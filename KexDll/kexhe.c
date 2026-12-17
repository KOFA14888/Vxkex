///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     kexhe.c
//
// Abstract:
//
//     Hard Error handler.
//
//     TODO: long term, perhaps add some more user friendly UI like in
//     0.0.0.3? however, in the absence of kexsrv this might be difficult.
//
// Author:
//
//     vxiiduu (29-Oct-2022)
//
// Environment:
//
//     During static import resolution. The hard error handler in this file
//     is specifically tailored for the subset of NTSTATUS values that can be
//     passed by NTDLL while loading static imports.
//
// Revision History:
//
//     vxiiduu              29-Oct-2022  Initial creation.
//     vxiiduu              05-Nov-2022  Remove ability to remove the HE hook.
//     vxiiduu              06-Nov-2022  KEXDLL init failure message now works
//                                       even if KexSrv is not running.
//     vxiiduu              05-Jan-2023  Convert to user friendly NTSTATUS.
//     vxiiduu              23-Jun-2026  Add MLS to KexDll message boxes.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kexdllp.h"

//
// Determine whether this NTSTATUS is a loader failure indicating that a DLL,
// or a function within a DLL, could not be found. These are the error codes
// which NTDLL passes to NtRaiseHardError while loading static imports, and
// they are also the errors which produce the classic "The program can't start
// because X.dll is missing" dialog box.
//
STATIC BOOLEAN KexpIsMissingComponentError(
	IN	NTSTATUS	ErrorStatus)
{
	switch (ErrorStatus) {
	case STATUS_DLL_NOT_FOUND:
	case STATUS_ENTRYPOINT_NOT_FOUND:
	case STATUS_PROCEDURE_NOT_FOUND:
	case STATUS_ORDINAL_NOT_FOUND:
		return TRUE;
	default:
		return FALSE;
	}
}

STATIC BOOLEAN KexpUsHasDllSuffix(
	IN	PCUNICODE_STRING	String)
{
	UNICODE_STRING DllSuffix;

	if (String == NULL || String->Buffer == NULL || String->Length == 0) {
		return FALSE;
	}

	RtlInitConstantUnicodeString(&DllSuffix, L".dll");

	return KexRtlUnicodeStringEndsWith(String, &DllSuffix, TRUE);
}

STATIC BOOLEAN KexpUsStartsWith(
	IN	PCUNICODE_STRING	String,
	IN	PCWSTR				Prefix)
{
	UNICODE_STRING PrefixUS;

	if (String == NULL || String->Buffer == NULL || String->Length == 0) {
		return FALSE;
	}

	RtlInitConstantUnicodeString(&PrefixUS, Prefix);

	return RtlPrefixUnicodeString(&PrefixUS, String, TRUE);
}

//
// Copy a counted UNICODE_STRING into a null terminated buffer, formatting it
// with an explicit precision so that a missing null terminator cannot cause
// a buffer overrun.
//
STATIC VOID KexpCopyUsToBuffer(
	IN	PCUNICODE_STRING	String,
	OUT	PWSTR				Buffer,
	IN	SIZE_T				BufferCch)
{
	if (BufferCch == 0) {
		return;
	}

	Buffer[0] = L'\0';

	if (String == NULL || String->Buffer == NULL || String->Length == 0) {
		return;
	}

	StringCchPrintf(
		Buffer,
		BufferCch,
		L"%.*s",
		(INT) (String->Length / sizeof(WCHAR)),
		String->Buffer);
}

//
// Returns TRUE if the DLL name refers to the Universal CRT or to a Microsoft
// Visual C++ runtime library. Missing files of these kinds are not caused by
// VxKex; they are caused by missing Windows updates or missing VC++
// Redistributable packages.
//
STATIC BOOLEAN KexpIsRuntimeLibraryDll(
	IN	PCUNICODE_STRING	DllName)
{
	if (DllName == NULL) {
		return FALSE;
	}

	return (BOOLEAN) (
		KexpUsStartsWith(DllName, L"api-ms-win-crt-") ||
		KexpUsStartsWith(DllName, L"ucrtbase") ||
		KexpUsStartsWith(DllName, L"vcruntime") ||
		KexpUsStartsWith(DllName, L"msvcp") ||
		KexpUsStartsWith(DllName, L"msvcr") ||
		KexpUsStartsWith(DllName, L"concrt"));
}

//
// Determine which troubleshooting hint should be displayed for a missing
// DLL or a missing function. Returns FALSE if only a generic hint is
// available.
//
STATIC BOOLEAN KexpGetMissingComponentHints(
	IN	NTSTATUS			ErrorStatus,
	IN	PCUNICODE_STRING	DllName OPTIONAL,
	IN	PCUNICODE_STRING	FunctionName OPTIONAL,
	OUT	PCWSTR				*HintRu,
	OUT	PCWSTR				*HintEn)
{
	BOOLEAN FunctionError;

	FunctionError = (BOOLEAN) (ErrorStatus != STATUS_DLL_NOT_FOUND &&
							   FunctionName != NULL &&
							   FunctionName->Length != 0);

	//
	// Runtime problems (including missing entry points inside ucrtbase.dll)
	// are always solved by installing the Universal CRT update and the
	// Visual C++ Redistributable.
	//

	if (KexpIsRuntimeLibraryDll(DllName)) {
		*HintRu =
			L"R\x0435\x0448\x0435\x043d\x0438\x0435: \x0443\x0441\x0442\x0430\x043d\x043e\x0432\x0438\x0442\x0435 "
			L"\x043e\x0431\x043d\x043e\x0432\x043b\x0435\x043d\x0438\x0435 KB2999226 (Universal CRT) \x0447\x0435\x0440\x0435\x0437\r\n"
			L"Windows Update \x0438\x043b\x0438 \x0441 \x0441\x0430\x0439\x0442\x0430 Microsoft, \x0437\x0430\x0442\x0435\x043c \x043f\x0435\x0440\x0435\x0443\x0441\x0442\x0430\x043d\x043e\x0432\x0438\x0442\x0435\r\n"
			L"\x043f\x0430\x043a\x0435\x0442 Microsoft Visual C++ Redistributable 2015-2022.";
		*HintEn =
			L"Solution: install update KB2999226 (Universal CRT) from\r\n"
			L"Windows Update or the Microsoft website, then reinstall the\r\n"
			L"Microsoft Visual C++ Redistributable 2015-2022 package.";
		return TRUE;
	}

	//
	// A missing function inside an otherwise existing DLL means that the
	// current version of VxKex does not implement that function yet.
	//

	if (FunctionError) {
		*HintRu =
			L"\x042d\x0442\x0430 \x0444\x0443\x043d\x043a\x0446\x0438\x044f \x0435\x0449\x0451 \x043d\x0435 \x0440\x0435\x0430\x043b\x0438\x0437\x043e\x0432\x0430\x043d\x0430 \x0432 \x0442\x0435\x043a\x0443\x0449\x0435\x0439 \x0432\x0435\x0440\x0441\x0438\x0438 VxKex.\r\n"
			L"\x041e\x0431\x043d\x043e\x0432\x0438\x0442\x0435 VxKex \x0438\x043b\x0438 \x043e\x0442\x043a\x043b\x044e\x0447\u0438\u0442\u0435 VxKex \x0434\u043b\u044f \u044d\u0442\u043e\u0439 \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u044b\r\n"
			L"(\u043f\u0440\u0430\u0432\u044b\u0439 \u043a\u043b\u0438\u043a \u043f\u043e \u0444\u0430\u0439\u043b\u0443 -> \u0432\u043a\u043b\u0430\u0434\u043a\u0430 VxKex).";
		*HintEn =
			L"This function is not yet implemented in this version of VxKex.\r\n"
			L"Update VxKex, or disable VxKex for this program\r\n"
			L"(file Properties -> VxKex tab).";
		return TRUE;
	}

	if (DllName == NULL) {
		return FALSE;
	}

	//
	// API set DLLs (api-ms-win-*, ext-ms-win-*) only exist on Windows 8 and
	// later. VxKex normally redirects them automatically, so if one is
	// still missing, VxKex is probably not enabled for this program.
	//

	if (KexpUsStartsWith(DllName, L"api-ms-win-") ||
		KexpUsStartsWith(DllName, L"ext-ms-win-")) {

		*HintRu =
			L"\u042d\u0442\u043e \u0441\u0438\u0441\u0442\u0435\u043c\u043d\u044b\u0439 API-\u043d\u0430\u0431\u043e\u0440 Windows 8/10/11.\r\n"
			L"\u0412\u043a\u043b\u044e\u0447\u0438\u0442\u0435 VxKex \u0434\u043b\u044f \u044d\u0442\u043e\u0439 \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u044b: \u043f\u0440\u0430\u0432\u044b\u0439 \u043a\u043b\u0438\u043a \u043f\u043e .exe\r\n"
			L"-> \u0421\u0432\u043e\u0439\u0441\u0442\u0432\u0430 -> \u0432\u043a\u043b\u0430\u0434\u043a\u0430 VxKex. \u0415\u0441\u043b\u0438 VxKex \u0443\u0436\u0435 \u0432\u043a\u043b\u044e\u0447\u0451\u043d \u2014 \u043e\u0431\u043d\u043e\u0432\u0438\u0442\u0435\r\n"
			L"VxKex \u0438 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 \u043e\u0431\u043d\u043e\u0432\u043b\u0435\u043d\u0438\u044f KB2533623 \u0438 KB2670838.";
		*HintEn =
			L"This is a Windows 8/10/11 system API set.\r\n"
			L"Enable VxKex for this program: right click the .exe ->\r\n"
			L"Properties -> VxKex tab. If VxKex is already enabled,\r\n"
			L"update VxKex and install updates KB2533623 and KB2670838.";
		return TRUE;
	}

	//
	// VxKex extension DLLs (kxbase.dll, kxnt.dll, ...) could not be found.
	// This means that KexDir is broken or that something (usually an
	// antivirus) removed the VxKex files.
	//

	if (KexpUsStartsWith(DllName, L"kx") ||
		KexpUsStartsWith(DllName, L"KexDll")) {

		*HintRu =
			L"\u0424\u0430\u0439\u043b\u044b \u043a\u043e\u043c\u043f\u043e\u043d\u0435\u043d\u0442\u043e\u0432 VxKex (kx*.dll) \u043d\u0435 \u043d\u0430\u0439\u0434\u0435\u043d\u044b.\r\n"
			L"\u041f\u0435\u0440\u0435\u0443\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 VxKex \u0438 \u043f\u0440\u043e\u0432\u0435\u0440\u044c\u0442\u0435, \u043d\u0435 \u0443\u0434\u0430\u043b\u044f\u0435\u0442 \u043b\u0438 \u0430\u043d\u0442\u0438\u0432\u0438\u0440\u0443\u0441\r\n"
			L"\u0444\u0430\u0439\u043b\u044b VxKex (\u0434\u043e\u0431\u0430\u0432\u044c\u0442\u0435 \u0438\u0441\u043a\u043b\u044e\u0447\u0435\u043d\u0438\u0435).";
		*HintEn =
			L"VxKex component files (kx*.dll) were not found.\r\n"
			L"Reinstall VxKex and check that your antivirus is not\r\n"
			L"deleting the VxKex files (add an exclusion).";
		return TRUE;
	}

	//
	// DirectX related DLLs.
	//

	if (KexpUsStartsWith(DllName, L"d3d") ||
		KexpUsStartsWith(DllName, L"dxgi") ||
		KexpUsStartsWith(DllName, L"d2d1") ||
		KexpUsStartsWith(DllName, L"dcomp") ||
		KexpUsStartsWith(DllName, L"opengl32")) {

		*HintRu =
			L"\u0423\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 \u043e\u0431\u043d\u043e\u0432\u043b\u0435\u043d\u0438\u0435 \u043f\u043b\u0430\u0442\u0444\u043e\u0440\u043c\u044b KB2670838 (Platform Update\r\n"
			L"\u0434\u043b\u044f Windows 7 SP1) \u0438 \u043e\u0431\u043d\u043e\u0432\u0438\u0442\u0435 \u0432\u0438\u0434\u0435\u043e\u0434\u0440\u0430\u0439\u0432\u0435\u0440.";
		*HintEn =
			L"Install update KB2670838 (Platform Update for Windows 7 SP1)\r\n"
			L"and update your graphics driver.";
		return TRUE;
	}

	//
	// XInput.
	//

	if (KexpUsStartsWith(DllName, L"xinput")) {
		*HintRu =
			L"\u0423\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 DirectX End-User Runtime (\u0438\u044e\u043d\u044c 2010)\r\n"
			L"\u0441 \u0441\u0430\u0439\u0442\u0430 Microsoft (\u0444\u0430\u0439\u043b dxwebsetup.exe).";
		*HintEn =
			L"Install the DirectX End-User Runtime (June 2010) from the\r\n"
			L"Microsoft website (dxwebsetup.exe).";
		return TRUE;
	}

	return FALSE;
}

//
// Display a detailed explanation of a missing DLL or missing function,
// written in both Russian and English, instead of the standard Windows
// error dialog. Returns TRUE if the message was displayed (in which case
// the original hard error must be suppressed), or FALSE if the caller
// should let the original hard error happen.
//
STATIC BOOLEAN KexpReportMissingComponent(
	IN	NTSTATUS			ErrorStatus,
	IN	PCUNICODE_STRING	StringParameter1,
	IN	PCUNICODE_STRING	StringParameter2)
{
	PCUNICODE_STRING DllName;
	PCUNICODE_STRING FunctionName;
	PCWSTR HintRu;
	PCWSTR HintEn;
	PCWSTR GenericRu;
	PCWSTR GenericEn;
	WCHAR DllBuf[256];
	WCHAR FuncBuf[256];
	WCHAR RuLine[512];
	WCHAR EnLine[512];
	WCHAR Message[3072];
	BOOLEAN FunctionError;

	DllName = NULL;
	FunctionName = NULL;

	//
	// The loader passes the DLL name, and for procedure errors also the
	// function name, as unicode string parameters. The exact order is not
	// guaranteed, so identify the parameters by looking for the ".dll"
	// suffix.
	//

	if (StringParameter1 != NULL && StringParameter1->Length != 0) {
		if (KexpUsHasDllSuffix(StringParameter1)) {
			DllName = StringParameter1;
		} else {
			FunctionName = StringParameter1;
		}
	}

	if (StringParameter2 != NULL && StringParameter2->Length != 0) {
		if (KexpUsHasDllSuffix(StringParameter2)) {
			DllName = StringParameter2;
		} else if (FunctionName == NULL) {
			FunctionName = StringParameter2;
		}
	}

	if (DllName == NULL) {
		//
		// Without a DLL name we cannot classify the problem, so let the
		// standard Windows error dialog handle it.
		//

		return FALSE;
	}

	KexpCopyUsToBuffer(DllName, DllBuf, ARRAYSIZE(DllBuf));
	KexpCopyUsToBuffer(FunctionName, FuncBuf, ARRAYSIZE(FuncBuf));

	FunctionError = (BOOLEAN) (ErrorStatus != STATUS_DLL_NOT_FOUND &&
							   FunctionName != NULL &&
							   FunctionName->Length != 0);

	if (FunctionError) {
		StringCchPrintf(
			RuLine,
			ARRAYSIZE(RuLine),
			L"\u041d\u0435 \u043d\u0430\u0439\u0434\u0435\u043d\u0430 \u0444\u0443\u043d\u043a\u0446\u0438\u044f:\r\n  %s\r\n\r\n\u0424\u0430\u0439\u043b:\r\n  %s",
			FuncBuf,
			DllBuf);

		StringCchPrintf(
			EnLine,
			ARRAYSIZE(EnLine),
			L"Function not found:\r\n  %s\r\n\r\nFile:\r\n  %s",
			FuncBuf,
			DllBuf);
	} else {
		StringCchPrintf(
			RuLine,
			ARRAYSIZE(RuLine),
			L"\u041d\u0435 \u043d\u0430\u0439\u0434\u0435\u043d \u0441\u0438\u0441\u0442\u0435\u043c\u043d\u044b\u0439 \u0444\u0430\u0439\u043b:\r\n  %s",
			DllBuf);

		StringCchPrintf(
			EnLine,
			ARRAYSIZE(EnLine),
			L"System file not found:\r\n  %s",
			DllBuf);
	}

	GenericRu =
		L"\u0420\u0435\u0448\u0435\u043d\u0438\u0435: \u043f\u0435\u0440\u0435\u0443\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u0443.\r\n"
		L"\u0415\u0441\u043b\u0438 \u0444\u0430\u0439\u043b \u043f\u0440\u0438\u043d\u0430\u0434\u043b\u0435\u0436\u0438\u0442 VxKex \u2014 \u043f\u0435\u0440\u0435\u0443\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 VxKex.";
	GenericEn =
		L"Solution: reinstall the program. If the file belongs to\r\n"
		L"VxKex, reinstall VxKex.";

	if (!KexpGetMissingComponentHints(
			ErrorStatus,
			DllName,
			FunctionName,
			&HintRu,
			&HintEn)) {

		HintRu = GenericRu;
		HintEn = GenericEn;
	}

	StringCchPrintf(
		Message,
		ARRAYSIZE(Message),
		L"VxKex \u2014 \u043e\u0448\u0438\u0431\u043a\u0430 \u0437\u0430\u0433\u0440\u0443\u0437\u043a\u0438 \u043a\u043e\u043c\u043f\u043e\u043d\u0435\u043d\u0442\u0430\r\n"
		L"========================================\r\n"
		L"%s\r\n\r\n"
		L"%s\r\n\r\n"
		L"\u041f\u043e\u0434\u0440\u043e\u0431\u043d\u043e\u0441\u0442\u0438 \u2014 \u0432 \u0436\u0443\u0440\u043d\u0430\u043b\u0435 VxKex (VxlView).\r\n"
		L"----------------------------------------\r\n"
		L"VxKex \u2014 component loading error\r\n"
		L"%s\r\n\r\n"
		L"%s",
		RuLine,
		HintRu,
		EnLine,
		HintEn);

	KexMessageBox(
		MB_OK | MB_ICONERROR | MB_SETFOREGROUND,
		L"VxKex",
		Message);

	return TRUE;
}

//
// Log hard errors.
//
NTSTATUS NTAPI Ext_NtRaiseHardError(
	IN	NTSTATUS	ErrorStatus,
	IN	ULONG		NumberOfParameters,
	IN	ULONG		UnicodeStringParameterMask,
	IN	PULONG_PTR	Parameters,
	IN	ULONG		ValidResponseOptions,
	OUT	PULONG		Response) PROTECTED_FUNCTION
{
	NTSTATUS Status;
	ULONG UlongParameter;
	PCUNICODE_STRING StringParameter1;
	PCUNICODE_STRING StringParameter2;
	CONST UNICODE_STRING BlankString = RTL_CONSTANT_STRING(L"");

	StringParameter1 = &BlankString;
	StringParameter2 = &BlankString;

	//
	// Check the parameters. If anything seems strange, just bail out and
	// let the original code deal with it.
	//

	if (NumberOfParameters == 0 || NumberOfParameters > 2) {
		// All valid error codes here have 1 or 2 params.
		goto BailOut;
	}

	if (NumberOfParameters == 2 && UnicodeStringParameterMask == 0) {
		// Can't have two ULONG parameters
		goto BailOut;
	}

	//
	// Check which members of the Parameters array are strings.
	//

	if (UnicodeStringParameterMask & 1) {
		StringParameter1 = (PCUNICODE_STRING) Parameters[0];
	} else {
		UlongParameter = (ULONG) Parameters[0];
	}

	if (NumberOfParameters >= 2) {
		if (UnicodeStringParameterMask & 2) {
			StringParameter2 = (PCUNICODE_STRING) Parameters[1];
		} else {
			UlongParameter = (ULONG) Parameters[1];
		}
	}

	KexLogErrorEvent(
		L"Hard Error handler has been called.\r\n\r\n"
		L"ErrorStatus:                  %s (0x%08lx)\r\n"
		L"NumberOfParameters:           0x%08lx\r\n"
		L"UnicodeStringParameterMask:   0x%08lx\r\n"
		L"Parameters:                   0x%p\r\n"
		L"ValidResponseOptions:         %lu\r\n"
		L"Response:                     0x%p\r\n\r\n"
		L"UlongParameter:               0x%08lx\r\n"
		L"StringParameter1:             \"%wZ\"\r\n"
		L"StringParameter2:             \"%wZ\"\r\n",
		KexRtlNtStatusToString(ErrorStatus),
		ErrorStatus,
		NumberOfParameters,
		UnicodeStringParameterMask,
		Parameters,
		ValidResponseOptions,
		Response,
		UlongParameter,
		StringParameter1,
		StringParameter2);

	//
	// If this is a missing DLL or missing function error, display our own
	// detailed explanation (in Russian and English) instead of the standard
	// Windows dialog, and suppress the original hard error so that the user
	// only sees one message box.
	//

	if (KexpIsMissingComponentError(ErrorStatus)) {
		if (KexpReportMissingComponent(
				ErrorStatus,
				StringParameter1,
				StringParameter2)) {

			if (Response != NULL) {
				*Response = ResponseOk;
			}

			return STATUS_SUCCESS;
		}
	}

	//
	// call original NtRaiseHardError
	//

BailOut:
	KexDebugCheckpoint();

	Status = KexNtRaiseHardError(
		ErrorStatus,
		NumberOfParameters,
		UnicodeStringParameterMask,
		Parameters,
		ValidResponseOptions,
		Response);

	return Status;
} PROTECTED_FUNCTION_END

VOID KexMessageBox(
	IN	ULONG	Flags,
	IN	PCWSTR	Caption OPTIONAL,
	IN	PCWSTR	Message OPTIONAL)
{
	UNICODE_STRING MessageUS;
	UNICODE_STRING CaptionUS;
	ULONG_PTR Parameters[4];
	ULONG Response;

	if (!Message) {
		Message = L"";
	}

	if (!Caption) {
		Caption = L"VxKex";
	}

	RtlInitUnicodeString(&CaptionUS, Caption);
	RtlInitUnicodeString(&MessageUS, Message);

	Parameters[0] = (ULONG_PTR) &MessageUS;
	Parameters[1] = (ULONG_PTR) &CaptionUS;
	Parameters[2] = Flags;						// MB_* from kexdllp.h
	Parameters[3] = INFINITE;					// Timeout in milliseconds

	KexNtRaiseHardError(
		STATUS_SERVICE_NOTIFICATION | HARDERROR_OVERRIDE_ERRORMODE,
		ARRAYSIZE(Parameters),
		3,
		Parameters,
		0,
		&Response);
}

VOID KexMessageBoxF(
	IN	ULONG	Flags,
	IN	PCWSTR	Caption OPTIONAL,
	IN	PCWSTR	Message OPTIONAL,
	IN	...)
{
	HRESULT Result;
	WCHAR Buffer[512];
	ARGLIST ArgList;

	va_start(ArgList, Message);

	Result = StringCchVPrintf(
		Buffer,
		ARRAYSIZE(Buffer),
		Message,
		ArgList);

	va_end(ArgList);

	ASSERT (SUCCEEDED(Result));

	if (SUCCEEDED(Result)) {
		KexMessageBox(Flags, Caption, Buffer);
	}
}

NORETURN VOID KexHeErrorBox(
	IN	PCWSTR	ErrorMessage)
{
	KexMessageBox(MB_ICONERROR, _(L"Application Error (VxKex)"), ErrorMessage);
	NtTerminateProcess(NtCurrentProcess(), STATUS_KEXDLL_INITIALIZATION_FAILURE);
}