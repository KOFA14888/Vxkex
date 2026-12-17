///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     verspoof.c
//
// Abstract:
//
//     Contains routines for spoofing Windows version.
//
// Author:
//
//     vxiiduu (06-Nov-2022)
//
// Revision History:
//
//     vxiiduu              06-Nov-2022  Initial creation.
//     vxiiduu              07-Nov-2022  Increase resilience of KexApplyVersionSpoof
//     vxiiduu              05-Jan-2023  Convert to user friendly NTSTATUS.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kexdllp.h"

PCWSTR HumanReadableWinVerSpoof[] = {
	L"None",
	L"Windows 7 SP1",
	L"Windows 8",
	L"Windows 8.1",
	L"Windows 10",
	L"Windows 11"
};

UNICODE_STRING CSDVersionUnicodeString;

STATIC NTSTATUS NTAPI Ext_RtlGetVersion(
	OUT	PRTL_OSVERSIONINFOEXW	Version)
{
	PPEB Peb;

	Peb = NtCurrentPeb();

	Version->dwMajorVersion	= Peb->OSMajorVersion;
	Version->dwMinorVersion	= Peb->OSMinorVersion;
	Version->dwBuildNumber	= Peb->OSBuildNumber;
	Version->dwPlatformId	= Peb->OSPlatformId;

	if (Peb->CSDVersion.Buffer && Peb->CSDVersion.Buffer[0] != '\0') {
		StringCchCopy(
			Version->szCSDVersion,
			ARRAYSIZE(Version->szCSDVersion),
			Peb->CSDVersion.Buffer);
	} else {
		Version->szCSDVersion[0] = '\0';
	}

	if (Version->dwOSVersionInfoSize == sizeof(RTL_OSVERSIONINFOEXW)) {
		NT_PRODUCT_TYPE ProductType;

		Version->wServicePackMajor	= HIBYTE(Peb->OSCSDVersion);
		Version->wServicePackMinor	= LOBYTE(Peb->OSCSDVersion);
		Version->wSuiteMask			= (WORD) SharedUserData->SuiteMask;
		Version->wProductType		= 0;

		if (RtlGetNtProductType(&ProductType)) {
			Version->wProductType = ProductType;
		}

		if (ProductType == NtProductWinNt) {
			Version->wSuiteMask &= ~VER_SUITE_TERMINAL;
		}
	}

	if (AshModuleIsWindowsModule(ReturnAddress()) &&
		!AshModuleBaseNameIs(ReturnAddress(), L"kernelbase.dll") &&
		!AshModuleBaseNameIs(ReturnAddress(), L"ntdll.dll")) {

		//
		// WinInet calls RtlGetVersion at some point in its DllMain and if we
		// don't return 6.1 then it will cause problems with connectivity.
		//
		// We'll return the real Windows version for all Windows DLLs except
		// for kernelbase and ntdll, which call RtlGetVersion and can leak the
		// real version number to the target application.
		//

		Version->dwMajorVersion	= 6;
		Version->dwMinorVersion	= 1;
		Version->dwBuildNumber	= 7601;
	} else if (AshModuleBaseNameIs(ReturnAddress(), L"System.Private.CoreLib.dll")) {
		//
		// As far as I can tell, System.Private.CoreLib is what tells "managed code" the
		// Windows version, so that's all we need to spoof.
		// Keep in mind that we need all this code here because the PEB version is not
		// spoofed for .NET applications because it will break .NET.
		//

		Version->szCSDVersion[0] = '\0';

		if (Version->dwOSVersionInfoSize == sizeof(RTL_OSVERSIONINFOEXW)) {
			Version->wServicePackMajor = 0;
			Version->wServicePackMinor = 0;
		}

		switch (KexData->IfeoParameters.WinVerSpoof) {
		case WinVerSpoofWin7: // SP1
			Version->dwMajorVersion		= 6;
			Version->dwMinorVersion		= 1;
			Version->dwBuildNumber		= 7601;

			if (Version->dwOSVersionInfoSize == sizeof(RTL_OSVERSIONINFOEXW)) {
				Version->wServicePackMajor	= 1;
				Version->wServicePackMinor	= 0;
			}
			
			StringCchCopy(
				Version->szCSDVersion,
				ARRAYSIZE(Version->szCSDVersion),
				L"Service Pack 1");

			break;
		case WinVerSpoofWin8:
			Version->dwMajorVersion		= 6;
			Version->dwMinorVersion		= 2;
			Version->dwBuildNumber		= 9200;
			break;
		case WinVerSpoofWin8Point1:
			Version->dwMajorVersion		= 6;
			Version->dwMinorVersion		= 3;
			Version->dwBuildNumber		= 9600;
			break;
		case WinVerSpoofWin10:
			Version->dwMajorVersion		= 10;
			Version->dwMinorVersion		= 0;
			Version->dwBuildNumber		= 19044;
			break;
		case WinVerSpoofWin11:
		default:
			Version->dwMajorVersion		= 10;
			Version->dwMinorVersion		= 0;
			Version->dwBuildNumber		= 22000;
			break;
		}
	}

	return STATUS_SUCCESS;
}

STATIC VOID NTAPI Ext_RtlGetNtVersionNumbers(
	OUT	PULONG	MajorVersion OPTIONAL,
	OUT	PULONG	MinorVersion OPTIONAL,
	OUT	PULONG	BuildNumber OPTIONAL)
{
	PPEB Peb;
	ULONG ReturnMajorVersion;
	ULONG ReturnMinorVersion;
	ULONG ReturnBuildNumber;

	Peb = NtCurrentPeb();
	ReturnMajorVersion = Peb->OSMajorVersion;
	ReturnMinorVersion = Peb->OSMinorVersion;
	ReturnBuildNumber = Peb->OSBuildNumber;

	//
	// If a call to this function comes from a native Windows DLL, we will
	// return the real version numbers.
	//
	// MSVCRT.DLL checks to see if it's running on the intended OS
	// version and will fail in its DllMain if that isn't the case.
	//

	if (AshModuleIsWindowsModule(ReturnAddress())) {
		ReturnMajorVersion = 6;
		ReturnMinorVersion = 1;
		ReturnBuildNumber = 7601;
	}

	if (MajorVersion) {
		*MajorVersion = ReturnMajorVersion;
	}

	if (MinorVersion) {
		*MinorVersion = ReturnMinorVersion;
	}

	if (BuildNumber) {
		*BuildNumber = ReturnBuildNumber | 0xF0000000;
	}
}

//
// Evaluate a single version field comparison, as specified by one nibble of
// the ConditionMask parameter of RtlVerifyVersionInfo.
//
STATIC BOOLEAN KexpVersionFieldSatisfiesCondition(
	IN	ULONG	Current,
	IN	ULONG	Requested,
	IN	ULONG	Condition)
{
	switch (Condition) {
	case VER_EQUAL:
		return (BOOLEAN) (Current == Requested);
	case VER_GREATER:
		return (BOOLEAN) (Current > Requested);
	case VER_GREATER_EQUAL:
		return (BOOLEAN) (Current >= Requested);
	case VER_LESS:
		return (BOOLEAN) (Current < Requested);
	case VER_LESS_EQUAL:
		return (BOOLEAN) (Current <= Requested);
	case VER_AND:
		return (BOOLEAN) ((Current & Requested) == Requested);
	case VER_OR:
		return (BOOLEAN) ((Current & Requested) != 0);
	default:
		return FALSE;
	}
}

//
// Hook for ntdll!RtlVerifyVersionInfo, which is what kernel32!
// VerifyVersionInfoW ultimately calls. Without this hook, applications
// which use VerifyVersionInfo or the VersionHelpers API (IsWindows10OrGreater
// and friends) would see the real Windows 7 version even when version
// spoofing is enabled, which causes many applications, game launchers and
// anti-cheat components to refuse to start with "Windows 10 or newer
// required" errors. Evaluating the requested version against the spoofed
// version keeps all version APIs consistent with each other.
//
STATIC NTSTATUS NTAPI Ext_RtlVerifyVersionInfo(
	IN	PRTL_OSVERSIONINFOEXW	VersionInfo,
	IN	ULONG					TypeMask,
	IN	ULONGLONG				ConditionMask)
{
	ULONG CurrentMajorVersion;
	ULONG CurrentMinorVersion;
	ULONG CurrentBuildNumber;
	ULONG CurrentServicePackMajor;
	ULONG CurrentServicePackMinor;
	ULONG CurrentPlatformId;
	ULONG CurrentSuiteMask;
	ULONG CurrentProductType;
	NT_PRODUCT_TYPE ProductType;
	ULONG Index;
	ULONG Condition;
	ULONG Current;
	ULONG Requested;

	if (VersionInfo == NULL ||
		VersionInfo->dwOSVersionInfoSize != sizeof(RTL_OSVERSIONINFOEXW)) {

		return STATUS_INVALID_PARAMETER;
	}

	//
	// Determine the version that the application is supposed to see. This
	// must match the values which KexApplyVersionSpoof writes into the PEB
	// and returns from the RtlGetVersion hook.
	//

	switch (KexData->IfeoParameters.WinVerSpoof) {
	case WinVerSpoofWin7:
		CurrentMajorVersion = 6;
		CurrentMinorVersion = 1;
		CurrentBuildNumber = 7601;
		CurrentServicePackMajor = 1;
		CurrentServicePackMinor = 0;
		break;
	case WinVerSpoofWin8:
		CurrentMajorVersion = 6;
		CurrentMinorVersion = 2;
		CurrentBuildNumber = 9200;
		CurrentServicePackMajor = 0;
		CurrentServicePackMinor = 0;
		break;
	case WinVerSpoofWin8Point1:
		CurrentMajorVersion = 6;
		CurrentMinorVersion = 3;
		CurrentBuildNumber = 9600;
		CurrentServicePackMajor = 0;
		CurrentServicePackMinor = 0;
		break;
	case WinVerSpoofWin10:
		CurrentMajorVersion = 10;
		CurrentMinorVersion = 0;
		CurrentBuildNumber = 19044;
		CurrentServicePackMajor = 0;
		CurrentServicePackMinor = 0;
		break;
	case WinVerSpoofWin11:
	default:
		CurrentMajorVersion = 10;
		CurrentMinorVersion = 0;
		CurrentBuildNumber = 22000;
		CurrentServicePackMajor = 0;
		CurrentServicePackMinor = 0;
		break;
	}

	CurrentPlatformId = VER_PLATFORM_WIN32_NT;
	CurrentSuiteMask = (ULONG) SharedUserData->SuiteMask;
	CurrentProductType = VER_NT_WORKSTATION;

	if (RtlGetNtProductType(&ProductType)) {
		CurrentProductType = (ULONG) ProductType;
	}

	//
	// Validate TypeMask and the condition nibbles, in the same way that the
	// real RtlVerifyVersionInfo does.
	//

	if (TypeMask == 0 ||
		(TypeMask & ~(VER_MINORVERSION |
					  VER_MAJORVERSION |
					  VER_BUILDNUMBER |
					  VER_PLATFORMID |
					  VER_SERVICEPACKMINOR |
					  VER_SERVICEPACKMAJOR |
					  VER_SUITENAME |
					  VER_PRODUCT_TYPE))) {

		return STATUS_INVALID_PARAMETER;
	}

	//
	// Each bit of TypeMask has an associated 4-bit condition within
	// ConditionMask, at the nibble position equal to the bit position.
	//

	for (Index = 0; Index < 8; ++Index) {
		if (!(TypeMask & (1UL << Index))) {
			continue;
		}

		Condition = (ULONG) ((ConditionMask >> (Index * 4)) & 0xF);

		if (Condition == 0 || Condition >= VER_CONDITION_MAXIMUM) {
			return STATUS_INVALID_PARAMETER;
		}

		switch (1UL << Index) {
		case VER_MINORVERSION:
			Current = CurrentMinorVersion;
			Requested = VersionInfo->dwMinorVersion;
			break;
		case VER_MAJORVERSION:
			Current = CurrentMajorVersion;
			Requested = VersionInfo->dwMajorVersion;
			break;
		case VER_BUILDNUMBER:
			Current = CurrentBuildNumber;
			Requested = VersionInfo->dwBuildNumber;
			break;
		case VER_PLATFORMID:
			Current = CurrentPlatformId;
			Requested = VersionInfo->dwPlatformId;
			break;
		case VER_SERVICEPACKMINOR:
			Current = CurrentServicePackMinor;
			Requested = VersionInfo->wServicePackMinor;
			break;
		case VER_SERVICEPACKMAJOR:
			Current = CurrentServicePackMajor;
			Requested = VersionInfo->wServicePackMajor;
			break;
		case VER_SUITENAME:
			Current = CurrentSuiteMask;
			Requested = VersionInfo->wSuiteMask;
			break;
		case VER_PRODUCT_TYPE:
			Current = CurrentProductType;
			Requested = VersionInfo->wProductType;
			break;
		default:
			return STATUS_INVALID_PARAMETER;
		}

		if (!KexpVersionFieldSatisfiesCondition(Current, Requested, Condition)) {
			return STATUS_REVISION_MISMATCH;
		}
	}

	return STATUS_SUCCESS;
}

VOID KexApplyVersionSpoof(
	VOID)
{
	PPEB Peb;
	ULONG MajorVersion;
	ULONG MinorVersion;
	USHORT BuildNumber;
	USHORT CSDVersion;

	if (KexData->IfeoParameters.WinVerSpoof == WinVerSpoofNone) {
		KexLogDebugEvent(L"Not spoofing Windows version since it is not requested.");
		return;
	}

	KexLogInformationEvent(
		L"Applying Windows version spoof: %s",
		ARRAY_LOOKUP_BOUNDS_CHECKED(HumanReadableWinVerSpoof, KexData->IfeoParameters.WinVerSpoof));

	//
	// Hook RtlGetVersion specially because its return value needs to be different
	// depending on what module is calling it.
	//

	KexHkInstallBasicHook(RtlGetVersion, Ext_RtlGetVersion, NULL);

	//
	// APPSPECIFICHACK: Spoof version of .NET applications without breaking .NET
	// Only leave the RtlGetVersion hook active and leave everything else the same.
	//

	unless (KexData->IfeoParameters.DisableAppSpecific) {
		if (AshExeBaseNameIs(L"HandBrake.exe") ||
			AshExeBaseNameIs(L"HandBrake.Worker.exe") ||
			AshExeBaseNameIs(L"osu!.exe") ||
			AshExeBaseNameIs(L"paintdotnet.exe") ||
			AshExeBaseNameIs(L"ChocolateyGui.exe")) {
			
			return;
		}
	}

	Peb = NtCurrentPeb();

	//
	// CSDVersion is the service pack number, and therefore should be 0
	// for anything higher than Windows 7 since those OSes don't have any
	// service packs.
	//

	CSDVersion = 0;
	RtlInitConstantUnicodeString(&CSDVersionUnicodeString, L"");

	switch (KexData->IfeoParameters.WinVerSpoof) {
	case WinVerSpoofWin7:
		// Spoofing Windows 7 on Windows 7 is mainly meant for users of Win7 RTM,
		// since there are some programs which require SP1.
		MajorVersion = 6;
		MinorVersion = 1;
		BuildNumber = 7601;
		CSDVersion = 0x100;
		RtlInitConstantUnicodeString(&CSDVersionUnicodeString, L"Service Pack 1");
		break;
	case WinVerSpoofWin8:
		MajorVersion = 6;
		MinorVersion = 2;
		BuildNumber = 9200;
		break;
	case WinVerSpoofWin8Point1:
		MajorVersion = 6;
		MinorVersion = 3;
		BuildNumber = 9600;
		break;
	case WinVerSpoofWin10:
		MajorVersion = 10;
		MinorVersion = 0;
		BuildNumber = 19044; // Win10 21H2
		break;
	case WinVerSpoofWin11:
	default: // default case should always be at the highest win version
		MajorVersion = 10;
		MinorVersion = 0;
		BuildNumber = 22000; // Win11 21H2
		break;
	}

	Peb->OSMajorVersion = MajorVersion;
	Peb->OSMinorVersion = MinorVersion;
	Peb->OSBuildNumber = BuildNumber;
	Peb->OSCSDVersion = CSDVersion;
	Peb->CSDVersion = CSDVersionUnicodeString;

	//
	// RtlGetNtVersionNumbers has hard coded numbers, so we have to hook and
	// replace it with a custom function.
	//

	KexHkInstallBasicHook(RtlGetNtVersionNumbers, Ext_RtlGetNtVersionNumbers, NULL);

	//
	// Hook RtlVerifyVersionInfo (called by VerifyVersionInfo and the
	// VersionHelpers API) so that version checks are evaluated against the
	// spoofed version. Game launchers and anti-cheat components commonly
	// use these APIs to require "Windows 10 or newer", so without this hook
	// they would see the real Windows 7 version and refuse to start.
	//

	KexHkInstallBasicHook(RtlVerifyVersionInfo, Ext_RtlVerifyVersionInfo, NULL);

	//
	// Strong version spoofing is anything that involves runtime performance
	// penalty, or a potential application compatibility penalty to apply.
	// For example, spoofing the version number in the registry, in the file
	// system, or in SharedUserData.
	//
	// The StrongVersionSpoof IFEO parameter is a bit field.
	//
	
	if (KexData->IfeoParameters.StrongVersionSpoof & KEX_STRONGSPOOF_SHAREDUSERDATA) {
		NTSTATUS Status;
		PVOID SharedUserDataPageAddress;
		SIZE_T SharedUserDataSize;
		ULONG OldProtect;

		//
		// SharedUserData spoofing requires additional support from BASE dlls
		// and even then, may cause an app compat problem if anything reads
		// from it directly.
		//
		// We are lucky in that it can be made read-write, but any write to it
		// will cause the system time fields to stop updating, as the page is
		// copy on write.
		//

		SharedUserDataPageAddress = SharedUserData;
		SharedUserDataSize = sizeof(KUSER_SHARED_DATA);
		Status = NtProtectVirtualMemory(
			NtCurrentProcess(),
			&SharedUserDataPageAddress,
			&SharedUserDataSize,
			PAGE_READWRITE,
			&OldProtect);

		if (NT_SUCCESS(Status)) {
			SharedUserData->NtMajorVersion = MajorVersion;
			SharedUserData->NtMinorVersion = MinorVersion;

			if (MajorVersion >= 10) {
				// win10+ only field, reserved in win7
				SharedUserData->NtBuildNumber = BuildNumber;
			}

			//
			// Performance counter is queried from SharedUserData directly
			// unless bit 1 of TscQpcData (i.e. TscQpcEnabled) is cleared.
			// See RtlQueryPerformanceCounter for more information.
			//
			SharedUserData->TscQpcEnabled = FALSE;

			//
			// The NtQuerySystemTime stub actually reads from SharedUserData,
			// which is why we need to redirect it to the custom syscall stub.
			//
			KexHkInstallBasicHook(NtQuerySystemTime, KexNtQuerySystemTime, NULL);
		} else {
			KexLogWarningEvent(
				L"Failed to make SharedUserData read-write.\r\n\r\n"
				L"NTSTATUS error code: %s",
				KexRtlNtStatusToString(Status));
		}
	}
	
	//
	// TODO: Implement registry strong spoofing.
	//
}