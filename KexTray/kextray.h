#pragma once

#include "buildcfg.h"
#include "resource.h"
#include <KexComm.h>
#include <KexDll.h>
#include <KexGui.h>
#include <KxCfgHlp.h>
#include <ShlObj.h>
#include <winreg.h>

//
// Some include orders in this project do not pull in winreg.h; provide the
// predefined key handles ourselves if the SDK has not defined them.
//

#ifndef HKCU
#  define HKCU ((HKEY)(ULONG_PTR)((LONG)0x80000001))
#endif

#ifndef HKLM
#  define HKLM ((HKEY)(ULONG_PTR)((LONG)0x80000002))
#endif

//
// Window class and tray icon message.
//

#define KEXTRAY_WINDOW_CLASS		L"VxKexTrayMainWindow"
#define KEXTRAY_MUTEX_NAME			L"Local\\VxKexTraySingleton"
#define KEXTRAY_RUN_VALUE_NAME		L"VxKexTray"
#define KEXTRAY_SETTINGS_REG_KEY	L"Software\\VXsoft\\VxKexTray"
#define WM_TRAYICON					(WM_APP + 1)

//
// Tray menu command identifiers.
//

#define M_TRAYOPEN		1
#define M_TRAYAUTOSTART	2
#define M_TRAYEXIT		3

//
// Color scheme: dark charcoal with a teal accent. Purple is deliberately
// not used anywhere.
//

#define CLR_BG			RGB(30, 33, 40)
#define CLR_SIDEBAR		RGB(21, 23, 28)
#define CLR_CARD		RGB(38, 43, 51)
#define CLR_CARD_HOVER	RGB(46, 52, 62)
#define CLR_CARD_SEL	RGB(34, 44, 48)
#define CLR_BORDER		RGB(54, 60, 71)
#define CLR_TEXT		RGB(232, 234, 237)
#define CLR_TEXT2		RGB(154, 160, 166)
#define CLR_TEXT3		RGB(110, 116, 126)
#define CLR_ACCENT		RGB(46, 196, 182)
#define CLR_ACCENT_HOVER RGB(70, 214, 200)
#define CLR_ACCENT_DIM	RGB(28, 74, 70)
#define CLR_BTN			RGB(48, 54, 65)
#define CLR_BTN_HOVER	RGB(58, 65, 78)
#define CLR_BTN_PRESS	RGB(40, 46, 56)
#define CLR_TOGGLE_OFF	RGB(74, 80, 92)
#define CLR_OK			RGB(102, 187, 106)
#define CLR_WARN		RGB(255, 167, 38)
#define CLR_ERR			RGB(239, 83, 80)
#define CLR_INFO		RGB(100, 181, 246)

//
// Pages.
//

typedef enum _KEXTRAY_PAGE {
	PagePrograms,
	PageDiagnostics,
	PageLogs,
	PageSettings
} KEXTRAY_PAGE;

//
// A program which has VxKex enabled.
//

typedef struct _KEXTRAY_PROGRAM {
	WCHAR						Path[MAX_PATH];
	BOOLEAN						IsLegacy;
	KXCFG_PROGRAM_CONFIGURATION	Configuration;
	HICON						Icon;
} KEXTRAY_PROGRAM, *PKEXTRAY_PROGRAM;

//
// Log files on disk.
//

typedef struct _KEXTRAY_LOGFILE {
	WCHAR		Path[MAX_PATH];
	FILETIME	Time;
	ULONGLONG	Size;
} KEXTRAY_LOGFILE, *PKEXTRAY_LOGFILE;

//
// Diagnostics.
//

typedef enum _KEXTRAY_DIAG_STATUS {
	DiagOk,
	DiagWarn,
	DiagFail,
	DiagInfo
} KEXTRAY_DIAG_STATUS;

typedef struct _KEXTRAY_DIAG_RESULT {
	KEXTRAY_DIAG_STATUS	Status;
	WCHAR				Title[96];
	WCHAR				Detail[300];
} KEXTRAY_DIAG_RESULT, *PKEXTRAY_DIAG_RESULT;

#define KEXTRAY_MAX_DIAG_RESULTS 16

//
// Hit-testing regions. RegionListRow and RegionLogRow use HotIndex to
// carry the row number.
//

typedef enum _KEXTRAY_REGION {
	RegionNone,
	RegionNavPrograms,
	RegionNavDiagnostics,
	RegionNavLogs,
	RegionNavSettings,
	RegionListRow,
	RegionScrollbar,
	RegionBtnAdd,
	RegionBtnRemove,
	RegionBtnProperties,
	RegionBtnRun,
	RegionBtnPresetBE,
	RegionBtnPresetEAC,
	RegionBtnPresetRoblox,
	RegionToggleEnabled,
	RegionCycleWinVer,
	RegionChkStrongSpoof,
	RegionChkNoChild,
	RegionChkNoAsh,
	RegionBtnCheck,
	RegionBtnCopy,
	RegionBtnOpenLogDir,
	RegionBtnToggleLogging,
	RegionBtnCopyLogs,
	RegionLogRow,
	RegionChkAutostart,
	RegionChkStartMinimized,
	RegionChkCloseToTray,
	RegionBtnOpenKexDir,
	RegionBtnMin,
	RegionBtnClose,
	RegionCount
} KEXTRAY_REGION;

//
// Application settings stored in the registry (per user).
//

typedef struct _KEXTRAY_SETTINGS {
	BOOLEAN	StartMinimized;
	BOOLEAN	CloseToTray;
	BOOLEAN	FirstRunHintShown;
} KEXTRAY_SETTINGS, *PKEXTRAY_SETTINGS;

//
// Global state (defined in main.c).
//

EXTERN_C HWND	KexTrayMainWindow;
EXTERN_C HINSTANCE KexTrayInstance;
EXTERN_C KEXTRAY_SETTINGS KexTraySettings;
EXTERN_C KEXTRAY_PAGE KexTrayCurrentPage;
EXTERN_C PKEXTRAY_PROGRAM KexTrayPrograms;
EXTERN_C ULONG KexTrayNumberOfPrograms;
EXTERN_C LONG KexTraySelectedProgram;
EXTERN_C KEXTRAY_DIAG_RESULT KexTrayDiagResults[KEXTRAY_MAX_DIAG_RESULTS];
EXTERN_C ULONG KexTrayNumberOfDiagResults;
EXTERN_C BOOLEAN KexTrayDiagRan;
EXTERN_C PKEXTRAY_LOGFILE KexTrayLogFiles;
EXTERN_C ULONG KexTrayNumberOfLogFiles;
EXTERN_C LONG KexTraySelectedLog;
EXTERN_C WCHAR KexTrayLogDir[MAX_PATH];
EXTERN_C BOOLEAN KexTrayLoggingEnabled;
EXTERN_C INT KexTrayDpiX;
EXTERN_C INT KexTrayDpiY;
EXTERN_C BOOLEAN KexTrayVxKexInstalled;
EXTERN_C ULONG KexTrayVxKexBuild;

//
// main.c
//

VOID KexTrayShowMainWindow(
	VOID);

VOID KexTrayHideToTray(
	VOID);

VOID KexTrayHandleTrayMessage(
	IN	WPARAM	WParam,
	IN	LPARAM	LParam);

//
// config.c
//

VOID KexTrayLoadSettings(
	VOID);

VOID KexTraySaveSettings(
	VOID);

BOOLEAN KexTrayQueryAutostart(
	VOID);

VOID KexTraySetAutostart(
	IN	BOOLEAN	Enable);

VOID KexTrayRefreshPrograms(
	VOID);

VOID KexTrayFreePrograms(
	VOID);

BOOLEAN KexTrayAddPrograms(
	VOID);

VOID KexTrayRemoveSelectedProgram(
	VOID);

BOOLEAN KexTraySaveSelectedConfiguration(
	VOID);

VOID KexTrayApplyPreset(
	IN	ULONG	PresetIndex);

VOID KexTrayRunSelectedProgram(
	VOID);

VOID KexTrayRefreshLogs(
	VOID);

VOID KexTrayFreeLogs(
	VOID);

VOID KexTrayOpenLogDir(
	VOID);

VOID KexTrayOpenLogFile(
	IN	ULONG	Index);

VOID KexTrayOpenKexDir(
	VOID);

VOID KexTrayToggleLogging(
	VOID);

VOID KexTrayQueryVxKexInstall(
	VOID);

//
// diag.c
//

VOID KexTrayRunDiagnostics(
	VOID);

VOID KexTrayCopyDiagReport(
	VOID);

VOID KexTrayCopyAllLogs(
	VOID);

//
// ui.c
//

LRESULT CALLBACK KexTrayWindowProc(
	IN	HWND	Window,
	IN	UINT	Message,
	IN	WPARAM	WParam,
	IN	LPARAM	LParam);

VOID KexTrayInvalidate(
	VOID);
