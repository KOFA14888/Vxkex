//////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     ui.c
//
// Abstract:
//
//     User interface for the KexTray control panel: a custom-drawn dark
//     theme (charcoal with a teal accent, no purple), a navigation sidebar,
//     the program list with per-application settings and anti-cheat
//     presets, the diagnostics page, the log viewer and the settings page.
//     All text is in Russian.
//
// Environment:
//
//     Win32 mode.
//
//////////////////////////////////////////////////////////////////////////////

#define NEED_VERSION_DEFS

#include "kextray.h"
#include <KexVer.h>

//
// DPI-aware scaling of layout constants.
//

#define SX(v)	(((v) * KexTrayDpiX + 48) / 96)
#define SY(v)	(((v) * KexTrayDpiY + 48) / 96)

//
// Layout geometry (base values, scaled at use).
//

#define SIDEBAR_W		240
#define CONTENT_PAD		26
#define TOPBAR_H		78
#define CAPTION_H		34
#define DETAIL_W		330
#define DETAIL_GAP		16
#define ROW_H			58
#define LOG_ROW_H		54
#define DIAG_ROW_H		66
#define CARD_PAD		10
#define NAV_TOP			104
#define NAV_H			46
#define NAV_W			216
#define NAV_X			12

//
// Fonts.
//

STATIC HFONT FontLogo;
STATIC HFONT FontTitle;
STATIC HFONT FontNav;
STATIC HFONT FontNavActive;
STATIC HFONT FontBody;
STATIC HFONT FontBodyBold;
STATIC HFONT FontSmall;
STATIC HFONT FontButton;

//
// Interaction state.
//

STATIC KEXTRAY_REGION HotRegion = RegionNone;
STATIC LONG HotIndex = -1;
STATIC KEXTRAY_REGION DownRegion = RegionNone;
STATIC LONG DownIndex = -1;
STATIC BOOLEAN MouseTracked = FALSE;
STATIC INT ScrollDragY = 0;
STATIC INT ScrollDragStart = 0;
STATIC BOOLEAN ScrollDragging = FALSE;

//
// Per-page scroll offsets in pixels.
//

STATIC INT ProgramsScroll = 0;
STATIC INT LogsScroll = 0;
STATIC INT DiagScroll = 0;

//
// Window rectangle of the whole client area (redrawn from scratch).
//

STATIC RECT KtClientRect;

//
// Layout shared between painting and hit-testing.
//

typedef struct _KT_LAYOUT {
	RECT	Sidebar;
	RECT	Caption;
	RECT	BtnMin;
	RECT	BtnClose;
	RECT	Nav[4];
	RECT	Title;
	RECT	Subtitle;
	RECT	BtnAdd;
	RECT	BtnRemove;
	RECT	ListCard;
	RECT	DetailCard;
	RECT	BtnCheck;
	RECT	BtnCopy;
	RECT	DiagCard;
	RECT	BtnOpenLogDir;
	RECT	BtnToggleLogging;
	RECT	BtnCopyLogs;
	RECT	LogCard;
	RECT	CardAutostart;
	RECT	CardSystem;
	RECT	CardAbout;
	RECT	ChkAutostart;
	RECT	ChkStartMin;
	RECT	ChkCloseTray;
	RECT	BtnOpenKexDir;
} KT_LAYOUT, *PKT_LAYOUT;

typedef struct _KT_DETAIL {
	RECT	Name;
	RECT	Path;
	RECT	RowEnabled;
	RECT	SwEnabled;
	RECT	BtnWinVer;
	RECT	ChkStrong;
	RECT	ChkNoChild;
	RECT	ChkNoAsh;
	RECT	Preset[3];
	RECT	BtnProps;
	RECT	BtnRun;
} KT_DETAIL, *PKT_DETAIL;

//
// Small drawing helpers.
//

STATIC VOID KtFill(
	IN	HDC			DeviceContext,
	IN	CONST RECT	*Rect,
	IN	COLORREF	Color)
{
	HBRUSH Brush;

	Brush = CreateSolidBrush(Color);
	FillRect(DeviceContext, Rect, Brush);
	DeleteObject(Brush);
}

STATIC VOID KtBorder(
	IN	HDC			DeviceContext,
	IN	CONST RECT	*Rect,
	IN	COLORREF	Color)
{
	HBRUSH Brush;

	Brush = CreateSolidBrush(Color);
	FrameRect(DeviceContext, Rect, Brush);
	DeleteObject(Brush);
}

STATIC VOID KtRoundRect(
	IN	HDC			DeviceContext,
	IN	CONST RECT	*Rect,
	IN	INT			Radius,
	IN	COLORREF	Fill,
	IN	COLORREF	Border)
{
	HBRUSH Brush;
	HPEN Pen;
	HBRUSH OldBrush;
	HPEN OldPen;

	Brush = CreateSolidBrush(Fill);
	Pen = CreatePen(PS_SOLID, Border == Fill ? 0 : 1, Border);

	OldBrush = (HBRUSH)SelectObject(DeviceContext, Brush);
	OldPen = (HPEN)SelectObject(DeviceContext, Pen);

	RoundRect(
		DeviceContext,
		Rect->left,
		Rect->top,
		Rect->right,
		Rect->bottom,
		SY(Radius),
		SY(Radius));

	SelectObject(DeviceContext, OldBrush);
	SelectObject(DeviceContext, OldPen);
	DeleteObject(Brush);
	DeleteObject(Pen);
}

STATIC VOID KtEllipse(
	IN	HDC			DeviceContext,
	IN	INT			Left,
	IN	INT			Top,
	IN	INT			Right,
	IN	INT			Bottom,
	IN	COLORREF	Fill,
	IN	COLORREF	Border)
{
	HBRUSH Brush;
	HPEN Pen;
	HBRUSH OldBrush;
	HPEN OldPen;

	Brush = CreateSolidBrush(Fill);
	Pen = CreatePen(PS_SOLID, Border == Fill ? 0 : 1, Border);

	OldBrush = (HBRUSH)SelectObject(DeviceContext, Brush);
	OldPen = (HPEN)SelectObject(DeviceContext, Pen);

	Ellipse(DeviceContext, Left, Top, Right, Bottom);

	SelectObject(DeviceContext, OldBrush);
	SelectObject(DeviceContext, OldPen);
	DeleteObject(Brush);
	DeleteObject(Pen);
}

STATIC VOID KtLine(
	IN	HDC			DeviceContext,
	IN	INT			X1,
	IN	INT			Y1,
	IN	INT			X2,
	IN	INT			Y2,
	IN	COLORREF	Color,
	IN	INT			Width)
{
	HPEN Pen;
	HPEN OldPen;

	Pen = CreatePen(PS_SOLID, Width, Color);
	OldPen = (HPEN)SelectObject(DeviceContext, Pen);

	MoveToEx(DeviceContext, X1, Y1, NULL);
	LineTo(DeviceContext, X2, Y2);

	SelectObject(DeviceContext, OldPen);
	DeleteObject(Pen);
}

STATIC VOID KtText(
	IN	HDC				DeviceContext,
	IN	CONST RECT		*Rect,
	IN	PCWSTR			Text,
	IN	HFONT			Font,
	IN	COLORREF		Color,
	IN	UINT			Flags)
{
	RECT Clip;

	CopyRect(&Clip, Rect);
	SetBkMode(DeviceContext, TRANSPARENT);
	SetTextColor(DeviceContext, Color);
	SelectObject(DeviceContext, Font);

	DrawTextW(
		DeviceContext,
		Text,
		-1,
		&Clip,
		DT_LEFT | DT_END_ELLIPSIS | DT_NOPREFIX | Flags);
}

//
// Button styles.
//

typedef enum _KT_BUTTON_STYLE {
	ButtonPrimary,
	ButtonSecondary
} KT_BUTTON_STYLE;

STATIC VOID KtButton(
	IN	HDC					DeviceContext,
	IN	CONST RECT			*Rect,
	IN	PCWSTR				Label,
	IN	KT_BUTTON_STYLE		Style,
	IN	BOOLEAN				Hot,
	IN	BOOLEAN				Pressed)
{
	RECT TextRect;
	COLORREF Fill;
	COLORREF Border;
	COLORREF TextColor;

	if (Style == ButtonPrimary) {
		Fill = Pressed ? CLR_ACCENT_DIM :
			(Hot ? CLR_ACCENT_HOVER : CLR_ACCENT);
		Border = Fill;
		TextColor = RGB(14, 30, 29);
	} else {
		Fill = Pressed ? CLR_BTN_PRESS : (Hot ? CLR_BTN_HOVER : CLR_BTN);
		Border = CLR_BORDER;
		TextColor = CLR_TEXT;
	}

	KtRoundRect(DeviceContext, Rect, 6, Fill, Border);

	CopyRect(&TextRect, Rect);
	KtText(
		DeviceContext,
		&TextRect,
		Label,
		FontButton,
		TextColor,
		DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

//
// Toggle switch (pill).
//

STATIC VOID KtToggle(
	IN	HDC			DeviceContext,
	IN	CONST RECT	*Rect,
	IN	BOOLEAN		On,
	IN	BOOLEAN		Hot)
{
	INT Knob;
	RECT FillRect;
	INT Height;

	Height = Rect->bottom - Rect->top;
	FillRect = *Rect;

	KtRoundRect(
		DeviceContext,
		&FillRect,
		Height / 2,
		On ? (Hot ? CLR_ACCENT_HOVER : CLR_ACCENT) : CLR_TOGGLE_OFF,
		On ? CLR_ACCENT : CLR_TOGGLE_OFF);

	Knob = Height - SY(6);
	FillRect.left = Rect->left + (On ? (Rect->right - Rect->left) - Knob - SY(3) : SY(3));
	FillRect.right = FillRect.left + Knob;
	FillRect.top = Rect->top + SY(3);
	FillRect.bottom = FillRect.top + Knob;

	KtRoundRect(
		DeviceContext,
		&FillRect,
		Knob / 2,
		RGB(255, 255, 255),
		RGB(255, 255, 255));
}

//
// Checkbox: 18x18 box with a check mark.
//

STATIC VOID KtCheckbox(
	IN	HDC			DeviceContext,
	IN	CONST RECT	*Rect,
	IN	BOOLEAN		Checked,
	IN	BOOLEAN		Hot)
{
	RECT Box;
	INT Size;

	Size = SY(18);
	Box.left = Rect->left;
	Box.top = Rect->top + ((Rect->bottom - Rect->top) - Size) / 2;
	Box.right = Box.left + Size;
	Box.bottom = Box.top + Size;

	KtRoundRect(
		DeviceContext,
		&Box,
		4,
		Checked ? CLR_ACCENT : (Hot ? CLR_BTN_HOVER : CLR_BTN),
		Checked ? CLR_ACCENT : CLR_BORDER);

	if (Checked) {
		INT cx;
		INT cy;

		cx = (Box.left + Box.right) / 2;
		cy = (Box.top + Box.bottom) / 2;

		KtLine(
			DeviceContext,
			cx - SX(4),
			cy,
			cx - SX(1),
			cy + SY(3),
			RGB(14, 30, 29),
			2);
		KtLine(
			DeviceContext,
			cx - SX(1),
			cy + SY(3),
			cx + SX(5),
			cy - SY(4),
			RGB(14, 30, 29),
			2);
	}
}

//
// Checkbox row: box + label.
//

STATIC VOID KtCheckRow(
	IN	HDC			DeviceContext,
	IN	CONST RECT	*Rect,
	IN	PCWSTR		Label,
	IN	BOOLEAN		Checked,
	IN	BOOLEAN		Hot)
{
	RECT LabelRect;

	KtCheckbox(DeviceContext, Rect, Checked, Hot);

	LabelRect.left = Rect->left + SX(28);
	LabelRect.top = Rect->top;
	LabelRect.right = Rect->right;
	LabelRect.bottom = Rect->bottom;

	KtText(
		DeviceContext,
		&LabelRect,
		Label,
		FontBody,
		Checked ? CLR_TEXT : (Hot ? CLR_TEXT : CLR_TEXT2),
		DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

//
// Status circle for diagnostics results.
//

STATIC VOID KtStatusGlyph(
	IN	HDC					DeviceContext,
	IN	CONST RECT			*Rect,
	IN	KEXTRAY_DIAG_STATUS	Status)
{
	INT cx;
	INT cy;
	INT r;
	COLORREF Color;
	RECT TextRect;

	cx = (Rect->left + Rect->right) / 2;
	cy = (Rect->top + Rect->bottom) / 2;
	r = SX(9);

	switch (Status) {
	case DiagOk:
		Color = CLR_OK;
		break;
	case DiagWarn:
		Color = CLR_WARN;
		break;
	case DiagFail:
		Color = CLR_ERR;
		break;
	default:
		Color = CLR_INFO;
		break;
	}

	KtEllipse(
		DeviceContext,
		cx - r,
		cy - r,
		cx + r,
		cy + r,
		Color,
		Color);

	if (Status == DiagOk) {
		KtLine(DeviceContext, cx - SX(4), cy + SY(1),
			cx - SX(1), cy + SY(4), RGB(255, 255, 255), 2);
		KtLine(DeviceContext, cx - SX(1), cy + SY(4),
			cx + SX(5), cy - SY(4), RGB(255, 255, 255), 2);
	} else if (Status == DiagFail) {
		KtLine(DeviceContext, cx - SX(4), cy - SY(4),
			cx + SX(4), cy + SY(4), RGB(255, 255, 255), 2);
		KtLine(DeviceContext, cx + SX(4), cy - SY(4),
			cx - SX(4), cy + SY(4), RGB(255, 255, 255), 2);
	} else {
		PCWSTR Glyph;

		Glyph = (Status == DiagWarn) ? L"!" : L"i";

		SetRect(&TextRect, cx - r, cy - r, cx + r, cy + r);
		KtText(
			DeviceContext,
			&TextRect,
			Glyph,
			FontBodyBold,
			RGB(255, 255, 255),
			DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	}
}

//
// Layout computation. Used by both painting and hit-testing so that the
// two can never disagree.
//

STATIC VOID KtBuildLayout(
	IN	INT			Width,
	IN	INT			Height,
	OUT	PKT_LAYOUT	Layout)
{
	INT ContentLeft;
	INT ContentRight;
	INT ContentWidth;

	RtlZeroMemory(Layout, sizeof(KT_LAYOUT));

	//
	// Custom title bar (the window has no standard non-client area).
	//

	SetRect(&Layout->Caption, 0, 0, Width, SY(CAPTION_H));
	SetRect(&Layout->BtnMin,
		Width - SX(92), 0, Width - SX(46), SY(CAPTION_H));
	SetRect(&Layout->BtnClose,
		Width - SX(46), 0, Width, SY(CAPTION_H));

	SetRect(&Layout->Sidebar, 0, SY(CAPTION_H), SX(SIDEBAR_W), Height);

	ContentLeft = SX(SIDEBAR_W + CONTENT_PAD);
	ContentRight = Width - SX(CONTENT_PAD);
	ContentWidth = ContentRight - ContentLeft;

	SetRect(&Layout->Title, ContentLeft, SY(18 + CAPTION_H), ContentRight, SY(48 + CAPTION_H));
	SetRect(&Layout->Subtitle, ContentLeft, SY(48 + CAPTION_H), ContentRight, SY(68 + CAPTION_H));

	//
	// Top-right buttons on the programs page.
	//

	SetRect(&Layout->BtnRemove,
		ContentRight - SX(130), SY(20 + CAPTION_H), ContentRight, SY(54 + CAPTION_H));
	SetRect(&Layout->BtnAdd,
		ContentRight - SX(130) - SX(10) - SX(150), SY(20 + CAPTION_H),
		ContentRight - SX(140), SY(54 + CAPTION_H));

	//
	// Program list and detail panel.
	//

	SetRect(&Layout->ListCard,
		ContentLeft, SY(TOPBAR_H + CAPTION_H),
		ContentRight - SX(DETAIL_W + DETAIL_GAP), Height - SY(CONTENT_PAD));
	SetRect(&Layout->DetailCard,
		ContentRight - SX(DETAIL_W), SY(TOPBAR_H + CAPTION_H),
		ContentRight, Height - SY(CONTENT_PAD));

	//
	// Diagnostics page buttons.
	//

	SetRect(&Layout->BtnCopy,
		ContentRight - SX(170), SY(20 + CAPTION_H), ContentRight, SY(54 + CAPTION_H));
	SetRect(&Layout->BtnCheck,
		ContentRight - SX(170) - SX(10) - SX(140), SY(20 + CAPTION_H),
		ContentRight - SX(180), SY(54 + CAPTION_H));
	SetRect(&Layout->DiagCard,
		ContentLeft, SY(TOPBAR_H + CAPTION_H), ContentRight, Height - SY(CONTENT_PAD));

	//
	// Logs page buttons.
	//

	SetRect(&Layout->BtnToggleLogging,
		ContentRight - SX(230), SY(20 + CAPTION_H), ContentRight, SY(54 + CAPTION_H));
	SetRect(&Layout->BtnOpenLogDir,
		ContentRight - SX(230) - SX(10) - SX(150), SY(20 + CAPTION_H),
		ContentRight - SX(240), SY(54 + CAPTION_H));
	SetRect(&Layout->BtnCopyLogs,
		ContentRight - SX(400) - SX(170), SY(20 + CAPTION_H),
		ContentRight - SX(400), SY(54 + CAPTION_H));
	SetRect(&Layout->LogCard,
		ContentLeft, SY(TOPBAR_H + CAPTION_H), ContentRight, Height - SY(CONTENT_PAD));

	//
	// Settings page cards.
	//

	SetRect(&Layout->CardAutostart,
		ContentLeft, SY(TOPBAR_H + CAPTION_H), ContentRight, SY(TOPBAR_H + CAPTION_H + 176));
	SetRect(&Layout->CardSystem,
		ContentLeft, SY(TOPBAR_H + CAPTION_H + 192), ContentRight, SY(TOPBAR_H + CAPTION_H + 316));
	SetRect(&Layout->CardAbout,
		ContentLeft, SY(TOPBAR_H + CAPTION_H + 332), ContentRight, SY(TOPBAR_H + CAPTION_H + 470));

	SetRect(&Layout->ChkAutostart,
		ContentLeft + SX(20), SY(TOPBAR_H + CAPTION_H + 54),
		ContentRight - SX(20), SY(TOPBAR_H + CAPTION_H + 82));
	SetRect(&Layout->ChkStartMin,
		ContentLeft + SX(20), SY(TOPBAR_H + CAPTION_H + 92),
		ContentRight - SX(20), SY(TOPBAR_H + CAPTION_H + 120));
	SetRect(&Layout->ChkCloseTray,
		ContentLeft + SX(20), SY(TOPBAR_H + CAPTION_H + 130),
		ContentRight - SX(20), SY(TOPBAR_H + CAPTION_H + 158));

	SetRect(&Layout->BtnOpenKexDir,
		ContentRight - SX(200), SY(TOPBAR_H + CAPTION_H + 228),
		ContentRight - SX(20), SY(TOPBAR_H + CAPTION_H + 262));

	UNREFERENCED_PARAMETER(ContentWidth);
}

//
// Detail panel inner layout (programs page).
//

STATIC VOID KtBuildDetail(
	IN	CONST RECT	*Card,
	OUT	PKT_DETAIL	Detail)
{
	INT Left;
	INT Right;
	INT Y;

	Left = Card->left + SX(20);
	Right = Card->right - SX(20);
	Y = Card->top + SY(16);

	SetRect(&Detail->Name, Left, Y, Right, Y + SY(24));
	Y += SY(26);
	SetRect(&Detail->Path, Left, Y, Right, Y + SY(16));
	Y += SY(26);

	SetRect(&Detail->RowEnabled, Left, Y, Right - SX(60), Y + SY(28));
	SetRect(&Detail->SwEnabled,
		Right - SX(46), Y + SY(2), Right, Y + SY(26));
	Y += SY(40);

	SetRect(&Detail->BtnWinVer, Left, Y, Right, Y + SY(34));
	Y += SY(44);

	SetRect(&Detail->ChkStrong, Left, Y, Right, Y + SY(26));
	Y += SY(32);
	SetRect(&Detail->ChkNoChild, Left, Y, Right, Y + SY(26));
	Y += SY(32);
	SetRect(&Detail->ChkNoAsh, Left, Y, Right, Y + SY(26));
	Y += SY(44);

	SetRect(&Detail->Preset[0], Left, Y, Right, Y + SY(32));
	Y += SY(38);
	SetRect(&Detail->Preset[1], Left, Y, Right, Y + SY(32));
	Y += SY(38);
	SetRect(&Detail->Preset[2], Left, Y, Right, Y + SY(32));

	SetRect(&Detail->BtnProps,
		Left, Card->bottom - SY(18) - SY(36),
		Left + SX(140), Card->bottom - SY(18));
	SetRect(&Detail->BtnRun,
		Right - SX(140), Card->bottom - SY(18) - SY(36),
		Right, Card->bottom - SY(18));
}

//
// Row rectangle inside a scrolling card.
//

STATIC BOOLEAN KtRowRect(
	IN	CONST RECT	*Card,
	IN	INT			Scroll,
	IN	INT			RowHeight,
	IN	ULONG		Index,
	OUT	PRECT		Row)
{
	INT InnerTop;
	INT InnerBottom;
	INT Top;

	InnerTop = Card->top + SY(CARD_PAD);
	InnerBottom = Card->bottom - SY(CARD_PAD);

	Top = InnerTop + (INT)Index * RowHeight - Scroll;

	SetRect(Row,
		Card->left + SY(CARD_PAD),
		Top,
		Card->right - SY(CARD_PAD),
		Top + RowHeight);

	return (Row->bottom > InnerTop && Row->top < InnerBottom);
}

//
// Scrollbar rectangle for a card, or an empty rect when not needed.
//

STATIC BOOLEAN KtScrollbarRect(
	IN	CONST RECT	*Card,
	IN	INT			ContentHeight,
	IN	INT			Scroll,
	OUT	PRECT		Bar)
{
	INT InnerTop;
	INT InnerBottom;
	INT InnerHeight;
	INT MaxScroll;
	INT ThumbHeight;
	INT ThumbTop;

	SetRect(Bar, 0, 0, 0, 0);

	InnerTop = Card->top + SY(CARD_PAD);
	InnerBottom = Card->bottom - SY(CARD_PAD);
	InnerHeight = InnerBottom - InnerTop;

	if (ContentHeight <= InnerHeight) {
		return FALSE;
	}

	MaxScroll = ContentHeight - InnerHeight;

	ThumbHeight = (InnerHeight * InnerHeight) / ContentHeight;

	if (ThumbHeight < SY(40)) {
		ThumbHeight = SY(40);
	}

	ThumbTop = InnerTop;

	if (MaxScroll > 0) {
		ThumbTop = InnerTop +
			((Scroll * (InnerHeight - ThumbHeight)) + (MaxScroll / 2)) /
			MaxScroll;
	}

	SetRect(Bar,
		Card->right - SY(12),
		ThumbTop,
		Card->right - SY(4),
		ThumbTop + ThumbHeight);

	return TRUE;
}

STATIC INT KtClampScroll(
	IN	INT	Scroll,
	IN	INT	ContentHeight,
	IN	INT	InnerHeight)
{
	INT MaxScroll;

	MaxScroll = ContentHeight - InnerHeight;

	if (MaxScroll < 0) {
		MaxScroll = 0;
	}

	if (Scroll < 0) {
		return 0;
	}

	if (Scroll > MaxScroll) {
		return MaxScroll;
	}

	return Scroll;
}

STATIC INT KtCardInnerHeight(
	IN	CONST RECT	*Card)
{
	return (Card->bottom - SY(CARD_PAD)) - (Card->top + SY(CARD_PAD));
}

//
// Win version labels for the cycle button.
//

STATIC PCWSTR KtWinVerLabel(
	IN	ULONG	WinVerSpoof)
{
	static CONST WCHAR *Labels[] = {
		L"\u0412\u044b\u043a\u043b",
		L"Windows 7",
		L"Windows 8",
		L"Windows 8.1",
		L"Windows 10",
		L"Windows 11"
	};

	if (WinVerSpoof >= ARRAYSIZE(Labels)) {
		return Labels[0];
	}

	return Labels[WinVerSpoof];
}

//
// Navigation labels.
//

STATIC CONST WCHAR *KtNavLabels[4] = {
	L"\u041f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u044b",
	L"\u0414\u0438\u0430\u0433\u043d\u043e\u0441\u0442\u0438\u043a\u0430",
	L"\u0416\u0443\u0440\u043d\u0430\u043b\u044b",
	L"\u041d\u0430\u0441\u0442\u0440\u043e\u0439\u043a\u0438"
};

STATIC CONST WCHAR *KtPageTitles[4] = {
	L"\u041f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u044b",
	L"\u0414\u0438\u0430\u0433\u043d\u043e\u0441\u0442\u0438\u043a\u0430",
	L"\u0416\u0443\u0440\u043d\u0430\u043b\u044b",
	L"\u041d\u0430\u0441\u0442\u0440\u043e\u0439\u043a\u0438"
};

//
// Painting.
//

STATIC VOID KtPaintSidebar(
	IN	HDC				DeviceContext,
	IN	CONST KT_LAYOUT	*Layout)
{
	INT Index;
	INT Y;
	RECT TextRect;
	PCWSTR StatusText;
	COLORREF StatusColor;

	KtFill(DeviceContext, &Layout->Sidebar, CLR_SIDEBAR);

	//
	// Logo.
	//

	SetRect(&TextRect, SX(24), SY(24 + CAPTION_H), SX(SIDEBAR_W - 24), SY(50 + CAPTION_H));
	KtText(
		DeviceContext,
		&TextRect,
		L"VXKEX",
		FontLogo,
		CLR_TEXT,
		DT_LEFT | DT_SINGLELINE);

	SetRect(&TextRect, SX(24), SY(52 + CAPTION_H), SX(SIDEBAR_W - 24), SY(70 + CAPTION_H));
	KtText(
		DeviceContext,
		&TextRect,
		L"\u0426\u0435\u043d\u0442\u0440 \u0443\u043f\u0440\u0430\u0432\u043b\u0435\u043d\u0438\u044f",
		FontSmall,
		CLR_TEXT3,
		DT_LEFT | DT_SINGLELINE);

	//
	// Divider.
	//

	KtLine(
		DeviceContext,
		SX(24),
		SY(86 + CAPTION_H),
		SX(SIDEBAR_W - 24),
		SY(86 + CAPTION_H),
		CLR_BORDER,
		1);

	//
	// Navigation items.
	//

	for (Index = 0; Index < 4; Index = Index + 1) {
		RECT Item;
		BOOLEAN Active;
		BOOLEAN Hot;

		Y = SY(NAV_TOP + CAPTION_H) + Index * (SY(NAV_H) + SY(4));
		SetRect(&Item, SX(NAV_X), Y, SX(NAV_X + NAV_W), Y + SY(NAV_H));

		Active = ((ULONG)KexTrayCurrentPage == (ULONG)Index);
		Hot = (HotRegion == (KEXTRAY_REGION)(RegionNavPrograms + Index) &&
			!Active);

		if (Active) {
			RECT ActiveRect;

			ActiveRect = Item;
			KtRoundRect(DeviceContext, &ActiveRect, 6,
				RGB(28, 38, 42), RGB(28, 38, 42));

			{
				RECT Bar;

				KtFill(DeviceContext, &Item, RGB(28, 38, 42));
				SetRect(&Bar,
					Item.left,
					Item.top + SY(6),
					Item.left + SX(3),
					Item.bottom - SY(6));
				KtFill(DeviceContext, &Bar, CLR_ACCENT);
			}
		} else if (Hot) {
			KtRoundRect(DeviceContext, &Item, 6,
				CLR_CARD_HOVER, CLR_CARD_HOVER);
		}

		TextRect = Item;
		TextRect.left += SX(16);

		KtText(
			DeviceContext,
			&TextRect,
			KtNavLabels[Index],
			Active ? FontNavActive : FontNav,
			Active ? CLR_ACCENT : (Hot ? CLR_TEXT : CLR_TEXT2),
			DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	}

	//
	// Footer: installation status and version.
	//

	if (KexTrayVxKexInstalled) {
		StatusColor = CLR_OK;
		StatusText = L"VxKex ";
	} else {
		StatusColor = CLR_ERR;
		StatusText = L"VxKex \u043d\u0435 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d";
	}

	{
		RECT Footer;

		SetRect(&Footer,
			0,
			KtClientRect.bottom - SY(76),
			SX(SIDEBAR_W),
			KtClientRect.bottom - SY(16));

		KtEllipse(
			DeviceContext,
			SX(24),
			Footer.top + SY(4),
			SX(24) + SX(10),
			Footer.top + SY(14),
			StatusColor,
			StatusColor);

		SetRect(&TextRect,
			SX(44),
			Footer.top,
			SX(SIDEBAR_W - 16),
			Footer.top + SY(20));
		KtText(
			DeviceContext,
			&TextRect,
			StatusText,
			FontSmall,
			CLR_TEXT2,
			DT_LEFT | DT_SINGLELINE);

		SetRect(&TextRect,
			SX(44),
			Footer.top + SY(22),
			SX(SIDEBAR_W - 16),
			Footer.top + SY(40));
		{
			WCHAR VersionLine[64];

			StringCchPrintf(
				VersionLine,
				ARRAYSIZE(VersionLine),
				L"VxKex \u0426\u0435\u043d\u0442\u0440 %S",
				KEX_VERSION_STR);

			KtText(
				DeviceContext,
				&TextRect,
				VersionLine,
				FontSmall,
				CLR_TEXT3,
				DT_LEFT | DT_SINGLELINE);
		}
	}
}

STATIC VOID KtPaintPrograms(
	IN	HDC				DeviceContext,
	IN	CONST KT_LAYOUT	*Layout)
{
	RECT Clip;
	INT SaveState;
	ULONG Index;
	INT InnerHeight;
	INT ContentHeight;
	RECT ScrollBar;
	BOOLEAN HasScroll;
	WCHAR Buffer[320];

	//
	// Top bar.
	//

	KtText(
		DeviceContext,
		&Layout->Title,
		KtPageTitles[0],
		FontTitle,
		CLR_TEXT,
		DT_LEFT | DT_SINGLELINE);

	StringCchPrintf(
		Buffer,
		ARRAYSIZE(Buffer),
		L"%lu \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c(\u044b) \u0441 \u0432\u043a\u043b\u044e\u0447\u0451\u043d\u043d\u044b\u043c VxKex",
		KexTrayNumberOfPrograms);

	KtText(
		DeviceContext,
		&Layout->Subtitle,
		Buffer,
		FontSmall,
		CLR_TEXT2,
		DT_LEFT | DT_SINGLELINE);

	KtButton(
		DeviceContext,
		&Layout->BtnAdd,
		L"+ \u0414\u043e\u0431\u0430\u0432\u0438\u0442\u044c",
		ButtonPrimary,
		HotRegion == RegionBtnAdd,
		DownRegion == RegionBtnAdd);

	KtButton(
		DeviceContext,
		&Layout->BtnRemove,
		L"\u0423\u0431\u0440\u0430\u0442\u044c",
		ButtonSecondary,
		HotRegion == RegionBtnRemove,
		DownRegion == RegionBtnRemove);

	//
	// List card.
	//

	KtRoundRect(DeviceContext, &Layout->ListCard, 8, CLR_CARD, CLR_BORDER);

	InnerHeight = KtCardInnerHeight(&Layout->ListCard);
	ContentHeight = KexTrayNumberOfPrograms * ROW_H;
	HasScroll = KtScrollbarRect(
		&Layout->ListCard,
		ContentHeight,
		ProgramsScroll,
		&ScrollBar);

	if (HasScroll) {
		ProgramsScroll = KtClampScroll(
			ProgramsScroll,
			ContentHeight,
			InnerHeight);
	}

	SaveState = SaveDC(DeviceContext);
	Clip = Layout->ListCard;
	Clip.left += SY(CARD_PAD);
	Clip.right -= SY(CARD_PAD);
	Clip.top += SY(CARD_PAD);
	Clip.bottom -= SY(CARD_PAD);
	IntersectClipRect(DeviceContext,
		Clip.left, Clip.top, Clip.right, Clip.bottom);

	if (KexTrayNumberOfPrograms == 0) {
		RECT Hint;

		SetRect(&Hint,
			Layout->ListCard.left + SX(24),
			Layout->ListCard.top + SY(70),
			Layout->ListCard.right - SX(24),
			Layout->ListCard.top + SY(140));

		KtText(
			DeviceContext,
			&Hint,
			L"\u0421\u043f\u0438\u0441\u043e\u043a \u043f\u0443\u0441\u0442",
			FontBodyBold,
			CLR_TEXT,
			DT_CENTER | DT_SINGLELINE);

		Hint.top += SY(30);
		Hint.bottom += SY(30);

		KtText(
			DeviceContext,
			&Hint,
			L"\u041d\u0430\u0436\u043c\u0438\u0442\u0435 \u00ab\u0414\u043e\u0431\u0430\u0432\u0438\u0442\u044c\u00bb, \u0447\u0442\u043e\u0431\u044b \u0432\u043a\u043b\u044e\u0447\u0438\u0442\u044c "
			L"VxKex \u0434\u043b\u044f \u0438\u0433\u0440\u044b \u0438\u043b\u0438 \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u044b.",
			FontSmall,
			CLR_TEXT2,
			DT_CENTER | DT_WORD_ELLIPSIS);
	}

	for (Index = 0; Index < KexTrayNumberOfPrograms; Index = Index + 1) {
		RECT Row;
		RECT TextRect;
		BOOLEAN Selected;
		BOOLEAN Hot;
		PCWSTR BaseName;
		PKEXTRAY_PROGRAM Program;

		if (!KtRowRect(
				&Layout->ListCard,
				ProgramsScroll,
				ROW_H,
				Index,
				&Row)) {
			continue;
		}

		Program = &KexTrayPrograms[Index];
		Selected = (KexTraySelectedProgram == (LONG)Index);
		Hot = (HotRegion == RegionListRow && HotIndex == (LONG)Index);

		if (Selected) {
			RECT Bar;

			KtFill(DeviceContext, &Row, CLR_CARD_SEL);
			SetRect(&Bar,
				Row.left,
				Row.top + SY(6),
				Row.left + SX(3),
				Row.bottom - SY(6));
			KtFill(DeviceContext, &Bar, CLR_ACCENT);
		} else if (Hot) {
			KtFill(DeviceContext, &Row, CLR_CARD_HOVER);
		}

		//
		// Icon.
		//

		if (Program->Icon != NULL) {
			DrawIconEx(
				DeviceContext,
				Row.left + SX(14),
				Row.top + (ROW_H - SY(32)) / 2,
				Program->Icon,
				SY(32),
				SY(32),
				0,
				NULL,
				DI_NORMAL);
		}

		BaseName = PathFindFileNameW(Program->Path);

		SetRect(&TextRect,
			Row.left + SX(58),
			Row.top + SY(7),
			Row.right - SX(70),
			Row.top + SY(30));
		KtText(
			DeviceContext,
			&TextRect,
			BaseName,
			FontBodyBold,
			CLR_TEXT,
			DT_LEFT | DT_SINGLELINE);

		SetRect(&TextRect,
			Row.left + SX(58),
			Row.top + SY(31),
			Row.right - SX(70),
			Row.bottom - SY(5));
		KtText(
			DeviceContext,
			&TextRect,
			Program->Path,
			FontSmall,
			CLR_TEXT2,
			DT_LEFT | DT_SINGLELINE);

		//
		// Enabled switch.
		//

		{
			RECT SwitchRect;

			SetRect(&SwitchRect,
				Row.right - SX(58),
				Row.top + (ROW_H - SY(24)) / 2,
				Row.right - SX(14),
				Row.top + (ROW_H - SY(24)) / 2 + SY(24));

			KtToggle(
				DeviceContext,
				&SwitchRect,
				!!Program->Configuration.Enabled,
				Hot);
		}
	}

	RestoreDC(DeviceContext, SaveState);

	if (HasScroll) {
		RECT Track;

		Track = ScrollBar;
		Track.top = Layout->ListCard.top + SY(CARD_PAD);
		Track.bottom = Layout->ListCard.bottom - SY(CARD_PAD);

		KtRoundRect(DeviceContext, &Track, 4, CLR_BORDER, CLR_BORDER);
		KtRoundRect(DeviceContext, &ScrollBar, 4,
			HotRegion == RegionScrollbar ? CLR_TEXT3 : CLR_TEXT2,
			HotRegion == RegionScrollbar ? CLR_TEXT3 : CLR_TEXT2);
	}

	//
	// Detail panel.
	//

	KtRoundRect(DeviceContext, &Layout->DetailCard, 8, CLR_CARD, CLR_BORDER);

	if (KexTraySelectedProgram < 0 ||
		(ULONG)KexTraySelectedProgram >= KexTrayNumberOfPrograms) {
		RECT Hint;

		SetRect(&Hint,
			Layout->DetailCard.left + SX(20),
			Layout->DetailCard.top + SY(80),
			Layout->DetailCard.right - SX(20),
			Layout->DetailCard.top + SY(160));

		KtText(
			DeviceContext,
			&Hint,
			L"\u0412\u044b\u0431\u0435\u0440\u0438\u0442\u0435 \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u0443 \u0441\u043b\u0435\u0432\u0430",
			FontBodyBold,
			CLR_TEXT,
			DT_CENTER | DT_SINGLELINE);

		Hint.top += SY(28);
		Hint.bottom += SY(28);

		KtText(
			DeviceContext,
			&Hint,
			L"\u0417\u0434\u0435\u0441\u044c \u0431\u0443\u0434\u0443\u0442 \u043d\u0430\u0441\u0442\u0440\u043e\u0439\u043a\u0438 \u0438 \u043f\u0440\u0435\u0441\u0435\u0442\u044b "
			L"\u0430\u043d\u0442\u0438\u0447\u0438\u0442\u043e\u0432.",
			FontSmall,
			CLR_TEXT2,
			DT_CENTER | DT_WORD_ELLIPSIS);
	} else {
		PKEXTRAY_PROGRAM Program;
		KT_DETAIL Detail;
		RECT TextRect;
		PCWSTR BaseName;

		Program = &KexTrayPrograms[KexTraySelectedProgram];
		KtBuildDetail(&Layout->DetailCard, &Detail);
		BaseName = PathFindFileNameW(Program->Path);

		//
		// Program name and path.
		//

		KtText(
			DeviceContext,
			&Detail.Name,
			BaseName,
			FontBodyBold,
			CLR_TEXT,
			DT_LEFT | DT_SINGLELINE);

		KtText(
			DeviceContext,
			&Detail.Path,
			Program->Path,
			FontSmall,
			CLR_TEXT3,
			DT_LEFT | DT_SINGLELINE);

		//
		// Enabled row.
		//

		KtText(
			DeviceContext,
			&Detail.RowEnabled,
			L"VxKex \u0432\u043a\u043b\u044e\u0447\u0451\u043d",
			FontBody,
			CLR_TEXT,
			DT_LEFT | DT_VCENTER | DT_SINGLELINE);

		KtToggle(
			DeviceContext,
			&Detail.SwEnabled,
			!!Program->Configuration.Enabled,
			HotRegion == RegionToggleEnabled);

		//
		// Version spoof cycle button.
		//

		{
			RECT ButtonRect;
			WCHAR Label[64];

			StringCchPrintf(
				Label,
				ARRAYSIZE(Label),
				L"%s   \u25be",
				KtWinVerLabel(Program->Configuration.IfeoParameters.WinVerSpoof));

			ButtonRect = Detail.BtnWinVer;
			KtRoundRect(
				DeviceContext,
				&ButtonRect,
				6,
				HotRegion == RegionCycleWinVer ? CLR_BTN_HOVER : CLR_BTN,
				CLR_BORDER);

			TextRect = ButtonRect;
			TextRect.left += SX(12);
			KtText(
				DeviceContext,
				&TextRect,
				Label,
				FontButton,
				CLR_TEXT,
				DT_LEFT | DT_VCENTER | DT_SINGLELINE);
		}

		//
		// Checkboxes.
		//

		KtCheckRow(
			DeviceContext,
			&Detail.ChkStrong,
			L"\u0421\u0438\u043b\u044c\u043d\u0430\u044f \u043f\u043e\u0434\u043c\u0435\u043d\u0430 \u0432\u0435\u0440\u0441\u0438\u0438 (\u0434\u043b\u044f \u0430\u043d\u0442\u0438\u0447\u0438\u0442\u043e\u0432)",
			Program->Configuration.IfeoParameters.StrongVersionSpoof != 0,
			HotRegion == RegionChkStrongSpoof);

		KtCheckRow(
			DeviceContext,
			&Detail.ChkNoChild,
			L"\u041d\u0435 \u0440\u0430\u0441\u043f\u0440\u043e\u0441\u0442\u0440\u0430\u043d\u044f\u0442\u044c \u043d\u0430 \u0434\u043e\u0447\u0435\u0440\u043d\u0438\u0435 \u043f\u0440\u043e\u0446\u0435\u0441\u0441\u044b",
			!!Program->Configuration.IfeoParameters.DisableForChild,
			HotRegion == RegionChkNoChild);

		KtCheckRow(
			DeviceContext,
			&Detail.ChkNoAsh,
			L"\u041e\u0442\u043a\u043b\u044e\u0447\u0438\u0442\u044c \u043e\u0441\u043e\u0431\u044b\u0435 \u0445\u0430\u043a\u0438 (AppSpecific)",
			!!Program->Configuration.IfeoParameters.DisableAppSpecific,
			HotRegion == RegionChkNoAsh);

		//
		// Presets.
		//

		SetRect(&TextRect,
			Detail.Preset[0].left,
			Detail.Preset[0].top - SY(24),
			Detail.Preset[0].right,
			Detail.Preset[0].top - SY(6));
		KtText(
			DeviceContext,
			&TextRect,
			L"\u041f\u0440\u0435\u0441\u0435\u0442\u044b \u0430\u043d\u0442\u0438\u0447\u0438\u0442\u043e\u0432",
			FontSmall,
			CLR_TEXT3,
			DT_LEFT | DT_SINGLELINE);

		KtButton(
			DeviceContext,
			&Detail.Preset[0],
			L"BattlEye",
			ButtonSecondary,
			HotRegion == RegionBtnPresetBE,
			DownRegion == RegionBtnPresetBE);

		KtButton(
			DeviceContext,
			&Detail.Preset[1],
			L"Easy Anti-Cheat / Steam (ROB RUN)",
			ButtonSecondary,
			HotRegion == RegionBtnPresetEAC,
			DownRegion == RegionBtnPresetEAC);

		KtButton(
			DeviceContext,
			&Detail.Preset[2],
			L"Roblox",
			ButtonSecondary,
			HotRegion == RegionBtnPresetRoblox,
			DownRegion == RegionBtnPresetRoblox);

		//
		// Bottom actions.
		//

		KtButton(
			DeviceContext,
			&Detail.BtnProps,
			L"\u0421\u0432\u043e\u0439\u0441\u0442\u0432\u0430",
			ButtonSecondary,
			HotRegion == RegionBtnProperties,
			DownRegion == RegionBtnProperties);

		KtButton(
			DeviceContext,
			&Detail.BtnRun,
			L"\u0417\u0430\u043f\u0443\u0441\u0442\u0438\u0442\u044c",
			ButtonPrimary,
			HotRegion == RegionBtnRun,
			DownRegion == RegionBtnRun);
	}
}

STATIC VOID KtPaintDiagnostics(
	IN	HDC				DeviceContext,
	IN	CONST KT_LAYOUT	*Layout)
{
	ULONG Index;
	INT SaveState;
	RECT Clip;
	INT InnerHeight;
	INT ContentHeight;
	RECT ScrollBar;
	BOOLEAN HasScroll;

	KtText(
		DeviceContext,
		&Layout->Title,
		KtPageTitles[1],
		FontTitle,
		CLR_TEXT,
		DT_LEFT | DT_SINGLELINE);

	KtText(
		DeviceContext,
		&Layout->Subtitle,
		L"\u041e\u0431\u043d\u043e\u0432\u043b\u0435\u043d\u0438\u044f, \u0441\u043b\u0443\u0436\u0431\u044b \u0438 \u0430\u043d\u0442\u0438\u0447\u0438\u0442\u044b",
		FontSmall,
		CLR_TEXT2,
		DT_LEFT | DT_SINGLELINE);

	KtButton(
		DeviceContext,
		&Layout->BtnCheck,
		L"\u041f\u0440\u043e\u0432\u0435\u0440\u0438\u0442\u044c",
		ButtonPrimary,
		HotRegion == RegionBtnCheck,
		DownRegion == RegionBtnCheck);

	KtButton(
		DeviceContext,
		&Layout->BtnCopy,
		L"\u041a\u043e\u043f\u0438\u0440\u043e\u0432\u0430\u0442\u044c \u043e\u0442\u0447\u0451\u0442",
		ButtonSecondary,
		HotRegion == RegionBtnCopy,
		DownRegion == RegionBtnCopy);

	KtRoundRect(DeviceContext, &Layout->DiagCard, 8, CLR_CARD, CLR_BORDER);

	InnerHeight = KtCardInnerHeight(&Layout->DiagCard);
	ContentHeight = KexTrayNumberOfDiagResults * DIAG_ROW_H;
	HasScroll = KtScrollbarRect(
		&Layout->DiagCard,
		ContentHeight,
		DiagScroll,
		&ScrollBar);

	if (HasScroll) {
		DiagScroll = KtClampScroll(DiagScroll, ContentHeight, InnerHeight);
	}

	SaveState = SaveDC(DeviceContext);
	Clip = Layout->DiagCard;
	Clip.left += SY(CARD_PAD);
	Clip.right -= SY(CARD_PAD);
	Clip.top += SY(CARD_PAD);
	Clip.bottom -= SY(CARD_PAD);
	IntersectClipRect(DeviceContext,
		Clip.left, Clip.top, Clip.right, Clip.bottom);

	if (!KexTrayDiagRan) {
		RECT Hint;

		SetRect(&Hint,
			Layout->DiagCard.left + SX(24),
			Layout->DiagCard.top + SY(90),
			Layout->DiagCard.right - SX(24),
			Layout->DiagCard.top + SY(170));

		KtText(
			DeviceContext,
			&Hint,
			L"\u041f\u0440\u043e\u0432\u0435\u0440\u043a\u0430 \u043d\u0435 \u0437\u0430\u043f\u0443\u0449\u0435\u043d\u0430",
			FontBodyBold,
			CLR_TEXT,
			DT_CENTER | DT_SINGLELINE);

		Hint.top += SY(30);
		Hint.bottom += SY(30);

		KtText(
			DeviceContext,
			&Hint,
			L"\u041d\u0430\u0436\u043c\u0438\u0442\u0435 \u00ab\u041f\u0440\u043e\u0432\u0435\u0440\u0438\u0442\u044c\u00bb \u2014 \u043f\u0430\u043d\u0435\u043b\u044c \u043f\u0440\u043e\u0432\u0435\u0440\u0438\u0442, "
			L"\u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d\u044b \u043b\u0438 \u043e\u0431\u043d\u043e\u0432\u043b\u0435\u043d\u0438\u044f \u0438 \u0441\u043b\u0443\u0436\u0431\u044b \u0430\u043d\u0442\u0438\u0447\u0438\u0442\u043e\u0432.",
			FontSmall,
			CLR_TEXT2,
			DT_CENTER | DT_WORD_ELLIPSIS);
	}

	for (Index = 0; Index < KexTrayNumberOfDiagResults; Index = Index + 1) {
		RECT Row;
		RECT GlyphRect;
		RECT TextRect;
		PKEXTRAY_DIAG_RESULT Result;

		if (!KtRowRect(
				&Layout->DiagCard,
				DiagScroll,
				DIAG_ROW_H,
				Index,
				&Row)) {
			continue;
		}

		Result = &KexTrayDiagResults[Index];

		if (Index != 0) {
			KtLine(
				DeviceContext,
				Row.left + SX(16),
				Row.top,
				Row.right - SX(16),
				Row.top,
				CLR_BORDER,
				1);
		}

		SetRect(&GlyphRect,
			Row.left + SX(18),
			Row.top + (DIAG_ROW_H - SY(18)) / 2,
			Row.left + SX(40),
			Row.top + (DIAG_ROW_H - SY(18)) / 2 + SY(18));

		KtStatusGlyph(DeviceContext, &GlyphRect, Result->Status);

		SetRect(&TextRect,
			Row.left + SX(52),
			Row.top + SY(9),
			Row.right - SX(20),
			Row.top + SY(32));
		KtText(
			DeviceContext,
			&TextRect,
			Result->Title,
			FontBodyBold,
			CLR_TEXT,
			DT_LEFT | DT_SINGLELINE);

		SetRect(&TextRect,
			Row.left + SX(52),
			Row.top + SY(33),
			Row.right - SX(20),
			Row.bottom - SY(6));
		KtText(
			DeviceContext,
			&TextRect,
			Result->Detail,
			FontSmall,
			CLR_TEXT2,
			DT_LEFT | DT_WORD_ELLIPSIS);
	}

	RestoreDC(DeviceContext, SaveState);

	if (HasScroll) {
		RECT Track;

		Track = ScrollBar;
		Track.top = Layout->DiagCard.top + SY(CARD_PAD);
		Track.bottom = Layout->DiagCard.bottom - SY(CARD_PAD);

		KtRoundRect(DeviceContext, &Track, 4, CLR_BORDER, CLR_BORDER);
		KtRoundRect(DeviceContext, &ScrollBar, 4, CLR_TEXT2, CLR_TEXT2);
	}
}

STATIC VOID KtPaintLogs(
	IN	HDC				DeviceContext,
	IN	CONST KT_LAYOUT	*Layout)
{
	ULONG Index;
	INT SaveState;
	RECT Clip;
	INT InnerHeight;
	INT ContentHeight;
	RECT ScrollBar;
	BOOLEAN HasScroll;

	KtText(
		DeviceContext,
		&Layout->Title,
		KtPageTitles[2],
		FontTitle,
		CLR_TEXT,
		DT_LEFT | DT_SINGLELINE);

	KtText(
		DeviceContext,
		&Layout->Subtitle,
		KexTrayLogDir,
		FontSmall,
		CLR_TEXT2,
		DT_LEFT | DT_SINGLELINE);

	KtButton(
		DeviceContext,
		&Layout->BtnCopyLogs,
		L"\u041a\u043e\u043f\u0438\u0440\u043e\u0432\u0430\u0442\u044c \u0432\u0441\u0435",
		ButtonSecondary,
		HotRegion == RegionBtnCopyLogs,
		DownRegion == RegionBtnCopyLogs);

	KtButton(
		DeviceContext,
		&Layout->BtnOpenLogDir,
		L"\u041e\u0442\u043a\u0440\u044b\u0442\u044c \u043f\u0430\u043f\u043a\u0443",
		ButtonSecondary,
		HotRegion == RegionBtnOpenLogDir,
		DownRegion == RegionBtnOpenLogDir);

	KtButton(
		DeviceContext,
		&Layout->BtnToggleLogging,
		KexTrayLoggingEnabled ?
			L"\u0412\u044b\u043a\u043b\u044e\u0447\u0438\u0442\u044c \u043b\u043e\u0433\u0438" :
			L"\u0412\u043a\u043b\u044e\u0447\u0438\u0442\u044c \u043b\u043e\u0433\u0438",
		KexTrayLoggingEnabled ? ButtonSecondary : ButtonPrimary,
		HotRegion == RegionBtnToggleLogging,
		DownRegion == RegionBtnToggleLogging);

	KtRoundRect(DeviceContext, &Layout->LogCard, 8, CLR_CARD, CLR_BORDER);

	InnerHeight = KtCardInnerHeight(&Layout->LogCard);
	ContentHeight = KexTrayNumberOfLogFiles * LOG_ROW_H;
	HasScroll = KtScrollbarRect(
		&Layout->LogCard,
		ContentHeight,
		LogsScroll,
		&ScrollBar);

	if (HasScroll) {
		LogsScroll = KtClampScroll(LogsScroll, ContentHeight, InnerHeight);
	}

	SaveState = SaveDC(DeviceContext);
	Clip = Layout->LogCard;
	Clip.left += SY(CARD_PAD);
	Clip.right -= SY(CARD_PAD);
	Clip.top += SY(CARD_PAD);
	Clip.bottom -= SY(CARD_PAD);
	IntersectClipRect(DeviceContext,
		Clip.left, Clip.top, Clip.right, Clip.bottom);

	if (KexTrayNumberOfLogFiles == 0) {
		RECT Hint;

		SetRect(&Hint,
			Layout->LogCard.left + SX(24),
			Layout->LogCard.top + SY(90),
			Layout->LogCard.right - SX(24),
			Layout->LogCard.top + SY(170));

		if (KexTrayLoggingEnabled) {
			KtText(
				DeviceContext,
				&Hint,
				L"\u0416\u0443\u0440\u043d\u0430\u043b\u043e\u0432 \u043f\u043e\u043a\u0430 \u043d\u0435\u0442",
				FontBodyBold,
				CLR_TEXT,
				DT_CENTER | DT_SINGLELINE);

			Hint.top += SY(30);
			Hint.bottom += SY(30);

			KtText(
				DeviceContext,
				&Hint,
				L"\u0417\u0430\u043f\u0443\u0441\u0442\u0438\u0442\u0435 \u0438\u0433\u0440\u0443 \u0441 \u0432\u043a\u043b\u044e\u0447\u0451\u043d\u043d\u044b\u043c VxKex \u2014 "
				L"\u043e\u0448\u0438\u0431\u043a\u0438 \u0431\u0443\u0434\u0443\u0442 \u0437\u0430\u043f\u0438\u0441\u0430\u043d\u044b \u0441\u044e\u0434\u0430.",
				FontSmall,
				CLR_TEXT2,
				DT_CENTER | DT_WORD_ELLIPSIS);
		} else {
			KtText(
				DeviceContext,
				&Hint,
				L"\u041b\u043e\u0433\u0438\u0440\u043e\u0432\u0430\u043d\u0438\u0435 \u0432\u044b\u043a\u043b\u044e\u0447\u0435\u043d\u043e",
				FontBodyBold,
				CLR_TEXT,
				DT_CENTER | DT_SINGLELINE);

			Hint.top += SY(30);
			Hint.bottom += SY(30);

			KtText(
				DeviceContext,
				&Hint,
				L"\u0412\u043a\u043b\u044e\u0447\u0438\u0442\u0435 \u043b\u043e\u0433\u0438, \u0447\u0442\u043e\u0431\u044b \u0432\u0438\u0434\u0435\u0442\u044c \u043e\u0448\u0438\u0431\u043a\u0438 "
				L"VxKex \u0432 \u0438\u0433\u0440\u0430\u0445.",
				FontSmall,
				CLR_TEXT2,
				DT_CENTER | DT_WORD_ELLIPSIS);
		}
	}

	for (Index = 0; Index < KexTrayNumberOfLogFiles; Index = Index + 1) {
		RECT Row;
		RECT TextRect;
		BOOLEAN Selected;
		BOOLEAN Hot;
		SYSTEMTIME Time;
		FILETIME LocalTime;
		WCHAR Name[MAX_PATH];
		WCHAR Buffer[128];
		PCWSTR BaseName;
		ULONGLONG KiloBytes;

		if (!KtRowRect(
				&Layout->LogCard,
				LogsScroll,
				LOG_ROW_H,
				Index,
				&Row)) {
			continue;
		}

		Selected = (KexTraySelectedLog == (LONG)Index);
		Hot = (HotRegion == RegionLogRow && HotIndex == (LONG)Index);

		if (Selected) {
			RECT Bar;

			KtFill(DeviceContext, &Row, CLR_CARD_SEL);
			SetRect(&Bar,
				Row.left,
				Row.top + SY(6),
				Row.left + SX(3),
				Row.bottom - SY(6));
			KtFill(DeviceContext, &Bar, CLR_ACCENT);
		} else if (Hot) {
			KtFill(DeviceContext, &Row, CLR_CARD_HOVER);
		}

		BaseName = PathFindFileNameW(KexTrayLogFiles[Index].Path);
		StringCchCopy(Name, ARRAYSIZE(Name), BaseName);

		SetRect(&TextRect,
			Row.left + SX(16),
			Row.top + SY(7),
			Row.right - SX(20),
			Row.top + SY(30));
		KtText(
			DeviceContext,
			&TextRect,
			Name,
			FontBodyBold,
			CLR_TEXT,
			DT_LEFT | DT_SINGLELINE);

		FileTimeToLocalFileTime(
			&KexTrayLogFiles[Index].Time,
			&LocalTime);
		FileTimeToSystemTime(&LocalTime, &Time);

		KiloBytes = (KexTrayLogFiles[Index].Size + 512) / 1024;

		if (KiloBytes >= 1024) {
			StringCchPrintf(
				Buffer,
				ARRAYSIZE(Buffer),
				L"%02u.%02u.%04u %02u:%02u   %u.%u \u041c\u0411",
				Time.wDay,
				Time.wMonth,
				Time.wYear,
				Time.wHour,
				Time.wMinute,
				(unsigned)(KiloBytes / 1024),
				(unsigned)(((KiloBytes % 1024) * 10) / 1024));
		} else {
			StringCchPrintf(
				Buffer,
				ARRAYSIZE(Buffer),
				L"%02u.%02u.%04u %02u:%02u   %u \u041a\u0411",
				Time.wDay,
				Time.wMonth,
				Time.wYear,
				Time.wHour,
				Time.wMinute,
				(unsigned)KiloBytes);
		}

		SetRect(&TextRect,
			Row.left + SX(16),
			Row.top + SY(31),
			Row.right - SX(20),
			Row.bottom - SY(5));
		KtText(
			DeviceContext,
			&TextRect,
			Buffer,
			FontSmall,
			CLR_TEXT2,
			DT_LEFT | DT_SINGLELINE);
	}

	RestoreDC(DeviceContext, SaveState);

	if (HasScroll) {
		RECT Track;

		Track = ScrollBar;
		Track.top = Layout->LogCard.top + SY(CARD_PAD);
		Track.bottom = Layout->LogCard.bottom - SY(CARD_PAD);

		KtRoundRect(DeviceContext, &Track, 4, CLR_BORDER, CLR_BORDER);
		KtRoundRect(DeviceContext, &ScrollBar, 4, CLR_TEXT2, CLR_TEXT2);
	}
}

STATIC VOID KtPaintSettings(
	IN	HDC				DeviceContext,
	IN	CONST KT_LAYOUT	*Layout)
{
	RECT TextRect;
	BOOLEAN Autostart;
	WCHAR Buffer[256];

	KtText(
		DeviceContext,
		&Layout->Title,
		KtPageTitles[3],
		FontTitle,
		CLR_TEXT,
		DT_LEFT | DT_SINGLELINE);

	KtText(
		DeviceContext,
		&Layout->Subtitle,
		L"\u041f\u043e\u0432\u0435\u0434\u0435\u043d\u0438\u0435 \u043f\u0430\u043d\u0435\u043b\u044c\u044e \u0438 \u0441\u0438\u0441\u0442\u0435\u043c\u0430",
		FontSmall,
		CLR_TEXT2,
		DT_LEFT | DT_SINGLELINE);

	Autostart = KexTrayQueryAutostart();

	//
	// Card 1: startup behaviour.
	//

	KtRoundRect(DeviceContext, &Layout->CardAutostart, 8, CLR_CARD, CLR_BORDER);

	SetRect(&TextRect,
		Layout->CardAutostart.left + SX(20),
		Layout->CardAutostart.top + SY(16),
		Layout->CardAutostart.right - SX(20),
		Layout->CardAutostart.top + SY(42));
	KtText(
		DeviceContext,
		&TextRect,
		L"\u0410\u0432\u0442\u043e\u0437\u0430\u043f\u0443\u0441\u043a",
		FontBodyBold,
		CLR_TEXT,
		DT_LEFT | DT_SINGLELINE);

	KtCheckRow(
		DeviceContext,
		&Layout->ChkAutostart,
		L"\u0417\u0430\u043f\u0443\u0441\u043a\u0430\u0442\u044c \u0432\u043c\u0435\u0441\u0442\u0435 \u0441 Windows",
		Autostart,
		HotRegion == RegionChkAutostart);

	KtCheckRow(
		DeviceContext,
		&Layout->ChkStartMin,
		L"\u0421\u0432\u043e\u0440\u0430\u0447\u0438\u0432\u0430\u0442\u044c \u0432 \u0442\u0440\u0435\u0439 \u043f\u0440\u0438 \u0437\u0430\u043f\u0443\u0441\u043a\u0435",
		!!KexTraySettings.StartMinimized,
		HotRegion == RegionChkStartMinimized);

	KtCheckRow(
		DeviceContext,
		&Layout->ChkCloseTray,
		L"\u041a\u043d\u043e\u043f\u043a\u0430 \u00ab\u00d7\u00bb \u0441\u0432\u043e\u0440\u0430\u0447\u0438\u0432\u0430\u0435\u0442 \u0432 \u0442\u0440\u0435\u0439",
		!!KexTraySettings.CloseToTray,
		HotRegion == RegionChkCloseToTray);

	//
	// Card 2: system.
	//

	KtRoundRect(DeviceContext, &Layout->CardSystem, 8, CLR_CARD, CLR_BORDER);

	SetRect(&TextRect,
		Layout->CardSystem.left + SX(20),
		Layout->CardSystem.top + SY(16),
		Layout->CardSystem.right - SX(20),
		Layout->CardSystem.top + SY(42));
	KtText(
		DeviceContext,
		&TextRect,
		L"\u0421\u0438\u0441\u0442\u0435\u043c\u0430",
		FontBodyBold,
		CLR_TEXT,
		DT_LEFT | DT_SINGLELINE);

	SetRect(&TextRect,
		Layout->CardSystem.left + SX(20),
		Layout->CardSystem.top + SY(50),
		Layout->CardSystem.right - SX(220),
		Layout->CardSystem.top + SY(74));

	if (KexTrayVxKexInstalled) {
		StringCchPrintf(
			Buffer,
			ARRAYSIZE(Buffer),
			L"VxKex: \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d (\u0441\u0431\u043e\u0440\u043a\u0430 %lu)",
			KexTrayVxKexBuild);
	} else {
		StringCchCopy(
			Buffer,
			ARRAYSIZE(Buffer),
			L"VxKex: \u043d\u0435 \u0443\u0441\u0442\u0430\u043d\u043e\u0432\u043b\u0435\u043d");
	}

	KtText(
		DeviceContext,
		&TextRect,
		Buffer,
		FontBody,
		CLR_TEXT,
		DT_LEFT | DT_SINGLELINE);

	SetRect(&TextRect,
		Layout->CardSystem.left + SX(20),
		Layout->CardSystem.top + SY(78),
		Layout->CardSystem.right - SX(220),
		Layout->CardSystem.top + SY(102));
	KtText(
		DeviceContext,
		&TextRect,
		L"\u0416\u0443\u0440\u043d\u0430\u043b\u044b: "
		L"%LOCALAPPDATA%\\VxKex\\Logs",
		FontSmall,
		CLR_TEXT2,
		DT_LEFT | DT_SINGLELINE);

	KtButton(
		DeviceContext,
		&Layout->BtnOpenKexDir,
		L"\u041e\u0442\u043a\u0440\u044b\u0442\u044c \u043f\u0430\u043f\u043a\u0443 VxKex",
		ButtonSecondary,
		HotRegion == RegionBtnOpenKexDir,
		DownRegion == RegionBtnOpenKexDir);

	//
	// Card 3: about.
	//

	KtRoundRect(DeviceContext, &Layout->CardAbout, 8, CLR_CARD, CLR_BORDER);

	SetRect(&TextRect,
		Layout->CardAbout.left + SX(20),
		Layout->CardAbout.top + SY(16),
		Layout->CardAbout.right - SX(20),
		Layout->CardAbout.top + SY(42));
	KtText(
		DeviceContext,
		&TextRect,
		L"\u041e \u043f\u0440\u043e\u0433\u0440\u0430\u043c\u043c\u0435",
		FontBodyBold,
		CLR_TEXT,
		DT_LEFT | DT_SINGLELINE);

	SetRect(&TextRect,
		Layout->CardAbout.left + SX(20),
		Layout->CardAbout.top + SY(52),
		Layout->CardAbout.right - SX(20),
		Layout->CardAbout.top + SY(120));

	KtText(
		DeviceContext,
		&TextRect,
		L"VxKex \u0426\u0435\u043d\u0442\u0440 \u2014 \u0444\u043e\u043d\u043e\u0432\u0430\u044f \u043f\u0430\u043d\u0435\u043b\u044c \u0443\u043f\u0440\u0430\u0432\u043b\u0435\u043d\u0438\u044f VxKex.\n"
		L"\u0418\u043d\u0442\u0435\u0440\u0444\u0435\u0439\u0441 \u0430\u043d\u0442\u0438\u0447\u0438\u0442\u043e\u0432: BattlEye, Easy Anti-Cheat, Roblox.\n"
		L"\u0418\u0441\u0445\u043e\u0434\u043d\u044b\u0439 \u043a\u043e\u0434: KOFA14888/Vxkex (VxKex \u2014 vxiiduu).",
		FontSmall,
		CLR_TEXT2,
		DT_LEFT | DT_WORD_ELLIPSIS);
}

STATIC VOID KtPaint(
	VOID)
{
	PAINTSTRUCT Paint;
	HDC DeviceContext;
	HDC MemoryDevice;
	HBITMAP MemoryBitmap;
	HBITMAP OldBitmap;
	INT Width;
	INT Height;
	KT_LAYOUT Layout;
	RECT Client;
	UINT Page;

	DeviceContext = BeginPaint(KexTrayMainWindow, &Paint);

	GetClientRect(KexTrayMainWindow, &Client);
	Width = Client.right;
	Height = Client.bottom;
	KtClientRect = Client;

	if (Width <= 0 || Height <= 0) {
		EndPaint(KexTrayMainWindow, &Paint);
		return;
	}

	MemoryDevice = CreateCompatibleDC(DeviceContext);
	MemoryBitmap = CreateCompatibleBitmap(DeviceContext, Width, Height);
	OldBitmap = (HBITMAP)SelectObject(MemoryDevice, MemoryBitmap);

	KtBuildLayout(Width, Height, &Layout);

	//
	// Background and sidebar.
	//

	KtFill(MemoryDevice, &Client, CLR_BG);
	KtPaintSidebar(MemoryDevice, &Layout);

	//
	// Page content.
	//

	Page = (UINT)KexTrayCurrentPage;

	switch (Page) {
	case PagePrograms:
		KtPaintPrograms(MemoryDevice, &Layout);
		break;
	case PageDiagnostics:
		KtPaintDiagnostics(MemoryDevice, &Layout);
		break;
	case PageLogs:
		KtPaintLogs(MemoryDevice, &Layout);
		break;
	default:
		KtPaintSettings(MemoryDevice, &Layout);
		break;
	}

	//
	// Custom title bar. Drawn last so it overlaps nothing else; the window
	// has no standard non-client area (WM_NCCALCSIZE).
	//

	{
		RECT CaptionRect;
		RECT TextRect;
		RECT ButtonRect;

		SetRect(&CaptionRect, 0, 0, Width, SY(CAPTION_H));
		KtFill(MemoryDevice, &CaptionRect, CLR_SIDEBAR);
		KtLine(MemoryDevice,
			0, SY(CAPTION_H) - 1, Width, SY(CAPTION_H) - 1, CLR_BORDER, 1);

		SetRect(&TextRect, SX(14), 0, Width - SX(110), SY(CAPTION_H));
		KtText(
			MemoryDevice,
			&TextRect,
			L"VxKex \u0426\u0435\u043d\u0442\u0440",
			FontBodyBold,
			CLR_TEXT,
			DT_LEFT | DT_VCENTER | DT_SINGLELINE);

		SetRect(&ButtonRect,
			Width - SX(92), 0, Width - SX(46), SY(CAPTION_H));

		if (HotRegion == RegionBtnMin || DownRegion == RegionBtnMin) {
			KtFill(MemoryDevice, &ButtonRect,
				DownRegion == RegionBtnMin ? CLR_BTN_PRESS : CLR_BTN_HOVER);
		}

		KtText(
			MemoryDevice,
			&ButtonRect,
			L"\u2013",
			FontBodyBold,
			CLR_TEXT,
			DT_CENTER | DT_VCENTER | DT_SINGLELINE);

		SetRect(&ButtonRect, Width - SX(46), 0, Width, SY(CAPTION_H));

		if (HotRegion == RegionBtnClose || DownRegion == RegionBtnClose) {
			KtFill(MemoryDevice, &ButtonRect,
				DownRegion == RegionBtnClose ? RGB(198, 57, 55) : CLR_ERR);
		}

		KtText(
			MemoryDevice,
			&ButtonRect,
			L"\u2715",
			FontBodyBold,
			CLR_TEXT,
			DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	}

	KtBorder(MemoryDevice, &Client, CLR_BORDER);

	BitBlt(
		DeviceContext,
		0,
		0,
		Width,
		Height,
		MemoryDevice,
		0,
		0,
		SRCCOPY);

	SelectObject(MemoryDevice, OldBitmap);
	DeleteObject(MemoryBitmap);
	DeleteDC(MemoryDevice);

	EndPaint(KexTrayMainWindow, &Paint);
}

//
// Hit-testing. Returns the region under the cursor and, for row regions,
// the row index.
//

STATIC KEXTRAY_REGION KtHitTest(
	IN	INT		X,
	IN	INT		Y,
	OUT	PLONG	Index)
{
	KT_LAYOUT Layout;
	INT Width;
	INT Height;
	ULONG Row;
	POINT HitPoint;
	RECT Client;

	*Index = -1;

	GetClientRect(KexTrayMainWindow, &Client);
	Width = Client.right;
	Height = Client.bottom;
	KtBuildLayout(Width, Height, &Layout);

	HitPoint.x = X;
	HitPoint.y = Y;

	//
	// Custom title bar buttons.
	//

	if (PtInRect(&Layout.BtnClose, HitPoint)) {
		return RegionBtnClose;
	}

	if (PtInRect(&Layout.BtnMin, HitPoint)) {
		return RegionBtnMin;
	}

	//
	// Sidebar navigation.
	//

	if (X < Layout.Sidebar.right) {
		INT NavIndex;

		for (NavIndex = 0; NavIndex < 4; NavIndex = NavIndex + 1) {
			RECT Item;

			SetRect(&Item,
				SX(NAV_X),
				SY(NAV_TOP + CAPTION_H) + NavIndex * (SY(NAV_H) + SY(4)),
				SX(NAV_X + NAV_W),
				SY(NAV_TOP + CAPTION_H) + NavIndex * (SY(NAV_H) + SY(4)) + SY(NAV_H));

			if (PtInRect(&Item, HitPoint)) {
				return (KEXTRAY_REGION)(RegionNavPrograms + NavIndex);
			}
		}

		return RegionNone;
	}

	switch (KexTrayCurrentPage) {
	case PagePrograms:
		if (PtInRect(&Layout.BtnAdd, HitPoint)) {
			return RegionBtnAdd;
		}

		if (PtInRect(&Layout.BtnRemove, HitPoint)) {
			return RegionBtnRemove;
		}

		//
		// Detail panel controls.
		//

		if (KexTraySelectedProgram >= 0 &&
			(ULONG)KexTraySelectedProgram < KexTrayNumberOfPrograms) {
			KT_DETAIL Detail;

			KtBuildDetail(&Layout.DetailCard, &Detail);

			if (PtInRect(&Detail.SwEnabled, HitPoint) ||
				PtInRect(&Detail.RowEnabled, HitPoint)) {
				return RegionToggleEnabled;
			}

			if (PtInRect(&Detail.BtnWinVer, HitPoint)) {
				return RegionCycleWinVer;
			}

			if (PtInRect(&Detail.ChkStrong, HitPoint)) {
				return RegionChkStrongSpoof;
			}

			if (PtInRect(&Detail.ChkNoChild, HitPoint)) {
				return RegionChkNoChild;
			}

			if (PtInRect(&Detail.ChkNoAsh, HitPoint)) {
				return RegionChkNoAsh;
			}

			if (PtInRect(&Detail.Preset[0], HitPoint)) {
				return RegionBtnPresetBE;
			}

			if (PtInRect(&Detail.Preset[1], HitPoint)) {
				return RegionBtnPresetEAC;
			}

			if (PtInRect(&Detail.Preset[2], HitPoint)) {
				return RegionBtnPresetRoblox;
			}

			if (PtInRect(&Detail.BtnProps, HitPoint)) {
				return RegionBtnProperties;
			}

			if (PtInRect(&Detail.BtnRun, HitPoint)) {
				return RegionBtnRun;
			}
		}

		//
		// Program list rows and scrollbar.
		//

		if (PtInRect(&Layout.ListCard, HitPoint)) {
			INT InnerTop;
			INT RelativeY;
			INT ContentHeight;

			InnerTop = Layout.ListCard.top + SY(CARD_PAD);
			RelativeY = Y - InnerTop + ProgramsScroll;

			if (RelativeY >= 0) {
				Row = (ULONG)(RelativeY / ROW_H);

				if (Row < KexTrayNumberOfPrograms &&
					Y < Layout.ListCard.bottom - SY(CARD_PAD)) {
					RECT RowRect;

					if (KtRowRect(
							&Layout.ListCard,
							ProgramsScroll,
							ROW_H,
							Row,
							&RowRect) &&
						Y >= RowRect.top &&
						Y < RowRect.bottom) {
						*Index = (LONG)Row;
						return RegionListRow;
					}
				}
			}

			ContentHeight = KexTrayNumberOfPrograms * ROW_H;

			{
				RECT Bar;

				if (KtScrollbarRect(
						&Layout.ListCard,
						ContentHeight,
						ProgramsScroll,
						&Bar)) {
					RECT Track;

					Track = Bar;
					Track.top = Layout.ListCard.top + SY(CARD_PAD);
					Track.bottom = Layout.ListCard.bottom - SY(CARD_PAD);

					if (PtInRect(&Track, HitPoint)) {
						return RegionScrollbar;
					}
				}
			}
		}

		return RegionNone;

	case PageDiagnostics:
		if (PtInRect(&Layout.BtnCheck, HitPoint)) {
			return RegionBtnCheck;
		}

		if (PtInRect(&Layout.BtnCopy, HitPoint)) {
			return RegionBtnCopy;
		}

		if (PtInRect(&Layout.DiagCard, HitPoint) &&
			KexTrayDiagRan &&
			KexTrayNumberOfDiagResults != 0) {
			INT InnerTop;
			INT RelativeY;
			INT ContentHeight;

			InnerTop = Layout.DiagCard.top + SY(CARD_PAD);
			RelativeY = Y - InnerTop + DiagScroll;

			if (RelativeY >= 0) {
				Row = (ULONG)(RelativeY / DIAG_ROW_H);

				if (Row < KexTrayNumberOfDiagResults) {
					return RegionNone;
				}
			}

			ContentHeight = KexTrayNumberOfDiagResults * DIAG_ROW_H;

			{
				RECT Bar;

				if (KtScrollbarRect(
						&Layout.DiagCard,
						ContentHeight,
						DiagScroll,
						&Bar)) {
					RECT Track;

					Track = Bar;
					Track.top = Layout.DiagCard.top + SY(CARD_PAD);
					Track.bottom = Layout.DiagCard.bottom - SY(CARD_PAD);

					if (PtInRect(&Track, HitPoint)) {
						return RegionScrollbar;
					}
				}
			}
		}

		return RegionNone;

	case PageLogs:
		if (PtInRect(&Layout.BtnCopyLogs, HitPoint)) {
			return RegionBtnCopyLogs;
		}

		if (PtInRect(&Layout.BtnOpenLogDir, HitPoint)) {
			return RegionBtnOpenLogDir;
		}

		if (PtInRect(&Layout.BtnToggleLogging, HitPoint)) {
			return RegionBtnToggleLogging;
		}

		if (PtInRect(&Layout.LogCard, HitPoint) &&
			KexTrayNumberOfLogFiles != 0) {
			INT InnerTop;
			INT RelativeY;
			INT ContentHeight;

			InnerTop = Layout.LogCard.top + SY(CARD_PAD);
			RelativeY = Y - InnerTop + LogsScroll;

			if (RelativeY >= 0) {
				Row = (ULONG)(RelativeY / LOG_ROW_H);

				if (Row < KexTrayNumberOfLogFiles &&
					Y < Layout.LogCard.bottom - SY(CARD_PAD)) {
					RECT RowRect;

					if (KtRowRect(
							&Layout.LogCard,
							LogsScroll,
							LOG_ROW_H,
							Row,
							&RowRect) &&
						Y >= RowRect.top &&
						Y < RowRect.bottom) {
						*Index = (LONG)Row;
						return RegionLogRow;
					}
				}
			}

			ContentHeight = KexTrayNumberOfLogFiles * LOG_ROW_H;

			{
				RECT Bar;

				if (KtScrollbarRect(
						&Layout.LogCard,
						ContentHeight,
						LogsScroll,
						&Bar)) {
					RECT Track;

					Track = Bar;
					Track.top = Layout.LogCard.top + SY(CARD_PAD);
					Track.bottom = Layout.LogCard.bottom - SY(CARD_PAD);

					if (PtInRect(&Track, HitPoint)) {
						return RegionScrollbar;
					}
				}
			}
		}

		return RegionNone;

	default:
		if (PtInRect(&Layout.ChkAutostart, HitPoint)) {
			return RegionChkAutostart;
		}

		if (PtInRect(&Layout.ChkStartMin, HitPoint)) {
			return RegionChkStartMinimized;
		}

		if (PtInRect(&Layout.ChkCloseTray, HitPoint)) {
			return RegionChkCloseToTray;
		}

		if (PtInRect(&Layout.BtnOpenKexDir, HitPoint)) {
			return RegionBtnOpenKexDir;
		}

		return RegionNone;
	}
}

//
// Activation of a region on mouse button release.
//

STATIC VOID KtActivate(
	IN	KEXTRAY_REGION	Region,
	IN	LONG			Index)
{
	PKEXTRAY_PROGRAM Program;

	switch (Region) {
	case RegionNavPrograms:
	case RegionNavDiagnostics:
	case RegionNavLogs:
	case RegionNavSettings:
		KexTrayCurrentPage =
			(KEXTRAY_PAGE)(Region - RegionNavPrograms);
		break;

	case RegionBtnAdd:
		KexTrayAddPrograms();
		break;

	case RegionBtnRemove:
		KexTrayRemoveSelectedProgram();
		break;

	case RegionBtnPresetBE:
		KexTrayApplyPreset(0);
		break;

	case RegionBtnPresetEAC:
		KexTrayApplyPreset(1);
		break;

	case RegionBtnPresetRoblox:
		KexTrayApplyPreset(2);
		break;

	case RegionBtnProperties:
		if (KexTraySelectedProgram >= 0 &&
			(ULONG)KexTraySelectedProgram < KexTrayNumberOfPrograms) {
			ShowPropertiesDialog(
				KexTrayPrograms[KexTraySelectedProgram].Path,
				SW_SHOWDEFAULT);
		}
		break;

	case RegionBtnRun:
		KexTrayRunSelectedProgram();
		break;

	case RegionToggleEnabled:
		if (KexTraySelectedProgram >= 0 &&
			(ULONG)KexTraySelectedProgram < KexTrayNumberOfPrograms) {
			Program = &KexTrayPrograms[KexTraySelectedProgram];
			Program->Configuration.Enabled =
				!Program->Configuration.Enabled;

			if (!KexTraySaveSelectedConfiguration()) {
				KxCfgGetConfiguration(
					Program->Path,
					&Program->Configuration);
			}
		}
		break;

	case RegionCycleWinVer:
		if (KexTraySelectedProgram >= 0 &&
			(ULONG)KexTraySelectedProgram < KexTrayNumberOfPrograms) {
			ULONG Next;

			Program = &KexTrayPrograms[KexTraySelectedProgram];
			Next = Program->Configuration.IfeoParameters.WinVerSpoof + 1;

			if (Next > WinVerSpoofWin11) {
				Next = WinVerSpoofNone;
			}

			Program->Configuration.IfeoParameters.WinVerSpoof = Next;

			if (!KexTraySaveSelectedConfiguration()) {
				KxCfgGetConfiguration(
					Program->Path,
					&Program->Configuration);
			}
		}
		break;

	case RegionChkStrongSpoof:
		if (KexTraySelectedProgram >= 0 &&
			(ULONG)KexTraySelectedProgram < KexTrayNumberOfPrograms) {
			Program = &KexTrayPrograms[KexTraySelectedProgram];

			Program->Configuration.IfeoParameters.StrongVersionSpoof =
				(Program->Configuration.IfeoParameters.StrongVersionSpoof != 0) ?
				0 : KEX_STRONGSPOOF_SHAREDUSERDATA |
					KEX_STRONGSPOOF_REGISTRY;

			if (!KexTraySaveSelectedConfiguration()) {
				KxCfgGetConfiguration(
					Program->Path,
					&Program->Configuration);
			}
		}
		break;

	case RegionChkNoChild:
		if (KexTraySelectedProgram >= 0 &&
			(ULONG)KexTraySelectedProgram < KexTrayNumberOfPrograms) {
			Program = &KexTrayPrograms[KexTraySelectedProgram];
			Program->Configuration.IfeoParameters.DisableForChild =
				!Program->Configuration.IfeoParameters.DisableForChild;

			if (!KexTraySaveSelectedConfiguration()) {
				KxCfgGetConfiguration(
					Program->Path,
					&Program->Configuration);
			}
		}
		break;

	case RegionChkNoAsh:
		if (KexTraySelectedProgram >= 0 &&
			(ULONG)KexTraySelectedProgram < KexTrayNumberOfPrograms) {
			Program = &KexTrayPrograms[KexTraySelectedProgram];
			Program->Configuration.IfeoParameters.DisableAppSpecific =
				!Program->Configuration.IfeoParameters.DisableAppSpecific;

			if (!KexTraySaveSelectedConfiguration()) {
				KxCfgGetConfiguration(
					Program->Path,
					&Program->Configuration);
			}
		}
		break;

	case RegionBtnCheck:
		KexTrayRunDiagnostics();
		break;

	case RegionBtnCopy:
		KexTrayCopyDiagReport();
		break;

	case RegionBtnOpenLogDir:
		KexTrayOpenLogDir();
		break;

	case RegionBtnCopyLogs:
		KexTrayCopyAllLogs();
		break;

	case RegionBtnMin:
		SendMessage(KexTrayMainWindow, WM_SYSCOMMAND, SC_MINIMIZE, 0);
		break;

	case RegionBtnClose:
		SendMessage(KexTrayMainWindow, WM_CLOSE, 0, 0);
		break;

	case RegionBtnToggleLogging:
		KexTrayToggleLogging();
		break;

	case RegionChkAutostart:
		KexTraySetAutostart(!KexTrayQueryAutostart());
		break;

	case RegionChkStartMinimized:
		KexTraySettings.StartMinimized =
			!KexTraySettings.StartMinimized;
		KexTraySaveSettings();
		break;

	case RegionChkCloseToTray:
		KexTraySettings.CloseToTray =
			!KexTraySettings.CloseToTray;
		KexTraySaveSettings();
		break;

	case RegionBtnOpenKexDir:
		KexTrayOpenKexDir();
		break;

	case RegionLogRow:
		KexTraySelectedLog = Index;
		break;

	case RegionListRow:
		KexTraySelectedProgram = Index;
		break;

	default:
		break;
	}
}

//
// Scrollbar dragging support.
//

STATIC INT *KtCurrentScrollOffset(
	VOID)
{
	switch (KexTrayCurrentPage) {
	case PagePrograms:
		return &ProgramsScroll;
	case PageDiagnostics:
		return &DiagScroll;
	case PageLogs:
		return &LogsScroll;
	default:
		return NULL;
	}
}

STATIC INT KtCurrentContentHeight(
	VOID)
{
	switch (KexTrayCurrentPage) {
	case PagePrograms:
		return (INT)KexTrayNumberOfPrograms * ROW_H;
	case PageDiagnostics:
		return (INT)KexTrayNumberOfDiagResults * DIAG_ROW_H;
	case PageLogs:
		return (INT)KexTrayNumberOfLogFiles * LOG_ROW_H;
	default:
		return 0;
	}
}

STATIC RECT KtCurrentCard(
	VOID)
{
	KT_LAYOUT Layout;
	RECT Client;
	RECT Card;

	GetClientRect(KexTrayMainWindow, &Client);
	KtBuildLayout(Client.right, Client.bottom, &Layout);

	switch (KexTrayCurrentPage) {
	case PagePrograms:
		Card = Layout.ListCard;
		break;
	case PageDiagnostics:
		Card = Layout.DiagCard;
		break;
	case PageLogs:
		Card = Layout.LogCard;
		break;
	default:
		SetRect(&Card, 0, 0, 0, 0);
		break;
	}

	return Card;
}

VOID KexTrayInvalidate(
	VOID)
{
	if (KexTrayMainWindow != NULL) {
		InvalidateRect(KexTrayMainWindow, NULL, FALSE);
	}
}

//
// Window procedure.
//

LRESULT CALLBACK KexTrayWindowProc(
	IN	HWND	Window,
	IN	UINT	Message,
	IN	WPARAM	WParam,
	IN	LPARAM	LParam)
{
	switch (Message) {
	case WM_CREATE:
	{
		FontLogo = CreateFontW(
			-SY(24), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		FontTitle = CreateFontW(
			-SY(24), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		FontNav = CreateFontW(
			-SY(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		FontNavActive = CreateFontW(
			-SY(15), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		FontBody = CreateFontW(
			-SY(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		FontBodyBold = CreateFontW(
			-SY(15), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		FontSmall = CreateFontW(
			-SY(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		FontButton = CreateFontW(
			-SY(14), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

		KexTrayQueryVxKexInstall();
		KexTrayRefreshPrograms();
		KexTrayRefreshLogs();
		return 0;
	}

	case WM_ACTIVATE:
		if (LOWORD(WParam) != WA_INACTIVE) {
			WCHAR SelectedPath[MAX_PATH];
			ULONG Index;

			SelectedPath[0] = L'\0';

			if (KexTraySelectedProgram >= 0 &&
				(ULONG)KexTraySelectedProgram < KexTrayNumberOfPrograms) {
				StringCchCopy(
					SelectedPath,
					ARRAYSIZE(SelectedPath),
					KexTrayPrograms[KexTraySelectedProgram].Path);
			}

			KexTrayQueryVxKexInstall();
			KexTrayRefreshPrograms();
			KexTrayRefreshLogs();

			KexTraySelectedProgram = -1;

			if (SelectedPath[0] != L'\0') {
				for (Index = 0; Index < KexTrayNumberOfPrograms; Index = Index + 1) {
					if (StringEqual(KexTrayPrograms[Index].Path, SelectedPath)) {
						KexTraySelectedProgram = (LONG)Index;
						break;
					}
				}
			}

			KexTrayInvalidate();
		}
		return 0;

	case WM_ERASEBKGND:
		return 1;

	case WM_PAINT:
		KtPaint();
		return 0;

	case WM_SIZE:
		KexTrayInvalidate();
		return 0;

	case WM_MOUSEMOVE:
	{
		INT X;
		INT Y;
		KEXTRAY_REGION Region;
		LONG Index;

		X = (SHORT)LOWORD(LParam);
		Y = (SHORT)HIWORD(LParam);

		if (!MouseTracked) {
			TRACKMOUSEEVENT TrackEvent;

			TrackEvent.cbSize = sizeof(TrackEvent);
			TrackEvent.dwFlags = TME_LEAVE;
			TrackEvent.hwndTrack = Window;
			TrackEvent.dwHoverTime = 0;

			TrackMouseEvent(&TrackEvent);
			MouseTracked = TRUE;
		}

		//
		// Scrollbar dragging.
		//

		if (DownRegion == RegionScrollbar && ScrollDragging) {
			INT *Offset;
			INT ContentHeight;
			INT InnerHeight;
			INT Delta;
			RECT Card;

			Offset = KtCurrentScrollOffset();
			ContentHeight = KtCurrentContentHeight();
			Card = KtCurrentCard();
			InnerHeight = KtCardInnerHeight(&Card);

			if (Offset != NULL && ContentHeight > InnerHeight) {
				Delta = ((Y - ScrollDragY) *
					(ContentHeight - InnerHeight)) /
					(InnerHeight - SY(CARD_PAD) * 2);

				*Offset = KtClampScroll(
					ScrollDragStart + Delta,
					ContentHeight,
					InnerHeight);

				KexTrayInvalidate();
			}

			return 0;
		}

		Region = KtHitTest(X, Y, &Index);

		if (Region != HotRegion || Index != HotIndex) {
			HotRegion = Region;
			HotIndex = Index;
			KexTrayInvalidate();
		}

		return 0;
	}

	case WM_MOUSELEAVE:
		MouseTracked = FALSE;

		if (HotRegion != RegionNone) {
			HotRegion = RegionNone;
			HotIndex = -1;
			KexTrayInvalidate();
		}

		return 0;

	case WM_LBUTTONDOWN:
	{
		INT X;
		INT Y;

		X = (SHORT)LOWORD(LParam);
		Y = (SHORT)HIWORD(LParam);

		SetCapture(Window);
		DownRegion = KtHitTest(X, Y, &DownIndex);

		if (DownRegion == RegionScrollbar) {
			INT *Offset;
			INT ContentHeight;
			INT InnerHeight;
			RECT Card;
			RECT Bar;
			KT_LAYOUT Layout;
			RECT Client;

			Offset = KtCurrentScrollOffset();
			ContentHeight = KtCurrentContentHeight();
			Card = KtCurrentCard();
			InnerHeight = KtCardInnerHeight(&Card);
			GetClientRect(Window, &Client);
			KtBuildLayout(Client.right, Client.bottom, &Layout);

			if (Offset != NULL &&
				KtScrollbarRect(&Card, ContentHeight, *Offset, &Bar)) {
				RECT Track;

				Track = Bar;
				Track.top = Card.top + SY(CARD_PAD);
				Track.bottom = Card.bottom - SY(CARD_PAD);

				{
					POINT Point;

					Point.x = X;
					Point.y = Y;

					if (PtInRect(&Bar, Point)) {
						ScrollDragging = TRUE;
						ScrollDragY = Y;
						ScrollDragStart = *Offset;
					} else if (Y < Bar.top) {
						*Offset = KtClampScroll(
							*Offset - InnerHeight,
							ContentHeight,
							InnerHeight);
						KexTrayInvalidate();
					} else {
						*Offset = KtClampScroll(
							*Offset + InnerHeight,
							ContentHeight,
							InnerHeight);
						KexTrayInvalidate();
					}
				}
			}
		} else if (DownRegion == RegionListRow) {
			//
			// Immediate selection so that the detail panel follows the
			// mouse click.
			//

			KexTraySelectedProgram = DownIndex;
			KexTrayInvalidate();
		} else if (DownRegion == RegionLogRow) {
			KexTraySelectedLog = DownIndex;
			KexTrayInvalidate();
		} else {
			KexTrayInvalidate();
		}

		return 0;
	}

	case WM_LBUTTONUP:
	{
		INT X;
		INT Y;
		KEXTRAY_REGION Region;
		LONG Index;

		X = (SHORT)LOWORD(LParam);
		Y = (SHORT)HIWORD(LParam);

		if (GetCapture() == Window) {
			ReleaseCapture();
		}

		ScrollDragging = FALSE;
		Region = KtHitTest(X, Y, &Index);

		if (Region == DownRegion && Index == DownIndex) {
			KtActivate(Region, Index);
		}

		DownRegion = RegionNone;
		DownIndex = -1;
		KexTrayInvalidate();
		return 0;
	}

	case WM_LBUTTONDBLCLK:
	{
		INT X;
		INT Y;
		KEXTRAY_REGION Region;
		LONG Index;

		X = (SHORT)LOWORD(LParam);
		Y = (SHORT)HIWORD(LParam);
		Region = KtHitTest(X, Y, &Index);

		if (Region == RegionListRow && Index >= 0) {
			KexTraySelectedProgram = Index;
			KexTrayRunSelectedProgram();
		} else if (Region == RegionLogRow && Index >= 0) {
			KexTraySelectedLog = Index;
			KexTrayOpenLogFile((ULONG)Index);
		}

		return 0;
	}

	case WM_MOUSEWHEEL:
	{
		POINT Point;
		INT *Offset;
		INT ContentHeight;
		INT InnerHeight;
		RECT Card;
		INT Lines;

		Point.x = (SHORT)LOWORD(LParam);
		Point.y = (SHORT)HIWORD(LParam);
		ScreenToClient(Window, &Point);

		Offset = KtCurrentScrollOffset();
		ContentHeight = KtCurrentContentHeight();
		Card = KtCurrentCard();
		InnerHeight = KtCardInnerHeight(&Card);

		if (Offset == NULL || !PtInRect(&Card, Point)) {
			return 0;
		}

		Lines = -(GET_WHEEL_DELTA_WPARAM(WParam) / WHEEL_DELTA) * (ROW_H * 2);

		*Offset = KtClampScroll(
			*Offset + Lines,
			ContentHeight,
			InnerHeight);

		KexTrayInvalidate();
		return 0;
	}

	case WM_TRAYICON:
		KexTrayHandleTrayMessage(WParam, LParam);
		return 0;

	case WM_KEYDOWN:
		if (WParam == VK_ESCAPE) {
			KexTrayHideToTray();
		}

		return 0;

	case WM_NCCALCSIZE:
		//
		// Custom frame: the client area covers the entire window. Borders,
		// caption and buttons are drawn by KtPaint.
		//
		return 0;

	case WM_NCHITTEST:
	{
		POINT Point;
		POINT ClientPoint;
		RECT WindowRect;
		RECT ButtonRect;
		INT WindowWidth;
		INT Edge;

		Point.x = (SHORT)LOWORD(LParam);
		Point.y = (SHORT)HIWORD(LParam);

		GetWindowRect(Window, &WindowRect);
		Edge = SX(6);

		if (!IsZoomed(Window)) {
			BOOLEAN LeftEdge;
			BOOLEAN RightEdge;
			BOOLEAN TopEdge;
			BOOLEAN BottomEdge;

			LeftEdge = Point.x < WindowRect.left + Edge;
			RightEdge = Point.x >= WindowRect.right - Edge;
			TopEdge = Point.y < WindowRect.top + Edge;
			BottomEdge = Point.y >= WindowRect.bottom - Edge;

			if (TopEdge && LeftEdge) {
				return HTTOPLEFT;
			}

			if (TopEdge && RightEdge) {
				return HTTOPRIGHT;
			}

			if (BottomEdge && LeftEdge) {
				return HTBOTTOMLEFT;
			}

			if (BottomEdge && RightEdge) {
				return HTBOTTOMRIGHT;
			}

			if (LeftEdge) {
				return HTLEFT;
			}

			if (RightEdge) {
				return HTRIGHT;
			}

			if (TopEdge) {
				return HTTOP;
			}

			if (BottomEdge) {
				return HTBOTTOM;
			}
		}

		if (Point.y < WindowRect.top + SY(CAPTION_H)) {
			ClientPoint = Point;
			ScreenToClient(Window, &ClientPoint);
			WindowWidth = WindowRect.right - WindowRect.left;

			SetRect(&ButtonRect,
				WindowWidth - SX(92), 0,
				WindowWidth - SX(46), SY(CAPTION_H));

			if (PtInRect(&ButtonRect, ClientPoint)) {
				return HTCLIENT;
			}

			SetRect(&ButtonRect,
				WindowWidth - SX(46), 0,
				WindowWidth, SY(CAPTION_H));

			if (PtInRect(&ButtonRect, ClientPoint)) {
				return HTCLIENT;
			}

			//
			// Everything else in the strip is the caption: the system
			// handles dragging, double-click maximize and the menu.
			//

			return HTCAPTION;
		}

		return HTCLIENT;
	}

	case WM_GETMINMAXINFO:
	{
		PMINMAXINFO MinMaxInfo;
		MONITORINFO MonitorInfo;
		HMONITOR Monitor;

		MinMaxInfo = (PMINMAXINFO)LParam;
		MinMaxInfo->ptMinTrackSize.x = SX(920);
		MinMaxInfo->ptMinTrackSize.y = SY(700);

		//
		// The custom frame reserves no non-client area, so keep a maximized
		// window inside the monitor work area (off the taskbar).
		//

		Monitor = MonitorFromWindow(Window, MONITOR_DEFAULTTONEAREST);
		MonitorInfo.cbSize = sizeof(MonitorInfo);

		if (GetMonitorInfo(Monitor, &MonitorInfo)) {
			MinMaxInfo->ptMaxPosition.x =
				MonitorInfo.rcWork.left - MonitorInfo.rcMonitor.left;
			MinMaxInfo->ptMaxPosition.y =
				MonitorInfo.rcWork.top - MonitorInfo.rcMonitor.top;
			MinMaxInfo->ptMaxSize.x =
				MonitorInfo.rcWork.right - MonitorInfo.rcWork.left;
			MinMaxInfo->ptMaxSize.y =
				MonitorInfo.rcWork.bottom - MonitorInfo.rcWork.top;
		}

		return 0;
	}

	case WM_CLOSE:
		if (KexTraySettings.CloseToTray) {
			KexTrayHideToTray();
			return 0;
		}

		DestroyWindow(Window);
		return 0;

	case WM_DESTROY:
		if (FontLogo != NULL) {
			DeleteObject(FontLogo);
			FontLogo = NULL;
		}

		if (FontTitle != NULL) {
			DeleteObject(FontTitle);
			FontTitle = NULL;
		}

		if (FontNav != NULL) {
			DeleteObject(FontNav);
			FontNav = NULL;
		}

		if (FontNavActive != NULL) {
			DeleteObject(FontNavActive);
			FontNavActive = NULL;
		}

		if (FontBody != NULL) {
			DeleteObject(FontBody);
			FontBody = NULL;
		}

		if (FontBodyBold != NULL) {
			DeleteObject(FontBodyBold);
			FontBodyBold = NULL;
		}

		if (FontSmall != NULL) {
			DeleteObject(FontSmall);
			FontSmall = NULL;
		}

		if (FontButton != NULL) {
			DeleteObject(FontButton);
			FontButton = NULL;
		}

		PostQuitMessage(0);
		return 0;

	default:
		return DefWindowProcW(Window, Message, WParam, LParam);
	}
}
