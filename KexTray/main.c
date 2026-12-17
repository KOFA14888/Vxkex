//////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     main.c
//
// Abstract:
//
//     Entry point for KexTray (VxKex Center): a background (tray) control
//     panel for VxKex with a modern dark user interface. The program starts
//     automatically with Windows (can be disabled in settings), lives in the
//     notification area, and provides a graphical interface for enabling
//     VxKex for games and applications, anti-cheat presets (BattlEye, Easy
//     Anti-Cheat, Roblox), system diagnostics and log viewing.
//
// Environment:
//
//     Win32 mode.
//
//////////////////////////////////////////////////////////////////////////////

#include "kextray.h"

HWND		KexTrayMainWindow = NULL;
HINSTANCE	KexTrayInstance = NULL;
KEXTRAY_SETTINGS KexTraySettings;
KEXTRAY_PAGE KexTrayCurrentPage = PagePrograms;
PKEXTRAY_PROGRAM KexTrayPrograms = NULL;
ULONG KexTrayNumberOfPrograms = 0;
LONG KexTraySelectedProgram = -1;
KEXTRAY_DIAG_RESULT KexTrayDiagResults[KEXTRAY_MAX_DIAG_RESULTS];
ULONG KexTrayNumberOfDiagResults = 0;
BOOLEAN KexTrayDiagRan = FALSE;
PKEXTRAY_LOGFILE KexTrayLogFiles = NULL;
ULONG KexTrayNumberOfLogFiles = 0;
LONG KexTraySelectedLog = -1;
WCHAR KexTrayLogDir[MAX_PATH];
BOOLEAN KexTrayLoggingEnabled = FALSE;
INT KexTrayDpiX = 96;
INT KexTrayDpiY = 96;
BOOLEAN KexTrayVxKexInstalled = FALSE;
ULONG KexTrayVxKexBuild = 0;

STATIC HANDLE SingletonMutex = NULL;
STATIC BOOLEAN TrayIconAdded = FALSE;
STATIC BOOLEAN BalloonShown = FALSE;

//
// Add the icon to the notification area.
//
STATIC VOID KexTrayAddIcon(
	VOID)
{
	NOTIFYICONDATAW IconData;

	RtlZeroMemory(&IconData, sizeof(IconData));
	IconData.cbSize = sizeof(IconData);
	IconData.hWnd = KexTrayMainWindow;
	IconData.uID = 1;
	IconData.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
	IconData.uCallbackMessage = WM_TRAYICON;
	IconData.hIcon = LoadIconW(KexTrayInstance, MAKEINTRESOURCEW(IDI_APPICON));

	StringCchCopy(
		IconData.szTip,
		ARRAYSIZE(IconData.szTip),
		L"VxKex \u0426\u0435\u043d\u0442\u0440 \u2014 \u0443\u043f\u0440\u0430\u0432\u043b\u0435\u043d\u0438\u0435 VxKex");

	TrayIconAdded = Shell_NotifyIconW(NIM_ADD, &IconData);
}

//
// Remove the icon from the notification area.
//
STATIC VOID KexTrayRemoveIcon(
	VOID)
{
	NOTIFYICONDATAW IconData;

	if (!TrayIconAdded) {
		return;
	}

	RtlZeroMemory(&IconData, sizeof(IconData));
	IconData.cbSize = sizeof(IconData);
	IconData.hWnd = KexTrayMainWindow;
	IconData.uID = 1;

	Shell_NotifyIconW(NIM_DELETE, &IconData);
	TrayIconAdded = FALSE;
}

//
// Show a one-time balloon tip explaining that the program is running in
// the background.
//
STATIC VOID KexTrayShowBalloon(
	VOID)
{
	NOTIFYICONDATAW IconData;

	if (BalloonShown || !TrayIconAdded) {
		return;
	}

	BalloonShown = TRUE;

	RtlZeroMemory(&IconData, sizeof(IconData));
	IconData.cbSize = sizeof(IconData);
	IconData.hWnd = KexTrayMainWindow;
	IconData.uID = 1;
	IconData.uFlags = NIF_INFO;
	IconData.dwInfoFlags = NIIF_INFO;

	StringCchCopy(
		IconData.szInfoTitle,
		ARRAYSIZE(IconData.szInfoTitle),
		L"VxKex \u0426\u0435\u043d\u0442\u0440");

	StringCchCopy(
		IconData.szInfo,
		ARRAYSIZE(IconData.szInfo),
		L"\u041f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u0430 \u0440\u0430\u0431\u043e\u0442\u0430\u0435\u0442 \u0432 \u0444\u043e\u043d\u0435. "
		L"\u0414\u0432\u043e\u0439\u043d\u043e\u0439 \u043a\u043b\u0438\u043a \u043f\u043e \u0438\u043a\u043e\u043d\u043a\u0435 \u2014 \u043e\u0442\u043a\u0440\u044b\u0442\u044c \u043e\u043a\u043d\u043e.");

	Shell_NotifyIconW(NIM_MODIFY, &IconData);
}

VOID KexTrayShowMainWindow(
	VOID)
{
	ShowWindow(KexTrayMainWindow, SW_SHOW);
	SetForegroundWindow(KexTrayMainWindow);
	KexTrayInvalidate();
}

VOID KexTrayHideToTray(
	VOID)
{
	ShowWindow(KexTrayMainWindow, SW_HIDE);
	KexTrayShowBalloon();
}

//
// Handle a click or menu selection on the tray icon.
//
VOID KexTrayHandleTrayMessage(
	IN	WPARAM	WParam,
	IN	LPARAM	LParam)
{
	POINT CursorPos;
	HMENU Menu;
	ULONG Selection;
	BOOLEAN Autostart;

	//
	// Legacy tray callbacks pass the mouse message in lParam and the icon
	// identifier in wParam.
	//

	if (WParam != 1) {
		return;
	}

	if (LParam == WM_LBUTTONDBLCLK || LParam == WM_LBUTTONUP) {
		if (LParam == WM_LBUTTONDBLCLK) {
			KexTrayShowMainWindow();
		}

		return;
	}

	if (LParam != WM_RBUTTONUP) {
		return;
	}

	if (!GetCursorPos(&CursorPos)) {
		return;
	}

	Menu = CreatePopupMenu();

	if (Menu == NULL) {
		return;
	}

	Autostart = KexTrayQueryAutostart();

	AppendMenuW(Menu, MF_STRING | MF_DEFAULT, M_TRAYOPEN,
		L"\u041e\u0442\u043a\u0440\u044b\u0442\u044c VxKex \u0426\u0435\u043d\u0442\u0440");
	AppendMenuW(Menu, MF_SEPARATOR, 0, NULL);
	AppendMenuW(Menu, MF_STRING | (Autostart ? MF_CHECKED : 0), M_TRAYAUTOSTART,
		L"\u0417\u0430\u043f\u0443\u0441\u043a\u0430\u0442\u044c \u0441 Windows");
	AppendMenuW(Menu, MF_SEPARATOR, 0, NULL);
	AppendMenuW(Menu, MF_STRING, M_TRAYEXIT,
		L"\u0412\u044b\u0445\u043e\u0434");

	SetMenuDefaultItem(Menu, M_TRAYOPEN, FALSE);

	//
	// The window must be the foreground window while the menu is open, or
	// the menu will not close when clicking elsewhere.
	//

	SetForegroundWindow(KexTrayMainWindow);
	Selection = TrackPopupMenu(
		Menu,
		TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
		CursorPos.x,
		CursorPos.y,
		0,
		KexTrayMainWindow,
		NULL);

	DestroyMenu(Menu);

	if (Selection == M_TRAYOPEN) {
		KexTrayShowMainWindow();
	} else if (Selection == M_TRAYAUTOSTART) {
		KexTraySetAutostart(!Autostart);
		KexTrayInvalidate();
	} else if (Selection == M_TRAYEXIT) {
		DestroyWindow(KexTrayMainWindow);
	}
}

VOID EntryPoint(
	VOID)
{
	WNDCLASSEXW WindowClass;
	RECT WorkArea;
	INT WindowWidth;
	INT WindowHeight;
	MSG Message;
	INITCOMMONCONTROLSEX InitComctl;

	KexTrayInstance = GetModuleHandleW(NULL);

	//
	// Only one instance of the program may run at a time. If another
	// instance is already running, show its window and exit.
	//

	SingletonMutex = CreateMutexW(NULL, TRUE, KEXTRAY_MUTEX_NAME);

	if (SingletonMutex == NULL || GetLastError() == ERROR_ALREADY_EXISTS) {
		HWND ExistingWindow;

		ExistingWindow = FindWindowW(KEXTRAY_WINDOW_CLASS, NULL);

		if (ExistingWindow != NULL) {
			ShowWindow(ExistingWindow, SW_SHOW);
			SetForegroundWindow(ExistingWindow);
		}

		if (SingletonMutex != NULL) {
			CloseHandle(SingletonMutex);
		}

		ExitProcess(0);
	}

	KexgApplicationFriendlyName = L"VxKex \u0426\u0435\u043d\u0442\u0440";

	//
	// Read user settings. On the very first run this enables automatic
	// startup with Windows so that the program behaves as a background
	// utility, as intended.
	//

	KexTrayLoadSettings();

	InitComctl.dwSize = sizeof(InitComctl);
	InitComctl.dwICC = ICC_WIN95_CLASSES | ICC_BAR_CLASSES;
	InitCommonControlsEx(&InitComctl);

	//
	// DPI awareness. All layout constants in ui.c are scaled by
	// KexTrayDpiX/KexTrayDpiY.
	//

	SetProcessDPIAware();

	KexTrayDpiX = DpiScaleX(96);
	KexTrayDpiY = DpiScaleY(96);

	RtlZeroMemory(&WindowClass, sizeof(WindowClass));
	WindowClass.cbSize = sizeof(WindowClass);
	WindowClass.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
	WindowClass.lpfnWndProc = KexTrayWindowProc;
	WindowClass.hInstance = KexTrayInstance;
	WindowClass.hIcon = LoadIconW(KexTrayInstance, MAKEINTRESOURCEW(IDI_APPICON));
	WindowClass.hCursor = LoadCursorW(NULL, IDC_ARROW);
	WindowClass.hbrBackground = CreateSolidBrush(CLR_BG);
	WindowClass.lpszClassName = KEXTRAY_WINDOW_CLASS;

	if (!RegisterClassExW(&WindowClass)) {
		ExitProcess(1);
	}

	WindowWidth = DpiScaleX(980);
	WindowHeight = DpiScaleY(660);

	GetSystemParametersInfoW(SPI_GETWORKAREA, 0, &WorkArea, 0);

	KexTrayMainWindow = CreateWindowExW(
		0,
		KEXTRAY_WINDOW_CLASS,
		L"VxKex \u0426\u0435\u043d\u0442\u0440",
		WS_OVERLAPPEDWINDOW,
		WorkArea.left + ((WorkArea.right - WorkArea.left) - WindowWidth) / 2,
		WorkArea.top + ((WorkArea.bottom - WorkArea.top) - WindowHeight) / 2,
		WindowWidth,
		WindowHeight,
		NULL,
		NULL,
		KexTrayInstance,
		NULL);

	if (KexTrayMainWindow == NULL) {
		ExitProcess(1);
	}

	KexTrayAddIcon();

	if (KexTraySettings.StartMinimized) {
		ShowWindow(KexTrayMainWindow, SW_HIDE);
	} else {
		ShowWindow(KexTrayMainWindow, SW_SHOW);
	}

	while (GetMessageW(&Message, NULL, 0, 0)) {
		TranslateMessage(&Message);
		DispatchMessageW(&Message);
	}

	//
	// Clean up.
	//

	KexTrayRemoveIcon();
	KexTrayFreePrograms();
	KexTrayFreeLogs();

	if (SingletonMutex != NULL) {
		ReleaseMutex(SingletonMutex);
		CloseHandle(SingletonMutex);
	}

	ExitProcess(0);
}
