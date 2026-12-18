/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "TerminalCtrl.h"
#include "AppSettings.h"
#include "AppTheme.h"
#include "Messages.h"
#include "Log.h"

#include <imm.h>
#include <algorithm>
#include <set>

#pragma comment(lib, "imm32.lib")

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using namespace Terminal;

namespace
{
	std::set<CTerminalCtrl*> g_all;

	const int kBasePointSize = 10;
	const ULONGLONG kPaintInterval = 33;   // ms: at most ~30 paints a second while output streams
	const size_t kOutputSlice = 1024 * 1024;  // bytes handled per message (then the message loop runs again)

	// Campbell (Windows Terminal) for dark backgrounds, One Half Light for light ones
	const COLORREF kDark16[16] = {
		RGB(12, 12, 12), RGB(197, 15, 31), RGB(19, 161, 14), RGB(193, 156, 0), RGB(0, 55, 218), RGB(136, 23, 152), RGB(58, 150, 221), RGB(204, 204, 204),
		RGB(118, 118, 118), RGB(231, 72, 86), RGB(22, 198, 12), RGB(249, 241, 165), RGB(59, 120, 255), RGB(180, 0, 158), RGB(97, 214, 214), RGB(242, 242, 242) };
	const COLORREF kLight16[16] = {
		RGB(56, 58, 66), RGB(228, 86, 73), RGB(80, 161, 79), RGB(193, 132, 1), RGB(1, 132, 188), RGB(166, 38, 164), RGB(9, 151, 179), RGB(250, 250, 250),
		RGB(79, 82, 93), RGB(223, 108, 117), RGB(152, 195, 121), RGB(228, 192, 122), RGB(97, 175, 239), RGB(197, 119, 221), RGB(86, 181, 193), RGB(255, 255, 255) };

	COLORREF Mix(COLORREF a, COLORREF b, int percentB)
	{
		auto m = [&](int x, int y) { return (x * (100 - percentB) + y * percentB) / 100; };
		return RGB(m(GetRValue(a), GetRValue(b)), m(GetGValue(a), GetGValue(b)), m(GetBValue(a), GetBValue(b)));
	}

	int WindowDpi(HWND hwnd)
	{
		typedef UINT(WINAPI* GetDpiForWindowFn)(HWND);
		static GetDpiForWindowFn fn = reinterpret_cast<GetDpiForWindowFn>(::GetProcAddress(::GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
		if (fn && hwnd) { const UINT dpi = fn(hwnd); if (dpi) return static_cast<int>(dpi); }
		HDC dc = ::GetDC(nullptr);
		const int dpi = ::GetDeviceCaps(dc, LOGPIXELSY);
		::ReleaseDC(nullptr, dc);
		return dpi;
	}

	bool FaceExists(HDC dc, const wchar_t* face)
	{
		LOGFONTW lf = {};
		lf.lfCharSet = DEFAULT_CHARSET;
		wcsncpy_s(lf.lfFaceName, face, _TRUNCATE);
		bool found = false;
		::EnumFontFamiliesExW(dc, &lf, [](const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM p) -> int { *reinterpret_cast<bool*>(p) = true; return 0; },
			reinterpret_cast<LPARAM>(&found), 0);
		return found;
	}

	bool IsWordChar(char32_t ch)
	{
		if (ch == U' ' || ch == 0) return false;
		static const char32_t* kStops = U"\"'`()[]{}<>|;,";
		for (const char32_t* p = kStops; *p; ++p) if (*p == ch) return false;
		return true;
	}

	bool KeyDown(int vk) { return (::GetKeyState(vk) & 0x8000) != 0; }

#ifdef _DEBUG
	CString g_testClipboardFile;   // tests: this file instead of the clipboard
	int g_testModifiers = -1;      // tests: KeyModifier bits of routed keys instead of the keyboard
	int g_testMenuChoice = -1;     // tests: the context menu item chosen without showing the menu
	int g_testMenuEnabled = 0;     // tests: the items the context menu enabled
#endif

	enum : UINT { MENU_COPY = 1, MENU_PASTE, MENU_SELECT_ALL };
}

#ifdef _DEBUG
void CTerminalCtrl::SetTestClipboardFile(const CString& strFile) { g_testClipboardFile = strFile; }
void CTerminalCtrl::SetTestModifiers(int modifiers) { g_testModifiers = modifiers; }

int CTerminalCtrl::TestMouse(int action, int col1, int row1, int col2, int row2)
{
	auto at = [&](int col, int row) { return MAKELPARAM(m_pad + col * m_cellW, m_pad / 2 + row * m_cellH + m_cellH / 2); };
	switch (action)
	{
	case 1:
		SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, at(col1, row1));
		SendMessage(WM_MOUSEMOVE, MK_LBUTTON, at((col1 + col2) / 2, (row1 + row2) / 2));
		SendMessage(WM_MOUSEMOVE, MK_LBUTTON, at(col2, row2));
		SendMessage(WM_LBUTTONUP, 0, at(col2, row2));
		return 1;
	case 2:
		// a double click: down, up, double click, up (the double click position is inside the cell)
		SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, at(col1, row1));
		SendMessage(WM_LBUTTONUP, 0, at(col1, row1));
		SendMessage(WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(m_pad + col1 * m_cellW + m_cellW / 2, m_pad / 2 + row1 * m_cellH + m_cellH / 2));
		SendMessage(WM_LBUTTONUP, 0, at(col1, row1));
		return 1;
	case 3:
		SendMessage(WM_LBUTTONDOWN, MK_LBUTTON | MK_SHIFT, at(col2, row2));
		SendMessage(WM_LBUTTONUP, MK_SHIFT, at(col2, row2));
		return 1;
	case 4:
		SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, at(col1, row1));
		SendMessage(WM_LBUTTONUP, 0, at(col1, row1));
		return 1;
	default:
		return 0;
	}
}

int CTerminalCtrl::TestContextMenu(int choice)
{
	g_testMenuChoice = choice;
	g_testMenuEnabled = 0;
	SendMessage(WM_CONTEXTMENU, reinterpret_cast<WPARAM>(m_hWnd), MAKELPARAM(-1, -1));
	g_testMenuChoice = -1;
	return g_testMenuEnabled;
}
#endif

CTerminalCtrl::CTerminalCtrl()
{
	g_all.insert(this);
}

CTerminalCtrl::~CTerminalCtrl()
{
	g_all.erase(this);
	m_session.reset();  // stops the shell (bounded waits) before the window goes
	DestroyFonts();
}

BEGIN_MESSAGE_MAP(CTerminalCtrl, CWnd)
	ON_WM_CREATE()
	ON_WM_DESTROY()
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_SETFOCUS()
	ON_WM_KILLFOCUS()
	ON_WM_CHAR()
	ON_WM_SYSCHAR()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_LBUTTONDBLCLK()
	ON_WM_MOUSEMOVE()
	ON_WM_CONTEXTMENU()
	ON_WM_MOUSEWHEEL()
	ON_WM_VSCROLL()
	ON_WM_TIMER()
	ON_WM_CAPTURECHANGED()
	ON_WM_GETDLGCODE()
	ON_WM_SETCURSOR()
	ON_MESSAGE(WM_TERMINAL_OUTPUT, &CTerminalCtrl::OnTerminalOutput)
	ON_MESSAGE(WM_TERMINAL_EXIT, &CTerminalCtrl::OnTerminalExit)
	ON_MESSAGE(WM_IME_STARTCOMPOSITION, &CTerminalCtrl::OnImeStartComposition)
	ON_MESSAGE(0x02E3 /* WM_DPICHANGED_AFTERPARENT */, &CTerminalCtrl::OnDpiChangedAfterParent)
END_MESSAGE_MAP()

BOOL CTerminalCtrl::Create(CWnd* pParent, UINT nID)
{
	const CString cls = AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(nullptr, IDC_IBEAM), nullptr, nullptr);
	return CWnd::Create(cls, Loc::T("terminal.terminal", L"Terminal"), WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN, CRect(0, 0, 100, 100), pParent, nID);
}

int CTerminalCtrl::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CWnd::OnCreate(lpCreateStruct) == -1) return -1;
	m_dpi = WindowDpi(m_hWnd);
	const size_t scrollback = static_cast<size_t>((std::max)(0, AppSettingMgr.m_nTerminalScrollbackLines));
	m_screen.reset(new Screen(m_cols, m_rows, scrollback));
	m_screen->onReply = [this](const std::string& reply) { SendBytes(reply); };
	m_screen->onBell = [this]() { ::MessageBeep(MB_OK); };
	ApplySettings();
	if (ThemeMgr.IsDark() && !ThemeMgr.IsHighContrast()) ::SetWindowTheme(m_hWnd, L"DarkMode_Explorer", nullptr);
	return 0;
}

void CTerminalCtrl::OnDestroy()
{
	KillTimer(TIMER_BLINK);
	KillTimer(TIMER_AUTOSCROLL);
	m_session.reset();
	if (m_pOldBitmap) { m_memDC.SelectObject(m_pOldBitmap); m_pOldBitmap = nullptr; }
	m_memBitmap.DeleteObject();
	m_memDC.DeleteDC();
	CWnd::OnDestroy();
}

// ---------------------------------------------------------------- settings, fonts, colors
void CTerminalCtrl::ApplySettingsToAll()
{
	for (CTerminalCtrl* p : g_all)
	{
		if (p->GetSafeHwnd()) p->ApplySettings();
	}
}

void CTerminalCtrl::ApplySettings()
{
	if (m_screen) m_screen->SetMaxScrollback(static_cast<size_t>((std::max)(0, AppSettingMgr.m_nTerminalScrollbackLines)));
	UpdatePalette();
	CreateFonts();
	if (GetSafeHwnd())
	{
		::SetWindowTheme(m_hWnd, ThemeMgr.IsDark() && !ThemeMgr.IsHighContrast() ? L"DarkMode_Explorer" : L"Explorer", nullptr);
		UpdateLayout(true);
		UpdateScrollBar();
		if (m_screen) m_screen->DamageAll();
		Invalidate(FALSE);
	}
}

void CTerminalCtrl::UpdatePalette()
{
	m_bHighContrast = ThemeMgr.IsHighContrast();
	const bool dark = ThemeMgr.IsDark();
	const COLORREF* base = dark ? kDark16 : kLight16;
	for (int i = 0; i < 16; ++i) m_palette[i] = base[i];
	static const int levels[6] = { 0, 95, 135, 175, 215, 255 };
	for (int i = 0; i < 216; ++i) m_palette[16 + i] = RGB(levels[i / 36], levels[(i / 6) % 6], levels[i % 6]);
	for (int i = 0; i < 24; ++i) { const int v = 8 + i * 10; m_palette[232 + i] = RGB(v, v, v); }
	if (m_bHighContrast)
	{
		m_fg = ::GetSysColor(COLOR_WINDOWTEXT);
		m_bg = ::GetSysColor(COLOR_WINDOW);
		m_selFg = ::GetSysColor(COLOR_HIGHLIGHTTEXT);
		m_selBg = ::GetSysColor(COLOR_HIGHLIGHT);
	}
	else
	{
		m_fg = THEME_COLOR(Foreground);
		m_bg = THEME_COLOR(Background);
		m_selFg = THEME_COLOR(SelectionForeground);
		m_selBg = THEME_COLOR(SelectionBackground);
	}
	m_cursor = m_fg;
}

void CTerminalCtrl::DestroyFonts()
{
	for (HFONT f : m_fonts) if (f) ::DeleteObject(f);
	m_fonts.clear();
}

void CTerminalCtrl::CreateFonts()
{
	DestroyFonts();
	m_faces.clear();
	m_coverage.clear();
	HDC dc = ::GetDC(nullptr);
	const wchar_t* primary = FaceExists(dc, L"Cascadia Mono") ? L"Cascadia Mono" : L"Consolas";
	m_faces.push_back(primary);
	// faces for characters the primary face lacks (symbols, CJK, Hangul); emoji outside the BMP use Segoe UI Emoji
	static const wchar_t* kFallback[] = { L"Segoe UI Symbol", L"MS Gothic", L"Microsoft YaHei", L"Malgun Gothic", L"Segoe UI Emoji" };
	for (const wchar_t* face : kFallback) if (FaceExists(dc, face)) m_faces.push_back(face);
	::ReleaseDC(nullptr, dc);

	const int points = (std::max)(6, (std::min)(36, kBasePointSize + m_nZoom));
	const int height = -MulDiv(points, m_dpi, 72);
	for (const std::wstring& face : m_faces)
	{
		for (int style = 0; style < FontStyles; ++style)
		{
			LOGFONTW lf = {};
			lf.lfHeight = height;
			lf.lfWeight = (style == FontBold || style == FontBoldItalic) ? FW_BOLD : FW_NORMAL;
			lf.lfItalic = (style == FontItalic || style == FontBoldItalic) ? TRUE : FALSE;
			lf.lfCharSet = DEFAULT_CHARSET;
			lf.lfQuality = CLEARTYPE_QUALITY;
			lf.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
			wcsncpy_s(lf.lfFaceName, face.c_str(), _TRUNCATE);
			m_fonts.push_back(::CreateFontIndirectW(&lf));
		}
		m_coverage.push_back(std::vector<uint8_t>(0x10000, 0));
	}
	// the cell: the advance of the primary face
	CClientDC cdc(this->GetSafeHwnd() ? this : CWnd::GetDesktopWindow());
	HGDIOBJ old = ::SelectObject(cdc.m_hDC, m_fonts[0]);
	TEXTMETRICW tm = {};
	::GetTextMetricsW(cdc.m_hDC, &tm);
	SIZE size = {};
	::GetTextExtentPoint32W(cdc.m_hDC, L"MMMMMMMMMM", 10, &size);
	::SelectObject(cdc.m_hDC, old);
	m_cellW = (std::max)(1, static_cast<int>((size.cx + 5) / 10));
	m_cellH = (std::max)(1, static_cast<int>(tm.tmHeight + tm.tmExternalLeading));
	m_ascent = tm.tmAscent;
	m_pad = MulDiv(4, m_dpi, 96);
}

int CTerminalCtrl::FontForChar(char32_t cp, int style)
{
	if (cp < 0x2000 || m_faces.size() <= 1) return style;  // Latin, Vietnamese, Greek, Cyrillic...: the primary face
	if (cp >= 0x10000) return static_cast<int>(m_faces.size() - 1) * FontStyles + style;  // emoji and other astral symbols
	for (size_t face = 0; face < m_faces.size(); ++face)
	{
		uint8_t& known = m_coverage[face][cp];
		if (known == 0)
		{
			CClientDC dc(this);
			HGDIOBJ old = ::SelectObject(dc.m_hDC, m_fonts[face * FontStyles]);
			WORD glyph = 0xFFFF;
			const wchar_t ch = static_cast<wchar_t>(cp);
			::GetGlyphIndicesW(dc.m_hDC, &ch, 1, &glyph, GGI_MARK_NONEXISTING_GLYPHS);
			::SelectObject(dc.m_hDC, old);
			known = glyph == 0xFFFF ? 2 : 1;
		}
		if (known == 1) return static_cast<int>(face) * FontStyles + style;
	}
	return style;
}

COLORREF CTerminalCtrl::ColorOf(uint32_t color, bool fg) const
{
	if (m_bHighContrast) return fg ? m_fg : m_bg;  // high contrast: the system colors only
	switch (Color::Kind(color))
	{
	case Color::Indexed: return m_palette[Color::Index(color) & 0xFF];
	case Color::Rgb: return RGB((color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);
	default: return fg ? m_fg : m_bg;
	}
}

// ---------------------------------------------------------------- the shell
DWORD CTerminalCtrl::Start(const std::wstring& program, const std::wstring& arguments, const std::wstring& workingFolder)
{
	m_program = program;
	m_arguments = arguments;
	m_workingFolder = workingFolder;
	m_session.reset(new Session(m_hWnd, WM_TERMINAL_OUTPUT, WM_TERMINAL_EXIT));
	UpdateLayout(true);
	Session::Options options;
	options.program = program;
	options.arguments = arguments;
	options.workingFolder = workingFolder;
	options.cols = static_cast<short>(m_cols);
	options.rows = static_cast<short>(m_rows);
	const DWORD error = m_session->Start(options);
	m_bExited = error != 0;
	if (error)
	{
		m_session.reset();
		Log::Writef(Log::Level::Error, Log::Component::Application, _T("Unable to start the terminal shell %s (error %lu)."), program.c_str(), error);
	}
	else
	{
		Log::Writef(Log::Level::Info, Log::Component::Application, _T("Terminal shell %s started (process %lu)."), program.c_str(), m_session->ProcessId());
	}
	return error;
}

void CTerminalCtrl::Restart()
{
	m_session.reset();
	m_screen->Feed("\x1b[0m\r\n", 6);
	const DWORD error = Start(m_program, m_arguments, m_workingFolder);
	if (error) ShowExitLine(error);
	ScrollToBottom();
}

void CTerminalCtrl::Stop()
{
	m_session.reset();
}

void CTerminalCtrl::SendBytes(const std::string& bytes)
{
	if (m_session && m_session->IsRunning()) m_session->Write(bytes);
}

void CTerminalCtrl::TypeText(const CString& text)
{
	SendBytes(EncodeText(std::wstring(text.GetString(), text.GetLength()), false));
	ScrollToBottom();
}

void CTerminalCtrl::ShowExitLine(DWORD code)
{
	char line[160];
	sprintf_s(line, "\x1b[0m\r\n\x1b[7m[process exited with code %lu; press Enter to restart]\x1b[0m\r\n", code);
	m_screen->Feed(line, strlen(line));
	InvalidateDamage();
	UpdateScrollBar();
}

LRESULT CTerminalCtrl::OnTerminalOutput(WPARAM, LPARAM)
{
	ProcessOutput();
	return 0;
}

void CTerminalCtrl::ProcessOutput()
{
	if (!m_session) return;
	m_pending.clear();
	if (m_session->TakeOutput(m_pending, kOutputSlice) == 0) return;
	m_screen->Feed(m_pending.data(), m_pending.size());
	InvalidateDamage();
	UpdateScrollBar();
	// streams of output post messages back to back: WM_PAINT would wait until they stop
	if (::GetTickCount64() - m_lastPaint >= kPaintInterval) UpdateWindow();
}

LRESULT CTerminalCtrl::OnTerminalExit(WPARAM wParam, LPARAM)
{
	if (!m_session) return 0;
	// the output written just before the end comes first
	while (m_session->HasOutput()) ProcessOutput();
	m_bExited = true;
	ShowExitLine(static_cast<DWORD>(wParam));
	Log::Writef(Log::Level::Info, Log::Component::Application, _T("Terminal shell ended with code %lu."), static_cast<DWORD>(wParam));
	return 0;
}

CString CTerminalCtrl::DescribeState() const
{
	CString s;
	if (!m_screen) return s;
	s.Format(L"cols=%d\nrows=%d\ncursor=%d,%d\nalt=%d\nscrollback=%zu\nfirst=%llu\nfollow=%d\nrunning=%d\nexited=%d\nexitcode=%lu\npid=%lu\nbytes=%llu\nappcursor=%d\nbracketed=%d\ncell=%dx%d\n",
		m_screen->Cols(), m_screen->Rows(), m_screen->CursorX(), m_screen->CursorY(), m_screen->AltScreen() ? 1 : 0, m_screen->ScrollbackSize(),
		static_cast<unsigned long long>(m_screen->FirstLineNumber()), m_bFollow ? 1 : 0, IsRunning() ? 1 : 0, m_bExited ? 1 : 0,
		m_session ? m_session->ExitCode() : 0UL, m_session ? m_session->ProcessId() : 0UL, m_session ? m_session->BytesRead() : 0ULL,
		m_screen->GetModes().appCursorKeys ? 1 : 0, m_screen->GetModes().bracketedPaste ? 1 : 0, m_cellW, m_cellH);
	s += L"text:\n";
	const uint64_t first = m_screen->FirstLineNumber();
	s += m_screen->Text(first, 0, first + m_screen->TotalLines() - 1, INT_MAX).c_str();
	return s;
}

// ---------------------------------------------------------------- layout and scrolling
void CTerminalCtrl::UpdateLayout(bool bForce)
{
	if (!GetSafeHwnd() || !m_screen) return;
	CRect rc;
	GetClientRect(rc);
	const int cols = (std::max)(2, (rc.Width() - 2 * m_pad) / m_cellW);
	const int rows = (std::max)(1, (rc.Height() - m_pad) / m_cellH);
	if (!bForce && cols == m_cols && rows == m_rows) return;
	if (cols != m_cols || rows != m_rows)
	{
		m_cols = cols;
		m_rows = rows;
		m_screen->Resize(cols, rows);
		ClearSelection();
	}
	if (m_session) m_session->Resize(static_cast<short>(m_cols), static_cast<short>(m_rows));
	Invalidate(FALSE);
}

size_t CTerminalCtrl::ViewTopIndex() const
{
	const size_t sb = m_screen->ScrollbackSize();
	if (m_bFollow) return sb;
	const uint64_t first = m_screen->FirstLineNumber();
	if (m_viewTop <= first) return 0;
	return static_cast<size_t>((std::min)(m_viewTop - first, static_cast<uint64_t>(sb)));
}

void CTerminalCtrl::UpdateScrollBar()
{
	if (!GetSafeHwnd() || !m_screen) return;
	SCROLLINFO si = { sizeof(si) };
	si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
	si.nMin = 0;
	si.nMax = static_cast<int>((std::min)(m_screen->TotalLines(), static_cast<size_t>(INT_MAX)) - 1);
	si.nPage = static_cast<UINT>(m_screen->Rows());
	si.nPos = static_cast<int>(ViewTopIndex());
	SetScrollInfo(SB_VERT, &si, TRUE);
}

void CTerminalCtrl::ScrollToBottom()
{
	if (m_bFollow) return;
	m_bFollow = true;
	UpdateScrollBar();
	Invalidate(FALSE);
}

void CTerminalCtrl::ScrollViewBy(int lines)
{
	const size_t sb = m_screen->ScrollbackSize();
	long long top = static_cast<long long>(ViewTopIndex()) + lines;
	top = (std::max)(0LL, (std::min)(top, static_cast<long long>(sb)));
	if (static_cast<size_t>(top) == sb) m_bFollow = true;
	else { m_bFollow = false; m_viewTop = m_screen->FirstLineNumber() + static_cast<uint64_t>(top); }
	UpdateScrollBar();
	Invalidate(FALSE);
}

void CTerminalCtrl::OnVScroll(UINT nSBCode, UINT, CScrollBar*)
{
	SCROLLINFO si = { sizeof(si) };
	si.fMask = SIF_ALL;
	GetScrollInfo(SB_VERT, &si);
	const int page = (std::max)(1, m_screen->Rows() - 1);
	switch (nSBCode)
	{
	case SB_LINEUP: ScrollViewBy(-1); break;
	case SB_LINEDOWN: ScrollViewBy(1); break;
	case SB_PAGEUP: ScrollViewBy(-page); break;
	case SB_PAGEDOWN: ScrollViewBy(page); break;
	case SB_TOP: ScrollViewBy(INT_MIN / 2); break;
	case SB_BOTTOM: ScrollToBottom(); break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: ScrollViewBy(si.nTrackPos - static_cast<int>(ViewTopIndex())); break;
	default: break;
	}
}

BOOL CTerminalCtrl::OnMouseWheel(UINT nFlags, short zDelta, CPoint)
{
	if (nFlags & MK_CONTROL)  // zoom (this tab only, not saved)
	{
		m_nZoom = (std::max)(-4, (std::min)(26, m_nZoom + (zDelta > 0 ? 1 : -1)));
		CreateFonts();
		UpdateLayout(true);
		UpdateScrollBar();
		m_screen->DamageAll();
		Invalidate(FALSE);
		return TRUE;
	}
	UINT linesPerNotch = 3;
	::SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &linesPerNotch, 0);
	if (linesPerNotch == WHEEL_PAGESCROLL) linesPerNotch = static_cast<UINT>((std::max)(1, m_screen->Rows() - 1));
	m_wheelRemainder += zDelta;
	const int notches = m_wheelRemainder / WHEEL_DELTA;
	m_wheelRemainder -= notches * WHEEL_DELTA;
	if (notches) ScrollViewBy(-notches * static_cast<int>(linesPerNotch));
	return TRUE;
}

void CTerminalCtrl::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (cx > 0 && cy > 0)
	{
		UpdateLayout(false);
		UpdateScrollBar();
	}
}

LRESULT CTerminalCtrl::OnDpiChangedAfterParent(WPARAM, LPARAM)
{
	m_dpi = WindowDpi(m_hWnd);
	ApplySettings();
	return 0;
}

// ---------------------------------------------------------------- damage and painting
void CTerminalCtrl::InvalidateDamage()
{
	std::vector<uint8_t> rows;
	bool all = false;
	const bool any = m_screen->TakeDamage(rows, all);
	const bool alt = m_screen->AltScreen();
	if (alt != m_lastAlt) { m_lastAlt = alt; ClearSelection(); m_bFollow = true; all = true; }
	const uint64_t pushed = m_screen->PushedLines();
	if (pushed != m_lastPushed)
	{
		m_lastPushed = pushed;
		if (m_bFollow) all = true;  // everything moved up
	}
	if (!any && !all) return;
	ResetBlink();
	if (all) { Invalidate(FALSE); return; }
	// screen row r is view row (index of row r) - (view top index)
	const long long offset = static_cast<long long>(m_screen->ScrollbackSize()) - static_cast<long long>(ViewTopIndex());
	CRect rc;
	GetClientRect(rc);
	for (size_t r = 0; r < rows.size(); ++r)
	{
		if (!rows[r]) continue;
		const long long viewRow = static_cast<long long>(r) + offset;
		if (viewRow < 0 || viewRow >= m_screen->Rows()) continue;
		InvalidateRect(CRect(0, m_pad / 2 + static_cast<int>(viewRow) * m_cellH, rc.right, m_pad / 2 + static_cast<int>(viewRow + 1) * m_cellH), FALSE);
	}
	// the row the cursor left
	if (m_lastCursorRow >= 0) InvalidateRect(CRect(0, m_pad / 2 + m_lastCursorRow * m_cellH, rc.right, m_pad / 2 + (m_lastCursorRow + 1) * m_cellH), FALSE);
}

BOOL CTerminalCtrl::OnEraseBkgnd(CDC*)
{
	return TRUE;  // all of it is painted in OnPaint
}

void CTerminalCtrl::OnPaint()
{
	CPaintDC dc(this);
	m_lastPaint = ::GetTickCount64();
	CRect rc;
	GetClientRect(rc);
	if (rc.IsRectEmpty() || !m_screen) return;
	if (!m_memDC.GetSafeHdc() || m_memSize != rc.Size())
	{
		if (m_pOldBitmap) { m_memDC.SelectObject(m_pOldBitmap); m_pOldBitmap = nullptr; }
		m_memBitmap.DeleteObject();
		if (!m_memDC.GetSafeHdc()) m_memDC.CreateCompatibleDC(&dc);
		m_memBitmap.CreateCompatibleBitmap(&dc, rc.Width(), rc.Height());
		m_pOldBitmap = m_memDC.SelectObject(&m_memBitmap);
		m_memSize = rc.Size();
		dc.m_ps.rcPaint = rc;  // a new buffer: everything
	}
	CRect paint = dc.m_ps.rcPaint;
	// the margins
	m_memDC.FillSolidRect(paint, m_bg);
	const int top = m_pad / 2;
	const int firstRow = (std::max)(0, static_cast<int>((paint.top - top) / m_cellH));
	const int lastRow = (std::min)(m_screen->Rows() - 1, static_cast<int>((paint.bottom - top) / m_cellH));
	m_memDC.SetBkMode(TRANSPARENT);
	m_memDC.SetTextAlign(TA_LEFT | TA_BASELINE);  // every face (fallbacks too) on the baseline of the primary one
	m_lastCursorRow = -1;
	PaintRows(m_memDC, firstRow, lastRow);
	dc.BitBlt(paint.left, paint.top, paint.Width(), paint.Height(), &m_memDC, paint.left, paint.top, SRCCOPY);
}

void CTerminalCtrl::PaintRows(CDC& dc, int firstRow, int lastRow)
{
	const size_t topIndex = ViewTopIndex();
	const size_t total = m_screen->TotalLines();
	for (int row = firstRow; row <= lastRow; ++row)
	{
		const size_t index = topIndex + static_cast<size_t>(row);
		if (index >= total) break;
		PaintRow(dc, row, index);
	}
	// the cursor
	const bool cursorShown = m_screen->GetModes().cursorVisible && (!m_bExited || m_session);
	const long long cursorRow = static_cast<long long>(m_screen->ScrollbackSize() + m_screen->CursorY()) - static_cast<long long>(topIndex);
	if (cursorShown && cursorRow >= 0 && cursorRow < m_screen->Rows())
	{
		m_lastCursorRow = static_cast<int>(cursorRow);
		if (cursorRow < firstRow || cursorRow > lastRow) return;
		const int shape = m_screen->GetModes().cursorShape;
		const bool blinking = shape == 0 || shape == 1 || shape == 3 || shape == 5;
		if (m_bFocus && blinking && !m_bBlinkOn) return;
		const Line& line = m_screen->LineAt(m_screen->ScrollbackSize() + m_screen->CursorY());
		const int x = m_screen->CursorX();
		const int width = (x < static_cast<int>(line.cells.size()) && line.cells[x].width == 2) ? 2 : 1;
		CRect cell(m_pad + x * m_cellW, m_pad / 2 + static_cast<int>(cursorRow) * m_cellH, 0, 0);
		cell.right = cell.left + width * m_cellW;
		cell.bottom = cell.top + m_cellH;
		const int thick = (std::max)(1, MulDiv(2, m_dpi, 96));
		if (!m_bFocus) { CBrush b(m_cursor); dc.FrameRect(cell, &b); return; }
		if (shape == 3 || shape == 4) dc.FillSolidRect(cell.left, cell.bottom - thick, cell.Width(), thick, m_cursor);
		else if (shape == 5 || shape == 6) dc.FillSolidRect(cell.left, cell.top, thick, cell.Height(), m_cursor);
		else dc.InvertRect(cell);  // block: the character stays readable
	}
}

void CTerminalCtrl::PaintRow(CDC& dc, int row, size_t index)
{
	const Line& line = m_screen->LineAt(index);
	const uint64_t lineNumber = m_screen->FirstLineNumber() + index;
	const int y = m_pad / 2 + row * m_cellH;
	const int cols = (std::min)(static_cast<int>(line.cells.size()), m_screen->Cols());
	const bool reverseScreen = m_screen->GetModes().reverseVideo;
	std::wstring text;
	std::vector<int> dx;
	int c = 0;
	while (c < cols)
	{
		// a run: the same colors, attributes and font
		const Cell& first = line.cells[c];
		if (first.width == 0) { ++c; continue; }
		const bool selected = IsSelected(lineNumber, c);
		const Style style = first.style;
		const int fontStyle = ((style.flags & AttrBold) ? 1 : 0) + ((style.flags & AttrItalic) ? 2 : 0);
		const int font = FontForChar(first.ch, fontStyle == 0 ? FontNormal : fontStyle == 1 ? FontBold : fontStyle == 2 ? FontItalic : FontBoldItalic);
		text.clear();
		dx.clear();
		const int start = c;
		while (c < cols)
		{
			const Cell& cell = line.cells[c];
			if (cell.width == 0) { ++c; continue; }  // the second half of a wide character: its advance is in the first
			if (c != start && (!(cell.style == style) || IsSelected(lineNumber, c) != selected || FontForChar(cell.ch, font % FontStyles) != font)) break;
			const size_t before = text.size();
			AppendUtf16(cell.ch == 0 ? U' ' : cell.ch, text);
			if (cell.comb) AppendUtf16(cell.comb, text);
			// the first UTF-16 unit advances the whole cell, the rest (surrogate, combining mark) nothing
			const size_t units = text.size() - before;
			if (cell.comb)
			{
				// base then combining mark at the same place: the base advances 0, the mark the cell
				dx.push_back(0);
				for (size_t u = 1; u < units; ++u) dx.push_back(u + 1 == units ? m_cellW * cell.width : 0);
			}
			else
			{
				dx.push_back(m_cellW * cell.width);
				for (size_t u = 1; u < units; ++u) { dx.back() = 0; dx.push_back(m_cellW * cell.width); }
			}
			++c;
		}
		COLORREF fg = ColorOf(style.fg, true), bg = ColorOf(style.bg, false);
		if (style.flags & AttrInverse) std::swap(fg, bg);
		if (reverseScreen) std::swap(fg, bg);
		if (style.flags & AttrFaint) fg = Mix(fg, bg, 40);
		if (style.flags & AttrHidden) fg = bg;
		if (selected) { fg = m_selFg; bg = m_selBg; }
		CRect rc(m_pad + start * m_cellW, y, m_pad + c * m_cellW, y + m_cellH);
		if (bg != m_bg || selected) dc.FillSolidRect(rc, bg);
		bool blank = true;
		for (wchar_t ch : text) if (ch != L' ') { blank = false; break; }
		if (!blank)
		{
			HGDIOBJ old = dc.SelectObject(CFont::FromHandle(m_fonts[font]));
			dc.SetTextColor(fg);
			::ExtTextOutW(dc.m_hDC, rc.left, y + m_ascent, ETO_CLIPPED, &rc, text.c_str(), static_cast<UINT>(text.size()), dx.data());
			dc.SelectObject(old);
		}
		const int thin = (std::max)(1, MulDiv(1, m_dpi, 96));
		if (style.flags & (AttrUnderline | AttrDoubleUnderline)) dc.FillSolidRect(rc.left, y + m_ascent + thin, rc.Width(), thin, fg);
		if (style.flags & AttrDoubleUnderline) dc.FillSolidRect(rc.left, y + m_ascent + 3 * thin, rc.Width(), thin, fg);
		if (style.flags & AttrStrike) dc.FillSolidRect(rc.left, y + m_ascent / 2 + m_cellH / 6, rc.Width(), thin, fg);
	}
}

// ---------------------------------------------------------------- cursor and focus
void CTerminalCtrl::ResetBlink()
{
	m_bBlinkOn = true;
	if (m_bFocus) SetTimer(TIMER_BLINK, ::GetCaretBlinkTime() == INFINITE ? 530 : ::GetCaretBlinkTime(), nullptr);
}

void CTerminalCtrl::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == TIMER_BLINK)
	{
		if (::GetCaretBlinkTime() == INFINITE) { m_bBlinkOn = true; KillTimer(TIMER_BLINK); return; }
		m_bBlinkOn = !m_bBlinkOn;
		if (m_lastCursorRow >= 0)
		{
			CRect rc;
			GetClientRect(rc);
			InvalidateRect(CRect(0, m_pad / 2 + m_lastCursorRow * m_cellH, rc.right, m_pad / 2 + (m_lastCursorRow + 1) * m_cellH), FALSE);
		}
		return;
	}
	if (nIDEvent == TIMER_AUTOSCROLL && m_bSelecting)
	{
		CPoint pt;
		::GetCursorPos(&pt);
		ScreenToClient(&pt);
		CRect rc;
		GetClientRect(rc);
		if (pt.y < rc.top) ScrollViewBy(-1);
		else if (pt.y >= rc.bottom) ScrollViewBy(1);
		m_selB = PointFromClient(pt, true);
		Invalidate(FALSE);
		return;
	}
	CWnd::OnTimer(nIDEvent);
}

void CTerminalCtrl::OnSetFocus(CWnd* pOldWnd)
{
	CWnd::OnSetFocus(pOldWnd);
	m_bFocus = true;
	ResetBlink();
	if (m_screen && m_screen->GetModes().focusEvents) SendBytes("\x1b[I");
	Invalidate(FALSE);
}

void CTerminalCtrl::OnKillFocus(CWnd* pNewWnd)
{
	CWnd::OnKillFocus(pNewWnd);
	m_bFocus = false;
	KillTimer(TIMER_BLINK);
	if (m_screen && m_screen->GetModes().focusEvents) SendBytes("\x1b[O");
	Invalidate(FALSE);
}

UINT CTerminalCtrl::OnGetDlgCode()
{
	return DLGC_WANTALLKEYS | DLGC_WANTCHARS | DLGC_WANTARROWS | DLGC_WANTTAB;
}

BOOL CTerminalCtrl::OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message)
{
	if (nHitTest == HTCLIENT) { ::SetCursor(::LoadCursor(nullptr, IDC_IBEAM)); return TRUE; }
	return CWnd::OnSetCursor(pWnd, nHitTest, message);
}

LRESULT CTerminalCtrl::OnImeStartComposition(WPARAM wParam, LPARAM lParam)
{
	PlaceImeWindow();
	return DefWindowProc(WM_IME_STARTCOMPOSITION, wParam, lParam);
}

void CTerminalCtrl::PlaceImeWindow()
{
	HIMC imc = ::ImmGetContext(m_hWnd);
	if (!imc) return;
	const long long row = static_cast<long long>(m_screen->ScrollbackSize() + m_screen->CursorY()) - static_cast<long long>(ViewTopIndex());
	COMPOSITIONFORM cf = {};
	cf.dwStyle = CFS_POINT;
	cf.ptCurrentPos.x = m_pad + m_screen->CursorX() * m_cellW;
	cf.ptCurrentPos.y = m_pad / 2 + static_cast<int>((std::max)(0LL, (std::min)(row, static_cast<long long>(m_screen->Rows() - 1)))) * m_cellH;
	::ImmSetCompositionWindow(imc, &cf);
	LOGFONTW lf = {};
	if (!m_fonts.empty() && ::GetObjectW(m_fonts[0], sizeof(lf), &lf)) ::ImmSetCompositionFontW(imc, &lf);
	::ImmReleaseContext(m_hWnd, imc);
}

// ---------------------------------------------------------------- keyboard
BOOL CTerminalCtrl::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->hwnd == m_hWnd && (pMsg->message == WM_KEYDOWN || pMsg->message == WM_SYSKEYDOWN) && HandleKey(pMsg)) return TRUE;
	return CWnd::PreTranslateMessage(pMsg);
}

// true: the key was handled here (the application shortcuts do not see it)
bool CTerminalCtrl::HandleKey(MSG* pMsg)
{
	const UINT vk = static_cast<UINT>(pMsg->wParam);
	bool ctrl = KeyDown(VK_CONTROL), shift = KeyDown(VK_SHIFT), alt = KeyDown(VK_MENU);
#ifdef _DEBUG
	if (g_testModifiers >= 0) { ctrl = (g_testModifiers & ModCtrl) != 0; shift = (g_testModifiers & ModShift) != 0; alt = (g_testModifiers & ModAlt) != 0; }
#endif
	const bool altGr = ctrl && alt;  // AltGr arrives as Ctrl+Alt: it types characters
	// the application's shortcuts
	if (ctrl && vk == VK_TAB) return false;
	if (ctrl && vk == VK_F4) return false;
	if (alt && !ctrl && (vk == VK_F4 || vk == VK_SPACE)) return false;
	if (ctrl && shift && !alt && ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) && vk != 'C' && vk != 'V') return false;
	if (vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN || vk == VK_CAPITAL || vk == VK_NUMLOCK) return false;

	// copy, paste, view scrolling
	if (ctrl && !alt && vk == 'C' && (shift || HasSelection())) { CopySelection(); if (!shift) ClearSelection(); return true; }
	if (ctrl && !shift && !alt && vk == VK_INSERT && HasSelection()) { CopySelection(); return true; }  // the Windows copy key
	if ((ctrl && !alt && vk == 'V') || (shift && !ctrl && !alt && vk == VK_INSERT)) { Paste(); return true; }
	if (shift && !ctrl && !alt && (vk == VK_PRIOR || vk == VK_NEXT)) { ScrollViewBy((vk == VK_PRIOR ? -1 : 1) * (std::max)(1, m_screen->Rows() - 1)); return true; }
	if (ctrl && shift && !alt && (vk == VK_HOME || vk == VK_END)) { if (vk == VK_HOME) ScrollViewBy(INT_MIN / 2); else ScrollToBottom(); return true; }

	if (m_bExited) { if (vk == VK_RETURN) Restart(); return true; }  // the shell ended: Enter starts it again

	unsigned modifiers = (shift ? ModShift : 0) | (alt ? ModAlt : 0) | (ctrl ? ModCtrl : 0);
	if (altGr) modifiers &= ~(ModCtrl | ModAlt);
	std::string bytes;
	const bool extended = (pMsg->lParam & (1 << 24)) != 0;
	if (!altGr && EncodeKey(vk, modifiers, extended, m_screen->GetModes(), bytes))
	{
		ClearSelection();
		ScrollToBottom();
		SendBytes(bytes);
		ResetBlink();
		return true;
	}
	// characters: WM_CHAR / WM_SYSCHAR from the keyboard layout and the IME
	::TranslateMessage(pMsg);
	::DispatchMessage(pMsg);
	return true;
}

void CTerminalCtrl::OnChar(UINT nChar, UINT, UINT)
{
	if (m_bExited) return;
	const wchar_t ch = static_cast<wchar_t>(nChar);
	if (ch >= 0xD800 && ch <= 0xDBFF) { m_highSurrogate = ch; return; }  // the first half of an emoji...
	std::wstring text;
	if (ch >= 0xDC00 && ch <= 0xDFFF)
	{
		if (!m_highSurrogate) return;
		text.push_back(m_highSurrogate);
	}
	m_highSurrogate = 0;
	text.push_back(ch);
	ClearSelection();
	ScrollToBottom();
	// Ctrl+letters arrive as their control codes (Ctrl+C = 0x03) and are sent as they are
	SendBytes(EncodeText(text, false));
	ResetBlink();
}

void CTerminalCtrl::OnSysChar(UINT nChar, UINT, UINT)
{
	if (m_bExited) return;
	// Alt+character: ESC then the character (readline, Emacs, Vim...)
	ClearSelection();
	ScrollToBottom();
	SendBytes(EncodeText(std::wstring(1, static_cast<wchar_t>(nChar)), true));
}

// ---------------------------------------------------------------- clipboard
bool CTerminalCtrl::WriteClipboardText(const std::wstring& text)
{
#ifdef _DEBUG
	if (!g_testClipboardFile.IsEmpty())
	{
		CFile file;
		if (!file.Open(g_testClipboardFile, CFile::modeCreate | CFile::modeWrite)) return false;
		const std::string bytes = ToUtf8(text);
		file.Write(bytes.data(), static_cast<UINT>(bytes.size()));
		return true;
	}
#endif
	if (!OpenClipboard()) return false;
	::EmptyClipboard();
	const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
	bool ok = false;
	if (HGLOBAL mem = ::GlobalAlloc(GMEM_MOVEABLE, bytes))
	{
		if (void* p = ::GlobalLock(mem))
		{
			memcpy(p, text.c_str(), bytes);
			::GlobalUnlock(mem);
			ok = ::SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
		}
		if (!ok) ::GlobalFree(mem);  // owned by the clipboard only when SetClipboardData succeeded
	}
	::CloseClipboard();
	return ok;
}

bool CTerminalCtrl::ReadClipboardText(std::wstring& text)
{
	text.clear();
#ifdef _DEBUG
	if (!g_testClipboardFile.IsEmpty())
	{
		CFile file;
		if (!file.Open(g_testClipboardFile, CFile::modeRead | CFile::shareDenyNone)) return false;
		std::string bytes(static_cast<size_t>(file.GetLength()), '\0');
		if (!bytes.empty()) file.Read(&bytes[0], static_cast<UINT>(bytes.size()));
		const int n = ::MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
		text.assign(static_cast<size_t>((std::max)(n, 0)), L' ');
		if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), &text[0], n);
		return true;
	}
#endif
	if (!::IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard()) return false;
	if (HANDLE data = ::GetClipboardData(CF_UNICODETEXT))
	{
		if (const wchar_t* p = static_cast<const wchar_t*>(::GlobalLock(data)))
		{
			// the clipboard block can be larger than the text: up to the first NUL
			text.assign(p, wcsnlen(p, ::GlobalSize(data) / sizeof(wchar_t)));
			::GlobalUnlock(data);
		}
	}
	::CloseClipboard();
	return true;
}

bool CTerminalCtrl::CanPaste() const
{
	if (m_bExited || !m_session || !m_session->IsRunning()) return false;
#ifdef _DEBUG
	if (!g_testClipboardFile.IsEmpty()) return true;
#endif
	return ::IsClipboardFormatAvailable(CF_UNICODETEXT) != FALSE;
}

bool CTerminalCtrl::CopySelection()
{
	if (!HasSelection()) return false;
	SelPoint from, to;
	SelectionRange(from, to);
	const std::wstring text = m_screen->Text(from.line, from.col, to.line, to.col - 1);
	if (text.empty()) return false;
	return WriteClipboardText(text);
}

void CTerminalCtrl::Copy()
{
	if (CopySelection()) ClearSelection();
}

void CTerminalCtrl::SelectAll()
{
	const uint64_t first = m_screen->FirstLineNumber();
	m_selA.line = first;
	m_selA.col = 0;
	m_selB.line = first + m_screen->TotalLines() - 1;
	m_selB.col = m_screen->Cols();
	m_bSelection = true;
	Invalidate(FALSE);
}

void CTerminalCtrl::Paste()
{
	if (m_bExited || !m_session) return;
	std::wstring text;
	if (!ReadClipboardText(text) || text.empty()) return;
	const bool bracketed = m_screen->GetModes().bracketedPaste;
	if (!bracketed && PasteHasLineBreak(text))
	{
		// without bracketed paste every line break runs a command: ask first
		size_t lines = 1;
		for (size_t i = 0; i < text.size(); ++i)
		{
			if (text[i] == L'\n' || (text[i] == L'\r' && (i + 1 == text.size() || text[i + 1] != L'\n'))) ++lines;
		}
		if (text.back() == L'\n' || text.back() == L'\r') --lines;  // a final line break ends the last line
		CString count;
		count.Format(L"%zu", (std::max)(lines, static_cast<size_t>(1)));
		if (Msg::Show("Terminal.Paste.MultiLine", { { L"count", count } }) != IDYES) return;
		SetFocus();
	}
	ClearSelection();
	ScrollToBottom();
	SendBytes(EncodePaste(text, bracketed));
}

// ---------------------------------------------------------------- selection
void CTerminalCtrl::ClearSelection()
{
	if (!m_bSelection) return;
	m_bSelection = false;
	if (GetSafeHwnd()) Invalidate(FALSE);
}

void CTerminalCtrl::SelectionRange(SelPoint& from, SelPoint& to) const
{
	from = m_selA;
	to = m_selB;
	if (to.line < from.line || (to.line == from.line && to.col < from.col)) std::swap(from, to);
}

bool CTerminalCtrl::IsSelected(uint64_t line, int col) const
{
	if (!HasSelection()) return false;
	SelPoint from, to;
	SelectionRange(from, to);
	if (line < from.line || line > to.line) return false;
	if (line == from.line && col < from.col) return false;
	if (line == to.line && col >= to.col) return false;
	return true;
}

CTerminalCtrl::SelPoint CTerminalCtrl::PointFromClient(CPoint pt, bool bClamp) const
{
	SelPoint p;
	int row = (pt.y - m_pad / 2) / m_cellH;
	if (pt.y < m_pad / 2) row = -1;
	if (bClamp) row = (std::max)(0, (std::min)(row, m_screen->Rows() - 1));
	const int col = (std::max)(0, (std::min)(static_cast<int>((pt.x - m_pad + m_cellW / 2) / m_cellW), m_screen->Cols()));
	p.line = m_screen->FirstLineNumber() + ViewTopIndex() + static_cast<uint64_t>((std::max)(0, row));
	p.col = col;
	return p;
}

void CTerminalCtrl::OnLButtonDown(UINT nFlags, CPoint point)
{
	SetFocus();
	const SelPoint p = PointFromClient(point, true);
	if ((nFlags & MK_SHIFT) && m_bSelection) m_selB = p;
	else { m_selA = m_selB = p; }
	m_bSelection = true;
	m_bSelecting = true;
	SetCapture();
	SetTimer(TIMER_AUTOSCROLL, 50, nullptr);
	Invalidate(FALSE);
}

void CTerminalCtrl::OnMouseMove(UINT nFlags, CPoint point)
{
	if (m_bSelecting && (nFlags & MK_LBUTTON))
	{
		const SelPoint p = PointFromClient(point, true);
		if (p.line != m_selB.line || p.col != m_selB.col) { m_selB = p; Invalidate(FALSE); }
	}
	CWnd::OnMouseMove(nFlags, point);
}

void CTerminalCtrl::OnLButtonUp(UINT nFlags, CPoint point)
{
	if (m_bSelecting)
	{
		m_bSelecting = false;
		KillTimer(TIMER_AUTOSCROLL);
		ReleaseCapture();
		if (!HasSelection()) ClearSelection();
	}
	CWnd::OnLButtonUp(nFlags, point);
}

void CTerminalCtrl::OnCaptureChanged(CWnd* pWnd)
{
	m_bSelecting = false;
	KillTimer(TIMER_AUTOSCROLL);
	CWnd::OnCaptureChanged(pWnd);
}

void CTerminalCtrl::OnLButtonDblClk(UINT, CPoint point)
{
	CPoint pt = point;
	pt.x -= m_cellW / 2;  // the cell under the mouse, not the nearest boundary
	SelectWordAt(PointFromClient(pt, true));
}

void CTerminalCtrl::SelectWordAt(const SelPoint& p)
{
	const uint64_t first = m_screen->FirstLineNumber();
	if (p.line < first) return;
	const size_t index = static_cast<size_t>(p.line - first);
	if (index >= m_screen->TotalLines()) return;
	const Line& line = m_screen->LineAt(index);
	const int size = static_cast<int>(line.cells.size());
	if (p.col >= size || !IsWordChar(line.cells[p.col].ch)) return;
	int a = p.col, b = p.col;
	while (a > 0 && (line.cells[a - 1].width == 0 || IsWordChar(line.cells[a - 1].ch))) --a;
	while (b + 1 < size && (line.cells[b + 1].width == 0 || IsWordChar(line.cells[b + 1].ch))) ++b;
	m_selA.line = m_selB.line = p.line;
	m_selA.col = a;
	m_selB.col = b + 1;
	m_bSelection = true;
	Invalidate(FALSE);
}

void CTerminalCtrl::OnContextMenu(CWnd*, CPoint point)
{
	if (point.x == -1 && point.y == -1)  // from the keyboard (Shift+F10, the menu key): at the cursor
	{
		point.x = m_pad + m_screen->CursorX() * m_cellW;
		point.y = m_pad / 2 + (m_screen->CursorY() + 1) * m_cellH;
		ClientToScreen(&point);
	}
	CMenu menu;
	if (!menu.CreatePopupMenu()) return;
	menu.AppendMenu(MF_STRING | (CanCopy() ? 0 : MF_GRAYED), MENU_COPY, Loc::T("terminal.copy", L"&Copy\tCtrl+C"));
	menu.AppendMenu(MF_STRING | (CanPaste() ? 0 : MF_GRAYED), MENU_PASTE, Loc::T("terminal.paste", L"&Paste\tCtrl+V"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, MENU_SELECT_ALL, Loc::T("terminal.select_all", L"Select &All"));
#ifdef _DEBUG
	if (g_testMenuChoice >= 0)
	{
		for (UINT id : { MENU_COPY, MENU_PASTE, MENU_SELECT_ALL })
		{
			if (!(menu.GetMenuState(id, MF_BYCOMMAND) & (MF_GRAYED | MF_DISABLED))) g_testMenuEnabled |= id == MENU_COPY ? 1 : id == MENU_PASTE ? 2 : 4;
		}
	}
	const UINT cmd = g_testMenuChoice >= 0 ? static_cast<UINT>(g_testMenuChoice)
		: menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, this);
#else
	const UINT cmd = menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, this);
#endif
	switch (cmd)
	{
	case MENU_COPY: Copy(); break;
	case MENU_PASTE: Paste(); break;
	case MENU_SELECT_ALL: SelectAll(); break;
	default: break;
	}
}
