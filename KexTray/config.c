//////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     config.c
//
// Abstract:
//
//     Program list management, VxKex configuration read/write, anti-cheat
//     presets, log file enumeration and application settings for the
//     KexTray control panel.
//
// Environment:
//
//     Win32 mode.
//
//////////////////////////////////////////////////////////////////////////////

#include "kextray.h"

//
// Read a REG_DWORD value from an open key, returning Default when the
// value does not exist.
//
STATIC ULONG KexTrayQueryDword(
	IN	HKEY	KeyHandle,
	IN	PCWSTR	ValueName,
	IN	ULONG	Default)
{
	ULONG Type;
	ULONG Value;
	ULONG Size;

	Size = sizeof(Value);
	Value = Default;

	if (RegQueryValueExW(
			KeyHandle,
			ValueName,
			NULL,
			&Type,
			(PBYTE)&Value,
			&Size) != ERROR_SUCCESS ||
		Type != REG_DWORD) {
		return Default;
	}

	return Value;
}

//
// Application settings. On the very first run, the program enables
// automatic startup with Windows so that it behaves as a background
// utility.
//

VOID KexTrayLoadSettings(
	VOID)
{
	HKEY KeyHandle;
	ULONG ErrorCode;

	ErrorCode = RegOpenKeyExW(
		HKCU,
		KEXTRAY_SETTINGS_REG_KEY,
		0,
		KEY_READ | KEY_WRITE,
		&KeyHandle);

	if (ErrorCode != ERROR_SUCCESS) {
		KexTraySettings.StartMinimized = TRUE;
		KexTraySettings.CloseToTray = TRUE;
		KexTraySettings.FirstRunHintShown = FALSE;

		KexTraySaveSettings();
		KexTraySetAutostart(TRUE);
		return;
	}

	KexTraySettings.StartMinimized =
		!!KexTrayQueryDword(KeyHandle, L"StartMinimized", TRUE);
	KexTraySettings.CloseToTray =
		!!KexTrayQueryDword(KeyHandle, L"CloseToTray", TRUE);
	KexTraySettings.FirstRunHintShown =
		!!KexTrayQueryDword(KeyHandle, L"FirstRunHintShown", FALSE);

	RegCloseKey(KeyHandle);
}

VOID KexTraySaveSettings(
	VOID)
{
	HKEY KeyHandle;
	ULONG ErrorCode;

	ErrorCode = RegCreateKeyExW(
		HKCU,
		KEXTRAY_SETTINGS_REG_KEY,
		0,
		NULL,
		0,
		KEY_WRITE,
		NULL,
		&KeyHandle,
		NULL);

	if (ErrorCode != ERROR_SUCCESS) {
		return;
	}

	{
		ULONG Value;

		Value = KexTraySettings.StartMinimized ? 1 : 0;
		RegSetValueExW(
			KeyHandle,
			L"StartMinimized",
			0,
			REG_DWORD,
			(const BYTE *)&Value,
			sizeof(ULONG));

		Value = KexTraySettings.CloseToTray ? 1 : 0;
		RegSetValueExW(
			KeyHandle,
			L"CloseToTray",
			0,
			REG_DWORD,
			(const BYTE *)&Value,
			sizeof(ULONG));

		Value = KexTraySettings.FirstRunHintShown ? 1 : 0;
		RegSetValueExW(
			KeyHandle,
			L"FirstRunHintShown",
			0,
			REG_DWORD,
			(const BYTE *)&Value,
			sizeof(ULONG));
	}

	RegCloseKey(KeyHandle);
}

//
// Automatic startup with Windows (HKCU Run key).
//

BOOLEAN KexTrayQueryAutostart(
	VOID)
{
	HKEY KeyHandle;
	BOOLEAN Present;
	ULONG Type;
	ULONG Size;

	Present = FALSE;

	if (RegOpenKeyExW(
			HKCU,
			L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
			0,
			KEY_READ,
			&KeyHandle) != ERROR_SUCCESS) {
		return FALSE;
	}

	//
	// Query only for existence: the value data (the executable path) may
	// be much larger than our buffer, and a size query with a NULL data
	// pointer is enough.
	//

	Size = 0;

	if (RegQueryValueExW(
			KeyHandle,
			KEXTRAY_RUN_VALUE_NAME,
			NULL,
			&Type,
			NULL,
			&Size) == ERROR_SUCCESS) {
		Present = TRUE;
	}

	RegCloseKey(KeyHandle);
	return Present;
}

VOID KexTraySetAutostart(
	IN	BOOLEAN	Enable)
{
	HKEY KeyHandle;
	ULONG ErrorCode;
	WCHAR ExePath[MAX_PATH];

	ErrorCode = RegOpenKeyExW(
		HKCU,
		L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
		0,
		KEY_SET_VALUE,
		&KeyHandle);

	if (ErrorCode != ERROR_SUCCESS) {
		return;
	}

	if (Enable) {
		ErrorCode = GetModuleFileNameW(NULL, ExePath, ARRAYSIZE(ExePath));

		if (ErrorCode != 0 && ErrorCode < ARRAYSIZE(ExePath)) {
			RegSetValueExW(
				KeyHandle,
				KEXTRAY_RUN_VALUE_NAME,
				0,
				REG_SZ,
				(const BYTE *)ExePath,
				(DWORD)((wcslen(ExePath) + 1) * sizeof(WCHAR)));
		}
	} else {
		RegDeleteValueW(KeyHandle, KEXTRAY_RUN_VALUE_NAME);
	}

	RegCloseKey(KeyHandle);
}

//
// Query whether VxKex itself is installed (HKLM\VXsoft\VxKex).
//

VOID KexTrayQueryVxKexInstall(
	VOID)
{
	HKEY KeyHandle;
	ULONG Type;
	ULONG Size;
	ULONG Value32;
	WCHAR Buffer[64];

	KexTrayVxKexInstalled = FALSE;
	KexTrayVxKexBuild = 0;

	if (RegOpenKeyExW(
			HKLM,
			L"Software\\VXsoft\\VxKex",
			0,
			KEY_READ,
			&KeyHandle) != ERROR_SUCCESS) {
		return;
	}

	//
	// KexSetup writes InstalledVersion as REG_DWORD (a packed version
	// number written with KexSetupRegWriteI32).  Older builds may have
	// InstalledBuild; very old ones may have a REG_SZ InstalledVersion.
	//

	Size = sizeof(Value32);

	if (RegQueryValueExW(
			KeyHandle,
			L"InstalledBuild",
			NULL,
			&Type,
			(PBYTE)&Value32,
			&Size) == ERROR_SUCCESS &&
		Type == REG_DWORD &&
		Value32 != 0) {
		KexTrayVxKexBuild = Value32;
		KexTrayVxKexInstalled = TRUE;
	} else {
		Size = sizeof(Value32);

		if (RegQueryValueExW(
				KeyHandle,
				L"InstalledVersion",
				NULL,
				&Type,
				(PBYTE)&Value32,
				&Size) == ERROR_SUCCESS &&
			Type == REG_DWORD &&
			Value32 != 0) {
			KexTrayVxKexBuild = Value32;
			KexTrayVxKexInstalled = TRUE;
		} else {
			Size = sizeof(Buffer);
			Buffer[0] = L'\0';

			if (RegQueryValueExW(
					KeyHandle,
					L"InstalledVersion",
					NULL,
					&Type,
					(PBYTE)Buffer,
					&Size) == ERROR_SUCCESS &&
				Type == REG_SZ &&
				Buffer[0] != L'\0') {
				KexTrayVxKexInstalled = TRUE;
			}
		}
	}

	RegCloseKey(KeyHandle);
}

//
// Program list.
//

//
// The filter used while enumerating configured programs. Explorer and
// msiexec are managed by the configuration tool itself, and executables
// that live in the Windows directory are not valid VxKex targets.
//

STATIC BOOLEAN KexTrayShouldSkipProgram(
	IN	PCWSTR	ExeFullPathOrBaseName,
	IN	BOOLEAN	IsLegacy)
{
	if (IsLegacy) {
		return TRUE;
	}

	if (StringEqual(ExeFullPathOrBaseName, L"explorer.exe") ||
		StringEqual(ExeFullPathOrBaseName, L"msiexec.exe")) {
		return TRUE;
	}

	if (PathIsPrefixW(ExeFullPathOrBaseName, SharedUserData->NtSystemRoot)) {
		return TRUE;
	}

	return FALSE;
}

STATIC BOOLEAN CALLBACK KexTrayCountProgramCallback(
	IN	PCWSTR	ExeFullPathOrBaseName,
	IN	BOOLEAN	IsLegacy,
	IN	PVOID	Param)
{
	if (KexTrayShouldSkipProgram(ExeFullPathOrBaseName, IsLegacy)) {
		return TRUE;
	}

	*(PULONG)Param = *(PULONG)Param + 1;
	return TRUE;
}

typedef struct _KEXTRAY_ENUM_CONTEXT {
	PKEXTRAY_PROGRAM	Buffer;
	ULONG				Count;
	ULONG				Capacity;
} KEXTRAY_ENUM_CONTEXT, *PKEXTRAY_ENUM_CONTEXT;

STATIC BOOLEAN CALLBACK KexTrayFillProgramCallback(
	IN	PCWSTR	ExeFullPathOrBaseName,
	IN	BOOLEAN	IsLegacy,
	IN	PVOID	Param)
{
	PKEXTRAY_ENUM_CONTEXT Context;
	PKEXTRAY_PROGRAM Program;
	SHFILEINFOW FileInfo;

	Context = (PKEXTRAY_ENUM_CONTEXT)Param;

	if (KexTrayShouldSkipProgram(ExeFullPathOrBaseName, IsLegacy)) {
		return TRUE;
	}

	if (Context->Count == 0 || Context->Count > Context->Capacity) {
		return TRUE;
	}

	Program = &Context->Buffer[Context->Count - 1];

	StringCchCopy(Program->Path, ARRAYSIZE(Program->Path),
		ExeFullPathOrBaseName);
	Program->IsLegacy = IsLegacy;
	Program->Icon = NULL;

	KexRtlZeroMemory(&Program->Configuration, sizeof(Program->Configuration));
	KxCfgGetConfiguration(Program->Path, &Program->Configuration);

	RtlZeroMemory(&FileInfo, sizeof(FileInfo));

	if (SHGetFileInfoW(
			Program->Path,
			0,
			&FileInfo,
			sizeof(FileInfo),
			SHGFI_ICON | SHGFI_SMALLICON) != 0) {
		Program->Icon = FileInfo.hIcon;
	}

	Context->Count = Context->Count + 1;
	return TRUE;
}

VOID KexTrayFreePrograms(
	VOID)
{
	ULONG Index;

	if (KexTrayPrograms != NULL) {
		for (Index = 0; Index < KexTrayNumberOfPrograms; Index = Index + 1) {
			if (KexTrayPrograms[Index].Icon != NULL) {
				DestroyIcon(KexTrayPrograms[Index].Icon);
			}
		}

		LocalFree(KexTrayPrograms);
	}

	KexTrayPrograms = NULL;
	KexTrayNumberOfPrograms = 0;
	KexTraySelectedProgram = -1;
}

VOID KexTrayRefreshPrograms(
	VOID)
{
	ULONG Count;
	KEXTRAY_ENUM_CONTEXT Context;

	KexTrayFreePrograms();

	Count = 0;
	KxCfgEnumerateConfiguration(KexTrayCountProgramCallback, &Count);

	if (Count == 0) {
		return;
	}

	KexTrayPrograms = (PKEXTRAY_PROGRAM)LocalAlloc(
		LMEM_FIXED,
		Count * sizeof(KEXTRAY_PROGRAM));

	if (KexTrayPrograms == NULL) {
		return;
	}

	KexRtlZeroMemory(KexTrayPrograms, Count * sizeof(KEXTRAY_PROGRAM));

	Context.Buffer = KexTrayPrograms;
	Context.Count = 1;
	Context.Capacity = Count;

	KxCfgEnumerateConfiguration(KexTrayFillProgramCallback, &Context);

	KexTrayNumberOfPrograms = Context.Count - 1;
}

//
// Add programs to the list (multi-select open file dialog).
//

STATIC BOOLEAN KexTrayAddSingleProgram(
	IN	PCWSTR	ExeFullPath)
{
	KXCFG_PROGRAM_CONFIGURATION Configuration;

	if (!KxCfgIsUserAllowedToEnableVxKexForFile(ExeFullPath)) {
		MessageBoxW(
			KexTrayMainWindow,
			L"\u0414\u043b\u044f \u044d\u0442\u043e\u0439 \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u044b \u043d\u0435\u043b\u044c\u0437\u044f \u0432\u043a\u043b\u044e\u0447\u0438\u0442\u044c "
			L"VxKex \u2014 \u044d\u0442\u043e \u0441\u0438\u0441\u0442\u0435\u043c\u043d\u0430\u044f \u0438\u043b\u0438 \u0437\u0430\u0449\u0438\u0449\u0435\u043d\u043d\u0430\u044f \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u0430.",
			L"VxKex \u0426\u0435\u043d\u0442\u0440",
			MB_OK | MB_ICONWARNING);
		return FALSE;
	}

	KexRtlZeroMemory(&Configuration, sizeof(Configuration));
	KxCfgGetConfiguration(ExeFullPath, &Configuration);

	if (Configuration.Enabled) {
		return FALSE;
	}

	KexRtlZeroMemory(&Configuration, sizeof(Configuration));
	Configuration.Enabled = 1;

	if (!KxCfgSetConfiguration(ExeFullPath, &Configuration, NULL)) {
		WCHAR Buffer[512];

		StringCchPrintf(
			Buffer,
			ARRAYSIZE(Buffer),
			L"\u041d\u0435 \u0443\u0434\u0430\u043b\u043e\u0441\u044c \u0432\u043a\u043b\u044e\u0447\u0438\u0442\u044c VxKex \u0434\u043b\u044f \u0444\u0430\u0439\u043b\u0430:\n%s\n\n\u041a\u043e\u0434 \u043e\u0448\u0438\u0431\u043a\u0438: %lu",
			ExeFullPath,
			GetLastError());

		MessageBoxW(
			KexTrayMainWindow,
			Buffer,
			L"VxKex \u0426\u0435\u043d\u0442\u0440",
			MB_OK | MB_ICONERROR);
		return FALSE;
	}

	return TRUE;
}

BOOLEAN KexTrayAddPrograms(
	VOID)
{
	OPENFILENAMEW OpenFileInfo;
	WCHAR FileNames[32768];
	WCHAR Directory[MAX_PATH];
	WCHAR FullPath[MAX_PATH];
	WCHAR FirstAdded[MAX_PATH];
	PCWSTR FileName;
	BOOLEAN Added;

	RtlZeroMemory(&OpenFileInfo, sizeof(OpenFileInfo));
	RtlZeroMemory(FileNames, sizeof(FileNames));
	Added = FALSE;
	FirstAdded[0] = L'\0';

	OpenFileInfo.lStructSize = sizeof(OpenFileInfo);
	OpenFileInfo.hwndOwner = KexTrayMainWindow;
	OpenFileInfo.lpstrFilter =
		L"\u041f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u044b (*.exe)\0*.exe\0"
		L"\u0412\u0441\u0435 \u0444\u0430\u0439\u043b\u044b (*.*)\0*.*\0";
	OpenFileInfo.lpstrFile = FileNames;
	OpenFileInfo.nMaxFile = ARRAYSIZE(FileNames);
	OpenFileInfo.lpstrTitle =
		L"\u0414\u043e\u0431\u0430\u0432\u0438\u0442\u044c \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u044b \u0434\u043b\u044f VxKex";
	OpenFileInfo.Flags =
		OFN_ALLOWMULTISELECT |
		OFN_EXPLORER |
		OFN_FILEMUSTEXIST |
		OFN_PATHMUSTEXIST |
		OFN_HIDEREADONLY;

	if (!GetOpenFileNameW(&OpenFileInfo)) {
		return FALSE;
	}

	FileName = FileNames;
	StringCchCopy(Directory, ARRAYSIZE(Directory), FileName);
	FileName = FileName + wcslen(FileName) + 1;

	if (*FileName == L'\0') {
		//
		// Single selection: the buffer contains the full path.
		//

		if (KexTrayAddSingleProgram(Directory)) {
			StringCchCopy(FirstAdded, ARRAYSIZE(FirstAdded), Directory);
			Added = TRUE;
		}
	} else {
		//
		// Multiple selection: the first string is the directory, the rest
		// are file names.
		//

		while (*FileName != L'\0') {
			if (PathCchCombine(
					FullPath,
					ARRAYSIZE(FullPath),
					Directory,
					FileName) == S_OK) {
				if (KexTrayAddSingleProgram(FullPath)) {
					if (!Added) {
						StringCchCopy(
							FirstAdded,
							ARRAYSIZE(FirstAdded),
							FullPath);
					}

					Added = TRUE;
				}
			}

			FileName = FileName + wcslen(FileName) + 1;
		}
	}

	KexTrayRefreshPrograms();

	//
	// Select the program that was added first.
	//

	if (Added) {
		ULONG Index;

		for (Index = 0; Index < KexTrayNumberOfPrograms; Index = Index + 1) {
			if (StringEqual(KexTrayPrograms[Index].Path, FirstAdded)) {
				KexTraySelectedProgram = (LONG)Index;
				break;
			}
		}
	}

	return Added;
}

VOID KexTrayRemoveSelectedProgram(
	VOID)
{
	PKEXTRAY_PROGRAM Program;
	WCHAR Buffer[768];
	PCWSTR BaseName;

	if (KexTraySelectedProgram < 0 ||
		(ULONG)KexTraySelectedProgram >= KexTrayNumberOfPrograms) {
		return;
	}

	Program = &KexTrayPrograms[KexTraySelectedProgram];
	BaseName = PathFindFileNameW(Program->Path);

	StringCchPrintf(
		Buffer,
		ARRAYSIZE(Buffer),
		L"\u0423\u0431\u0440\u0430\u0442\u044c \u00ab%s\u00bb \u0438\u0437 \u0441\u043f\u0438\u0441\u043a\u0430?\n"
		L"VxKex \u0431\u0443\u0434\u0435\u0442 \u043e\u0442\u043a\u043b\u044e\u0447\u0451\u043d \u0434\u043b\u044f \u044d\u0442\u043e\u0439 \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u044b.",
		BaseName);

	if (MessageBoxW(
			KexTrayMainWindow,
			Buffer,
			L"VxKex \u0426\u0435\u043d\u0442\u0440",
			MB_YESNO | MB_ICONQUESTION) != IDYES) {
		return;
	}

	if (!KxCfgDeleteConfiguration(Program->Path, NULL)) {
		MessageBoxW(
			KexTrayMainWindow,
			L"\u041d\u0435 \u0443\u0434\u0430\u043b\u043e\u0441\u044c \u0443\u0431\u0440\u0430\u0442\u044c \u043a\u043e\u043d\u0444\u0438\u0433\u0443\u0440\u0430\u0446\u0438\u044e.",
			L"VxKex \u0426\u0435\u043d\u0442\u0440",
			MB_OK | MB_ICONERROR);
		return;
	}

	KexTrayRefreshPrograms();
}

BOOLEAN KexTraySaveSelectedConfiguration(
	VOID)
{
	PKEXTRAY_PROGRAM Program;
	WCHAR Buffer[512];

	if (KexTraySelectedProgram < 0 ||
		(ULONG)KexTraySelectedProgram >= KexTrayNumberOfPrograms) {
		return FALSE;
	}

	Program = &KexTrayPrograms[KexTraySelectedProgram];

	if (!KxCfgSetConfiguration(
			Program->Path,
			&Program->Configuration,
			NULL)) {
		StringCchPrintf(
			Buffer,
			ARRAYSIZE(Buffer),
			L"\u041d\u0435 \u0443\u0434\u0430\u043b\u043e\u0441\u044c \u0441\u043e\u0445\u0440\u0430\u043d\u0438\u0442\u044c \u043d\u0430\u0441\u0442\u0440\u043e\u0439\u043a\u0438. \u041a\u043e\u0434 \u043e\u0448\u0438\u0431\u043a\u0438: %lu",
			GetLastError());

		MessageBoxW(
			KexTrayMainWindow,
			Buffer,
			L"VxKex \u0426\u0435\u043d\u0442\u0440",
			MB_OK | MB_ICONERROR);
		return FALSE;
	}

	return TRUE;
}

//
// Anti-cheat presets. PresetIndex: 0 = BattlEye, 1 = Easy Anti-Cheat,
// 2 = Roblox.
//

VOID KexTrayApplyPreset(
	IN	ULONG	PresetIndex)
{
	PKEXTRAY_PROGRAM Program;
	WCHAR Buffer[512];
	PCWSTR PresetName;

	if (KexTraySelectedProgram < 0 ||
		(ULONG)KexTraySelectedProgram >= KexTrayNumberOfPrograms) {
		MessageBoxW(
			KexTrayMainWindow,
			L"\u0421\u043d\u0430\u0447\u0430\u043b\u0430 \u0432\u044b\u0431\u0435\u0440\u0438\u0442\u0435 \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u0443 \u0432 \u0441\u043f\u0438\u0441\u043a\u0435.",
			L"VxKex \u0426\u0435\u043d\u0442\u0440",
			MB_OK | MB_ICONINFORMATION);
		return;
	}

	Program = &KexTrayPrograms[KexTraySelectedProgram];

	//
	// All presets spoof the Windows 10 version and enable the full strong
	// version spoof (SharedUserData), which is what anti-cheats and games
	// that refuse to run on Windows 7 expect.
	//

	Program->Configuration.IfeoParameters.WinVerSpoof = WinVerSpoofWin10;
	Program->Configuration.IfeoParameters.StrongVersionSpoof =
		KEX_STRONGSPOOF_SHAREDUSERDATA | KEX_STRONGSPOOF_REGISTRY;
	Program->Configuration.IfeoParameters.DisableForChild = FALSE;
	Program->Configuration.IfeoParameters.DisableAppSpecific = FALSE;

	if (PresetIndex == 2) {
		//
		// Roblox: additionally clear DLL rewrite exemptions so that the
		// client loads the Kx DLLs normally.
		//

		Program->Configuration.IfeoParameters.DllRewriteExemptions[0] = L'\0';
	}

	if (!KexTraySaveSelectedConfiguration()) {
		return;
	}

	switch (PresetIndex) {
	case 0:
		PresetName = L"BattlEye";
		break;
	case 1:
		PresetName = L"Easy Anti-Cheat";
		break;
	default:
		PresetName = L"Roblox";
		break;
	}

	StringCchPrintf(
		Buffer,
		ARRAYSIZE(Buffer),
		L"\u041f\u0440\u0435\u0441\u0435\u0442 \u00ab%s\u00bb \u043f\u0440\u0438\u043c\u0435\u043d\u0451\u043d \u043a \u00ab%s\u00bb.\n"
		L"\u0412\u0435\u0440\u0441\u0438\u044f Windows: 10, \u0441\u0438\u043b\u044c\u043d\u0430\u044f \u043f\u043e\u0434\u043c\u0435\u043d\u0430 \u0432\u043a\u043b\u044e\u0447\u0435\u043d\u0430.",
		PresetName,
		PathFindFileNameW(Program->Path));

	MessageBoxW(
		KexTrayMainWindow,
		Buffer,
		L"VxKex \u0426\u0435\u043d\u0442\u0440",
		MB_OK | MB_ICONINFORMATION);
}

VOID KexTrayRunSelectedProgram(
	VOID)
{
	PKEXTRAY_PROGRAM Program;
	HINSTANCE Result;
	WCHAR Buffer[512];

	if (KexTraySelectedProgram < 0 ||
		(ULONG)KexTraySelectedProgram >= KexTrayNumberOfPrograms) {
		return;
	}

	Program = &KexTrayPrograms[KexTraySelectedProgram];

	//
	// Patch the subsystem version check so that programs which refuse to
	// run on Windows 7 do not show an error dialog.
	//

	KexPatchCpiwSubsystemVersionCheck();

	Result = ShellExecuteW(
		NULL,
		L"open",
		Program->Path,
		NULL,
		NULL,
		SW_SHOWNORMAL);

	if ((INT_PTR)Result <= 32) {
		StringCchPrintf(
			Buffer,
			ARRAYSIZE(Buffer),
			L"\u041d\u0435 \u0443\u0434\u0430\u043b\u043e\u0441\u044c \u0437\u0430\u043f\u0443\u0441\u0442\u0438\u0442\u044c \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u0443. \u041a\u043e\u0434 \u043e\u0448\u0438\u0431\u043a\u0438: %ld",
			(LONG)(INT_PTR)Result);

		MessageBoxW(
			KexTrayMainWindow,
			Buffer,
			L"VxKex \u0426\u0435\u043d\u0442\u0440",
			MB_OK | MB_ICONERROR);
	}
}

//
// Log files.
//

VOID KexTrayFreeLogs(
	VOID)
{
	if (KexTrayLogFiles != NULL) {
		LocalFree(KexTrayLogFiles);
	}

	KexTrayLogFiles = NULL;
	KexTrayNumberOfLogFiles = 0;
	KexTraySelectedLog = -1;
}

typedef struct _KEXTRAY_LOG_SORT_ENTRY {
	WCHAR		Path[MAX_PATH];
	FILETIME	Time;
	ULONGLONG	Size;
} KEXTRAY_LOG_SORT_ENTRY, *PKEXTRAY_LOG_SORT_ENTRY;

VOID KexTrayRefreshLogs(
	VOID)
{
	BOOLEAN Enabled;
	WCHAR LogDir[MAX_PATH];
	WCHAR Pattern[MAX_PATH];
	WIN32_FIND_DATAW FindData;
	HANDLE FindHandle;
	PKEXTRAY_LOG_SORT_ENTRY Entries;
	ULONG Count;
	ULONG Capacity;
	ULONG Index;
	ULONG Swap;

	KexTrayFreeLogs();

	Enabled = FALSE;
	LogDir[0] = L'\0';

	KxCfgQueryLoggingSettings(
		TRUE,
		&Enabled,
		LogDir,
		ARRAYSIZE(LogDir),
		NULL);

	KexTrayLoggingEnabled = Enabled;

	if (LogDir[0] == L'\0') {
		ExpandEnvironmentStringsW(
			L"%LOCALAPPDATA%\\VxKex\\Logs",
			KexTrayLogDir,
			ARRAYSIZE(KexTrayLogDir));
	} else {
		StringCchCopy(KexTrayLogDir, ARRAYSIZE(KexTrayLogDir), LogDir);
	}

	if (FAILED(StringCchPrintf(
			Pattern,
			ARRAYSIZE(Pattern),
			L"%s\\*.vxl",
			KexTrayLogDir))) {
		return;
	}

	Capacity = 512;
	Entries = (PKEXTRAY_LOG_SORT_ENTRY)LocalAlloc(
		LMEM_FIXED,
		Capacity * sizeof(KEXTRAY_LOG_SORT_ENTRY));

	if (Entries == NULL) {
		return;
	}

	Count = 0;
	FindHandle = FindFirstFileW(Pattern, &FindData);

	if (FindHandle != INVALID_HANDLE_VALUE) {
		do {
			if (FindData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
				continue;
			}

			if (Count == Capacity) {
				break;
			}

			StringCchCopy(
				Entries[Count].Path,
				ARRAYSIZE(Entries[Count].Path),
				FindData.cFileName);
			Entries[Count].Time = FindData.ftLastWriteTime;
			Entries[Count].Size =
				((ULONGLONG)FindData.nFileSizeHigh << 32) |
				FindData.nFileSizeLow;
			Count = Count + 1;
		} while (FindNextFileW(FindHandle, &FindData));

		FindClose(FindHandle);
	}

	if (Count == 0) {
		LocalFree(Entries);
		return;
	}

	//
	// Sort by modification time, newest first (simple insertion sort).
	//

	for (Index = 1; Index < Count; Index = Index + 1) {
		KEXTRAY_LOG_SORT_ENTRY Key;

		Key = Entries[Index];
		Swap = Index;

		while (Swap > 0 &&
			CompareFileTime(&Entries[Swap - 1].Time, &Key.Time) < 0) {
			Entries[Swap] = Entries[Swap - 1];
			Swap = Swap - 1;
		}

		Entries[Swap] = Key;
	}

	KexTrayLogFiles = (PKEXTRAY_LOGFILE)LocalAlloc(
		LMEM_FIXED,
		Count * sizeof(KEXTRAY_LOGFILE));

	if (KexTrayLogFiles == NULL) {
		LocalFree(Entries);
		return;
	}

	KexRtlZeroMemory(KexTrayLogFiles, Count * sizeof(KEXTRAY_LOGFILE));

	for (Index = 0; Index < Count; Index = Index + 1) {
		WCHAR FullPath[MAX_PATH];

		if (SUCCEEDED(PathCchCombine(
				FullPath,
				ARRAYSIZE(FullPath),
				KexTrayLogDir,
				Entries[Index].Path))) {
			StringCchCopy(
				KexTrayLogFiles[Index].Path,
				ARRAYSIZE(KexTrayLogFiles[Index].Path),
				FullPath);
		}

		KexTrayLogFiles[Index].Time = Entries[Index].Time;
		KexTrayLogFiles[Index].Size = Entries[Index].Size;
	}

	KexTrayNumberOfLogFiles = Count;
	LocalFree(Entries);
}

VOID KexTrayOpenLogDir(
	VOID)
{
	ShellExecuteW(
		NULL,
		L"open",
		KexTrayLogDir,
		NULL,
		NULL,
		SW_SHOWNORMAL);
}

VOID KexTrayOpenLogFile(
	IN	ULONG	Index)
{
	HINSTANCE Result;
	WCHAR VxKexDir[MAX_PATH];
	WCHAR VxlView[MAX_PATH];

	if (Index >= KexTrayNumberOfLogFiles) {
		return;
	}

	Result = ShellExecuteW(
		NULL,
		L"open",
		KexTrayLogFiles[Index].Path,
		NULL,
		NULL,
		SW_SHOWNORMAL);

	if ((INT_PTR)Result > 32) {
		return;
	}

	//
	// No file association for .vxl: try VxlView from the VxKex directory.
	//

	KxCfgGetKexDir(VxKexDir, ARRAYSIZE(VxKexDir));

	if (SUCCEEDED(PathCchCombine(
			VxlView,
			ARRAYSIZE(VxlView),
			VxKexDir,
			L"VxlView.exe"))) {
		Result = ShellExecuteW(
			NULL,
			L"open",
			VxlView,
			KexTrayLogFiles[Index].Path,
			NULL,
			SW_SHOWNORMAL);

		if ((INT_PTR)Result > 32) {
			return;
		}
	}

	MessageBoxW(
		KexTrayMainWindow,
		L"\u041d\u0435 \u0443\u0434\u0430\u043b\u043e\u0441\u044c \u043e\u0442\u043a\u0440\u044b\u0442\u044c \u0444\u0430\u0439\u043b \u0436\u0443\u0440\u043d\u0430\u043b\u0430. \u0412\u043e\u0437\u043c\u043e\u0436\u043d\u043e, \u043d\u0435\u0442 "
		L"\u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u044b, \u0441\u0432\u044f\u0437\u0430\u043d\u043d\u043e\u0439 \u0441 \u0440\u0430\u0441\u0448\u0438\u0440\u0435\u043d\u0438\u0435\u043c .vxl.",
		L"VxKex \u0426\u0435\u043d\u0442\u0440",
		MB_OK | MB_ICONWARNING);
}

VOID KexTrayOpenKexDir(
	VOID)
{
	WCHAR VxKexDir[MAX_PATH];

	KxCfgGetKexDir(VxKexDir, ARRAYSIZE(VxKexDir));

	ShellExecuteW(NULL, L"open", VxKexDir, NULL, NULL, SW_SHOWNORMAL);
}

VOID KexTrayToggleLogging(
	VOID)
{
	BOOLEAN Enabled;
	WCHAR LogDir[MAX_PATH];

	Enabled = FALSE;
	LogDir[0] = L'\0';

	KxCfgQueryLoggingSettings(
		TRUE,
		&Enabled,
		LogDir,
		ARRAYSIZE(LogDir),
		NULL);

	if (!KxCfgConfigureLoggingSettings(
			TRUE,
			!Enabled,
			(LogDir[0] != L'\0') ? LogDir : NULL,
			NULL)) {
		MessageBoxW(
			KexTrayMainWindow,
			L"\u041d\u0435 \u0443\u0434\u0430\u043b\u043e\u0441\u044c \u0438\u0437\u043c\u0435\u043d\u0438\u0442\u044c \u043d\u0430\u0441\u0442\u0440\u043e\u0439\u043a\u0438 \u0436\u0443\u0440\u043d\u0430\u043b\u043e\u0432.",
			L"VxKex \u0426\u0435\u043d\u0442\u0440",
			MB_OK | MB_ICONERROR);
		return;
	}

	KexTrayRefreshLogs();
}
