//////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     diag.c
//
// Abstract:
//
//     System diagnostics for the KexTray control panel: checks that the
//     required Windows 7 updates are installed (KB2533623, KB2670838,
//     KB2999226, SHA-2 signing updates KB4474419/KB4471318), whether test
//     signing is enabled, whether anti-cheat services (BattlEye, Easy
//     Anti-Cheat) are present and running, and whether a Roblox client is
//     installed. Also assembles a plain-text report for the clipboard.
//
// Environment:
//
//     Win32 mode.
//
//////////////////////////////////////////////////////////////////////////////

#include "kextray.h"

//
// Query a file version number. Returns TRUE on success.
//

STATIC BOOLEAN KexTrayQueryFileVersion(
	IN	PCWSTR	FilePath,
	OUT	PULONG	Major,
	OUT	PULONG	Minor)
{
	VS_FIXEDFILEINFO *FileInfo;
	UINT FileInfoSize;
	DWORD Handle;
	DWORD Size;

	*Major = 0;
	*Minor = 0;

	Handle = 0;
	Size = GetFileVersionInfoSizeW(FilePath, &Handle);

	if (Size == 0) {
		return FALSE;
	}

	{
		HGLOBAL Buffer;

		Buffer = GlobalAlloc(GMEM_FIXED, Size);

		if (Buffer == NULL) {
			return FALSE;
		}

		if (!GetFileVersionInfoW(FilePath, 0, Size, Buffer) ||
			!VerQueryValueW(Buffer, L"\\", (LPVOID *)&FileInfo, &FileInfoSize)) {
			GlobalFree(Buffer);
			return FALSE;
		}

		*Major = HIWORD(FileInfo->dwFileVersionMS);
		*Minor = LOWORD(FileInfo->dwFileVersionMS);
		GlobalFree(Buffer);
	}

	return TRUE;
}

//
// Query the state of a Windows service.
//

STATIC BOOLEAN KexTrayQueryService(
	IN	PCWSTR		ServiceName,
	OUT	PBOOLEAN	Exists,
	OUT	PBOOLEAN	Running)
{
	SC_HANDLE ServiceManager;
	SC_HANDLE Service;
	SERVICE_STATUS_PROCESS Status;
	DWORD Needed;

	*Exists = FALSE;
	*Running = FALSE;

	ServiceManager = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);

	if (ServiceManager == NULL) {
		return FALSE;
	}

	Service = OpenServiceW(
		ServiceManager,
		ServiceName,
		SERVICE_QUERY_STATUS);

	if (Service == NULL) {
		CloseServiceHandle(ServiceManager);
		return TRUE;
	}

	*Exists = TRUE;

	if (QueryServiceStatusEx(
			Service,
			SC_STATUS_PROCESS_INFO,
			(PBYTE)&Status,
			sizeof(Status),
			&Needed)) {
		*Running = (Status.dwCurrentState == SERVICE_RUNNING);
	}

	CloseServiceHandle(Service);
	CloseServiceHandle(ServiceManager);
	return TRUE;
}

//
// Search the CBS package store for a package whose name begins with the
// given prefix (for example, "Package_for_KB4474419").
//

STATIC BOOLEAN KexTrayCbsPackagePresent(
	IN	PCWSTR	PackagePrefix)
{
	HKEY KeyHandle;
	UNICODE_STRING Prefix;
	UNICODE_STRING Name;
	WCHAR NameBuffer[256];
	ULONG Index;
	ULONG NameLength;

	KeyHandle = NULL;

	if (RegOpenKeyExW(
			HKLM,
			L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion"
			L"\\Component Based Servicing\\Packages",
			0,
			KEY_READ,
			&KeyHandle) != ERROR_SUCCESS) {
		return FALSE;
	}

	RtlInitUnicodeString(&Prefix, PackagePrefix);
	Index = 0;

	for (;;) {
		NameLength = (ULONG)(ARRAYSIZE(NameBuffer) - 1);
		NameBuffer[0] = L'\0';

		if (RegEnumKeyExW(
				KeyHandle,
				Index,
				NameBuffer,
				&NameLength,
				NULL,
				NULL,
				NULL,
				NULL) != ERROR_SUCCESS) {
			break;
		}

		Index = Index + 1;
		NameBuffer[NameLength] = L'\0';

		RtlInitUnicodeString(&Name, NameBuffer);

		if (RtlPrefixUnicodeString(&Prefix, &Name, TRUE)) {
			RegCloseKey(KeyHandle);
			return TRUE;
		}
	}

	RegCloseKey(KeyHandle);
	return FALSE;
}

//
// Determine whether test signing is enabled by capturing the output of
// "bcdedit /enum {current}".
//

STATIC BOOLEAN KexTrayQueryTestSigning(
	OUT	PBOOLEAN	Readable,
	OUT	PBOOLEAN	Enabled)
{
	SECURITY_ATTRIBUTES SecurityAttributes;
	STARTUPINFOW StartupInfo;
	PROCESS_INFORMATION ProcessInfo;
	HANDLE ReadHandle;
	HANDLE WriteHandle;
	CHAR Buffer[4096];
	WCHAR WideBuffer[2048];
	WCHAR CommandLine[] = L"bcdedit.exe /enum {current}";
	ULONG BytesRead;
	ULONG Index;
	ULONG WideLength;

	*Readable = FALSE;
	*Enabled = FALSE;

	RtlZeroMemory(&SecurityAttributes, sizeof(SecurityAttributes));
	SecurityAttributes.nLength = sizeof(SecurityAttributes);
	SecurityAttributes.bInheritHandle = TRUE;

	if (!CreatePipe(&ReadHandle, &WriteHandle, &SecurityAttributes, 0)) {
		return FALSE;
	}

	RtlZeroMemory(&StartupInfo, sizeof(StartupInfo));
	StartupInfo.cb = sizeof(StartupInfo);
	StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
	StartupInfo.wShowWindow = SW_HIDE;
	StartupInfo.hStdOutput = WriteHandle;
	StartupInfo.hStdError = WriteHandle;
	StartupInfo.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

	RtlZeroMemory(&ProcessInfo, sizeof(ProcessInfo));

	if (!CreateProcessW(
			NULL,
			CommandLine,
			NULL,
			NULL,
			TRUE,
			CREATE_NO_WINDOW,
			NULL,
			NULL,
			&StartupInfo,
			&ProcessInfo)) {
		CloseHandle(ReadHandle);
		CloseHandle(WriteHandle);
		return FALSE;
	}

	//
	// The write end must be closed before reading, or ReadFile will not
	// return after the child exits.
	//

	CloseHandle(WriteHandle);

	BytesRead = 0;

	for (;;) {
		ULONG Chunk;

		Chunk = 0;

		if (!ReadFile(
				ReadHandle,
				Buffer + BytesRead,
				(DWORD)(sizeof(Buffer) - BytesRead - 1),
				&Chunk,
				NULL) ||
			Chunk == 0) {
			break;
		}

		BytesRead = BytesRead + Chunk;

		if (BytesRead >= sizeof(Buffer) - 1) {
			break;
		}
	}

	CloseHandle(ReadHandle);
	WaitForSingleObject(ProcessInfo.hProcess, 10000);
	CloseHandle(ProcessInfo.hProcess);
	CloseHandle(ProcessInfo.hThread);

	if (BytesRead == 0) {
		return FALSE;
	}

	Buffer[BytesRead] = '\0';

	WideLength = MultiByteToWideChar(
		CP_ACP,
		0,
		Buffer,
		(DWORD)BytesRead,
		WideBuffer,
		(ARRAYSIZE(WideBuffer) - 1));

	if (WideLength == 0) {
		return FALSE;
	}

	WideBuffer[WideLength] = L'\0';
	*Readable = TRUE;

	//
	// Look for "testsigning" followed by whitespace and "yes".
	//

	for (Index = 0; Index + 10 < ARRAYSIZE(WideBuffer); Index = Index + 1) {
		if ((WideBuffer[Index] == L't' || WideBuffer[Index] == L'T') &&
			(WideBuffer[Index + 1] == L'e' || WideBuffer[Index + 1] == L'E') &&
			(WideBuffer[Index + 2] == L's' || WideBuffer[Index + 2] == L'S') &&
			(WideBuffer[Index + 3] == L't' || WideBuffer[Index + 3] == L'T') &&
			(WideBuffer[Index + 4] == L's' || WideBuffer[Index + 4] == L'S') &&
			(WideBuffer[Index + 5] == L'i' || WideBuffer[Index + 5] == L'I') &&
			(WideBuffer[Index + 6] == L'g' || WideBuffer[Index + 6] == L'G') &&
			(WideBuffer[Index + 7] == L'n' || WideBuffer[Index + 7] == L'N') &&
			(WideBuffer[Index + 8] == L'i' || WideBuffer[Index + 8] == L'I') &&
			(WideBuffer[Index + 9] == L'n' || WideBuffer[Index + 9] == L'N') &&
			(WideBuffer[Index + 10] == L'g' || WideBuffer[Index + 10] == L'G')) {
			ULONG Cursor;

			Cursor = Index + 11;

			while (WideBuffer[Cursor] == L' ' || WideBuffer[Cursor] == L'\t') {
				Cursor = Cursor + 1;
			}

			if (WideBuffer[Cursor] == L'y' || WideBuffer[Cursor] == L'Y') {
				*Enabled = TRUE;
			}

			break;
		}
	}

	return TRUE;
}

//
// Append one result to the global results array.
//

STATIC VOID KexTrayAddDiagResult(
	IN	KEXTRAY_DIAG_STATUS	Status,
	IN	PCWSTR				Title,
	IN	PCWSTR				Detail)
{
	PKEXTRAY_DIAG_RESULT Result;

	if (KexTrayNumberOfDiagResults >= KEXTRAY_MAX_DIAG_RESULTS) {
		return;
	}

	Result = &KexTrayDiagResults[KexTrayNumberOfDiagResults];
	Result->Status = Status;
	StringCchCopy(Result->Title, ARRAYSIZE(Result->Title), Title);
	StringCchCopy(Result->Detail, ARRAYSIZE(Result->Detail), Detail);

	KexTrayNumberOfDiagResults = KexTrayNumberOfDiagResults + 1;
}

VOID KexTrayRunDiagnostics(
	VOID)
{
	WCHAR Buffer[512];
	BOOLEAN Exists;
	BOOLEAN Running;
	BOOLEAN Readable;
	BOOLEAN Enabled;
	ULONG Major;
	ULONG Minor;
	HMODULE Module;
	HMODULE D2D1;

	KexTrayNumberOfDiagResults = 0;
	KexTrayDiagRan = TRUE;

	//
	// 1. VxKex installation.
	//

	KexTrayQueryVxKexInstall();

	if (!KexTrayVxKexInstalled) {
		KexTrayAddDiagResult(
			DiagFail,
			L"VxKex \u043d\u0435 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d",
			L"\u0412 \u0440\u0435\u0435\u0441\u0442\u0440\u0435 \u043d\u0435\u0442 HKLM\\Software\\VXsoft\\VxKex. "
			L"\u0423\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 VxKex \u0447\u0435\u0440\u0435\u0437 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u0449\u0438\u043a KexSetup.");
	} else {
		StringCchPrintf(
			Buffer,
			ARRAYSIZE(Buffer),
			L"\u0423\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d, "
			L"HKLM\\Software\\VXsoft\\VxKex. \u0421\u0431\u043e\u0440\u043a\u0430 %lu.",
			KexTrayVxKexBuild);

		KexTrayAddDiagResult(DiagOk, L"VxKex", Buffer);
	}

	//
	// 1b. Host operating system. VxKex is a Windows 7 compatibility layer: on
	// Windows 8 and later the APIs it provides already exist, and its shims can
	// interfere with programs (the Roblox installer is a known example).
	//

	{
		typedef LONG (NTAPI *PFN_RTL_GET_VERSION)(POSVERSIONINFOW);

		PFN_RTL_GET_VERSION RtlGetVersionFunction;
		OSVERSIONINFOW VersionInfo;

		RtlGetVersionFunction = (PFN_RTL_GET_VERSION) GetProcAddress(
			GetModuleHandleW(L"ntdll.dll"),
			"RtlGetVersion");

		VersionInfo.dwOSVersionInfoSize = sizeof(VersionInfo);

		if (RtlGetVersionFunction != NULL &&
			RtlGetVersionFunction(&VersionInfo) == 0 &&
			(VersionInfo.dwMajorVersion > 6 ||
			 (VersionInfo.dwMajorVersion == 6 && VersionInfo.dwMinorVersion >= 2))) {
			StringCchPrintf(
				Buffer,
				ARRAYSIZE(Buffer),
				L"Windows %lu.%lu, build %lu",
				VersionInfo.dwMajorVersion,
				VersionInfo.dwMinorVersion,
				VersionInfo.dwBuildNumber);

			KexTrayAddDiagResult(
				DiagWarn,
				L"VxKex \u043d\u0435 \u043d\u0443\u0436\u0435\u043d \u043d\u0430 \u044d\u0442\u043e\u0439 \u0441\u0438\u0441\u0442\u0435\u043c\u0435",
				L"VxKex \u0441\u043e\u0437\u0434\u0430\u043d \u0434\u043b\u044f Windows 7: \u0437\u0434\u0435\u0441\u044c \u0432\u0441\u0435 \u043d\u0443\u0436\u043d\u044b\u0435 API \u0443\u0436\u0435 \u0435\u0441\u0442\u044c. \u0412\u043a\u043b\u044e\u0447\u0451\u043d\u043d\u044b\u0439 VxKex \u043c\u043e\u0436\u0435\u0442 \u043b\u043e\u043c\u0430\u0442\u044c" 
				L"\u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u044b (\u043d\u0430\u043f\u0440\u0438\u043c\u0435\u0440, \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u0449\u0438\u043a Roblox) \u2014 \u043e\u0442\u043a\u043b\u044e\u0447\u0438\u0442\u0435 \u0435\u0433\u043e \u0434\u043b\u044f \u0432\u0441\u0435\u0445 \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c \u0438 \u0437\u0430\u043f\u0443\u0441\u043a\u0430\u0439\u0442\u0435 \u0438\u0445 \u043a\u0430\u043a" 
				L"\u043e\u0431\u044b\u0447\u043d\u043e.");
		} else if (RtlGetVersionFunction != NULL &&
			RtlGetVersionFunction(&VersionInfo) == 0) {
			StringCchPrintf(
				Buffer,
				ARRAYSIZE(Buffer),
				L"Windows %lu.%lu, build %lu",
				VersionInfo.dwMajorVersion,
				VersionInfo.dwMinorVersion,
				VersionInfo.dwBuildNumber);

			KexTrayAddDiagResult(
				DiagOk,
				L"\u0412\u0435\u0440\u0441\u0438\u044f Windows",
				Buffer);
		}
	}

	//
	// 2. KB2533623 (AddDllDirectory and dynamic load fixes).
	//

	Module = GetModuleHandleW(L"kernel32.dll");

	if (Module != NULL &&
		GetProcAddress(Module, "AddDllDirectory") != NULL) {
		KexTrayAddDiagResult(
			DiagOk,
			L"KB2533623 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d\u043e",
			L"\u0414\u0438\u043d\u0430\u043c\u0438\u0447\u0435\u0441\u043a\u0430\u044f \u0437\u0430\u0433\u0440\u0443\u0437\u043a\u0430 \u0431\u0438\u0431\u043b\u0438\u043e\u0442\u0435\u043a \u0440\u0430\u0431\u043e\u0442\u0430\u0435\u0442 "
			L"\u043a\u043e\u0440\u0440\u0435\u043a\u0442\u043d\u043e.");
	} else {
		KexTrayAddDiagResult(
			DiagWarn,
			L"\u041d\u0435\u0442 \u043e\u0431\u043d\u043e\u0432\u043b\u0435\u043d\u0438\u044f KB2533623",
			L"\u0411\u0435\u0437 \u043d\u0435\u0433\u043e \u0434\u0438\u043d\u0430\u043c\u0438\u0447\u0435\u0441\u043a\u0438\u0435 \u0437\u0430\u0433\u0440\u0443\u0437\u043a\u0438 DLL \u0440\u0430\u0431\u043e\u0442\u0430\u044e\u0442 "
			L"\u0441 \u043e\u0448\u0438\u0431\u043a\u0430\u043c\u0438. \u0423\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 \u043e\u0431\u043d\u043e\u0432\u043b\u0435\u043d\u0438\u0435 KB2533623 \u0434\u043b\u044f Windows 7 SP1.");
	}

	//
	// 3. KB2670838 (platform update, Direct2D >= 6.2).
	//

	D2D1 = LoadLibraryW(L"d2d1.dll");

	if (D2D1 != NULL) {
		WCHAR D2D1Path[MAX_PATH];

		if (GetModuleFileNameW(D2D1, D2D1Path, ARRAYSIZE(D2D1Path)) != 0 &&
			KexTrayQueryFileVersion(D2D1Path, &Major, &Minor)) {
			if (Minor >= 2) {
				KexTrayAddDiagResult(
					DiagOk,
					L"KB2670838 (\u043e\u0431\u043d\u043e\u0432\u043b\u0435\u043d\u0438\u0435 \u043f\u043b\u0430\u0442\u0444\u043e\u0440\u043c\u044b) \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d\u043e",
					L"Direct2D \u0432\u0435\u0440\u0441\u0438\u0438 6.2 \u0438\u043b\u0438 \u0432\u044b\u0448\u0435 \u2014 \u0445\u043e\u0440\u043e\u0448\u043e.");
			} else {
				KexTrayAddDiagResult(
					DiagWarn,
					L"\u041d\u0435\u0442 \u043e\u0431\u043d\u043e\u0432\u043b\u0435\u043d\u0438\u044f KB2670838",
					L"\u0411\u0435\u0437 \u043d\u0435\u0433\u043e \u043d\u0435\u043a\u043e\u0442\u043e\u0440\u044b\u0435 \u0438\u0433\u0440\u044b \u0438 \u0430\u043d\u0442\u0438\u0447\u0438\u0442\u044b \u043c\u043e\u0433\u0443\u0442 \u043d\u0435 "
					L"\u0437\u0430\u043f\u0443\u0441\u043a\u0430\u0442\u044c\u0441\u044f. \u0423\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 KB2670838 \u0438\u043b\u0438 Windows 7 SP2 (Platform Update).");
			}
		}

		FreeLibrary(D2D1);
	}

	//
	// 4. KB2999226 (Universal C Runtime).
	//

	{
		WCHAR UcrtPath[MAX_PATH];

		StringCchPrintf(
			UcrtPath,
			ARRAYSIZE(UcrtPath),
			L"%s\\System32\\ucrtbase.dll",
			SharedUserData->NtSystemRoot);

		if (FileExists(UcrtPath)) {
			KexTrayAddDiagResult(
				DiagOk,
				L"UCRT \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d\u043e (KB2999226)",
				L"\u0411\u0438\u0431\u043b\u0438\u043e\u0442\u0435\u043a\u0438 \u043d\u0430 C/C++ \u0440\u0430\u0431\u043e\u0442\u0430\u044e\u0442.");
		} else {
			KexTrayAddDiagResult(
				DiagWarn,
				L"\u041d\u0435\u0442 UCRT (KB2999226)",
				L"\u0418\u0433\u0440\u044b \u043d\u0430 C/C++ \u0440\u0443\u043d\u0442\u0430\u043c\u0435 \u043c\u043e\u0433\u0443\u0442 \u0432\u044b\u0434\u0430\u0432\u0430\u0442\u044c \u043e\u0448\u0438\u0431\u043a\u0443 "
				L"\u00abapi-ms-win-crt-runtime-l1-1-0.dll\u00bb. \u0423\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 KB2999226.");
		}
	}

	//
	// 5. SHA-2 code signing (KB4474419 / KB4471318) - required for
	//    BattlEye drivers (error 577) and other anti-cheats.
	//

	if (KexTrayCbsPackagePresent(L"Package_for_KB4474419") ||
		KexTrayCbsPackagePresent(L"Package_for_KB4471318")) {
		KexTrayAddDiagResult(
			DiagOk,
			L"\u041e\u0431\u043d\u043e\u0432\u043b\u0435\u043d\u0438\u044f \u043f\u043e\u0434\u043f\u0438\u0441\u0438 SHA-2 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d\u044b",
			L"KB4474419 / KB4471318 \u2014 \u0434\u0440\u0430\u0439\u0432\u0435\u0440\u044b \u0430\u043d\u0442\u0438\u0447\u0438\u0442\u043e\u0432 \u043f\u043e\u0434\u043f\u0438\u0441\u0430\u043d\u044b.");
	} else {
		KexTrayAddDiagResult(
			DiagWarn,
			L"\u041d\u0435\u0442 \u043e\u0431\u043d\u043e\u0432\u043b\u0435\u043d\u0438\u0439 \u043f\u043e\u0434\u043f\u0438\u0441\u0438 SHA-2",
			L"BattlEye \u0434\u0430\u0435\u0442 \u043e\u0448\u0438\u0431\u043a\u0443 577 \u0431\u0435\u0437 KB4474419 / KB4471318. "
			L"\u0423\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 \u044d\u0442\u0438 \u043e\u0431\u043d\u043e\u0432\u043b\u0435\u043d\u0438\u044f \u0441 \u0441\u0430\u0439\u0442\u0430 Microsoft.");
	}

	//
	// 6. Test signing mode.
	//

	if (KexTrayQueryTestSigning(&Readable, &Enabled)) {
		if (Enabled) {
			KexTrayAddDiagResult(
				DiagWarn,
				L"\u0412\u043a\u043b\u044e\u0447\u0451\u043d \u0442\u0435\u0441\u0442\u043e\u0432\u044b\u0439 \u0440\u0435\u0436\u0438\u043c \u043f\u043e\u0434\u043f\u0438\u0441\u0438",
				L"\u0410\u043d\u0442\u0438\u0447\u0438\u0442\u044b \u043c\u043e\u0433\u0443\u0442 \u043e\u0442\u043a\u043b\u043e\u043d\u044f\u0442\u044c \u0443\u0441\u043b\u0443\u0433\u0438. "
				L"\u041e\u0442\u043a\u043b\u044e\u0447\u0438\u0442\u0435: bcdedit /set testsigning off");
		} else if (Readable) {
			KexTrayAddDiagResult(
				DiagOk,
				L"\u0422\u0435\u0441\u0442\u043e\u0432\u044b\u0439 \u0440\u0435\u0436\u0438\u043c \u043f\u043e\u0434\u043f\u0438\u0441\u0438 \u0432\u044b\u043a\u043b\u044e\u0447\u0451\u043d",
				L"\u0414\u0440\u0430\u0439\u0432\u0435\u0440\u044b \u0430\u043d\u0442\u0438\u0447\u0438\u0442\u043e\u0432 \u043c\u043e\u0433\u0443\u0442 \u0437\u0430\u0433\u0440\u0443\u0436\u0430\u0442\u044c\u0441\u044f \u043d\u043e\u0440\u043c\u0430\u043b\u044c\u043d\u043e.");
		} else {
			KexTrayAddDiagResult(
				DiagInfo,
				L"\u0421\u0442\u0430\u0442\u0443\u0441 \u043f\u043e\u0434\u043f\u0438\u0441\u0438 \u043d\u0435\u043b\u044c\u0437\u044f \u043e\u043f\u0440\u0435\u0434\u0435\u043b\u0438\u0442\u044c",
				L"bcdedit \u043d\u0435 \u0434\u043e\u0441\u0442\u0443\u043f\u0435\u043d \u0431\u0435\u0437 \u043f\u043e\u0432\u044b\u0448\u0435\u043d\u043d\u044b\u0445 \u043f\u0440\u0430\u0432.");
		}
	}

	//
	// 7. User Account Control - installers for anti-cheats require it.
	//

	{
		HKEY PolicyKey;
		ULONG UacValue;
		ULONG Type;
		ULONG Size;

		UacValue = 1;
		Size = sizeof(UacValue);

		if (RegOpenKeyExW(
				HKLM,
				L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Policies\\System",
				0,
				KEY_READ,
				&PolicyKey) == ERROR_SUCCESS) {
			if (RegQueryValueExW(
					PolicyKey,
					L"EnableLUA",
					NULL,
					&Type,
					(PBYTE)&UacValue,
					&Size) != ERROR_SUCCESS ||
				Type != REG_DWORD) {
				UacValue = 1;
			}

			RegCloseKey(PolicyKey);
		}

		if (UacValue == 0) {
			KexTrayAddDiagResult(
				DiagWarn,
				L"UAC \u043e\u0442\u043a\u043b\u044e\u0447\u0451\u043d",
				L"\u0423\u0441\u0442\u0430\u043d\u043e\u0432\u0449\u0438\u043a\u0438 BattlEye \u0438 Easy Anti-Cheat \u0442\u0440\u0435\u0431\u0443\u044e\u0442 UAC. "
				L"\u0412\u043a\u043b\u044e\u0447\u0438\u0442\u0435 UAC \u0432 \u043f\u0430\u043d\u0435\u043b\u0438 \u0443\u043f\u0440\u0430\u0432\u043b\u0435\u043d\u0438\u044f.");
		} else {
			KexTrayAddDiagResult(
				DiagOk,
				L"UAC \u0432\u043a\u043b\u044e\u0447\u0451\u043d",
				L"\u0423\u0441\u0442\u0430\u043d\u043e\u0432\u0449\u0438\u043a\u0438 \u0430\u043d\u0442\u0438\u0447\u0438\u0442\u043e\u0432 \u043c\u043e\u0433\u0443\u0442 \u0440\u0430\u0431\u043e\u0442\u0430\u0442\u044c.");
		}
	}

	//
	// 8. BattlEye service (BEService is installed under
	//    "C:\Program Files (x86)\Common Files\BattlEye").
	//

	if (KexTrayQueryService(L"BEService", &Exists, &Running)) {
		if (!Exists) {
			KexTrayAddDiagResult(
				DiagInfo,
				L"BattlEye \u043d\u0435 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d",
				L"\u0421\u043b\u0443\u0436\u0431\u0430 BEService \u043d\u0435 \u043d\u0430\u0439\u0434\u0435\u043d\u0430. \u041e\u043d\u0430 \u043f\u043e\u044f\u0432\u0438\u0442\u0441\u044f "
				L"\u043f\u0440\u0438 \u043f\u0435\u0440\u0432\u043e\u043c \u0437\u0430\u043f\u0443\u0441\u043a\u0435 \u0438\u0433\u0440\u044b \u0441 BattlEye.");
		} else if (Running) {
			KexTrayAddDiagResult(
				DiagOk,
				L"BattlEye: \u0441\u043b\u0443\u0436\u0431\u0430 BEService \u0440\u0430\u0431\u043e\u0442\u0430\u0435\u0442",
				L"\u0410\u043d\u0442\u0438\u0447\u0438\u0442 BattlEye \u0433\u043e\u0442\u043e\u0432 \u043a \u0437\u0430\u043f\u0443\u0441\u043a\u0443 \u0438\u0433\u0440\u044b.");
		} else {
			KexTrayAddDiagResult(
				DiagWarn,
				L"BattlEye: \u0441\u043b\u0443\u0436\u0431\u0430 BEService \u043d\u0435 \u0437\u0430\u043f\u0443\u0449\u0435\u043d\u0430",
				L"\u0417\u0430\u043f\u0443\u0441\u0442\u0438\u0442\u0435 \u0441\u043b\u0443\u0436\u0431\u0443 \u0438\u043b\u0438 \u043f\u0435\u0440\u0435\u0437\u0430\u043f\u0443\u0441\u0442\u0438\u0442\u0435 \u043a\u043e\u043c\u043f\u044c\u044e\u0442\u0435\u0440.");
		}
	}

	//
	// 9. Easy Anti-Cheat.
	//

	{
		WCHAR EacDir[MAX_PATH];
		BOOLEAN EacFound;

		EacFound = FALSE;

		EacDir[0] = L'\0';

		if (GetEnvironmentVariableW(
				L"ProgramFiles(x86)",
				EacDir,
				ARRAYSIZE(EacDir)) == 0) {
			GetEnvironmentVariableW(
				L"ProgramFiles",
				EacDir,
				ARRAYSIZE(EacDir));
		}

		if (EacDir[0] != L'\0') {
			WCHAR EacSetup[MAX_PATH];

			if (SUCCEEDED(PathCchCombine(
					EacSetup,
					ARRAYSIZE(EacSetup),
					EacDir,
					L"EasyAntiCheat\\EasyAntiCheat.exe"))) {
				EacFound = FileExists(EacSetup);
			}
		}

		KexTrayQueryService(L"EasyAntiCheat", &Exists, &Running);

		if (Running) {
			KexTrayAddDiagResult(
				DiagOk,
				L"Easy Anti-Cheat \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d",
				L"\u0421\u043b\u0443\u0436\u0431\u0430 EAC \u0437\u0430\u043f\u0443\u0449\u0435\u043d\u0430. \u0414\u043b\u044f ROB RUN: \u0437\u0430\u043f\u0443\u0441\u043a\u0430\u0439\u0442\u0435 "
				L"\u0438\u0433\u0440\u0443 \u0442\u043e\u043b\u044c\u043a\u043e \u0447\u0435\u0440\u0435\u0437 Steam.");
		} else if (EacFound || Exists) {
			KexTrayAddDiagResult(
				DiagInfo,
				L"Easy Anti-Cheat \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d",
				L"\u041a\u043b\u0438\u0435\u043d\u0442 \u043d\u0430\u0439\u0434\u0435\u043d, \u043d\u043e \u0441\u043b\u0443\u0436\u0431\u0430 \u043d\u0435 \u0437\u0430\u043f\u0443\u0449\u0435\u043d\u0430. "
				L"\u0417\u0430\u043f\u0443\u0441\u0442\u0438\u0442\u0435 \u0438\u0433\u0440\u0443 \u0447\u0435\u0440\u0435\u0437 Steam, \u0435\u0441\u043b\u0438 \u0445\u043e\u0447\u0435\u0442\u0441\u044f \u2014 \u0437\u0430\u043f\u0443\u0441\u0442\u0438\u0442\u0435 "
				L"EAC Setup \u043e\u0442 \u0438\u043c\u0435\u043d\u0438 \u0430\u0434\u043c\u0438\u043d\u0438\u0441\u0442\u0440\u0430\u0442\u0438\u0432\u043d\u043e \u0432 \u043f\u0430\u043f\u043a\u0435 \u0438\u0433\u0440\u044b.");
		} else {
			KexTrayAddDiagResult(
				DiagInfo,
				L"Easy Anti-Cheat \u043d\u0435 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d",
				L"\u041d\u0435 \u043d\u0430\u0439\u0434\u0435\u043d. \u041e\u043d \u043f\u043e\u044f\u0432\u0438\u0442\u0441\u044f \u043f\u0440\u0438 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043a\u0435 \u0438\u0433\u0440\u044b \u0441 EAC "
				L"(ROB RUN, Rust \u0438 \u0434\u0440.).");
		}
	}

	//
	// 10. Roblox client.
	//

	{
		WCHAR VersionsDir[MAX_PATH];
		WCHAR PlayerPath[MAX_PATH];

		VersionsDir[0] = L'\0';

		{
			WCHAR LocalAppData[MAX_PATH];

			LocalAppData[0] = L'\0';

			if (GetEnvironmentVariableW(
					L"LOCALAPPDATA",
					LocalAppData,
					ARRAYSIZE(LocalAppData)) != 0) {
				PathCchCombine(
					VersionsDir,
					ARRAYSIZE(VersionsDir),
					LocalAppData,
					L"Roblox\\Versions");
			} else {
				VersionsDir[0] = L'\0';
			}
		}

		if (VersionsDir[0] != L'\0' &&
			SUCCEEDED(PathCchCombine(
				PlayerPath,
				ARRAYSIZE(PlayerPath),
				VersionsDir,
				L"RobloxPlayerBeta.exe"))) {
			if (FileExists(PlayerPath)) {
				KexTrayAddDiagResult(
					DiagWarn,
					L"Roblox \u043d\u0430 Windows 7 \u043d\u0435 \u0440\u0430\u0431\u043e\u0442\u0430\u0435\u0442",
					L"\u041a\u043b\u0438\u0435\u043d\u0442 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d, \u043d\u043e \u0441 15.01.2025 Roblox \u0442\u0440\u0435\u0431\u0443\u0435\u0442 Windows 10: Hyperion \u0431\u043b\u043e\u043a\u0438\u0440\u0443\u0435\u0442 \u0437\u0430\u043f\u0443\u0441\u043a, \u0430" 
					L"\u0443\u0441\u0442\u0430\u043d\u043e\u0432\u0449\u0438\u043a \u043f\u0430\u0434\u0430\u0435\u0442 \u0441 \u00abCritical Error\u00bb. \u0428\u0438\u043c\u0430\u043c\u0438 \u044d\u0442\u043e \u043d\u0435 \u043b\u0435\u0447\u0438\u0442\u0441\u044f. \u041d\u0430 Windows 10/11 VxKex \u0434\u043b\u044f Roblox" 
					L"\u043d\u0435 \u043d\u0443\u0436\u0435\u043d \u2014 \u043e\u0442\u043a\u043b\u044e\u0447\u0438\u0442\u0435 \u0435\u0433\u043e \u0434\u043b\u044f RobloxPlayerBeta.exe \u0438 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u0449\u0438\u043a\u0430.");
			} else {
				KexTrayAddDiagResult(
					DiagInfo,
					L"Roblox \u043d\u0435 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d",
					L"\u041a\u043b\u0438\u0435\u043d\u0442 \u043d\u0435 \u043d\u0430\u0439\u0434\u0435\u043d \u0432 %LOCALAPPDATA%\\Roblox.");
			}
		}
	}

	//
	// 11. Logging.
	//

	{
		BOOLEAN LoggingEnabled;
		WCHAR LogDir[MAX_PATH];

		LoggingEnabled = FALSE;
		LogDir[0] = L'\0';

		KxCfgQueryLoggingSettings(
			TRUE,
			&LoggingEnabled,
			LogDir,
			ARRAYSIZE(LogDir),
			NULL);

		if (LoggingEnabled) {
			KexTrayAddDiagResult(
				DiagOk,
				L"\u0416\u0443\u0440\u043d\u0430\u043b\u0438\u0440\u043e\u0432\u0430\u043d\u0438\u0435 \u0432\u043a\u043b\u044e\u0447\u0435\u043d\u043e",
				LogDir[0] != L'\0' ? LogDir : L"%LOCALAPPDATA%\\VxKex\\Logs");
		} else {
			KexTrayAddDiagResult(
				DiagInfo,
				L"\u0416\u0443\u0440\u043d\u0430\u043b\u0438\u0440\u043e\u0432\u0430\u043d\u0438\u0435 \u0432\u044b\u043a\u043b\u044e\u0447\u0435\u043d\u043e",
				L"\u0412\u043a\u043b\u044e\u0447\u0438\u0442\u0435 \u043d\u0430 \u0432\u043a\u043b\u0430\u0434\u043a\u0435 \u00ab\u0416\u0443\u0440\u043d\u0430\u043b\u044b\u00bb, \u0447\u0442\u043e\u0431\u044b \u0432\u0438\u0434\u0435\u0442\u044c "
				L"\u043e\u0448\u0438\u0431\u043a\u0438 VxKex \u0432 \u0438\u0433\u0440\u0430\u0445.");
		}
	}

	//
	// 12. Direct3D shader compiler. Windows 7 only ships d3dcompiler_43;
	// Unity and Unreal builds expect d3dcompiler_47 to exist.
	//

	{
		WCHAR SystemDirectory[MAX_PATH];
		WCHAR CompilerPath[MAX_PATH];

		SystemDirectory[0] = L'\0';
		GetSystemDirectoryW(SystemDirectory, ARRAYSIZE(SystemDirectory));

		if (SystemDirectory[0] != L'\0' &&
			SUCCEEDED(PathCchCombine(
				CompilerPath,
				ARRAYSIZE(CompilerPath),
				SystemDirectory,
				L"d3dcompiler_47.dll")) &&
			FileExists(CompilerPath)) {
			KexTrayAddDiagResult(
				DiagOk,
				L"d3dcompiler_47 \u043d\u0430 \u043c\u0435\u0441\u0442\u0435",
				L"\u041a\u043e\u043c\u043f\u0438\u043b\u044f\u0442\u043e\u0440 \u0448\u0435\u0439\u0434\u0435\u0440\u043e\u0432 \u043d\u0430\u0439\u0434\u0435\u043d: Unity-\u0438\u0433\u0440\u044b \u0438 Unreal \u0441\u043c\u043e\u0433\u0443\u0442 \u043a\u043e\u043c\u043f\u0438\u043b\u0438\u0440\u043e\u0432\u0430\u0442\u044c \u0448\u0435\u0439\u0434\u0435\u0440\u044b.");
		} else {
			KexTrayAddDiagResult(
				DiagWarn,
				L"\u041d\u0435\u0442 d3dcompiler_47.dll",
				L"\u0415\u0433\u043e \u0442\u0440\u0435\u0431\u0443\u044e\u0442 Unity-\u0438\u0433\u0440\u044b \u0438 Unreal \u0434\u043b\u044f \u043a\u043e\u043c\u043f\u0438\u043b\u044f\u0446\u0438\u0438 \u0448\u0435\u0439\u0434\u0435\u0440\u043e\u0432 (\u0432 Windows 7 \u0435\u0441\u0442\u044c \u0442\u043e\u043b\u044c\u043a\u043e \u0432\u0435\u0440\u0441\u0438\u044f 43)." 
				L"\u041f\u043e\u0441\u0442\u0430\u0432\u044c\u0442\u0435 DirectX End-User Runtime \u0438\u043b\u0438 \u043f\u043e\u043b\u043e\u0436\u0438\u0442\u0435 d3dcompiler_47.dll \u0440\u044f\u0434\u043e\u043c \u0441 \u0438\u0433\u0440\u043e\u0439.");
		}
	}

	//
	// 13. Visual C++ 2015-2022 runtime.
	//

	{
		WCHAR SystemDirectory[MAX_PATH];
		WCHAR RuntimePath[MAX_PATH];
		WCHAR CppPath[MAX_PATH];
		BOOLEAN RuntimeFound;
		BOOLEAN CppFound;

		SystemDirectory[0] = L'\0';
		GetSystemDirectoryW(SystemDirectory, ARRAYSIZE(SystemDirectory));

		RuntimeFound = FALSE;
		CppFound = FALSE;

		if (SystemDirectory[0] != L'\0') {
			if (SUCCEEDED(PathCchCombine(
					RuntimePath,
					ARRAYSIZE(RuntimePath),
					SystemDirectory,
					L"vcruntime140.dll"))) {
				RuntimeFound = FileExists(RuntimePath);
			}

			if (SUCCEEDED(PathCchCombine(
					CppPath,
					ARRAYSIZE(CppPath),
					SystemDirectory,
					L"msvcp140.dll"))) {
				CppFound = FileExists(CppPath);
			}
		}

		if (RuntimeFound && CppFound) {
			KexTrayAddDiagResult(
				DiagOk,
				L"Visual C++ 2015-2022 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d",
				L"vcruntime140.dll \u0438 msvcp140.dll \u043d\u0430\u0439\u0434\u0435\u043d\u044b \u0432 System32.");
		} else {
			KexTrayAddDiagResult(
				DiagWarn,
				L"\u041d\u0435\u0442 Visual C++ 2015-2022",
				L"\u041c\u043d\u043e\u0433\u0438\u0435 \u0438\u0433\u0440\u044b \u0438 \u043b\u0430\u0443\u043d\u0447\u0435\u0440\u044b \u0442\u0440\u0435\u0431\u0443\u044e\u0442 vcruntime140.dll \u0438 msvcp140.dll. \u0423\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 \u0440\u0430\u0441\u043f\u0440\u043e\u0441\u0442\u0440\u0430\u043d\u044f\u0435\u043c\u044b\u0439" 
				L"\u043f\u0430\u043a\u0435\u0442 Visual C++ 2015-2022 (x64 \u0438 x86).");
		}
	}

	//
	// 14. .NET Framework version - most Unity games on Mono need 4.6.2 or newer.
	//

	{
		HKEY Key;
		DWORD Release;
		DWORD Type;
		DWORD Size;

		Key = NULL;
		Release = 0;
		Type = 0;
		Size = sizeof(Release);

		if (RegOpenKeyExW(
				HKEY_LOCAL_MACHINE,
				L"SOFTWARE\\Microsoft\\NET Framework Setup\\NDP\\v4\\Full",
				0,
				KEY_READ | KEY_WOW64_64KEY,
				&Key) == ERROR_SUCCESS) {
			RegQueryValueExW(Key, L"Release", NULL, &Type, (PBYTE) &Release, &Size);
			RegCloseKey(Key);
		}

		if (Release >= 461808) {
			StringCchPrintf(
				Buffer,
				ARRAYSIZE(Buffer),
				L".NET Framework 4.7.2+, Release = %lu",
				Release);

			KexTrayAddDiagResult(
				DiagOk,
				L".NET Framework 4.7.2+",
				Buffer);
		} else if (Release != 0) {
			StringCchPrintf(
				Buffer,
				ARRAYSIZE(Buffer),
				L"Release = %lu",
				Release);

			KexTrayAddDiagResult(
				DiagWarn,
				L".NET Framework \u0443\u0441\u0442\u0430\u0440\u0435\u043b",
				Buffer);
		} else {
			KexTrayAddDiagResult(
				DiagWarn,
				L"NET Framework 4.x \u043d\u0435 \u043d\u0430\u0439\u0434\u0435\u043d",
				L"Unity-\u0438\u0433\u0440\u0430\u043c \u043d\u0430 Mono \u043d\u0443\u0436\u0435\u043d .NET Framework 4.6.2 \u0438\u043b\u0438 \u043d\u043e\u0432\u0435\u0435 (\u043b\u0443\u0447\u0448\u0435 4.8). \u0423\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 .NET Framework" 
				L"4.8.");
		}
	}

	//
	// 15. Media Foundation source reader/writer - used by the Unity Video Player.
	//

	{
		WCHAR SystemDirectory[MAX_PATH];
		WCHAR ReaderPath[MAX_PATH];

		SystemDirectory[0] = L'\0';
		GetSystemDirectoryW(SystemDirectory, ARRAYSIZE(SystemDirectory));

		if (SystemDirectory[0] != L'\0' &&
			SUCCEEDED(PathCchCombine(
				ReaderPath,
				ARRAYSIZE(ReaderPath),
				SystemDirectory,
				L"mfreadwrite.dll")) &&
			FileExists(ReaderPath)) {
			KexTrayAddDiagResult(
				DiagOk,
				L"\u0412\u0438\u0434\u0435\u043e \u0432 Unity \u0440\u0430\u0431\u043e\u0442\u0430\u0435\u0442",
				L"mfreadwrite.dll \u043d\u0430\u0439\u0434\u0435\u043d: Unity Video Player \u0441\u043c\u043e\u0436\u0435\u0442 \u043f\u0440\u043e\u0438\u0433\u0440\u044b\u0432\u0430\u0442\u044c \u0432\u0438\u0434\u0435\u043e \u0447\u0435\u0440\u0435\u0437 Media Foundation.");
		} else {
			KexTrayAddDiagResult(
				DiagInfo,
				L"\u0412\u0438\u0434\u0435\u043e \u0432 Unity \u043d\u0435 \u0431\u0443\u0434\u0435\u0442 \u0440\u0430\u0431\u043e\u0442\u0430\u0442\u044c",
				L"\u041d\u0435\u0442 mfreadwrite.dll: Video Player \u0432 Unity-\u0438\u0433\u0440\u0430\u0445 \u043d\u0435 \u0441\u043c\u043e\u0436\u0435\u0442 \u043e\u0442\u043a\u0440\u044b\u0432\u0430\u0442\u044c \u0432\u0438\u0434\u0435\u043e. \u0421\u0430\u043c\u0430 \u0438\u0433\u0440\u0430 \u043f\u0440\u0438 \u044d\u0442\u043e\u043c "
				L"\u0440\u0430\u0431\u043e\u0442\u0430\u0435\u0442.");
		}
	}

	//
	// 16. XInput - xinput1_4 requests are redirected to xinput1_3 by VxKex.
	//

	{
		WCHAR SystemDirectory[MAX_PATH];
		WCHAR XinputPath[MAX_PATH];

		SystemDirectory[0] = L'\0';
		GetSystemDirectoryW(SystemDirectory, ARRAYSIZE(SystemDirectory));

		if (SystemDirectory[0] != L'\0' &&
			SUCCEEDED(PathCchCombine(
				XinputPath,
				ARRAYSIZE(XinputPath),
				SystemDirectory,
				L"xinput1_3.dll")) &&
			FileExists(XinputPath)) {
			KexTrayAddDiagResult(
				DiagOk,
				L"XInput (\u0433\u0435\u0439\u043c\u043f\u0430\u0434) \u0440\u0430\u0431\u043e\u0442\u0430\u0435\u0442",
				L"xinput1_3.dll \u043d\u0430\u0439\u0434\u0435\u043d, \u0430 \u0437\u0430\u043f\u0440\u043e\u0441\u044b xinput1_4.dll VxKex \u043f\u0435\u0440\u0435\u043d\u0430\u043f\u0440\u0430\u0432\u043b\u044f\u0435\u0442 \u043d\u0430 \u043d\u0435\u0433\u043e \u0430\u0432\u0442\u043e\u043c\u0430\u0442\u0438\u0447\u0435\u0441\u043a\u0438.");
		} else {
			KexTrayAddDiagResult(
				DiagInfo,
				L"\u0413\u0435\u0439\u043c\u043f\u0430\u0434\u044b Xbox \u043d\u0435 \u0431\u0443\u0434\u0443\u0442 \u0440\u0430\u0431\u043e\u0442\u0430\u0442\u044c",
				L"\u041d\u0435\u0442 xinput1_3.dll. \u0423\u0441\u0442\u0430\u043d\u043e\u0432\u0438\u0442\u0435 DirectX End-User Runtime (\u0438\u044e\u043d\u044c 2010).");
		}
	}

	KexTrayRefreshLogs();
}

//
// Copy a human-readable diagnostics report to the clipboard.
//

VOID KexTrayCopyDiagReport(
	VOID)
{
	WCHAR Report[8192];
	WCHAR Line[512];
	SYSTEMTIME Time;
	ULONG Index;
	ULONG Position;
	SIZE_T Bytes;
	HANDLE Memory;

	if (!KexTrayDiagRan || KexTrayNumberOfDiagResults == 0) {
		MessageBoxW(
			KexTrayMainWindow,
			L"\u0421\u043d\u0430\u0447\u0430\u043b\u0430 \u0432\u044b\u043f\u043e\u043b\u043d\u0438\u0442\u0435 \u043f\u0440\u043e\u0432\u0435\u0440\u043a\u0443.",
			L"VxKex \u0426\u0435\u043d\u0442\u0440",
			MB_OK | MB_ICONINFORMATION);
		return;
	}

	GetLocalTime(&Time);

	Report[0] = L'\0';
	Position = 0;

	#define KT_APPEND(Text)											\
		do {														\
			ULONG _Remaining;										\
			_Remaining = ARRAYSIZE(Report) - Position;				\
			if (StringCchCat(Report, _Remaining, (Text)) != S_OK) {	\
				goto AppendDone;									\
			}														\
			Position = Position + (ULONG)wcslen(Text);						\
		} while (0)

	StringCchPrintf(
		Line,
		ARRAYSIZE(Line),
		L"VxKex \u0414\u0438\u0430\u0433\u043d\u043e\u0441\u0442\u0438\u043a\u0430 \u2014 %04u.%02u.%02u %02u:%02u\r\n",
		Time.wYear,
		Time.wMonth,
		Time.wDay,
		Time.wHour,
		Time.wMinute);

	KT_APPEND(Line);

	for (Index = 0; Index < KexTrayNumberOfDiagResults; Index = Index + 1) {
		PCWSTR StatusWord;

		switch (KexTrayDiagResults[Index].Status) {
		case DiagOk:
			StatusWord = L"[\u041e\u041a]";
			break;
		case DiagWarn:
			StatusWord = L"[\u0412\u041d\u0418\u041c]";
			break;
		case DiagFail:
			StatusWord = L"[\u041e\u0428\u0418\u0411\u041a\u0410]";
			break;
		default:
			StatusWord = L"[\u0418\u041d\u0424\u041e]";
			break;
		}

		StringCchPrintf(
			Line,
			ARRAYSIZE(Line),
			L"%s %s \u2014 %s\r\n",
			StatusWord,
			KexTrayDiagResults[Index].Title,
			KexTrayDiagResults[Index].Detail);

		KT_APPEND(Line);
	}

AppendDone:

	#undef KT_APPEND

	Bytes = (wcslen(Report) + 1) * sizeof(WCHAR);
	Memory = GlobalAlloc(GMEM_MOVEABLE, Bytes);

	if (Memory == NULL) {
		return;
	}

	{
		PWSTR ClipboardText;

		ClipboardText = (PWSTR)GlobalLock(Memory);

		if (ClipboardText == NULL) {
			GlobalFree(Memory);
			return;
		}

		RtlCopyMemory(ClipboardText, Report, Bytes);
		GlobalUnlock(Memory);
	}

	if (!OpenClipboard(KexTrayMainWindow)) {
		GlobalFree(Memory);
		return;
	}

	EmptyClipboard();

	if (SetClipboardData(CF_UNICODETEXT, Memory) == NULL) {
		GlobalFree(Memory);
		CloseClipboard();
		return;
	}

	CloseClipboard();

	MessageBoxW(
		KexTrayMainWindow,
		L"\u041e\u0442\u0447\u0451\u0442 \u0441\u043a\u043e\u043f\u0438\u0440\u043e\u0432\u0430\u043d \u0432 \u0431\u0443\u0444\u0435\u0440 \u043e\u0431\u043c\u0435\u043d\u0430.",
		L"VxKex \u0426\u0435\u043d\u0442\u0440",
		MB_OK | MB_ICONINFORMATION);
}

//
// Copy the contents of every log file (newest first) to the clipboard as
// plain text, decoded from the binary VXLL format, so that launch failures
// can be diagnosed by pasting the text somewhere else.
//

#define KEXTRAY_LOGS_COPY_MAX_CCH (512 * 1024)

VOID KexTrayCopyAllLogs(
	VOID)
{
	WCHAR *Text;
	ULONG CapacityCch;
	ULONG Position;
	WCHAR Line[2048];
	ULONG FileIndex;
	BOOLEAN AnyFile;
	HANDLE Memory;

	if (KexTrayNumberOfLogFiles == 0 || KexTrayLogFiles == NULL) {
		MessageBoxW(
			KexTrayMainWindow,
			L"\u041d\u0435\u0442 \u0444\u0430\u0439\u043b\u043e\u0432 \u0436\u0443\u0440\u043d\u0430\u043b\u0430. \u0412\u043a\u043b\u044e\u0447\u0438\u0442\u0435 \u0436\u0443\u0440\u043d\u0430\u043b\u0438\u0440\u043e\u0432\u0430\u043d\u0438\u0435 \u043d\u0430 \u0432\u043a\u043b\u0430\u0434\u043a\u0435 \u00ab\u0416\u0443\u0440\u043d\u0430\u043b\u044b\u00bb \u0438 \u0437\u0430\u043f\u0443\u0441\u0442\u0438\u0442\u0435 \u0438\u0433\u0440\u0443.",
			L"VxKex \u0426\u0435\u043d\u0442\u0440",
			MB_OK | MB_ICONINFORMATION);
		return;
	}

	CapacityCch = KEXTRAY_LOGS_COPY_MAX_CCH;
	Text = (WCHAR *)LocalAlloc(LMEM_FIXED, CapacityCch * sizeof(WCHAR));

	if (Text == NULL) {
		return;
	}

	Text[0] = L'\0';
	Position = 0;
	AnyFile = FALSE;

	#define KT_LOG_APPEND(TextToAppend)\
		do {\
			ULONG _Remaining;\
			_Remaining = CapacityCch - Position;\
			if (StringCchCat(Text, _Remaining, (TextToAppend)) != S_OK) {\
				goto CopyDone;\
			}\
			Position = Position + (ULONG)wcslen(TextToAppend);\
		} while (0)

	for (FileIndex = 0; FileIndex < KexTrayNumberOfLogFiles; FileIndex++) {
		UNICODE_STRING NtPath;
		OBJECT_ATTRIBUTES ObjectAttributes;
		VXLHANDLE LogHandle;
		NTSTATUS Status;
		ULONG NumberOfEntries;
		ULONG Size;
		ULONG EntryIndex;

		Status = RtlDosPathNameToNtPathName_U_WithStatus(
			KexTrayLogFiles[FileIndex].Path,
			&NtPath,
			NULL,
			NULL);

		if (!NT_SUCCESS(Status)) {
			continue;
		}

		InitializeObjectAttributes(
			&ObjectAttributes,
			&NtPath,
			OBJ_CASE_INSENSITIVE,
			NULL,
			NULL);

		Status = VxlOpenLog(
			&LogHandle,
			NULL,
			&ObjectAttributes,
			GENERIC_READ,
			FILE_OPEN);

		RtlFreeUnicodeString(&NtPath);

		if (!NT_SUCCESS(Status)) {
			continue;
		}

		AnyFile = TRUE;
		NumberOfEntries = 0;
		Size = sizeof(NumberOfEntries);
		Status = VxlQueryInformationLog(
			LogHandle,
			LogTotalNumberOfEvents,
			&NumberOfEntries,
			&Size);

		StringCchPrintf(
			Line,
			ARRAYSIZE(Line),
			L"\r\n===== %s =====\r\n\u0421\u043e\u0431\u044b\u0442\u0438\u0439: %lu\r\n",
			KexTrayLogFiles[FileIndex].Path,
			NT_SUCCESS(Status) ? NumberOfEntries : 0UL);

		KT_LOG_APPEND(Line);

		if (NT_SUCCESS(Status)) {
			for (EntryIndex = 0; EntryIndex < NumberOfEntries; EntryIndex++) {
				VXLLOGENTRY Entry;
				PCWSTR SeverityWord;
				PCWSTR Component;
				PCWSTR SourceFile;
				PCWSTR Function;
				PCWSTR TextHeader;
				PCWSTR TextBody;
				PCWSTR Separator;

				RtlZeroMemory(&Entry, sizeof(Entry));

				Status = VxlReadLog(LogHandle, EntryIndex, &Entry);

				if (!NT_SUCCESS(Status)) {
					break;
				}

				switch (Entry.Severity) {
				case LogSeverityCritical:
					SeverityWord = L"\u041a\u0440\u0438\u0442\u0438\u0447\u0435\u0441\u043a\u0430\u044f";
					break;
				case LogSeverityError:
					SeverityWord = L"\u041e\u0448\u0438\u0431\u043a\u0430";
					break;
				case LogSeverityWarning:
					SeverityWord = L"\u041f\u0440\u0435\u0434\u0443\u043f\u0440\u0435\u0436\u0434\u0435\u043d\u0438\u0435";
					break;
				case LogSeverityInformation:
					SeverityWord = L"\u0418\u043d\u0444\u043e\u0440\u043c\u0430\u0446\u0438\u044f";
					break;
				case LogSeverityDetail:
					SeverityWord = L"\u0414\u0435\u0442\u0430\u043b\u044c";
					break;
				case LogSeverityDebug:
					SeverityWord = L"\u041e\u0442\u043b\u0430\u0434\u043a\u0430";
					break;
				default:
					SeverityWord = L"?";
					break;
				}

				Component = LogHandle->Header->SourceComponents[
					Entry.SourceComponentIndex % 64];
				SourceFile = LogHandle->Header->SourceFiles[
					Entry.SourceFileIndex % 128];
				Function = LogHandle->Header->SourceFunctions[
					Entry.SourceFunctionIndex % 256];

				TextHeader = Entry.TextHeader.Buffer != NULL ?
					Entry.TextHeader.Buffer : L"";
				TextBody = Entry.Text.Buffer != NULL ?
					Entry.Text.Buffer : L"";
				Separator = Entry.Text.Length != 0 ? L" \u2014 " : L"";

				StringCchPrintf(
					Line,
					ARRAYSIZE(Line),
					L"[%04u-%02u-%02u %02u:%02u:%02u] [%s] %s\\%s:%lu (%s): %s%s%s\r\n",
					Entry.Time.wYear,
					Entry.Time.wMonth,
					Entry.Time.wDay,
					Entry.Time.wHour,
					Entry.Time.wMinute,
					Entry.Time.wSecond,
					SeverityWord,
					Component,
					SourceFile,
					Entry.SourceLine,
					Function,
					TextHeader,
					Separator,
					TextBody);

				KT_LOG_APPEND(Line);
			}
		}

		VxlCloseLog(&LogHandle);
	}

CopyDone:

	#undef KT_LOG_APPEND

	if (!AnyFile) {
		LocalFree(Text);
		MessageBoxW(
			KexTrayMainWindow,
			L"\u041d\u0435 \u0443\u0434\u0430\u043b\u043e\u0441\u044c \u043e\u0442\u043a\u0440\u044b\u0442\u044c \u0444\u0430\u0439\u043b\u044b \u0436\u0443\u0440\u043d\u0430\u043b\u0430.",
			L"VxKex \u0426\u0435\u043d\u0442\u0440",
			MB_OK | MB_ICONWARNING);
		return;
	}

	Memory = GlobalAlloc(GMEM_MOVEABLE, (wcslen(Text) + 1) * sizeof(WCHAR));

	if (Memory == NULL) {
		LocalFree(Text);
		return;
	}

	{
		PWSTR ClipboardText;

		ClipboardText = (PWSTR)GlobalLock(Memory);

		if (ClipboardText == NULL) {
			GlobalFree(Memory);
			LocalFree(Text);
			return;
		}

		RtlCopyMemory(ClipboardText, Text, (wcslen(Text) + 1) * sizeof(WCHAR));
		GlobalUnlock(Memory);
	}

	LocalFree(Text);

	if (!OpenClipboard(KexTrayMainWindow)) {
		GlobalFree(Memory);
		return;
	}

	EmptyClipboard();

	if (SetClipboardData(CF_UNICODETEXT, Memory) == NULL) {
		GlobalFree(Memory);
		CloseClipboard();
		return;
	}

	CloseClipboard();

	MessageBoxW(
		KexTrayMainWindow,
		L"\u0421\u043e\u0434\u0435\u0440\u0436\u0438\u043c\u043e\u0435 \u0436\u0443\u0440\u043d\u0430\u043b\u043e\u0432 \u0441\u043a\u043e\u043f\u0438\u0440\u043e\u0432\u0430\u043d\u043e \u0432 \u0431\u0443\u0444\u0435\u0440 \u043e\u0431\u043c\u0435\u043d\u0430.\r\n\u0412\u0441\u0442\u0430\u0432\u044c\u0442\u0435 \u0435\u0433\u043e \u0442\u0435\u043a\u0441\u0442\u043e\u043c \u0442\u0443\u0434\u0430 \u0434\u043b\u044f \u0440\u0430\u0437\u0431\u043e\u0440\u0430.",
		L"VxKex \u0426\u0435\u043d\u0442\u0440",
		MB_OK | MB_ICONINFORMATION);
}
