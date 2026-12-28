///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     faulthk.c
//
// Abstract:
//
//     Recovery from data execution prevention violations which are caused by
//     applications that call the address of an export forwarder string.
//
//     The majority of KxNet's exports are export forwarders - see forwards.c.
//     A forwarder is stored in the export directory as the ASCII string
//     "ws2_32.accept" and the loader replaces it with the address of the real
//     function while resolving imports.
//
//     Some applications contain a hand-written implementation of
//     GetProcAddress which does not know about export forwarders. Such code
//     receives the address of the string instead of the address of the
//     function, calls it, and the processor attempts to fetch instructions
//     from KxNet's read-only data section. Data execution prevention refuses
//     to do that, so the process dies with a BEX64 event in kxnet.dll whose
//     "exception offset" points into the export directory (read-only data)
//     rather than into code, with exception code 0xc0000005 and exception
//     information 8 (dep violation on instruction fetch).
//
//     The handler below recognises exactly that situation, resolves the
//     forwarder itself, logs a full description of what happened (including
//     the module and offset which performed the call), and resumes the
//     faulting thread at the real function. The call therefore completes with
//     the arguments which the application originally passed, so the
//     application keeps working.
//
// Author:
//
//     VxKex contributors              17-Dec-2026  Initial creation.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxnetp.h"

//
// RtlAddVectoredExceptionHandler is exported by NTDLL but is not declared by
// the headers which VxKex includes, so declare it here.
//
NTSYSAPI
PVOID
NTAPI
RtlAddVectoredExceptionHandler(
	IN	ULONG						First,
	IN	PVECTORED_EXCEPTION_HANDLER	Handler);

STATIC PVOID KxNetImageBase = NULL;
STATIC ULONG KxNetImageSize = 0;
STATIC VOLATILE LONG KxNetForwarderFaults = 0;

//
// Applications which resolve imports with their own implementation of
// GetProcAddress do so for every function they use, every time, so the same
// forwarder strings are hit over and over again (a single run of one game
// produced more than 19,000 recoveries in a few seconds). The log is a
// memory-mapped file which grows without bound, so remember which forwarders
// have already been reported and only write a full log entry the first time
// each one is seen, plus a periodic summary.
//

#define KXNET_MAX_TRACKED_FORWARDERS 32

typedef struct {
	CHAR	Name[64];
	ULONG	Count;
} KXNET_FORWARDER_STAT, *PKXNET_FORWARDER_STAT;

STATIC KXNET_FORWARDER_STAT KxNetForwarderStats[KXNET_MAX_TRACKED_FORWARDERS];
STATIC ULONG KxNetForwarderStatsCount = 0;

STATIC VOID KxNetCopyAnsiString(
	OUT	PSTR	Destination,
	IN	ULONG	DestinationCch,
	IN	PCSTR	Source);

STATIC BOOLEAN KxNetNoteForwarder(
	IN	PCSTR	ForwarderString)
{
	ULONG Index;
	PKXNET_FORWARDER_STAT Stat;

	for (Index = 0; Index < KxNetForwarderStatsCount; ++Index) {
		Stat = &KxNetForwarderStats[Index];

		if (StringEqualA(Stat->Name, ForwarderString)) {
			++Stat->Count;
			return FALSE;
		}
	}

	if (KxNetForwarderStatsCount >= (ULONG) KXNET_MAX_TRACKED_FORWARDERS) {
		return FALSE;
	}

	Stat = &KxNetForwarderStats[KxNetForwarderStatsCount];
	Stat->Count = 1;
	KxNetCopyAnsiString(Stat->Name, (ULONG) ARRAYSIZE(Stat->Name), ForwarderString);
	++KxNetForwarderStatsCount;

	return TRUE;
}

//
// Copy an ANSI string into a buffer of the given size, always
// zero-terminating the result.
//
STATIC VOID KxNetCopyAnsiString(
	OUT	PSTR	Destination,
	IN	ULONG	DestinationCch,
	IN	PCSTR	Source)
{
	ULONG Index;

	if (!DestinationCch) {
		return;
	}

	for (Index = 0; Index < DestinationCch - 1; ++Index) {
		if (!Source[Index]) {
			break;
		}

		Destination[Index] = Source[Index];
	}

	Destination[Index] = '\0';
}

//
// Build the base name (without directory) of the module which contains the
// given address, and the offset of the address within that module.
//
STATIC VOID KxNetDescribeAddress(
	IN	PVOID	Address,
	OUT	PSTR	ModuleName,
	IN	ULONG	ModuleNameCch,
	OUT	PULONG	ModuleOffset)
{
	HMODULE Module;
	CHAR FullPath[MAX_PATH];
	ULONG Index;
	ULONG BaseNameIndex;

	*ModuleOffset = 0;

	if (!ModuleNameCch) {
		return;
	}

	ModuleName[0] = '\0';

	Module = NULL;

	unless (GetModuleHandleExA(
		GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		(PCSTR) Address,
		&Module)) {

		Module = NULL;
	}

	if (!Module) {
		KxNetCopyAnsiString(ModuleName, ModuleNameCch, "unknown");
		return;
	}

	*ModuleOffset = (ULONG) ((ULONG_PTR) Address - (ULONG_PTR) Module);

	if (!GetModuleFileNameA(Module, FullPath, (ULONG) ARRAYSIZE(FullPath))) {
		KxNetCopyAnsiString(ModuleName, ModuleNameCch, "unknown");
		return;
	}

	BaseNameIndex = 0;

	for (Index = 0; FullPath[Index] != '\0'; ++Index) {
		if (FullPath[Index] == '\\' || FullPath[Index] == '/') {
			BaseNameIndex = Index + 1;
		}
	}

	KxNetCopyAnsiString(ModuleName, ModuleNameCch, &FullPath[BaseNameIndex]);
}

//
// Determine whether the memory at the given address looks like an export
// forwarder string (e.g. "ws2_32.WSAPoll"). On success, a zero-terminated copy
// of the string is placed in Buffer.
//
STATIC BOOLEAN KxNetIsForwarderString(
	IN	PCSTR	Address,
	OUT	PSTR	Buffer,
	IN	ULONG	BufferCch)
{
	ULONG Index;
	ULONG Length;
	ULONG DotCount;
	BOOLEAN Terminated;
	CHAR Character;

	Length = 0;
	DotCount = 0;
	Terminated = FALSE;

	//
	// The faulting page must be committed (otherwise the fault would have been
	// an ordinary access violation while fetching the instruction, not a
	// dep violation), so reading from it is safe.
	//

	for (Index = 0; Index < BufferCch - 1; ++Index) {
		Character = Address[Index];

		if (Character == '\0') {
			Length = Index;
			Terminated = TRUE;
			break;
		}

		// Forwarder strings consist of printable ASCII characters only.
		if (Character < 0x20 || Character > 0x7E) {
			return FALSE;
		}

		if (Character == '.') {
			++DotCount;
		}

		Buffer[Index] = Character;
	}

	if (!Terminated || Length == 0 || DotCount != 1) {
		return FALSE;
	}

	Buffer[Length] = '\0';
	return TRUE;
}

//
// Resolve a forwarder string ("dllname.function") to the address of the real
// function. Returns NULL if the string cannot be resolved.
//
STATIC PVOID KxNetResolveForwarderString(
	IN	PCSTR	ForwarderString)
{
	CHAR DllName[48];
	CHAR FunctionName[64];
	ULONG Index;
	ULONG DotIndex;
	HMODULE TargetModule;
	PVOID TargetAddress;
	BOOLEAN DotFound;

	DotIndex = 0;
	DotFound = FALSE;

	for (Index = 0; Index < ARRAYSIZE(DllName) - 5; ++Index) {
		CHAR Character;

		Character = ForwarderString[Index];

		if (Character == '\0' || Character == '.') {
			DotIndex = Index;
			DotFound = (Character == '.');
			break;
		}

		DllName[Index] = Character;
	}

	if (!DotFound || DotIndex == 0) {
		return NULL;
	}

	// Append the file name extension, because forwarder strings don't include
	// it (e.g. "ws2_32.WSAPoll").
	DllName[DotIndex + 0] = '.';
	DllName[DotIndex + 1] = 'd';
	DllName[DotIndex + 2] = 'l';
	DllName[DotIndex + 3] = 'l';
	DllName[DotIndex + 4] = '\0';

	for (Index = 0; Index < ARRAYSIZE(FunctionName) - 1; ++Index) {
		CHAR Character;

		Character = ForwarderString[DotIndex + 1 + Index];

		if (Character == '\0') {
			break;
		}

		FunctionName[Index] = Character;
	}

	FunctionName[Index] = '\0';

	if (Index == 0) {
		return NULL;
	}

	TargetModule = GetModuleHandleA(DllName);

	if (!TargetModule) {
		TargetModule = LoadLibraryA(DllName);
	}

	if (!TargetModule) {
		return NULL;
	}

	TargetAddress = (PVOID) GetProcAddress(TargetModule, FunctionName);

	if (TargetAddress == (PVOID) ForwarderString) {
		return NULL;
	}

	return TargetAddress;
}

STATIC LONG NTAPI KxNetForwarderFaultHandler(
	IN	PEXCEPTION_POINTERS	ExceptionInfo)
{
	PEXCEPTION_RECORD ExceptionRecord;
	PCONTEXT ContextRecord;
	PVOID FaultAddress;
	PVOID TargetAddress;
	PVOID CallerAddress;
	CHAR ForwarderString[64];
	CHAR CallerModuleName[MAX_PATH];
	ULONG CallerModuleOffset;
	ULONG FaultCount;
	BOOLEAN ReportInDetail;

	ExceptionRecord = ExceptionInfo->ExceptionRecord;
	ContextRecord = ExceptionInfo->ContextRecord;

	if (ExceptionRecord->ExceptionCode != STATUS_ACCESS_VIOLATION) {
		return EXCEPTION_CONTINUE_SEARCH;
	}

	if (ExceptionRecord->NumberParameters < 2) {
		return EXCEPTION_CONTINUE_SEARCH;
	}

	//
	// ExceptionInformation[0] == 8 means that the processor tried to execute
	// non-executable memory. Anything else is an ordinary read or write
	// violation, which is not our business.
	//

	if (ExceptionRecord->ExceptionInformation[0] != 8) {
		return EXCEPTION_CONTINUE_SEARCH;
	}

	unless (KxNetImageBase) {
		return EXCEPTION_CONTINUE_SEARCH;
	}

	FaultAddress = (PVOID) ExceptionRecord->ExceptionInformation[1];

	unless ((ULONG_PTR) FaultAddress >= (ULONG_PTR) KxNetImageBase &&
			(ULONG_PTR) FaultAddress < (ULONG_PTR) KxNetImageBase + KxNetImageSize) {

		return EXCEPTION_CONTINUE_SEARCH;
	}

	//
	// Work out who is calling. For a call instruction, the return address is
	// at the top of the stack because the fault happens before the target
	// executes its first instruction.
	//

#ifdef KEX_ARCH_X64
	CallerAddress = (PVOID) *(PULONG_PTR) (ContextRecord->Rsp);
#else
	CallerAddress = (PVOID) *(PULONG) (ContextRecord->Esp);
#endif

	KxNetDescribeAddress(
		CallerAddress,
		CallerModuleName,
		(ULONG) ARRAYSIZE(CallerModuleName),
		&CallerModuleOffset);

	TargetAddress = NULL;

	if (KxNetIsForwarderString(FaultAddress, ForwarderString, (ULONG) ARRAYSIZE(ForwarderString))) {
		TargetAddress = KxNetResolveForwarderString(ForwarderString);
	}

	if (!TargetAddress) {
		KexLogWarningEvent(
			L"Data execution prevention violation at 0x%p, inside KxNet's "
			L"read-only data\r\n\r\n"
			L"Called from:   %hs+0x%lx\r\n"
			L"Cannot recover because the address does not contain a resolvable\r\n"
			L"export forwarder string.",
			FaultAddress,
			CallerModuleName,
			CallerModuleOffset);

		return EXCEPTION_CONTINUE_SEARCH;
	}

	FaultCount = (ULONG) InterlockedIncrement(&KxNetForwarderFaults);
	ReportInDetail = KxNetNoteForwarder(ForwarderString);

	if (!ReportInDetail) {
		if (FaultCount % 2000U == 0) {
			KexLogDetailEvent(
				L"%lu calls to export forwarder strings redirected so far "
				L"(last one: \"%hs\")",
				FaultCount,
				ForwarderString);
		}

#ifdef KEX_ARCH_X64
		ContextRecord->Rip = (DWORD64) TargetAddress;
#else
		ContextRecord->Eip = (DWORD) TargetAddress;
#endif

		return EXCEPTION_CONTINUE_EXECUTION;
	}

	KexLogWarningEvent(
		L"Recovered from a call to an export forwarder string\r\n\r\n"
		L"Forwarder string:  \"%hs\"\r\n"
		L"Faulting address:  0x%p (KxNet read-only data)\r\n"
		L"Real function:     0x%p\r\n"
		L"Called from:       %hs+0x%lx\r\n\r\n"
		L"The application resolves imports with its own implementation of\r\n"
		L"GetProcAddress, which does not support export forwarders, so it\r\n"
		L"called the address of the forwarder string instead of the address of\r\n"
		L"the function. The call has been redirected to the real function and\r\n"
		L"execution continues normally.\r\n\r\n"
		L"Further calls to the same function will not be logged individually.",
		ForwarderString,
		FaultAddress,
		TargetAddress,
		CallerModuleName,
		CallerModuleOffset);

#ifdef KEX_ARCH_X64
	ContextRecord->Rip = (DWORD64) TargetAddress;
#else
	ContextRecord->Eip = (DWORD) TargetAddress;
#endif

	return EXCEPTION_CONTINUE_EXECUTION;
}

VOID KexNetInstallForwarderFaultHandler(
	IN	PVOID	DllHandle)
{
	PIMAGE_DOS_HEADER DosHeader;
	PIMAGE_NT_HEADERS NtHeaders;

	DosHeader = (PIMAGE_DOS_HEADER) DllHandle;

	if (DosHeader->e_magic != IMAGE_DOS_SIGNATURE) {
		return;
	}

	NtHeaders = (PIMAGE_NT_HEADERS) RVA_TO_VA(DllHandle, DosHeader->e_lfanew);

	if (NtHeaders->Signature != IMAGE_NT_SIGNATURE) {
		return;
	}

	KxNetImageBase = DllHandle;
	KxNetImageSize = NtHeaders->OptionalHeader.SizeOfImage;

	//
	// A vectored exception handler is used instead of a structured exception
	// handler because it does not require /EHsc, it can be installed once for
	// the whole process, and because it must see exceptions raised by any
	// thread of the process, not just the thread which happens to be inside
	// KxNet's code.
	//

	RtlAddVectoredExceptionHandler(1, KxNetForwarderFaultHandler);
}
