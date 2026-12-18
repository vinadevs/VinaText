/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "MinimapWnd.h"
#include "Editor.h"
#include "EditorCommonDef.h"
#include "EditorView.h"
#include "AppSettings.h"
#include "AppTheme.h"
#include "IconManager.h"
#include "resource.h"
#include <algorithm>
#include <chrono>
#include <cmath>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using Minimap::Mark;

namespace
{
	constexpr UINT UMW_MINIMAP_UPDATE = WM_APP + 340; // the posted update (to the minimap itself)
	constexpr int MAX_LINE_BYTES = 1024 * 1024;       // a wrapped line longer than this is drawn up to here
	constexpr int MINIMAP_WIDTH = 40;                 // pixels at 100 % screen scaling (fixed: the smallest size)
	constexpr int MAX_CHANGED_LINES = 200000;         // changed lines marked by one edit (a huge paste: its ends)
	constexpr int KEEP_BUFFERS = 4;
	constexpr int64_t MAX_STYLE_BYTES = 4 * 1024 * 1024; // code colors worked out for the minimap in one update (more: idle styling)                   // minimaps that keep their bitmaps (the others draw again)

	std::vector<CMinimapWnd*> g_all;                  // every minimap
	std::vector<CMinimapWnd*> g_recent;               // the minimaps with bitmaps, most recent first

	uint32_t Pixel(COLORREF c) { return (static_cast<uint32_t>(GetRValue(c)) << 16) | (static_cast<uint32_t>(GetGValue(c)) << 8) | GetBValue(c); }

	// a mixed with b: alpha 0 (a) .. 255 (b); two channels at a time
	inline uint32_t Blend(uint32_t a, uint32_t b, unsigned alpha)
	{
		const unsigned inv = 255 - alpha;
		const uint32_t rb = (((a & 0xFF00FF) * inv + (b & 0xFF00FF) * alpha) >> 8) & 0xFF00FF;
		const uint32_t g = (((a & 0x00FF00) * inv + (b & 0x00FF00) * alpha) >> 8) & 0x00FF00;
		return rb | g;
	}

	double Now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

	// tiny glyphs: how much of each cell pixel the character covers (0-255), for ASCII 33-126; made once per cell size
	struct GlyphAtlas
	{
		int w = 0, h = 0;
		std::vector<uint8_t> alpha;
		const uint8_t* Get(int ch) const { return &alpha[static_cast<size_t>(ch - 32) * w * h]; }
	};

	const GlyphAtlas& Atlas(Minimap::Cell cell)
	{
		static GlyphAtlas atlas;
		if (atlas.w == cell.w && atlas.h == cell.h) return atlas;
		const int S = 8; // drawn 8 times larger, then averaged down
		const int bw = cell.w * S, bh = cell.h * S;
		atlas.w = cell.w; atlas.h = cell.h;
		atlas.alpha.assign(static_cast<size_t>(95) * cell.w * cell.h, 0);
		BITMAPINFO bi = {};
		bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
		bi.bmiHeader.biWidth = bw; bi.bmiHeader.biHeight = -bh; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
		void* bits = nullptr;
		HDC dc = ::CreateCompatibleDC(nullptr);
		HBITMAP bmp = ::CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
		if (!dc || !bmp || !bits)
		{
			if (bmp) ::DeleteObject(bmp);
			if (dc) ::DeleteDC(dc);
			std::fill(atlas.alpha.begin(), atlas.alpha.end(), static_cast<uint8_t>(150)); // blocks, if GDI fails
			return atlas;
		}
		HGDIOBJ oldBmp = ::SelectObject(dc, bmp);
		HFONT font = ::CreateFont(bh, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, _T("Consolas"));
		HGDIOBJ oldFont = ::SelectObject(dc, font);
		::SetBkMode(dc, TRANSPARENT);
		::SetTextColor(dc, RGB(255, 255, 255));
		RECT rc = { 0, 0, bw, bh };
		for (int ch = 33; ch < 127; ++ch)
		{
			::FillRect(dc, &rc, static_cast<HBRUSH>(::GetStockObject(BLACK_BRUSH)));
			const TCHAR text = static_cast<TCHAR>(ch);
			::DrawText(dc, &text, 1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
			::GdiFlush();
			const uint32_t* px = static_cast<const uint32_t*>(bits);
			uint8_t* out = &atlas.alpha[static_cast<size_t>(ch - 32) * cell.w * cell.h];
			for (int cy = 0; cy < cell.h; ++cy)
				for (int cx = 0; cx < cell.w; ++cx)
				{
					unsigned sum = 0;
					for (int y = 0; y < S; ++y)
						for (int x = 0; x < S; ++x)
							sum += (px[(cy * S + y) * bw + cx * S + x] >> 8) & 0xFF;
					const unsigned a = sum / (S * S);
					out[cy * cell.w + cx] = static_cast<uint8_t>((std::min)(255u, a * 2)); // thin strokes: made stronger
				}
		}
		::SelectObject(dc, oldFont);
		::DeleteObject(font);
		::SelectObject(dc, oldBmp);
		::DeleteObject(bmp);
		::DeleteDC(dc);
		return atlas;
	}

	COLORREF ThemeOr(AppTheme::Role role, COLORREF fallback)
	{
		return ThemeMgr.Active().given[static_cast<int>(role)] ? ThemeMgr.Color(role) : fallback;
	}
}

// bitmaps ----------------------------------------------------------------------------------------------------------

bool CMinimapWnd::Dib::Ensure(int width, int height)
{
	if (bitmap && w == width && h == height) return true;
	Release();
	if (width <= 0 || height <= 0) return false;
	BITMAPINFO bi = {};
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = width; bi.bmiHeader.biHeight = -height; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
	dc = ::CreateCompatibleDC(nullptr);
	void* p = nullptr;
	bitmap = dc ? ::CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &p, nullptr, 0) : nullptr;
	if (!bitmap || !p) { Release(); return false; }
	bits = static_cast<uint32_t*>(p);
	old = ::SelectObject(dc, bitmap);
	w = width; h = height;
	return true;
}

void CMinimapWnd::Dib::Release()
{
	if (dc && old) ::SelectObject(dc, old);
	if (bitmap) ::DeleteObject(bitmap);
	if (dc) ::DeleteDC(dc);
	bitmap = nullptr; bits = nullptr; dc = nullptr; old = nullptr; w = h = 0;
}

static const UINT WM_TEST_MINIMAP = ::RegisterWindowMessage(_T("VinaText.Test.Minimap"));

// window -----------------------------------------------------------------------------------------------------------

BEGIN_MESSAGE_MAP(CMinimapWnd, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_DESTROY()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_MOUSEMOVE()
	ON_MESSAGE(WM_MOUSELEAVE, OnMouseLeave)
	ON_WM_MOUSEWHEEL()
	ON_WM_MOUSEHWHEEL()
	ON_WM_CAPTURECHANGED()
	ON_WM_CONTEXTMENU()
	ON_WM_MOUSEACTIVATE()
	ON_MESSAGE(UMW_MINIMAP_UPDATE, OnPostedUpdate)
	ON_REGISTERED_MESSAGE(WM_TEST_MINIMAP, OnTestMessage)
END_MESSAGE_MAP()

CMinimapWnd::CMinimapWnd()
{
	g_all.push_back(this);
}

CMinimapWnd::~CMinimapWnd()
{
	g_all.erase(std::remove(g_all.begin(), g_all.end(), this), g_all.end());
	g_recent.erase(std::remove(g_recent.begin(), g_recent.end(), this), g_recent.end());
	if (m_hLabelFont) ::DeleteObject(m_hLabelFont);
}

BOOL CMinimapWnd::Create(CWnd* pParentView, CEditorCtrl* pEditor)
{
	m_pEditor = pEditor;
	static const CString cls = AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr);
	if (!CWnd::Create(cls, Loc::T("editor.minimap", L"Minimap"), WS_CHILD | WS_CLIPSIBLINGS, CRect(0, 0, 0, 0), pParentView, 0xE8F0)) return FALSE;
	// the changed-line markers draw nothing in the margins
	m_pEditor->DoCommand(SCI_MARKERDEFINE, SC_MARKER_MINIMAP_UNSAVED, SC_MARK_EMPTY);
	m_pEditor->DoCommand(SCI_MARKERDEFINE, SC_MARKER_MINIMAP_SAVED, SC_MARK_EMPTY);
	return TRUE;
}

void CMinimapWnd::OnDestroy()
{
	if (GetCapture() == this) ::ReleaseCapture();
	ReleaseBuffers();
	CWnd::OnDestroy();
}

int CMinimapWnd::Dpi() const
{
	const UINT dpi = GetSafeHwnd() ? ::GetDpiForWindow(m_hWnd) : 96;
	return dpi ? static_cast<int>(dpi) : 96;
}

int CMinimapWnd::Px(int logical) const
{
	return (std::max)(1, ::MulDiv(logical, Dpi(), 96));
}

bool CMinimapWnd::OnLeftSide() const
{
	return AppSettingMgr.m_nMinimapSide == 1;
}

int CMinimapWnd::WidthFor(int cx) const
{
	if (!AppSettingMgr.m_bMinimapEnabled || !m_pEditor || !GetSafeHwnd()) return 0;
	if (AppSettingMgr.m_nMinimapDisableAboveMB > 0)
	{
		const int64_t bytes = static_cast<int64_t>(m_pEditor->DoCommand(SCI_GETLENGTH));
		if (bytes > static_cast<int64_t>(AppSettingMgr.m_nMinimapDisableAboveMB) * 1024 * 1024) return 0;
	}
	const int w = Px(MINIMAP_WIDTH);
	// a narrow editor keeps its room for the text
	if (cx - w < Px(300)) return 0;
	return w;
}

bool CMinimapWnd::IsShown() const
{
	if (!GetSafeHwnd() || !IsWindowVisible() || !m_pEditor || !::IsWindow(m_pEditor->GetSafeHwnd())) return false;
	// a tab behind another one is "visible" to Windows but covered: only the front tab of its group draws
	CFrameWnd* pFrame = GetParentFrame();
	CWnd* pClient = pFrame ? pFrame->GetParent() : nullptr;
	if (pFrame && pClient && pFrame->IsKindOf(RUNTIME_CLASS(CMDIChildWnd)))
	{
		CRect rc; GetWindowRect(&rc);
		CPoint center = rc.CenterPoint();
		pClient->ScreenToClient(&center);
		const HWND top = ::ChildWindowFromPointEx(pClient->m_hWnd, center, CWP_SKIPINVISIBLE);
		if (top && top != pClient->m_hWnd && top != pFrame->m_hWnd) return false;
	}
	return true;
}

void CMinimapWnd::Refresh()
{
	MarkDirty(DIRTY_VIEW);
}

int CMinimapWnd::ContentLeft() const
{
	const int separator = AppSettingMgr.m_bMinimapShowSeparator ? Px(1) : 0;
	const int gutter = AppSettingMgr.m_bMinimapShowModified ? Px(4) : Px(2);
	return (OnLeftSide() ? 0 : separator) + gutter;
}

void CMinimapWnd::UseBuffers()
{
	g_recent.erase(std::remove(g_recent.begin(), g_recent.end(), this), g_recent.end());
	g_recent.insert(g_recent.begin(), this);
	while (g_recent.size() > KEEP_BUFFERS)
	{
		CMinimapWnd* last = g_recent.back();
		g_recent.pop_back();
		last->ReleaseBuffers();
	}
}

void CMinimapWnd::ReleaseBuffers()
{
	m_doc.Release();
	m_out.Release();
	m_drawn.clear();
	m_dirty |= DIRTY_ALL; m_nWhy |= 1;
	g_recent.erase(std::remove(g_recent.begin(), g_recent.end(), this), g_recent.end());
}

// changes -----------------------------------------------------------------------------------------------------------

void CMinimapWnd::MarkDirty(unsigned what)
{
	m_dirty |= what;
	if (!m_bPosted && GetSafeHwnd())
	{
		m_bPosted = true;
		PostMessage(UMW_MINIMAP_UPDATE);
	}
}

LRESULT CMinimapWnd::OnPostedUpdate(WPARAM, LPARAM)
{
	m_bPosted = false;
	Update();
	return 0;
}

void CMinimapWnd::OnEditorNotify(const SCNotification* n)
{
	if (!n || !GetSafeHwnd()) return;
	switch (n->nmhdr.code)
	{
	case SCN_MODIFIED:
	{
		const int type = n->modificationType;
		if (type & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT))
		{
			const int64_t line = static_cast<int64_t>(m_pEditor->DoCommand(SCI_LINEFROMPOSITION, static_cast<WPARAM>(n->position)));
			const int64_t added = static_cast<int64_t>(n->linesAdded);
			const int64_t last = line + (added > 0 ? added : 0);
			if (m_nDirtyLast < m_nDirtyFirst) { m_nDirtyFirst = line; m_nDirtyLast = last; }
			else { m_nDirtyFirst = (std::min)(m_nDirtyFirst, line); m_nDirtyLast = (std::max)(m_nDirtyLast, last); }
			if (added != 0) m_bLinesChanged = true;
			if (AppSettingMgr.m_bMinimapEnabled && AppSettingMgr.m_bMinimapShowModified)
			{
				// lines waiting for their marker move with the edit
				if (added != 0)
					for (LineRange& r : m_pendingChanged)
					{
						if (r.first > line) r.first = (std::max)(line, r.first + added);
						if (r.last > line) r.last = (std::max)(line, r.last + added);
					}
				m_pendingChanged.push_back({ line, last });
			}
			MarkDirty(DIRTY_TEXT | DIRTY_MARKS);
		}
		else if ((type & SC_MOD_CHANGESTYLE) && !m_bStyling)
		{
			const int64_t first = static_cast<int64_t>(m_pEditor->DoCommand(SCI_LINEFROMPOSITION, static_cast<WPARAM>(n->position)));
			const int64_t last = static_cast<int64_t>(m_pEditor->DoCommand(SCI_LINEFROMPOSITION, static_cast<WPARAM>(n->position + n->length)));
			if (m_nDirtyLast < m_nDirtyFirst) { m_nDirtyFirst = first; m_nDirtyLast = last; }
			else { m_nDirtyFirst = (std::min)(m_nDirtyFirst, first); m_nDirtyLast = (std::max)(m_nDirtyLast, last); }
			MarkDirty(DIRTY_TEXT);
		}
		if (type & (SC_MOD_CHANGEMARKER | SC_MOD_CHANGEINDICATOR)) MarkDirty(DIRTY_MARKS);
		if (type & SC_MOD_CHANGEFOLD) MarkDirty(DIRTY_VIEW);
		break;
	}
	case SCN_SAVEPOINTREACHED:
	{
		// saved: the unsaved changes become saved changes (after the marks still waiting)
		ApplyPendingChangedLines();
		std::vector<int64_t> lines;
		for (int64_t line = static_cast<int64_t>(m_pEditor->DoCommand(SCI_MARKERNEXT, 0, 1 << SC_MARKER_MINIMAP_UNSAVED)); line >= 0;
			line = static_cast<int64_t>(m_pEditor->DoCommand(SCI_MARKERNEXT, static_cast<WPARAM>(line + 1), 1 << SC_MARKER_MINIMAP_UNSAVED)))
			lines.push_back(line);
		m_pEditor->DoCommand(SCI_MARKERDELETEALL, SC_MARKER_MINIMAP_UNSAVED);
		for (int64_t line : lines) m_pEditor->DoCommand(SCI_MARKERADD, static_cast<WPARAM>(line), SC_MARKER_MINIMAP_SAVED);
		MarkDirty(DIRTY_MARKS);
		break;
	}
	case SCN_UPDATEUI:
	case SCN_PAINTED:
	case SCN_ZOOM:
		MarkDirty(DIRTY_VIEW);
		break;
	default:
		break;
	}
}

void CMinimapWnd::OnDocumentLoaded()
{
	m_pendingChanged.clear();
	if (m_pEditor)
	{
		m_pEditor->DoCommand(SCI_MARKERDELETEALL, SC_MARKER_MINIMAP_UNSAVED);
		m_pEditor->DoCommand(SCI_MARKERDELETEALL, SC_MARKER_MINIMAP_SAVED);
	}
	MarkDirty(DIRTY_ALL); m_nWhy |= 2;
}

void CMinimapWnd::OnSettingsChanged()
{
	++m_nSettingsGeneration;
	if (m_pEditor)
	{
		m_pEditor->DoCommand(SCI_MARKERDEFINE, SC_MARKER_MINIMAP_UNSAVED, SC_MARK_EMPTY);
		m_pEditor->DoCommand(SCI_MARKERDEFINE, SC_MARKER_MINIMAP_SAVED, SC_MARK_EMPTY);
	}
	if (!AppSettingMgr.m_bMinimapEnabled) ReleaseBuffers(); // hidden: no memory kept
	MarkDirty(DIRTY_ALL); m_nWhy |= 4;
}

void CMinimapWnd::ApplySettingsToAll()
{
	for (CMinimapWnd* p : g_all)
	{
		p->OnSettingsChanged();
		if (CEditorView* pView = DYNAMIC_DOWNCAST(CEditorView, p->GetParent())) pView->RelayoutEditor();
	}
}

void CMinimapWnd::ApplyPendingChangedLines()
{
	if (m_pendingChanged.empty() || !m_pEditor) return;
	const int64_t lines = static_cast<int64_t>(m_pEditor->DoCommand(SCI_GETLINECOUNT));
	for (const LineRange& r : m_pendingChanged)
	{
		const int64_t first = std::max<int64_t>(0, r.first);
		const int64_t last = (std::min)(lines - 1, r.last);
		auto mark = [&](int64_t line)
		{
			const int have = static_cast<int>(m_pEditor->DoCommand(SCI_MARKERGET, static_cast<WPARAM>(line)));
			if (!(have & (1 << SC_MARKER_MINIMAP_UNSAVED))) m_pEditor->DoCommand(SCI_MARKERADD, static_cast<WPARAM>(line), SC_MARKER_MINIMAP_UNSAVED);
		};
		if (last - first + 1 > MAX_CHANGED_LINES) { mark(first); mark(last); continue; }
		for (int64_t line = first; line <= last; ++line) mark(line);
	}
	m_pendingChanged.clear();
}

// reading the editor ---------------------------------------------------------------------------------------------------

void CMinimapWnd::ReadColors()
{
	for (int i = 0; i < 256; ++i) m_styleFore[i] = static_cast<COLORREF>(m_pEditor->DoCommand(SCI_STYLEGETFORE, static_cast<WPARAM>(i)));
	COLORREF back = static_cast<COLORREF>(m_pEditor->DoCommand(SCI_STYLEGETBACK, STYLE_DEFAULT));
	COLORREF fore = static_cast<COLORREF>(m_pEditor->DoCommand(SCI_STYLEGETFORE, STYLE_DEFAULT));
	back = ThemeOr(AppTheme::Role::MinimapBackground, back);
	fore = ThemeOr(AppTheme::Role::MinimapForeground, fore);
	if (AppSettingMgr.m_bMinimapCustomColors) back = AppSettingMgr.m_clrMinimapBackground;
	if (back != m_back || fore != m_fore) m_dirty |= DIRTY_ALL; m_nWhy |= 8;
	m_back = back; m_fore = fore;
	m_styleFore[STYLE_DEFAULT] = fore;
}

// the cells of one row: tabs expanded, UTF-8 decoded, wide characters two cells, long lines cut
void CMinimapWnd::ReadRow(int64_t docLine, int sub, int wraps, std::vector<Cell>& cells)
{
	cells.clear();
	const int64_t start = static_cast<int64_t>(m_pEditor->DoCommand(SCI_POSITIONFROMLINE, static_cast<WPARAM>(docLine)));
	const int64_t end = static_cast<int64_t>(m_pEditor->DoCommand(SCI_GETLINEENDPOSITION, static_cast<WPARAM>(docLine)));
	if (start < 0 || end <= start) return;
	const bool wrapped = wraps > 1;
	// unwrapped lines need at most 4 bytes per column (UTF-8)
	const int64_t want = wrapped ? std::min<int64_t>(end - start, MAX_LINE_BYTES) : std::min<int64_t>(end - start, static_cast<int64_t>(m_nMaxColumns) * 4);
	static std::vector<char> buf;
	buf.resize(static_cast<size_t>(want * 2 + 2));
	Sci_TextRange tr;
	tr.chrg.cpMin = static_cast<Sci_PositionCR>(start);
	tr.chrg.cpMax = static_cast<Sci_PositionCR>(start + want);
	tr.lpstrText = buf.data();
	m_pEditor->DoCommand(SCI_GETSTYLEDTEXT, 0, reinterpret_cast<LPARAM>(&tr));

	static std::vector<Cell> line;
	line.clear();
	const size_t limit = wrapped ? static_cast<size_t>(-1) : static_cast<size_t>(m_nMaxColumns);
	const int tab = (std::max)(1, m_nTabWidth);
	for (int64_t i = 0; i < want && line.size() < limit; )
	{
		const unsigned char c = static_cast<unsigned char>(buf[static_cast<size_t>(i * 2)]);
		const uint8_t style = static_cast<uint8_t>(buf[static_cast<size_t>(i * 2 + 1)]);
		if (c == '\t')
		{
			const int n = tab - static_cast<int>(line.size() % tab);
			for (int k = 0; k < n; ++k) line.push_back({ style, 0 });
			++i;
		}
		else if (c < 0x80)
		{
			line.push_back({ style, static_cast<uint8_t>(c > 32 && c < 127 ? c : 0) });
			++i;
		}
		else if (m_bUtf8)
		{
			int len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
			uint32_t cp = len == 4 ? (c & 0x07) : len == 3 ? (c & 0x0F) : len == 2 ? (c & 0x1F) : c;
			for (int k = 1; k < len && i + k < want; ++k) cp = (cp << 6) | (static_cast<unsigned char>(buf[static_cast<size_t>((i + k) * 2)]) & 0x3F);
			const int cols = Minimap::ColumnsOf(cp);
			for (int k = 0; k < cols; ++k) line.push_back({ style, 1 });
			i += len;
		}
		else
		{
			line.push_back({ style, 1 });
			++i;
		}
	}
	if (!wrapped) { cells.swap(line); return; }
	// a wrapped line: its rows share the columns evenly (Scintilla knows the real break points only on screen)
	const size_t per = (line.size() + wraps - 1) / wraps;
	const size_t from = per * static_cast<size_t>(sub);
	if (from >= line.size()) return;
	const size_t to = (std::min)(line.size(), (std::min)(from + per, from + static_cast<size_t>(m_nMaxColumns)));
	cells.assign(line.begin() + from, line.begin() + to);
}

// layout and drawing ----------------------------------------------------------------------------------------------------

void CMinimapWnd::ComputeLayout()
{
	CRect rc; GetClientRect(&rc);
	m_cell = Minimap::CellFor(AppSettingMgr.m_nMinimapScale, Dpi());
	m_nMaxColumns = (std::max)(20, (std::min)(400, AppSettingMgr.m_nMinimapMaxColumns));
	m_nTabWidth = static_cast<int>(m_pEditor->DoCommand(SCI_GETTABWIDTH));
	m_bWrapped = m_pEditor->DoCommand(SCI_GETWRAPMODE) != SC_WRAP_NONE;
	m_bUtf8 = m_pEditor->DoCommand(SCI_GETCODEPAGE) == SC_CP_UTF8;
	const int64_t lines = static_cast<int64_t>(m_pEditor->DoCommand(SCI_GETLINECOUNT));
	m_bBlocks = AppSettingMgr.m_nMinimapRenderMode == 1 || (AppSettingMgr.m_bMinimapAutoSimplify && lines > AppSettingMgr.m_nMinimapBlockModeLines);

	Minimap::Input in;
	in.height = rc.Height();
	in.rowHeight = m_cell.h;
	in.mode = static_cast<Minimap::SizeMode>((std::max)(0, (std::min)(2, AppSettingMgr.m_nMinimapSizeMode)));
	// rows: every display line (wrapped parts counted, folded lines not)
	in.totalRows = static_cast<int64_t>(m_pEditor->DoCommand(SCI_VISIBLEFROMDOCLINE, static_cast<WPARAM>(lines)));
	if (in.totalRows < 1) in.totalRows = 1;
	in.firstRow = static_cast<int64_t>(m_pEditor->DoCommand(SCI_GETFIRSTVISIBLELINE));
	in.rowsOnScreen = std::max<int64_t>(1, static_cast<int64_t>(m_pEditor->DoCommand(SCI_LINESONSCREEN)));
	const bool endAtLast = m_pEditor->DoCommand(SCI_GETENDATLASTLINE) != 0;
	in.maxFirstRow = endAtLast ? std::max<int64_t>(0, in.totalRows - in.rowsOnScreen) : in.totalRows - 1;
	in.minSliderHeight = Px(8);
	m_layout = Minimap::Compute(in);
}

void CMinimapWnd::RenderSpan(const Minimap::Span& span, Drawn& drawn)
{
	const int W = m_doc.w, H = m_doc.h;
	const int y0 = (std::max)(0, span.y), y1 = (std::min)(H, span.y + span.h);
	const uint32_t back = Pixel(m_back);
	for (int y = y0; y < y1; ++y) std::fill_n(m_doc.bits + static_cast<size_t>(y) * W, W, back);
	drawn.row = span.row; drawn.y = span.y; drawn.h = span.h;
	drawn.docLine = static_cast<int64_t>(m_pEditor->DoCommand(SCI_DOCLINEFROMVISIBLE, static_cast<WPARAM>(span.row)));
	const int64_t firstRow = static_cast<int64_t>(m_pEditor->DoCommand(SCI_VISIBLEFROMDOCLINE, static_cast<WPARAM>(drawn.docLine)));
	drawn.sub = static_cast<int>(std::max<int64_t>(0, span.row - firstRow));
	drawn.valid = span.y >= 0 && span.y + span.h <= H;
	++m_stats.spansDrawn;

	const int wraps = m_bWrapped ? (std::max)(1, static_cast<int>(m_pEditor->DoCommand(SCI_WRAPCOUNT, static_cast<WPARAM>(drawn.docLine)))) : 1;
	static std::vector<Cell> cells;
	ReadRow(drawn.docLine, drawn.sub, wraps, cells);
	if (cells.empty()) return;

	const int cw = m_cell.w, ch = m_cell.h;
	const int left = ContentLeft();
	const int right = W - (OnLeftSide() && AppSettingMgr.m_bMinimapShowSeparator ? Px(1) : 0);
	const bool glyphs = !m_bBlocks && span.h >= ch;
	const GlyphAtlas* atlas = glyphs ? &Atlas(m_cell) : nullptr;
	// blocks: one pixel row of space between rows when there is room
	const int blockH = (std::min)(span.h, ch) - ((std::min)(span.h, ch) >= 3 ? 1 : 0);
	for (size_t col = 0; col < cells.size(); ++col)
	{
		const Cell& cell = cells[col];
		if (!cell.glyph) continue;
		const int x = left + static_cast<int>(col) * cw;
		if (x + cw > right) break;
		const uint32_t fore = Pixel(m_styleFore[cell.style]);
		if (glyphs && cell.glyph >= 33)
		{
			const uint8_t* a = atlas->Get(cell.glyph);
			for (int dy = 0; dy < ch; ++dy)
			{
				const int y = span.y + dy;
				if (y < y0 || y >= y1) continue;
				uint32_t* row = m_doc.bits + static_cast<size_t>(y) * W + x;
				for (int dx = 0; dx < cw; ++dx)
					if (a[dy * cw + dx]) row[dx] = Blend(back, fore, a[dy * cw + dx]);
			}
		}
		else
		{
			const unsigned alpha = glyphs ? 140 : 190; // other scripts drawn as a lighter block among the glyphs
			const uint32_t color = Blend(back, fore, alpha);
			for (int dy = 0; dy < (std::max)(1, blockH); ++dy)
			{
				const int y = span.y + dy;
				if (y < y0 || y >= y1) continue;
				std::fill_n(m_doc.bits + static_cast<size_t>(y) * W + x, cw, color);
			}
		}
	}
}

// Scintilla works out code colors only for what the editor has shown; the minimap shows more of the file, so its
// rows are colored here first (up to MAX_STYLE_BYTES at a time: a longer rest gets its colors bit by bit)
void CMinimapWnd::StyleShownRows()
{
	Minimap::VisibleSpans(m_layout, m_spans);
	if (m_spans.empty()) return;
	const int64_t lastLine = static_cast<int64_t>(m_pEditor->DoCommand(SCI_DOCLINEFROMVISIBLE, static_cast<WPARAM>(m_spans.back().row)));
	const int64_t end = static_cast<int64_t>(m_pEditor->DoCommand(SCI_GETLINEENDPOSITION, static_cast<WPARAM>(lastLine)));
	const int64_t styled = static_cast<int64_t>(m_pEditor->DoCommand(SCI_GETENDSTYLED));
	if (end <= styled) return;
	m_bStyling = true; // the style notifications of this are not changes to draw again
	m_pEditor->DoCommand(SCI_COLOURISE, static_cast<WPARAM>(styled), static_cast<LPARAM>((std::min)(end, styled + MAX_STYLE_BYTES)));
	m_bStyling = false;
	if (end > styled + MAX_STYLE_BYTES) MarkDirty(DIRTY_ALL); m_nWhy |= 16; // the next part in the next update (rows drawn before it: again)
}

void CMinimapWnd::RenderDocument(bool bAll)
{
	const double t0 = Now();
	const int W = m_doc.w, H = m_doc.h;
	Minimap::VisibleSpans(m_layout, m_spans);
	std::vector<Drawn> old;
	old.swap(m_drawn);
	m_drawn.assign(m_spans.size(), Drawn());

	if (!bAll && (m_layout.rowH != m_dDrawnRowH)) { bAll = true; m_nWhy |= 1024; }
	// the content scrolled by whole pixels: move what is drawn and draw only the rows that came into view
	if (!bAll && m_layout.top != m_nDrawnTop)
	{
		const int d = m_layout.top - m_nDrawnTop;
		if (std::abs(d) >= H || m_layout.Sampled() || std::floor(m_layout.rowH) != m_layout.rowH) { bAll = true; m_nWhy |= 2048; }
		else
		{
			if (d > 0) memmove(m_doc.bits, m_doc.bits + static_cast<size_t>(d) * W, static_cast<size_t>(H - d) * W * 4);
			else memmove(m_doc.bits + static_cast<size_t>(-d) * W, m_doc.bits, static_cast<size_t>(H + d) * W * 4);
			for (Drawn& o : old) { o.y -= d; o.valid = o.valid && o.y >= 0 && o.y + o.h <= H; }
		}
	}
	if (bAll) old.clear();
	// text changes: those rows are drawn again
	if (!old.empty() && m_nDirtyLast >= m_nDirtyFirst)
	{
		std::vector<int64_t> lines(old.size());
		for (size_t i = 0; i < old.size(); ++i) lines[i] = old[i].docLine;
		std::vector<bool> dirty;
		Minimap::DirtySpans(lines, m_nDirtyFirst, m_nDirtyLast, m_bLinesChanged, dirty);
		for (size_t i = 0; i < old.size(); ++i) if (dirty[i]) old[i].valid = false;
	}
	if (bAll)
	{
		std::fill_n(m_doc.bits, static_cast<size_t>(W) * H, Pixel(m_back));
		++m_stats.fullRenders;
		m_stats.lastFullReason = m_nWhy;
	}
	else ++m_stats.partialRenders;

	size_t j = 0;
	int bottom = 0;
	for (size_t i = 0; i < m_spans.size(); ++i)
	{
		const Minimap::Span& s = m_spans[i];
		while (j < old.size() && old[j].row < s.row) ++j;
		bool reuse = false;
		if (j < old.size() && old[j].row == s.row && old[j].valid && old[j].y == s.y && old[j].h == s.h)
		{
			// the same row at the same place: still the same line (folding or wrapping may have moved it)?
			const int64_t docLine = static_cast<int64_t>(m_pEditor->DoCommand(SCI_DOCLINEFROMVISIBLE, static_cast<WPARAM>(s.row)));
			reuse = docLine == old[j].docLine;
		}
		if (reuse) m_drawn[i] = old[j];
		else RenderSpan(s, m_drawn[i]);
		bottom = (std::max)(bottom, s.y + s.h);
	}
	// below the end of the file
	if (!bAll && bottom < H) std::fill_n(m_doc.bits + static_cast<size_t>((std::max)(0, bottom)) * W, static_cast<size_t>(H - (std::max)(0, bottom)) * W, Pixel(m_back));
	m_nDrawnTop = m_layout.top;
	m_dDrawnRowH = m_layout.rowH;
	m_nDirtyFirst = 0; m_nDirtyLast = -1; m_bLinesChanged = false;
	m_nWhy = 0;
	m_stats.lastRenderMs = Now() - t0;
}

void CMinimapWnd::CollectMarks()
{
	m_cellMarks.clear();
	m_rowMarks.assign(m_spans.size(), 0);
	if (!m_pEditor) return;
	const bool search = AppSettingMgr.m_bMinimapShowSearch != FALSE, spelling = AppSettingMgr.m_bMinimapShowDiagnostics != FALSE;
	const bool bookmarks = AppSettingMgr.m_bMinimapShowBookmarks != FALSE, changed = AppSettingMgr.m_bMinimapShowModified != FALSE;
	const int markerMask = (bookmarks ? 1 << SC_MARKER_BOOKMARK : 0) | (changed ? (1 << SC_MARKER_MINIMAP_UNSAVED) | (1 << SC_MARKER_MINIMAP_SAVED) : 0);

	// the drawn rows
	for (size_t i = 0; i < m_spans.size(); ++i)
	{
		const int64_t line = m_drawn[i].docLine;
		if (line < 0) continue;
		const int have = markerMask ? static_cast<int>(m_pEditor->DoCommand(SCI_MARKERGET, static_cast<WPARAM>(line))) & markerMask : 0;
		m_rowMarks[i] = static_cast<uint8_t>(((have & (1 << SC_MARKER_BOOKMARK)) ? 1 : 0) | ((have & (1 << SC_MARKER_MINIMAP_UNSAVED)) ? 2 : 0) | ((have & (1 << SC_MARKER_MINIMAP_SAVED)) ? 4 : 0));
	}
	// the cells of search matches and spelling marks in the drawn rows
	auto cellRuns = [&](int indicator, Mark mark)
	{
		static std::vector<Cell> cells;
		for (size_t i = 0; i < m_spans.size(); ++i)
		{
			const Drawn& d = m_drawn[i];
			if (d.docLine < 0) continue;
			const int64_t start = static_cast<int64_t>(m_pEditor->DoCommand(SCI_POSITIONFROMLINE, static_cast<WPARAM>(d.docLine)));
			const int64_t end = static_cast<int64_t>(m_pEditor->DoCommand(SCI_GETLINEENDPOSITION, static_cast<WPARAM>(d.docLine)));
			int64_t pos = start;
			int guard = 0;
			while (pos < end && guard++ < 256)
			{
				const bool on = m_pEditor->DoCommand(SCI_INDICATORVALUEAT, indicator, static_cast<LPARAM>(pos)) != 0;
				int64_t next = static_cast<int64_t>(m_pEditor->DoCommand(SCI_INDICATOREND, indicator, static_cast<LPARAM>(pos)));
				if (next <= pos || next > end) next = end;
				if (on)
				{
					// columns of the run: the row's text up to it, measured like ReadRow does (no tabs or wide
					// characters in the run itself are expected to matter for a mark one cell high)
					const int64_t c0 = static_cast<int64_t>(m_pEditor->DoCommand(SCI_COUNTCHARACTERS, static_cast<WPARAM>(start), static_cast<LPARAM>(pos)));
					const int64_t c1 = static_cast<int64_t>(m_pEditor->DoCommand(SCI_COUNTCHARACTERS, static_cast<WPARAM>(start), static_cast<LPARAM>(next)));
					int64_t from = c0, to = c1;
					if (m_bWrapped)
					{
						const int wraps = (std::max)(1, static_cast<int>(m_pEditor->DoCommand(SCI_WRAPCOUNT, static_cast<WPARAM>(d.docLine))));
						const int64_t chars = static_cast<int64_t>(m_pEditor->DoCommand(SCI_COUNTCHARACTERS, static_cast<WPARAM>(start), static_cast<LPARAM>(end)));
						const int64_t per = std::max<int64_t>(1, (chars + wraps - 1) / wraps);
						from -= per * d.sub; to -= per * d.sub;
						if (to <= 0 || from >= per) { pos = next; continue; }
						from = std::max<int64_t>(0, from); to = (std::min)(per, to);
					}
					if (from < m_nMaxColumns) m_cellMarks.push_back({ static_cast<int>(i), static_cast<int>(from), static_cast<int>(std::min<int64_t>(to, m_nMaxColumns)), mark });
				}
				pos = next;
			}
		}
	};
	if (search) cellRuns(INDIC_HIGHLIGHT_GENERAL, Mark::Search);
	if (spelling) cellRuns(INDIC_SPELL_CHECKER, Mark::Diagnostic);

}

void CMinimapWnd::Compose()
{
	const double t0 = Now();
	::GdiFlush();
	const int W = m_out.w, H = m_out.h;
	memcpy(m_out.bits, m_doc.bits, static_cast<size_t>(W) * H * 4);
	const bool custom = AppSettingMgr.m_bMinimapCustomColors != FALSE;
	auto fill = [&](int x0, int x1, int y0, int y1, uint32_t color, unsigned alpha)
	{
		x0 = (std::max)(0, x0); x1 = (std::min)(W, x1); y0 = (std::max)(0, y0); y1 = (std::min)(H, y1);
		for (int y = y0; y < y1; ++y)
		{
			uint32_t* p = m_out.bits + static_cast<size_t>(y) * W;
			if (alpha >= 255) std::fill(p + x0, p + x1, color);
			else for (int x = x0; x < x1; ++x) p[x] = Blend(p[x], color, alpha);
		}
	};
	const bool left = OnLeftSide();
	const int sep = AppSettingMgr.m_bMinimapShowSeparator ? Px(1) : 0;
	const int innerL = left ? 0 : sep, innerR = left ? W - sep : W;
	const int contentL = ContentLeft();
	const uint32_t cSearch = Pixel(THEME_COLOR(MinimapSearch)), cBookmark = Pixel(THEME_COLOR(MinimapBookmark));
	const uint32_t cModified = Pixel(THEME_COLOR(MinimapModified)), cSaved = Pixel(THEME_COLOR(MinimapSaved)), cDiag = Pixel(THEME_COLOR(MinimapDiagnostic));

	// markers on the drawn rows: bookmarks shade the row, changes get a bar at the start, matches shade their cells
	for (size_t i = 0; i < m_spans.size() && i < m_rowMarks.size(); ++i)
	{
		const Minimap::Span& s = m_spans[i];
		const uint8_t m = m_rowMarks[i];
		if (m & 1) fill(innerL, innerR, s.y, s.y + s.h, cBookmark, 80);
		if (m & 2) fill(innerL, innerL + Px(2), s.y, s.y + s.h, cModified, 255);
		else if (m & 4) fill(innerL, innerL + Px(2), s.y, s.y + s.h, cSaved, 255);
	}
	for (const CellMark& c : m_cellMarks)
	{
		const Minimap::Span& s = m_spans[static_cast<size_t>(c.span)];
		const int x0 = contentL + c.col0 * m_cell.w, x1 = (std::min)(innerR, contentL + (std::max)(c.col1, c.col0 + 1) * m_cell.w);
		const int h = (std::max)(s.h, m_layout.Sampled() ? 1 : 2);
		fill(x0, x1, s.y, s.y + h, c.mark == Mark::Search ? cSearch : cDiag, 150);
	}

	// the visible area
	const bool slider = AppSettingMgr.m_nMinimapViewportVisibility == 0 || m_bHover || m_bDragging;
	if (slider)
	{
		// the theme's color when it gives one; otherwise the editor's text color, which always stands out on the
		// editor background (an application theme's text color may not: a light theme can have a dark editor)
		const AppTheme::Role role = (m_bHover || m_bDragging) ? AppTheme::Role::MinimapViewportHover : AppTheme::Role::MinimapViewport;
		const COLORREF base = custom ? AppSettingMgr.m_clrMinimapViewport : ThemeOr(role, ThemeOr(AppTheme::Role::MinimapViewport, m_fore));
		unsigned alpha = static_cast<unsigned>((std::max)(5, (std::min)(80, AppSettingMgr.m_nMinimapViewportOpacity)) * 255 / 100);
		if (m_bDragging) alpha = (std::min)(255u, alpha + 40); else if (m_bHover) alpha = (std::min)(255u, alpha + 20);
		const int y0 = static_cast<int>(std::floor(m_layout.sliderY)), y1 = static_cast<int>(std::ceil(m_layout.sliderY + m_layout.sliderH));
		fill(innerL, innerR, y0, y1, Pixel(base), alpha);
		if (AppSettingMgr.m_bMinimapViewportBorder)
		{
			const uint32_t b = Pixel(custom ? AppSettingMgr.m_clrMinimapViewportBorder : THEME_COLOR(MinimapViewportBorder));
			const int t = Px(1);
			fill(innerL, innerR, y0, y0 + t, b, 255); fill(innerL, innerR, y1 - t, y1, b, 255);
			fill(innerL, innerL + t, y0, y1, b, 255); fill(innerR - t, innerR, y0, y1, b, 255);
		}
	}

	// the separator and the marker strip
	if (sep)
	{
		const uint32_t c = Pixel(custom ? AppSettingMgr.m_clrMinimapSeparator : THEME_COLOR(MinimapSeparator));
		if (left) fill(W - sep, W, 0, H, c, 255); else fill(0, sep, 0, H, c, 255);
	}
	// the line under the mouse
	if (m_bHover && !m_bDragging && AppSettingMgr.m_bMinimapShowHoverLine && m_nHoverLine >= 0 && m_nHoverY >= 0)
	{
		if (!m_hLabelFont || m_nLabelFontDpi != Dpi())
		{
			if (m_hLabelFont) ::DeleteObject(m_hLabelFont);
			m_nLabelFontDpi = Dpi();
			m_hLabelFont = ::CreateFont(-::MulDiv(9, m_nLabelFontDpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
				CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, _T("Segoe UI"));
		}
		CString text; text = Loc::F("editor.line_2", L"Line {1}", m_nHoverLine + 1);
		HGDIOBJ oldFont = ::SelectObject(m_out.dc, m_hLabelFont);
		SIZE sz = {};
		::GetTextExtentPoint32(m_out.dc, text, text.GetLength(), &sz);
		const int pad = Px(4);
		RECT box = { innerL + Px(2), m_nHoverY - sz.cy - pad * 2, innerL + Px(2) + sz.cx + pad * 2, m_nHoverY - pad / 2 };
		if (box.top < 0) { box.top = m_nHoverY + pad; box.bottom = box.top + sz.cy + pad * 2; } // no room above the mouse: below it
		if (box.right > innerR) { const int dx = box.right - innerR; box.left -= dx; box.right -= dx; }
		::GdiFlush();
		fill(box.left, box.right, box.top, box.bottom, Pixel(THEME_COLOR(TooltipBorder)), 255);
		fill(box.left + 1, box.right - 1, box.top + 1, box.bottom - 1, Pixel(THEME_COLOR(TooltipBackground)), 255);
		::SetBkMode(m_out.dc, TRANSPARENT);
		::SetTextColor(m_out.dc, THEME_COLOR(TooltipForeground));
		::TextOut(m_out.dc, box.left + pad, box.top + pad, text, text.GetLength());
		::SelectObject(m_out.dc, oldFont);
		::GdiFlush();
	}
	++m_stats.composes;
	m_stats.lastComposeMs = Now() - t0;
}

void CMinimapWnd::Update()
{
	if (!IsShown()) return; // hidden (another tab): what changed is drawn when it is shown again
	const double t0 = Now();
	ApplyPendingChangedLines();
	CRect rc; GetClientRect(&rc);
	if (rc.Width() <= 0 || rc.Height() <= 0) return;
	UseBuffers();
	if (!m_doc.Ensure(rc.Width(), rc.Height()) || !m_out.Ensure(rc.Width(), rc.Height())) return;

	const Minimap::Layout before = m_layout;
	ReadColors();
	ComputeLayout();
	const unsigned theme = ThemeMgr.Generation();
	if (theme != m_nThemeGeneration || m_nSettingsGeneration != m_nDrawnSettingsGeneration || m_drawn.empty())
	{
		m_dirty |= DIRTY_ALL;
		m_nWhy |= (theme != m_nThemeGeneration ? 32 : 0) | (m_nSettingsGeneration != m_nDrawnSettingsGeneration ? 64 : 0) | (m_drawn.empty() ? 128 : 0);
	}
	m_nThemeGeneration = theme;
	m_nDrawnSettingsGeneration = m_nSettingsGeneration;

	// only a repaint of the editor: is anything different?
	const bool sameView = before.totalRows == m_layout.totalRows && before.firstRow == m_layout.firstRow &&
		before.rowsOnScreen == m_layout.rowsOnScreen && before.height == m_layout.height && before.top == m_layout.top && before.rowH == m_layout.rowH;
	if (m_dirty == DIRTY_VIEW && sameView) { m_dirty = 0; return; }

	const bool all = (m_dirty & DIRTY_ALL) != 0;
	const bool redraw = all || (m_dirty & DIRTY_TEXT) || !sameView;
	if (redraw)
	{
		StyleShownRows();
		RenderDocument(all);
	}
	if (redraw || (m_dirty & DIRTY_MARKS)) CollectMarks();
	Compose();
	m_dirty = 0;
	Invalidate(FALSE);
	const double ms = Now() - t0;
	++m_stats.updates;
	m_stats.totalUpdateMs += ms;
	m_stats.maxUpdateMs = (std::max)(m_stats.maxUpdateMs, ms);
}

void CMinimapWnd::OnPaint()
{
	CPaintDC dc(this);
	CRect rc; GetClientRect(&rc);
	if (m_out.bitmap && m_out.w == rc.Width() && m_out.h == rc.Height())
	{
		::BitBlt(dc.m_hDC, 0, 0, m_out.w, m_out.h, m_out.dc, 0, 0, SRCCOPY);
		// changes that came while the tab was covered: drawn now (the old picture is shown until then)
		if (m_dirty) MarkDirty(0);
	}
	else
	{
		dc.FillSolidRect(rc, m_back);
		MarkDirty(DIRTY_ALL); m_nWhy |= 256;
	}
}

BOOL CMinimapWnd::OnEraseBkgnd(CDC*)
{
	return TRUE; // everything is painted from the bitmap: no flicker
}

void CMinimapWnd::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	MarkDirty(DIRTY_ALL); m_nWhy |= 512;
}

// mouse -------------------------------------------------------------------------------------------------------------

void CMinimapWnd::SetEditorFirstRow(int64_t row)
{
	if (!m_pEditor) return;
	m_pEditor->DoCommand(SCI_SETFIRSTVISIBLELINE, static_cast<WPARAM>(row)); // scrolls only: the cursor and selection stay
	m_dirty |= DIRTY_VIEW;
	Update();
	UpdateWindow();
}

void CMinimapWnd::OnLButtonDown(UINT nFlags, CPoint point)
{
	CWnd::OnLButtonDown(nFlags, point);
	if (!m_pEditor) return;
	ComputeLayout();
	if (!Minimap::InSlider(m_layout, point.y))
	{
		const int64_t first = Minimap::FirstRowForClick(m_layout, point.y, static_cast<Minimap::ClickAction>(AppSettingMgr.m_nMinimapClickAction == 1 ? 1 : 0));
		SetEditorFirstRow(first);
	}
	// the press goes on as a drag of the visible area
	ComputeLayout();
	m_pressLayout = m_layout;
	m_nPressY = point.y;
	m_nPressFirst = m_layout.firstRow;
	m_bDragging = true;
	SetCapture();
	m_dirty |= DIRTY_VIEW;
	Compose();
	Invalidate(FALSE);
}

void CMinimapWnd::OnMouseMove(UINT nFlags, CPoint point)
{
	CWnd::OnMouseMove(nFlags, point);
	if (m_bDragging)
	{
		SetEditorFirstRow(Minimap::FirstRowForDrag(m_pressLayout, m_nPressFirst, static_cast<double>(point.y - m_nPressY)));
		return;
	}
	if (!m_bTracking)
	{
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
		m_bTracking = ::TrackMouseEvent(&tme) != FALSE;
	}
	const bool wasHover = m_bHover;
	m_bHover = true;
	int64_t line = -1;
	if (AppSettingMgr.m_bMinimapShowHoverLine && m_pEditor && m_layout.height > 0)
	{
		const int64_t row = static_cast<int64_t>(Minimap::RowAtY(m_layout, point.y));
		line = static_cast<int64_t>(m_pEditor->DoCommand(SCI_DOCLINEFROMVISIBLE, static_cast<WPARAM>(row)));
	}
	// drawn again only when what is shown changes (not for every mouse move)
	if (!wasHover || line != m_nHoverLine)
	{
		m_nHoverLine = line;
		m_nHoverY = point.y;
		if (m_out.bitmap && m_doc.bitmap) { Compose(); Invalidate(FALSE); }
	}
}

LRESULT CMinimapWnd::OnMouseLeave(WPARAM, LPARAM)
{
	m_bTracking = false;
	m_bHover = false;
	m_nHoverLine = -1;
	if (m_out.bitmap && m_doc.bitmap) { Compose(); Invalidate(FALSE); }
	return 0;
}

void CMinimapWnd::EndPress()
{
	m_bDragging = false;
	if (m_out.bitmap && m_doc.bitmap) { Compose(); Invalidate(FALSE); }
	if (m_pEditor && ::IsWindow(m_pEditor->GetSafeHwnd())) m_pEditor->SetFocus(); // typing goes on in the text
}

void CMinimapWnd::OnLButtonUp(UINT nFlags, CPoint point)
{
	CWnd::OnLButtonUp(nFlags, point);
	if (GetCapture() == this) ::ReleaseCapture(); // OnCaptureChanged ends the press
	else EndPress();
}

void CMinimapWnd::OnCaptureChanged(CWnd* pWnd)
{
	// mouse button released, or the capture taken away (another window, a dialog): the press ends where it is
	if (m_bDragging) EndPress();
	CWnd::OnCaptureChanged(pWnd);
}

BOOL CMinimapWnd::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	// the editor scrolls as it does for its own wheel (its scrolling settings apply)
	if (m_pEditor) return static_cast<BOOL>(m_pEditor->SendMessage(WM_MOUSEWHEEL, MAKEWPARAM(nFlags, zDelta), MAKELPARAM(pt.x, pt.y)) == 0);
	return FALSE;
}

void CMinimapWnd::OnMouseHWheel(UINT nFlags, short zDelta, CPoint pt)
{
	if (m_pEditor) m_pEditor->SendMessage(WM_MOUSEHWHEEL, MAKEWPARAM(nFlags, zDelta), MAKELPARAM(pt.x, pt.y));
}

int CMinimapWnd::OnMouseActivate(CWnd* pDesktopWnd, UINT nHitTest, UINT message)
{
	// the view and its frame become active as for a click in the text (the right document for the commands)
	return CWnd::OnMouseActivate(pDesktopWnd, nHitTest, message);
}

void CMinimapWnd::OnContextMenu(CWnd*, CPoint point)
{
	CMenu menu;
	if (!menu.CreatePopupMenu()) return;
	const bool blocks = AppSettingMgr.m_nMinimapRenderMode == 1;
	menu.AppendMenu(MF_STRING, ID_VIEW_MINIMAP, Loc::T("editor.hide_minimap", L"&Hide Minimap"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ID_MINIMAP_CHARACTERS, Loc::T("editor.characters", L"&Characters"));
	menu.AppendMenu(MF_STRING, ID_MINIMAP_BLOCKS, Loc::T("editor.blocks", L"&Blocks"));
	menu.CheckMenuRadioItem(ID_MINIMAP_CHARACTERS, ID_MINIMAP_BLOCKS, blocks ? ID_MINIMAP_BLOCKS : ID_MINIMAP_CHARACTERS, MF_BYCOMMAND);
	menu.AppendMenu(MF_SEPARATOR);
	if (OnLeftSide()) menu.AppendMenu(MF_STRING, ID_MINIMAP_MOVE_RIGHT, Loc::T("editor.move_to_right", L"Move to &Right"));
	else menu.AppendMenu(MF_STRING, ID_MINIMAP_MOVE_LEFT, Loc::T("editor.move_to_left", L"Move to &Left"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ID_VIEW_MINIMAP_SETTINGS, Loc::T("editor.minimap_settings", L"Minimap &Settings..."));
	IconMgr.ApplyToMenu(menu.GetSafeHmenu());
	if (point.x == -1 && point.y == -1) { CRect rc; GetWindowRect(&rc); point = rc.TopLeft(); }
	// the main frame runs the commands (they change settings of every minimap)
	menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, point.x, point.y, AfxGetMainWnd());
}

// test hook -----------------------------------------------------------------------------------------------------------
// "VinaText.Test.Minimap" sent to a minimap: wParam is the question, lParam its argument. The navigation questions run
// the same code as the mouse (press, move, release), without any input.
LRESULT CMinimapWnd::OnTestMessage(WPARAM wParam, LPARAM lParam)
{
	switch (wParam)
	{
	case 0: return IsShown() ? 1 : 0;
	case 1: return static_cast<LRESULT>(m_stats.fullRenders);
	case 2: return static_cast<LRESULT>(m_stats.partialRenders);
	case 3: return static_cast<LRESULT>(m_stats.spansDrawn);
	case 4: return static_cast<LRESULT>(m_stats.updates);
	case 5: return static_cast<LRESULT>(m_stats.lastRenderMs * 1000);
	case 6: return static_cast<LRESULT>(m_stats.maxUpdateMs * 1000);
	case 7: return static_cast<LRESULT>(m_stats.totalUpdateMs * 1000);
	case 8: return static_cast<LRESULT>(std::lround(m_layout.sliderY));
	case 9: return static_cast<LRESULT>(std::lround(m_layout.sliderH));
	case 10: return static_cast<LRESULT>(std::lround(m_layout.rowH * 1000));
	case 11: return static_cast<LRESULT>(m_layout.top);
	case 12: return static_cast<LRESULT>(m_layout.totalRows);
	case 13: return static_cast<LRESULT>(m_layout.firstRow);
	case 14: return static_cast<LRESULT>(m_stats.composes);
	case 15: return static_cast<LRESULT>(m_stats.lastComposeMs * 1000);
	case 16: return m_bBlocks ? 1 : 0;
	case 18: return static_cast<LRESULT>(m_cellMarks.size());
	case 19: { int n = 0; for (uint8_t m : m_rowMarks) n += m ? 1 : 0; return n; }
	case 20: case 21:
	{
		// press at y (20: and release: a click; 21: keep pressing)
		const CPoint p(ContentLeft() + Px(10), static_cast<int>(lParam));
		OnLButtonDown(MK_LBUTTON, p);
		if (wParam == 20) { if (GetCapture() == this) ::ReleaseCapture(); else EndPress(); }
		return static_cast<LRESULT>(m_pEditor->DoCommand(SCI_GETFIRSTVISIBLELINE));
	}
	case 22: OnMouseMove(MK_LBUTTON, CPoint(ContentLeft() + Px(10), static_cast<int>(lParam))); return static_cast<LRESULT>(m_pEditor->DoCommand(SCI_GETFIRSTVISIBLELINE));
	case 23: if (GetCapture() == this) ::ReleaseCapture(); else EndPress(); return static_cast<LRESULT>(m_pEditor->DoCommand(SCI_GETFIRSTVISIBLELINE));
	case 24: OnMouseMove(0, CPoint(ContentLeft() + Px(10), static_cast<int>(lParam))); return static_cast<LRESULT>(m_nHoverLine);
	case 25: return OnMouseLeave(0, 0);
	case 30: if (m_bPosted) { m_bPosted = false; } Update(); return 1;
	case 31: return static_cast<LRESULT>((static_cast<int64_t>(m_doc.w) * m_doc.h + static_cast<int64_t>(m_out.w) * m_out.h) * 4);
	case 32:
	{
		const int x = LOWORD(lParam), y = HIWORD(lParam);
		if (!m_out.bits || x >= m_out.w || y >= m_out.h) return -1;
		const uint32_t p = m_out.bits[static_cast<size_t>(y) * m_out.w + x];
		return RGB((p >> 16) & 0xFF, (p >> 8) & 0xFF, p & 0xFF);
	}
	case 33: return static_cast<LRESULT>(g_recent.size());
	case 34: return static_cast<LRESULT>(g_all.size());
	case 35: return static_cast<LRESULT>(m_spans.size());
	case 36: return static_cast<LRESULT>(m_stats.lastFullReason);
	case 40: m_stats = Stats(); return 1;
	default: return 0;
	}
}
