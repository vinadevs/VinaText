/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Office document tab, Excel part: a virtualized grid. Only the visible cells are painted; rows and cells are
// stored sparsely (OfficeExcel). Values are the ones stored in the file: nothing is calculated.

#include "stdafx.h"
#include "ResourceText.h"
#include "Messages.h"
#include "Log.h"
#include "OfficeDoc.h"
#include "OfficeView.h"
#include "OfficeViewCommon.h"
#include "AppSettings.h"

#include <algorithm>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using namespace OfficeViewCommon;
using namespace Office::Excel;

namespace
{
	constexpr uint32_t GRID_ROWS = 1048576, GRID_COLS = 16384;
	constexpr size_t MAX_CACHED_SHEETS = 6;
	constexpr uint64_t MAX_CACHED_CELLS = 8ull * 1000 * 1000;
	constexpr COLORREF CELL_BACK = RGB(255, 255, 255);
	constexpr COLORREF GRID_LINE = RGB(218, 220, 224);

	COLORREF HeaderBack() { return THEME_COLOR(PanelBackground); }
	COLORREF HeaderText() { return THEME_COLOR(ForegroundSecondary); }
	COLORREF HeaderLine() { return THEME_COLOR(Border); }
	COLORREF HeaderSelected() { return AppTheme::Mix(THEME_COLOR(PanelBackground), THEME_COLOR(Accent), 22); }
	COLORREF HeaderSelectedText() { return IsDark() ? AppTheme::Mix(THEME_COLOR(Accent), RGB(255, 255, 255), 45) : THEME_COLOR(Accent); }
	COLORREF FrozenLine() { return RGB(150, 150, 150); }

	bool Intersects(const Range& m, uint32_t r0, uint32_t r1, uint32_t c0, uint32_t c1)   // [r0, r1) x [c0, c1)
	{
		return m.r1 < r1 && m.r2 >= r0 && m.c1 < c1 && m.c2 >= c0;
	}

	bool IsEmptyCell(const Cell* c) { return !c || c->type == CellType::Empty; }

	std::wstring TsvField(const std::wstring& s)
	{
		if (s.find_first_of(L"\t\r\n\"") == std::wstring::npos) return s;
		std::wstring out = L"\"";
		for (wchar_t c : s) { if (c == L'"') out += L"\"\""; else out += c; }
		return out + L"\"";
	}
}

// ================================================================================================ windows

BEGIN_MESSAGE_MAP(COfficeGrid, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_VSCROLL()
	ON_WM_HSCROLL()
	ON_WM_MOUSEWHEEL()
	ON_WM_MOUSEHWHEEL()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_LBUTTONDBLCLK()
	ON_WM_MOUSEMOVE()
	ON_WM_KEYDOWN()
	ON_WM_GETDLGCODE()
	ON_WM_CONTEXTMENU()
	ON_WM_TIMER()
	ON_WM_SETFOCUS()
	ON_WM_KILLFOCUS()
END_MESSAGE_MAP()

void COfficeGrid::OnPaint()
{
	CPaintDC paint(this);
	CRect rc;
	GetClientRect(&rc);
	if (rc.IsRectEmpty()) return;
	CDC dc;
	dc.CreateCompatibleDC(&paint);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&paint, rc.Width(), rc.Height());
	CBitmap* pOld = dc.SelectObject(&bmp);
	m_pView->PaintGrid(dc, rc);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOld);
}

void COfficeGrid::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	m_pView->UpdateGridScrollBars();
	if (m_pView->m_bInitialScroll) m_pView->ApplyInitialScroll();   // the first size was not the final one (layout)
	else m_pView->SetGridScroll(m_pView->m_nScrollX, m_pView->m_nScrollY);
}

void COfficeGrid::OnVScroll(UINT nSBCode, UINT, CScrollBar*)
{
	COfficeView& v = *m_pView;
	if (!v.m_sheet) return;
	const CRect vp = v.GridViewport();
	const uint32_t fr = (std::min)(v.m_sheet->frozenRows, v.m_nExtentRows);
	const long long frozenH = v.RowY(fr);
	const int page = (std::max)(1, static_cast<int>(vp.Height() - frozenH));
	const uint32_t top = v.RowAt(frozenH + v.m_nScrollY);
	long long y = v.m_nScrollY;
	SCROLLINFO si = { sizeof(si), SIF_TRACKPOS };
	switch (nSBCode)
	{
	case SB_LINEUP: y = v.RowY(top > fr ? top - 1 : fr) - frozenH; break;
	case SB_LINEDOWN: v.EnsureExtent(top + 2 + static_cast<uint32_t>(page / (std::max)(1, v.m_nDefaultRow)), 0); y = v.RowY(top + 1) - frozenH; break;
	case SB_PAGEUP: y -= page; break;
	case SB_PAGEDOWN: y += page; break;
	case SB_TOP: y = 0; break;
	case SB_BOTTOM: y = LLONG_MAX / 4; break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: GetScrollInfo(SB_VERT, &si); y = si.nTrackPos; break;
	default: return;
	}
	v.m_bInitialScroll = false;
	v.SetGridScroll(v.m_nScrollX, static_cast<int>((std::min)(y, static_cast<long long>(INT_MAX / 2))));
}

void COfficeGrid::OnHScroll(UINT nSBCode, UINT, CScrollBar*)
{
	COfficeView& v = *m_pView;
	if (!v.m_sheet) return;
	const CRect vp = v.GridViewport();
	const uint32_t fc = (std::min)(v.m_sheet->frozenCols, v.m_nExtentCols);
	const int frozenW = v.ColX(fc);
	const int page = (std::max)(1, vp.Width() - frozenW);
	const uint32_t left = v.ColAt(frozenW + v.m_nScrollX);
	int x = v.m_nScrollX;
	SCROLLINFO si = { sizeof(si), SIF_TRACKPOS };
	switch (nSBCode)
	{
	case SB_LINELEFT: x = v.ColX(left > fc ? left - 1 : fc) - frozenW; break;
	case SB_LINERIGHT: v.EnsureExtent(0, left + 2 + static_cast<uint32_t>(page / 64)); x = v.ColX(left + 1) - frozenW; break;
	case SB_PAGELEFT: x -= page; break;
	case SB_PAGERIGHT: x += page; break;
	case SB_LEFT: x = 0; break;
	case SB_RIGHT: x = INT_MAX / 2; break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: GetScrollInfo(SB_HORZ, &si); x = si.nTrackPos; break;
	default: return;
	}
	v.m_bInitialScroll = false;
	v.SetGridScroll(x, v.m_nScrollY);
}

BOOL COfficeGrid::OnMouseWheel(UINT nFlags, short zDelta, CPoint)
{
	COfficeView& v = *m_pView;
	if (!v.m_sheet) return TRUE;
	if (nFlags & MK_CONTROL) { v.Zoom(zDelta > 0 ? 1 : -1); return TRUE; }
	v.m_bInitialScroll = false;
	UINT lines = 3;
	::SystemParametersInfo(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
	if (lines == 0) return TRUE;
	const int notches = zDelta / WHEEL_DELTA != 0 ? zDelta / WHEEL_DELTA : (zDelta > 0 ? 1 : -1);
	if (nFlags & MK_SHIFT)
	{
		v.SetGridScroll(v.m_nScrollX - notches * 3 * static_cast<int>(64 * v.m_excelZoom * v.m_dpi), v.m_nScrollY);
		return TRUE;
	}
	const uint32_t fr = (std::min)(v.m_sheet->frozenRows, v.m_nExtentRows);
	const long long frozenH = v.RowY(fr);
	const uint32_t top = v.RowAt(frozenH + v.m_nScrollY);
	const long long target = static_cast<long long>(top) - static_cast<long long>(notches) * (lines == WHEEL_PAGESCROLL ? 30 : lines);
	const uint32_t row = static_cast<uint32_t>((std::max)(static_cast<long long>(fr), (std::min)(target, static_cast<long long>(GRID_ROWS - 1))));
	v.EnsureExtent(row + 100, 0);
	v.SetGridScroll(v.m_nScrollX, static_cast<int>((std::min)(v.RowY(row) - frozenH, static_cast<long long>(INT_MAX / 2))));
	return TRUE;
}

void COfficeGrid::OnMouseHWheel(UINT, short zDelta, CPoint)
{
	COfficeView& v = *m_pView;
	v.m_bInitialScroll = false;
	v.SetGridScroll(v.m_nScrollX + zDelta * static_cast<int>(64 * v.m_excelZoom * v.m_dpi) / WHEEL_DELTA, v.m_nScrollY);
}

void COfficeGrid::OnLButtonDown(UINT nFlags, CPoint pt)
{
	SetFocus();
	COfficeView& v = *m_pView;
	if (!v.m_sheet) return;
	// headers: whole rows, whole columns, everything
	if (pt.x < v.m_nHeaderW && pt.y < v.m_nHeaderH) { v.OnEditSelectAll(); return; }
	if (pt.y < v.m_nHeaderH || pt.x < v.m_nHeaderW)
	{
		uint32_t row = 0, col = 0;
		CPoint probe(pt.x < v.m_nHeaderW ? v.m_nHeaderW : pt.x, pt.y < v.m_nHeaderH ? v.m_nHeaderH : pt.y);
		if (!v.CellAtPoint(probe, row, col)) return;
		if (pt.y < v.m_nHeaderH) v.SelectRange(0, col, GRID_ROWS - 1, col, false);
		else v.SelectRange(row, 0, row, GRID_COLS - 1, false);
		return;
	}
	uint32_t row = 0, col = 0;
	if (!v.CellAtPoint(pt, row, col)) return;
	if ((nFlags & MK_CONTROL) && v.m_sheet->LinkAt(row, col))
	{
		v.SelectCell(row, col, false);
		v.OpenCellLink(row, col);
		return;
	}
	v.SelectCell(row, col, (nFlags & MK_SHIFT) != 0);
	v.m_bSelecting = true;
	SetCapture();
	SetTimer(TIMER_GRID_SCROLL, 60, nullptr);
}

void COfficeGrid::OnLButtonUp(UINT, CPoint)
{
	if (m_pView->m_bSelecting)
	{
		m_pView->m_bSelecting = false;
		KillTimer(TIMER_GRID_SCROLL);
		if (GetCapture() == this) ReleaseCapture();
	}
}

void COfficeGrid::OnLButtonDblClk(UINT, CPoint pt)
{
	COfficeView& v = *m_pView;
	uint32_t row = 0, col = 0;
	if (v.m_sheet && pt.x >= v.m_nHeaderW && pt.y >= v.m_nHeaderH && v.CellAtPoint(pt, row, col) && v.m_sheet->LinkAt(row, col)) v.OpenCellLink(row, col);
}

void COfficeGrid::OnMouseMove(UINT, CPoint pt)
{
	COfficeView& v = *m_pView;
	if (!v.m_sheet) return;
	if (v.m_bSelecting)
	{
		CRect rc;
		GetClientRect(&rc);
		CPoint p((std::max)(static_cast<LONG>(v.m_nHeaderW), (std::min)(pt.x, rc.right - 1)), (std::max)(static_cast<LONG>(v.m_nHeaderH), (std::min)(pt.y, rc.bottom - 1)));
		uint32_t row = 0, col = 0;
		if (v.CellAtPoint(p, row, col) && (row != v.m_selRow || col != v.m_selCol)) v.SelectCell(row, col, true);
		return;
	}
	uint32_t row = 0, col = 0;
	const bool bLink = pt.x >= v.m_nHeaderW && pt.y >= v.m_nHeaderH && v.CellAtPoint(pt, row, col) && v.m_sheet->LinkAt(row, col);
	::SetCursor(::LoadCursor(nullptr, bLink && (::GetKeyState(VK_CONTROL) & 0x8000) ? IDC_HAND : IDC_ARROW));
}

void COfficeGrid::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent != TIMER_GRID_SCROLL) { CWnd::OnTimer(nIDEvent); return; }
	// dragging a selection beyond the edge scrolls
	COfficeView& v = *m_pView;
	if (!v.m_bSelecting || !v.m_sheet) { KillTimer(TIMER_GRID_SCROLL); return; }
	CPoint pt;
	::GetCursorPos(&pt);
	ScreenToClient(&pt);
	CRect rc;
	GetClientRect(&rc);
	const int step = static_cast<int>(20 * v.m_dpi);
	int dx = 0, dy = 0;
	if (pt.y >= rc.bottom) dy = step; else if (pt.y < v.m_nHeaderH) dy = -step;
	if (pt.x >= rc.right) dx = step; else if (pt.x < v.m_nHeaderW) dx = -step;
	if (!dx && !dy) return;
	if (dy > 0) v.EnsureExtent(v.m_selRow + 50, 0);
	if (dx > 0) v.EnsureExtent(0, v.m_selCol + 5);
	v.SetGridScroll(v.m_nScrollX + dx, v.m_nScrollY + dy);
	OnMouseMove(0, pt);
}

void COfficeGrid::OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	COfficeView& v = *m_pView;
	if (!v.m_sheet) return;
	const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
	const bool bShift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
	const CRect vp = v.GridViewport();
	const int pageRows = (std::max)(1, vp.Height() / (std::max)(1, v.m_nDefaultRow) - 1);
	switch (nChar)
	{
	case VK_UP: v.MoveSelection(-1, 0, bShift, bCtrl); return;
	case VK_DOWN: v.MoveSelection(1, 0, bShift, bCtrl); return;
	case VK_LEFT: v.MoveSelection(0, -1, bShift, bCtrl); return;
	case VK_RIGHT: v.MoveSelection(0, 1, bShift, bCtrl); return;
	case VK_TAB: v.MoveSelection(0, bShift ? -1 : 1, false, false); return;
	case VK_RETURN: v.MoveSelection(bShift ? -1 : 1, 0, false, false); return;
	case VK_PRIOR:
		if (bCtrl) { if (v.m_nSheet > 0) v.ShowSheet(v.m_nSheet - 1); }
		else v.MoveSelection(-pageRows, 0, bShift, false);
		return;
	case VK_NEXT:
		if (bCtrl) { if (v.m_book && v.m_nSheet + 1 < static_cast<int>(v.m_book->sheets.size())) v.ShowSheet(v.m_nSheet + 1); }
		else v.MoveSelection(pageRows, 0, bShift, false);
		return;
	case VK_HOME:
		if (bCtrl) v.SelectCell(v.m_sheet->frozenRows, v.m_sheet->frozenCols, bShift);
		else v.SelectCell(v.m_selRow, 0, bShift);
		return;
	case VK_END:
		if (bCtrl) v.SelectCell(v.m_sheet->usedRows ? v.m_sheet->usedRows - 1 : 0, v.m_sheet->usedCols ? v.m_sheet->usedCols - 1 : 0, bShift);
		return;
	case VK_APPS:
	{
		const CRect r = v.CellRect(v.m_selRow, v.m_selCol);
		CPoint p(r.left + 4, r.bottom);
		ClientToScreen(&p);
		v.ShowGridMenu(p);
		return;
	}
	case VK_F10: if (bShift) { OnKeyDown(VK_APPS, nRepCnt, nFlags); return; } break;
	}
	CWnd::OnKeyDown(nChar, nRepCnt, nFlags);
}

void COfficeGrid::OnContextMenu(CWnd*, CPoint pt)
{
	COfficeView& v = *m_pView;
	if (!v.m_sheet) return;
	if (pt.x == -1 && pt.y == -1) { OnKeyDown(VK_APPS, 1, 0); return; }
	CPoint client = pt;
	ScreenToClient(&client);
	uint32_t row = 0, col = 0;
	if (client.x >= v.m_nHeaderW && client.y >= v.m_nHeaderH && v.CellAtPoint(client, row, col))
	{
		// a click outside the selection selects the cell under the mouse
		const uint32_t r1 = (std::min)(v.m_anchorRow, v.m_selRow), r2 = (std::max)(v.m_anchorRow, v.m_selRow);
		const uint32_t c1 = (std::min)(v.m_anchorCol, v.m_selCol), c2 = (std::max)(v.m_anchorCol, v.m_selCol);
		if (row < r1 || row > r2 || col < c1 || col > c2) v.SelectCell(row, col, false);
	}
	v.ShowGridMenu(pt);
}

void COfficeGrid::OnSetFocus(CWnd* pOldWnd) { CWnd::OnSetFocus(pOldWnd); Invalidate(FALSE); }
void COfficeGrid::OnKillFocus(CWnd* pNewWnd) { CWnd::OnKillFocus(pNewWnd); Invalidate(FALSE); }

// ------------------------------------------------------------------------------------------------ sheet tabs

BEGIN_MESSAGE_MAP(COfficeSheetTabs, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_LBUTTONUP()
	ON_WM_MOUSEWHEEL()
END_MESSAGE_MAP()

void COfficeSheetTabs::OnPaint()
{
	CPaintDC paint(this);
	CRect rc;
	GetClientRect(&rc);
	CDC dc;
	dc.CreateCompatibleDC(&paint);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&paint, rc.Width(), rc.Height());
	CBitmap* pOldBmp = dc.SelectObject(&bmp);
	dc.FillSolidRect(&rc, BarBackground());
	dc.FillSolidRect(rc.left, rc.top, rc.Width(), 1, BarLine());
	dc.SetBkMode(TRANSPARENT);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int arrow = static_cast<int>(24 * k);
	m_rcLeft = CRect(rc.left + 2, rc.top + 1, rc.left + 2 + arrow, rc.bottom);
	m_rcRight = CRect(m_rcLeft.right, rc.top + 1, m_rcLeft.right + arrow, rc.bottom);
	CFont* pOldFont = dc.SelectObject(&m_font);
	dc.SetTextColor(m_nFirst > 0 ? BarText() : BarSecondaryText());
	dc.DrawText(_T("◀"), m_rcLeft, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
	m_tabs.clear();
	const Workbook* book = m_pView->m_book.get();
	int x = m_rcRight.right + static_cast<int>(6 * k);
	bool bMore = false;
	if (book)
	{
		for (int i = (std::max)(0, m_nFirst); i < static_cast<int>(book->sheets.size()); ++i)
		{
			const SheetInfo& info = book->sheets[i];
			const bool bHidden = info.state != 0;
			CString name = W(info.name);
			if (bHidden) name += Loc::T("office.hidden", L" (hidden)");
			dc.SelectObject(bHidden ? &m_fontItalic : &m_font);
			const int w = (std::min)(static_cast<int>(240 * k), static_cast<int>(dc.GetTextExtent(name).cx) + static_cast<int>(22 * k));
			if (x + w > rc.right && !m_tabs.empty()) { bMore = true; break; }
			CRect tab(x, rc.top + 1, x + w, rc.bottom - static_cast<int>(3 * k));
			const bool bCurrent = i == m_pView->m_nSheet;
			if (bCurrent)
			{
				dc.FillSolidRect(&tab, THEME_COLOR(Surface));
				dc.FillSolidRect(tab.left, tab.bottom - static_cast<int>(2 * k), tab.Width(), static_cast<int>(2 * k), Accent());
			}
			dc.FillSolidRect(tab.right, tab.top + static_cast<int>(4 * k), 1, tab.Height() - static_cast<int>(8 * k), BarLine());
			dc.SetTextColor(bHidden ? BarSecondaryText() : (bCurrent ? HeaderSelectedText() : BarText()));
			CRect text = tab;
			text.DeflateRect(static_cast<int>(10 * k), 0);
			dc.DrawText(name, text, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
			m_tabs.push_back({ i, tab });
			x += w + 1;
		}
	}
	dc.SelectObject(&m_font);
	dc.SetTextColor(bMore ? BarText() : BarSecondaryText());
	dc.DrawText(_T("▶"), m_rcRight, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
	dc.SelectObject(pOldFont);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOldBmp);
}

void COfficeSheetTabs::OnLButtonUp(UINT, CPoint pt)
{
	const Workbook* book = m_pView->m_book.get();
	if (!book) return;
	if (m_rcLeft.PtInRect(pt)) { if (m_nFirst > 0) { --m_nFirst; Invalidate(FALSE); } return; }
	if (m_rcRight.PtInRect(pt))
	{
		if (!m_tabs.empty() && m_tabs.back().first + 1 < static_cast<int>(book->sheets.size())) { ++m_nFirst; Invalidate(FALSE); }
		return;
	}
	for (const auto& t : m_tabs) if (t.second.PtInRect(pt)) { m_pView->ShowSheet(t.first); m_pView->m_grid.SetFocus(); return; }
}

BOOL COfficeSheetTabs::OnMouseWheel(UINT, short zDelta, CPoint)
{
	const Workbook* book = m_pView->m_book.get();
	if (!book) return TRUE;
	m_nFirst = (std::max)(0, (std::min)(static_cast<int>(book->sheets.size()) - 1, m_nFirst + (zDelta > 0 ? -1 : 1)));
	Invalidate(FALSE);
	return TRUE;
}

// ================================================================================================ sheets

void COfficeView::ShowSheet(int nSheet)
{
	if (!m_book || nSheet < 0 || nSheet >= static_cast<int>(m_book->sheets.size())) return;
	const bool bChange = nSheet != m_nSheet;
	m_nSheet = nSheet;
	m_sheet.reset();
	for (auto it = m_sheets.begin(); it != m_sheets.end(); ++it)
	{
		if (it->index != nSheet) continue;
		m_sheet = it->sheet;
		m_sheets.splice(m_sheets.begin(), m_sheets, it);   // most recent first
		break;
	}
	if (bChange)
	{
		m_cellMatches.clear();
		m_nMatchCount = m_nMatchCurrent = 0;
		m_bMessageBarClosed = false;
	}
	if (!m_sheet)
	{
		RequestSheet(nSheet);
	}
	else
	{
		PrepareGeometry();
		if (m_bPendingSelect)
		{
			m_bPendingSelect = false;
			m_bKeepSelection = false;
			SelectRange(m_pendingRow, m_pendingCol, m_pendingRow2, m_pendingCol2, true);
		}
		else if (m_bKeepSelection)
		{
			m_bKeepSelection = false;   // reload: the same cell, the same place
			EnsureExtent((std::max)(m_selRow, m_anchorRow), (std::max)(m_selCol, m_anchorCol));
			SetGridScroll(m_nScrollX, m_nScrollY);
		}
		else
		{
			m_anchorRow = m_selRow = m_sheet->activeRow;
			m_anchorCol = m_selCol = m_sheet->activeCol;
			EnsureExtent(m_selRow, m_selCol);
			m_bInitialScroll = true;
			ApplyInitialScroll();
		}
		if (m_bFindBar && !m_strFind.IsEmpty() && bChange) Find(0);
	}
	// the tab of the sheet is visible
	if (m_tabs.m_nFirst > nSheet) m_tabs.m_nFirst = nSheet;
	else if (!m_tabs.m_tabs.empty() && nSheet > m_tabs.m_tabs.back().first) m_tabs.m_nFirst = (std::max)(0, nSheet - static_cast<int>(m_tabs.m_tabs.size()) + 1);
	UpdateFormulaBar();
	UpdateMessageBar();
	UpdateGridScrollBars();
	m_tabs.Invalidate(FALSE);
	m_grid.Invalidate(FALSE);
}

void COfficeView::RequestSheet(int nSheet)
{
	if (m_sheetPending.count(nSheet)) return;
	m_sheetPending.insert(nSheet);
	std::shared_ptr<OfficeViewer::Sink> sink = m_sink;
	std::shared_ptr<Workbook> book = m_book;
	Office::CancelFlag cancel = m_cancel;
	const unsigned generation = m_sink->generation;
	OfficeViewer::Submit([sink, book, cancel, generation, nSheet]()
	{
		if (sink->closed || sink->generation != generation) return;
		OfficeViewer::Result r;
		r.kind = OfficeViewer::ResultKind::Sheet;
		r.generation = generation;
		r.index = nSheet;
		const auto t0 = std::chrono::steady_clock::now();
		auto sheet = std::make_shared<Sheet>();
		if (!LoadSheet(*book, nSheet, cancel, *sheet, r.status))
		{
			if (r.status.error == Office::Error::Cancelled) return;
			r.warnings.push_back(Loc::F("office.the_sheet_could_not_be_read", L"The sheet \"{1}\" could not be read: {2}", book->sheets[nSheet].name, r.status.detail));
			sheet = std::make_shared<Sheet>();
		}
		r.sheet = sheet;
		r.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		sink->Deliver(std::move(r));
	}, true);
}

void COfficeView::OnSheetLoaded(OfficeViewer::Result& r)
{
	m_sheetPending.erase(r.index);
	if (!r.sheet) return;
	for (const auto& w : r.warnings) m_warnings.push_back(w);
	m_sheets.push_back({ r.index, r.sheet });   // shown now: moved to the front by ShowSheet
	// bounded cache: sheets shown least recently are dropped (read again when shown)
	uint64_t cells = 0;
	for (const auto& e : m_sheets) cells += e.sheet->cellCount;
	while (m_sheets.size() > 1 && (m_sheets.size() > MAX_CACHED_SHEETS || cells > MAX_CACHED_CELLS))
	{
		auto victim = m_sheets.end();
		for (auto it = m_sheets.begin(); it != m_sheets.end(); ++it) if (it->index != m_nSheet && it->index != r.index) victim = it;
		if (victim == m_sheets.end()) break;
		cells -= victim->sheet->cellCount;
		m_sheets.erase(victim);
	}
	if (r.index == m_nSheet)
	{
		m_nSheet = -1;
		ShowSheet(r.index);
	}
}

void COfficeView::PrepareGeometry()
{
	if (!m_sheet) return;
	const Sheet& sheet = *m_sheet;
	const double z = m_excelZoom * m_dpi;
	m_nDefaultRow = (std::max)(2, static_cast<int>(sheet.defaultRowHeightPt * 96.0 / 72.0 * z + 0.5));
	m_nHeaderH = (std::max)(8, static_cast<int>(20 * z + 0.5));
	uint32_t maxRow = (std::max)(sheet.usedRows, sheet.frozenRows), maxCol = (std::max)(sheet.usedCols, sheet.frozenCols);
	for (const Range& m : sheet.merges) { maxRow = (std::max)(maxRow, m.r2 + 1); maxCol = (std::max)(maxCol, m.c2 + 1); }
	// the selected cell is inside the grid (whole rows and columns do not stretch it to Excel's limits)
	for (uint32_t r : { m_selRow, m_anchorRow }) if (r < GRID_ROWS - 1) maxRow = (std::max)(maxRow, r + 1);
	for (uint32_t c : { m_selCol, m_anchorCol }) if (c < GRID_COLS - 1) maxCol = (std::max)(maxCol, c + 1);
	m_nExtentRows = (std::min)(GRID_ROWS, (std::max)((std::max)(m_nExtentRows, 200u), maxRow + 100));
	m_nExtentCols = (std::min)(GRID_COLS, (std::max)((std::max)(m_nExtentCols, 30u), maxCol + 26));

	const int defaultCol = (std::max)(2, static_cast<int>(ColumnWidthPixels(sheet.defaultColumnWidth) * z + 0.5));
	m_colX.assign(m_nExtentCols + 1, 0);
	size_t ci = 0;
	for (uint32_t c = 0; c < m_nExtentCols; ++c)
	{
		while (ci < sheet.columns.size() && sheet.columns[ci].max < c) ++ci;
		int w = defaultCol;
		if (ci < sheet.columns.size() && sheet.columns[ci].min <= c)
		{
			const Column& col = sheet.columns[ci];
			if (col.hidden) w = 0;
			else if (col.width > 0) w = static_cast<int>(ColumnWidthPixels(col.width) * z + 0.5);
		}
		m_colX[c + 1] = m_colX[c] + w;
	}
	m_rowDelta.clear();
	for (const Row& row : sheet.rows)
	{
		if (row.index >= m_nExtentRows) break;
		int h = m_nDefaultRow;
		if (row.hidden) h = 0;
		else if (row.heightPt > 0) h = static_cast<int>(row.heightPt * 96.0 / 72.0 * z + 0.5);
		if (h != m_nDefaultRow) m_rowDelta.push_back({ row.index, h - m_nDefaultRow });
	}
	m_rowDeltaSum.assign(m_rowDelta.size() + 1, 0);
	for (size_t i = 0; i < m_rowDelta.size(); ++i) m_rowDeltaSum[i + 1] = m_rowDeltaSum[i] + m_rowDelta[i].second;
	// row numbers: wide enough for the last one
	CClientDC dc(&m_grid);
	CFont* pOld = dc.SelectObject(HeaderFont());
	CString last;
	last.Format(_T("%u"), m_nExtentRows);
	m_nHeaderW = (std::max)(static_cast<int>(28 * z), static_cast<int>(dc.GetTextExtent(last).cx) + static_cast<int>(12 * z));
	dc.SelectObject(pOld);
}

void COfficeView::EnsureExtent(uint32_t row, uint32_t col)
{
	if (!m_sheet) return;
	const uint32_t rows = (std::min)(GRID_ROWS, (std::max)(m_nExtentRows, row + 1));
	const uint32_t cols = (std::min)(GRID_COLS, (std::max)(m_nExtentCols, col + 1));
	if (rows == m_nExtentRows && cols == m_nExtentCols) return;
	m_nExtentRows = rows == m_nExtentRows ? rows : (std::min)(GRID_ROWS, rows + 100);
	m_nExtentCols = cols == m_nExtentCols ? cols : (std::min)(GRID_COLS, cols + 10);
	PrepareGeometry();
	UpdateGridScrollBars();
}

long long COfficeView::RowY(uint32_t r) const
{
	const size_t i = std::lower_bound(m_rowDelta.begin(), m_rowDelta.end(), std::make_pair(r, INT_MIN)) - m_rowDelta.begin();
	return static_cast<long long>(r) * m_nDefaultRow + m_rowDeltaSum[i];
}

int COfficeView::RowHeight(uint32_t r) const
{
	auto it = std::lower_bound(m_rowDelta.begin(), m_rowDelta.end(), std::make_pair(r, INT_MIN));
	return it != m_rowDelta.end() && it->first == r ? m_nDefaultRow + it->second : m_nDefaultRow;
}

bool COfficeView::IsHiddenRow(uint32_t r) const { return RowHeight(r) <= 0; }

uint32_t COfficeView::RowAt(long long y) const
{
	// the first row whose bottom is below y (hidden rows have no height and are passed over)
	if (y < 0) return 0;
	uint32_t lo = 0, hi = m_nExtentRows ? m_nExtentRows - 1 : 0;
	while (lo < hi)
	{
		const uint32_t mid = lo + (hi - lo) / 2;
		if (RowY(mid + 1) > y) hi = mid; else lo = mid + 1;
	}
	return lo;
}

uint32_t COfficeView::ColAt(int x) const
{
	if (x < 0 || m_colX.size() < 2) return 0;
	const size_t i = std::upper_bound(m_colX.begin(), m_colX.end(), x) - m_colX.begin();
	return static_cast<uint32_t>((std::min)(i == 0 ? 0 : i - 1, m_colX.size() - 2));
}

CRect COfficeView::GridViewport() const
{
	CRect rc;
	if (m_grid.GetSafeHwnd()) m_grid.GetClientRect(&rc);
	rc.left = (std::min)(static_cast<int>(rc.right), m_nHeaderW);
	rc.top = (std::min)(static_cast<int>(rc.bottom), m_nHeaderH);
	return rc;
}

CPoint COfficeView::GridOrigin(bool bFrozenRows, bool bFrozenCols) const
{
	return CPoint(m_nHeaderW - (bFrozenCols ? 0 : m_nScrollX), m_nHeaderH - (bFrozenRows ? 0 : m_nScrollY));
}

CRect COfficeView::CellRect(uint32_t row, uint32_t col) const
{
	if (!m_sheet) return CRect();
	const CPoint o = GridOrigin(row < m_sheet->frozenRows, col < m_sheet->frozenCols);
	return CRect(o.x + ColX(col), static_cast<int>(o.y + RowY(row)), o.x + ColX(col + 1), static_cast<int>(o.y + RowY(row + 1)));
}

bool COfficeView::CellAtPoint(CPoint pt, uint32_t& row, uint32_t& col) const
{
	if (!m_sheet || m_colX.size() < 2) return false;
	const uint32_t fr = (std::min)(m_sheet->frozenRows, m_nExtentRows), fc = (std::min)(m_sheet->frozenCols, m_nExtentCols);
	const long long y = pt.y - m_nHeaderH;
	const int x = pt.x - m_nHeaderW;
	if (x < 0 || y < 0) return false;
	row = y < RowY(fr) ? RowAt(y) : RowAt(y + m_nScrollY);
	col = x < ColX(fc) ? ColAt(x) : ColAt(x + m_nScrollX);
	return true;
}

// ------------------------------------------------------------------------------------------------ painting

CFont* COfficeView::CellFont(const Office::Excel::Font& f)
{
	const double z = m_excelZoom * m_dpi;
	wchar_t key[160];
	swprintf_s(key, L"%.60s|%.2f|%d%d%d%d", f.name.c_str(), f.size, f.bold ? 1 : 0, f.italic ? 1 : 0, f.underline ? 1 : 0, f.strike ? 1 : 0);
	auto it = m_fonts.find(key);
	if (it != m_fonts.end()) return it->second;
	if (m_fonts.size() > 256) ClearFonts();
	LOGFONT lf = {};
	lf.lfHeight = -(std::max)(1, static_cast<int>(f.size * 96.0 / 72.0 * z + 0.5));
	lf.lfWeight = f.bold ? FW_BOLD : FW_NORMAL;
	lf.lfItalic = f.italic ? TRUE : FALSE;
	lf.lfUnderline = f.underline ? TRUE : FALSE;
	lf.lfStrikeOut = f.strike ? TRUE : FALSE;
	lf.lfCharSet = DEFAULT_CHARSET;
	lf.lfQuality = CLEARTYPE_QUALITY;
	wcsncpy_s(lf.lfFaceName, f.name.empty() ? L"Calibri" : f.name.c_str(), _TRUNCATE);
	CFont* pFont = new CFont();
	pFont->CreateFontIndirect(&lf);
	m_fonts[key] = pFont;
	return pFont;
}

CFont* COfficeView::HeaderFont()
{
	Office::Excel::Font f;
	f.name = L"Segoe UI";
	f.size = 8.5;
	return CellFont(f);
}

void COfficeView::ClearFonts()
{
	for (auto& f : m_fonts) delete f.second;
	m_fonts.clear();
}

std::wstring COfficeView::CellDisplay(uint32_t row, uint32_t col) const
{
	if (!m_sheet || !m_book) return std::wstring();
	const Cell* c = m_sheet->FindCell(row, col);
	return c ? FormatCell(*m_book, *m_sheet, *c).text : std::wstring();
}

void COfficeView::PaintGrid(CDC& dc, const CRect& rcClient)
{
	dc.FillSolidRect(&rcClient, m_sheet ? CELL_BACK : ViewerBackground());
	if (!m_sheet || !m_book)
	{
		dc.SetBkMode(TRANSPARENT);
		dc.SetTextColor(BarSecondaryText());
		CFont* pOld = dc.SelectObject(&m_fontPanel);
		dc.DrawText(Loc::T("office.reading_the_sheet", L"Reading the sheet..."), CRect(rcClient), DT_SINGLELINE | DT_CENTER | DT_VCENTER);
		dc.SelectObject(pOld);
		return;
	}
	const uint32_t fr = (std::min)(m_sheet->frozenRows, m_nExtentRows), fc = (std::min)(m_sheet->frozenCols, m_nExtentCols);
	const int frozenH = static_cast<int>((std::min)(RowY(fr), static_cast<long long>(rcClient.Height()))), frozenW = (std::min)(ColX(fc), static_cast<int>(rcClient.Width()));
	const int left = m_nHeaderW, top = m_nHeaderH;
	struct Quadrant { CRect clip; bool frozenRows, frozenCols; uint32_t r0, r1, c0, c1; };
	const Quadrant quads[] =
	{
		{ CRect(left + frozenW, top + frozenH, rcClient.right, rcClient.bottom), false, false, fr, m_nExtentRows, fc, m_nExtentCols },
		{ CRect(left + frozenW, top, rcClient.right, top + frozenH), true, false, 0, fr, fc, m_nExtentCols },
		{ CRect(left, top + frozenH, left + frozenW, rcClient.bottom), false, true, fr, m_nExtentRows, 0, fc },
		{ CRect(left, top, left + frozenW, top + frozenH), true, true, 0, fr, 0, fc },
	};
	for (const Quadrant& q : quads)
	{
		if (q.clip.IsRectEmpty() || q.r0 >= q.r1 || q.c0 >= q.c1) continue;
		const CPoint o = GridOrigin(q.frozenRows, q.frozenCols);
		const uint32_t r0 = (std::max)(q.r0, RowAt(q.clip.top - o.y)), r1 = (std::min)(q.r1, RowAt(q.clip.bottom - o.y) + 1);
		const uint32_t c0 = (std::max)(q.c0, ColAt(q.clip.left - o.x)), c1 = (std::min)(q.c1, ColAt(q.clip.right - o.x) + 1);
		if (r0 >= r1 || c0 >= c1) continue;
		const int saved = dc.SaveDC();
		dc.IntersectClipRect(&q.clip);
		PaintCells(dc, q.clip, o, r0, r1, c0, c1);
		dc.RestoreDC(saved);
	}
	if (fr > 0) dc.FillSolidRect(left, top + frozenH - 1, rcClient.right - left, 1, FrozenLine());
	if (fc > 0) dc.FillSolidRect(left + frozenW - 1, top, 1, rcClient.bottom - top, FrozenLine());
	PaintHeaders(dc, rcClient);
}

void COfficeView::PaintCells(CDC& dc, const CRect& clip, CPoint o, uint32_t r0, uint32_t r1, uint32_t c0, uint32_t c1)
{
	const Sheet& sheet = *m_sheet;
	const Workbook& book = *m_book;
	const Styles& styles = book.styles;
	const double z = m_excelZoom * m_dpi;
	const int pad = (std::max)(1, static_cast<int>(2 * z + 0.5));
	auto cellRect = [&](uint32_t r, uint32_t c) { return CRect(o.x + ColX(c), static_cast<int>(o.y + RowY(r)), o.x + ColX(c + 1), static_cast<int>(o.y + RowY(r + 1))); };
	auto rangeRect = [&](const Range& m) { return CRect(o.x + ColX(m.c1), static_cast<int>(o.y + RowY(m.r1)), o.x + ColX(m.c2 + 1), static_cast<int>(o.y + RowY(m.r2 + 1))); };

	// merged ranges that show here
	std::vector<const Range*> merges;
	for (const Range& m : sheet.merges) if (Intersects(m, r0, r1, c0, c1)) { merges.push_back(&m); if (merges.size() > 4096) break; }
	auto mergeAt = [&](uint32_t r, uint32_t c) -> const Range*
	{
		for (const Range* m : merges) if (r >= m->r1 && r <= m->r2 && c >= m->c1 && c <= m->c2) return m;
		return nullptr;
	};
	auto rowBegin = std::lower_bound(sheet.rows.begin(), sheet.rows.end(), r0, [](const Row& row, uint32_t r) { return row.index < r; });
	auto rowEnd = std::lower_bound(rowBegin, sheet.rows.end(), r1, [](const Row& row, uint32_t r) { return row.index < r; });

	// 1. grid lines
	if (sheet.showGridLines && m_bGridLines)
	{
		for (uint32_t r = r0; r < r1; ++r)
		{
			const int h = RowHeight(r);
			if (h <= 0) continue;
			dc.FillSolidRect(clip.left, static_cast<int>(o.y + RowY(r + 1) - 1), clip.Width(), 1, GRID_LINE);
		}
		for (uint32_t c = c0; c < c1; ++c)
		{
			if (ColWidth(c) <= 0) continue;
			dc.FillSolidRect(o.x + ColX(c + 1) - 1, clip.top, 1, clip.Height(), GRID_LINE);
		}
	}

	// 2. fills: columns, rows, cells
	for (uint32_t c = c0; c < c1; ++c)
	{
		const Column* col = sheet.FindColumn(c);
		if (!col || !col->xf) continue;
		const Fill& f = styles.GetFill(styles.GetXf(col->xf).fill);
		if (f.solid && ColWidth(c) > 0) dc.FillSolidRect(o.x + ColX(c), clip.top, ColWidth(c), clip.Height(), ToColorRef(f.color));
	}
	for (auto it = rowBegin; it != rowEnd; ++it)
	{
		if (!it->hasXf || RowHeight(it->index) <= 0) continue;
		const Fill& f = styles.GetFill(styles.GetXf(it->xf).fill);
		if (f.solid) dc.FillSolidRect(clip.left, static_cast<int>(o.y + RowY(it->index)), clip.Width(), RowHeight(it->index), ToColorRef(f.color));
	}
	for (auto it = rowBegin; it != rowEnd; ++it)
	{
		if (RowHeight(it->index) <= 0) continue;
		auto cell = std::lower_bound(it->cells.begin(), it->cells.end(), c0, [](const Cell& x, uint32_t c) { return x.col < c; });
		for (; cell != it->cells.end() && cell->col < c1; ++cell)
		{
			if (!cell->xf || mergeAt(it->index, cell->col)) continue;
			const Fill& f = styles.GetFill(styles.GetXf(cell->xf).fill);
			if (f.solid) dc.FillSolidRect(cellRect(it->index, cell->col), ToColorRef(f.color));
		}
	}
	// merged ranges: one area (the grid lines inside are covered), with the fill of the first cell
	for (const Range* m : merges)
	{
		CRect r = rangeRect(*m);
		const Cell* first = sheet.FindCell(m->r1, m->c1);
		const Fill& f = styles.GetFill(styles.GetXf(first ? first->xf : 0).fill);
		if (f.solid) dc.FillSolidRect(&r, ToColorRef(f.color));
		else dc.FillSolidRect(r.left, r.top, r.Width() - 1, r.Height() - 1, CELL_BACK);
	}

	// 3. find results
	if (!m_cellMatches.empty())
	{
		auto it = std::lower_bound(m_cellMatches.begin(), m_cellMatches.end(), std::make_pair(r0, 0u));
		for (; it != m_cellMatches.end() && it->first < r1; ++it)
		{
			if (it->second < c0 || it->second >= c1) continue;
			const Range* m = mergeAt(it->first, it->second);
			FillAlpha(dc, m ? rangeRect(*m) : cellRect(it->first, it->second), RGB(255, 214, 0), 110);
		}
	}

	// 4. borders
	const int unit = (std::max)(1, static_cast<int>(m_dpi + 0.5));
	auto side = [&](const BorderSide& b, int x, int y, int len, bool bHorizontal)
	{
		if (b.style == 0 || len <= 0) return;
		const COLORREF color = ToColorRef(b.color);
		int w = unit;
		if (b.style == 2) w = 2 * unit; else if (b.style == 3) w = 3 * unit;
		if (b.style == 4 || b.style == 5 || b.style == 7)
		{
			const int dash = b.style == 4 ? 3 * unit : unit;
			for (int i = 0; i < len; i += 2 * dash)
			{
				const int n = (std::min)(dash, len - i);
				if (bHorizontal) dc.FillSolidRect(x + i, y, n, unit, color); else dc.FillSolidRect(x, y + i, unit, n, color);
			}
			return;
		}
		if (b.style == 6)
		{
			if (bHorizontal) { dc.FillSolidRect(x, y - unit, len, unit, color); dc.FillSolidRect(x, y + unit, len, unit, color); }
			else { dc.FillSolidRect(x - unit, y, unit, len, color); dc.FillSolidRect(x + unit, y, unit, len, color); }
			return;
		}
		if (bHorizontal) dc.FillSolidRect(x, y - (w - 1) / 2, len, w, color); else dc.FillSolidRect(x - (w - 1) / 2, y, w, len, color);
	};
	for (auto it = rowBegin; it != rowEnd; ++it)
	{
		if (RowHeight(it->index) <= 0) continue;
		auto cell = std::lower_bound(it->cells.begin(), it->cells.end(), c0, [](const Cell& x, uint32_t c) { return x.col < c; });
		for (; cell != it->cells.end() && cell->col < c1; ++cell)
		{
			if (!cell->xf) continue;
			const Xf& xf = styles.GetXf(cell->xf);
			if (!xf.border) continue;
			const Borders& b = styles.GetBorders(xf.border);
			const CRect r = cellRect(it->index, cell->col);
			const Range* m = mergeAt(it->index, cell->col);
			// inside a merged range only the sides on its edge are drawn
			if (!m || cell->col == m->c1) side(b.left, r.left - 1, r.top - 1, r.Height() + 1, false);
			if (!m || cell->col == m->c2) side(b.right, r.right - 1, r.top - 1, r.Height() + 1, false);
			if (!m || it->index == m->r1) side(b.top, r.left - 1, r.top - 1, r.Width() + 1, true);
			if (!m || it->index == m->r2) side(b.bottom, r.left - 1, r.bottom - 1, r.Width() + 1, true);
		}
	}

	// 5. text
	dc.SetBkMode(TRANSPARENT);
	CFont* pOldFont = dc.GetCurrentFont();
	auto drawCell = [&](uint32_t r, const Cell& cell, CRect rect, bool bMerged)
	{
		if (cell.type == CellType::Empty) return;
		const Display d = FormatCell(book, sheet, cell);
		if (d.text.empty()) return;
		const Xf& xf = styles.GetXf(cell.xf);
		const Office::Excel::Font& font = styles.GetFont(xf.font);
		dc.SelectObject(CellFont(font));
		dc.SetTextColor(d.hasColor ? ToColorRef(d.color) : (font.hasColor ? ToColorRef(font.color) : RGB(0, 0, 0)));
		std::wstring text = d.text;
		const bool bWrap = xf.wrap || xf.h == H_JUSTIFY || xf.h == H_DISTRIBUTED;
		if (!bWrap) std::replace_if(text.begin(), text.end(), [](wchar_t ch) { return ch == L'\n' || ch == L'\r'; }, L' ');
		HAlign align = d.align;
		if (xf.h == H_CENTER_ACROSS || xf.h == H_FILL) align = xf.h == H_FILL ? H_LEFT : H_CENTER;
		UINT format = DT_NOPREFIX | (bWrap ? DT_WORDBREAK | ResourceText::WrapFlag(text.c_str()) : DT_SINGLELINE);
		format |= align == H_RIGHT ? DT_RIGHT : (align == H_CENTER ? DT_CENTER : DT_LEFT);
		CRect area = rect;
		area.DeflateRect(pad, 0, pad + 1, 1);
		const int indent = xf.indent > 0 ? static_cast<int>(xf.indent * 9 * z) : 0;
		if (align == H_RIGHT) area.right -= indent; else if (align == H_LEFT) area.left += indent;
		const CSize extent = dc.GetTextExtent(text.c_str(), static_cast<int>(text.size()));
		if (!bWrap && !bMerged)
		{
			if (cell.type == CellType::Number && extent.cx > area.Width())
			{
				// a number never overflows into the next cells: Excel shows ###
				const int hash = (std::max)(1, static_cast<int>(dc.GetTextExtent(_T("#")).cx));
				text.assign(static_cast<size_t>((std::max)(1, area.Width() / hash)), L'#');
				format = (format & ~(DT_LEFT | DT_CENTER)) | DT_RIGHT;
			}
			else if ((cell.type == CellType::Text || cell.type == CellType::DateText) && extent.cx > area.Width())
			{
				// text overflows into the empty cells next to it
				const Row* row = sheet.FindRow(r);
				auto emptyAt = [&](uint32_t c) { return c < m_nExtentCols && !mergeAt(r, c) && IsEmptyCell(row ? sheet.FindCell(r, c) : nullptr); };
				int need = extent.cx - area.Width();
				if (align == H_LEFT || align == H_CENTER)
				{
					int share = align == H_CENTER ? need / 2 : need;
					for (uint32_t c = cell.col + 1; share > 0 && emptyAt(c) && c < cell.col + 64; ++c) { rect.right += ColWidth(c); area.right += ColWidth(c); share -= ColWidth(c); }
				}
				if (align == H_RIGHT || align == H_CENTER)
				{
					int share = align == H_CENTER ? need - need / 2 : need;
					for (uint32_t c = cell.col; share > 0 && c > 0 && emptyAt(c - 1) && c + 64 > cell.col; --c) { rect.left -= ColWidth(c - 1); area.left -= ColWidth(c - 1); share -= ColWidth(c - 1); }
				}
			}
		}
		if (bWrap)
		{
			CRect calc(0, 0, (std::max)(1, area.Width()), 0);
			dc.DrawText(text.c_str(), static_cast<int>(text.size()), &calc, format | DT_CALCRECT);
			const int h = calc.Height();
			if (xf.v == V_CENTER) area.top += (std::max)(0, (area.Height() - h) / 2);
			else if (xf.v == V_BOTTOM) area.top = (std::max)(static_cast<int>(area.top), static_cast<int>(area.bottom) - h);
		}
		else format |= xf.v == V_TOP ? DT_TOP : (xf.v == V_CENTER ? DT_VCENTER : DT_BOTTOM);
		dc.DrawText(text.c_str(), static_cast<int>(text.size()), &area, format);
	};
	for (auto it = rowBegin; it != rowEnd; ++it)
	{
		if (RowHeight(it->index) <= 0) continue;
		// cells on either side of the visible columns can overflow into them
		auto first = std::lower_bound(it->cells.begin(), it->cells.end(), c0, [](const Cell& x, uint32_t c) { return x.col < c; });
		auto last = std::lower_bound(first, it->cells.end(), c1, [](const Cell& x, uint32_t c) { return x.col < c; });
		if (first != it->cells.begin()) --first;
		if (last != it->cells.end()) ++last;
		for (auto cell = first; cell != last; ++cell)
		{
			if (ColWidth(cell->col) <= 0 || mergeAt(it->index, cell->col)) continue;
			drawCell(it->index, *cell, cellRect(it->index, cell->col), false);
		}
	}
	for (const Range* m : merges)
	{
		const Cell* first = sheet.FindCell(m->r1, m->c1);
		if (first) drawCell(m->r1, *first, rangeRect(*m), true);
	}
	dc.SelectObject(pOldFont);

	// 6. notes: a red mark in the corner
	const int mark = (std::max)(4, static_cast<int>(6 * z));
	CBrush red(RGB(220, 40, 30));
	CBrush* pOldBrush = dc.SelectObject(&red);
	CPen* pOldPen = static_cast<CPen*>(dc.SelectStockObject(NULL_PEN));
	for (auto it = rowBegin; it != rowEnd; ++it)
	{
		if (RowHeight(it->index) <= 0) continue;
		auto cell = std::lower_bound(it->cells.begin(), it->cells.end(), c0, [](const Cell& x, uint32_t c) { return x.col < c; });
		for (; cell != it->cells.end() && cell->col < c1; ++cell)
		{
			if (!(cell->flags & FLAG_COMMENT)) continue;
			const CRect r = cellRect(it->index, cell->col);
			POINT tri[3] = { { r.right - 1 - mark, r.top }, { r.right - 1, r.top }, { r.right - 1, r.top + mark } };
			dc.Polygon(tri, 3);
		}
	}
	dc.SelectObject(pOldPen);
	dc.SelectObject(pOldBrush);

	// 7. selection
	const uint32_t sr1 = (std::min)(m_anchorRow, m_selRow), sr2 = (std::max)(m_anchorRow, m_selRow);
	const uint32_t sc1 = (std::min)(m_anchorCol, m_selCol), sc2 = (std::max)(m_anchorCol, m_selCol);
	CRect sel(o.x + ColX(sc1), static_cast<int>((std::max)(static_cast<long long>(INT_MIN / 2), o.y + RowY(sr1))), o.x + ColX((std::min)(sc2 + 1, m_nExtentCols)),
		static_cast<int>((std::min)(static_cast<long long>(INT_MAX / 2), o.y + RowY((std::min)(sr2 + 1, m_nExtentRows)))));
	if (sr2 + 1 > m_nExtentRows) sel.bottom = clip.bottom + 10;
	if (sc2 + 1 > m_nExtentCols) sel.right = clip.right + 10;
	CRect active = cellRect(m_anchorRow, m_anchorCol);
	if (const Range* m = sheet.MergeAt(m_anchorRow, m_anchorCol)) { active = rangeRect(*m); sel.UnionRect(&sel, &active); }
	if (sr1 != sr2 || sc1 != sc2)
	{
		// the range is tinted; the active cell keeps its own background
		CRect visible;
		visible.IntersectRect(&sel, &clip);
		CRgn rgn, rgnActive;
		rgn.CreateRectRgnIndirect(&visible);
		rgnActive.CreateRectRgnIndirect(&active);
		rgn.CombineRgn(&rgn, &rgnActive, RGN_DIFF);
		CRect box;
		rgn.GetRgnBox(&box);
		const int saved = dc.SaveDC();
		dc.SelectClipRgn(&rgn, RGN_AND);
		FillAlpha(dc, box, Accent(), 40);
		dc.RestoreDC(saved);
	}
	const bool bFocus = ::GetFocus() == m_grid.GetSafeHwnd();
	const COLORREF frame = bFocus ? RGB(16, 124, 65) : RGB(120, 120, 120);
	const int t = (std::max)(2, static_cast<int>(2 * m_dpi + 0.5));
	dc.FillSolidRect(sel.left - 1, sel.top - 1, sel.Width() + 1, t, frame);
	dc.FillSolidRect(sel.left - 1, sel.bottom - t, sel.Width() + 1, t, frame);
	dc.FillSolidRect(sel.left - 1, sel.top - 1, t, sel.Height() + 1, frame);
	dc.FillSolidRect(sel.right - t, sel.top - 1, t, sel.Height() + 1, frame);
}

void COfficeView::PaintHeaders(CDC& dc, const CRect& rcClient)
{
	const uint32_t fr = (std::min)(m_sheet->frozenRows, m_nExtentRows), fc = (std::min)(m_sheet->frozenCols, m_nExtentCols);
	const int frozenH = static_cast<int>((std::min)(RowY(fr), static_cast<long long>(rcClient.Height()))), frozenW = (std::min)(ColX(fc), static_cast<int>(rcClient.Width()));
	const uint32_t sr1 = (std::min)(m_anchorRow, m_selRow), sr2 = (std::max)(m_anchorRow, m_selRow);
	const uint32_t sc1 = (std::min)(m_anchorCol, m_selCol), sc2 = (std::max)(m_anchorCol, m_selCol);
	dc.FillSolidRect(0, 0, rcClient.right, m_nHeaderH, HeaderBack());
	dc.FillSolidRect(0, 0, m_nHeaderW, rcClient.bottom, HeaderBack());
	CFont* pOld = dc.SelectObject(HeaderFont());
	dc.SetBkMode(TRANSPARENT);
	// column letters (frozen part, then scrolling part)
	for (int part = 0; part < 2; ++part)
	{
		const bool bFrozen = part == 0;
		const CRect clip(bFrozen ? m_nHeaderW : m_nHeaderW + frozenW, 0, bFrozen ? m_nHeaderW + frozenW : rcClient.right, m_nHeaderH);
		if (clip.IsRectEmpty()) continue;
		const int ox = m_nHeaderW - (bFrozen ? 0 : m_nScrollX);
		const uint32_t c0 = (std::max)(bFrozen ? 0u : fc, ColAt(clip.left - ox)), c1 = (std::min)(bFrozen ? fc : m_nExtentCols, ColAt(clip.right - ox) + 1);
		const int saved = dc.SaveDC();
		dc.IntersectClipRect(&clip);
		for (uint32_t c = c0; c < c1; ++c)
		{
			if (ColWidth(c) <= 0) continue;
			CRect r(ox + ColX(c), 0, ox + ColX(c + 1), m_nHeaderH);
			const bool bSel = c >= sc1 && c <= sc2;
			if (bSel) dc.FillSolidRect(&r, HeaderSelected());
			dc.FillSolidRect(r.right - 1, 0, 1, m_nHeaderH, HeaderLine());
			dc.SetTextColor(bSel ? HeaderSelectedText() : HeaderText());
			dc.DrawText(W(ColumnName(c)), r, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
		}
		dc.RestoreDC(saved);
	}
	// row numbers
	for (int part = 0; part < 2; ++part)
	{
		const bool bFrozen = part == 0;
		const CRect clip(0, bFrozen ? m_nHeaderH : m_nHeaderH + frozenH, m_nHeaderW, bFrozen ? m_nHeaderH + frozenH : rcClient.bottom);
		if (clip.IsRectEmpty()) continue;
		const long long oy = m_nHeaderH - (bFrozen ? 0 : m_nScrollY);
		const uint32_t r0 = (std::max)(bFrozen ? 0u : fr, RowAt(clip.top - oy)), r1 = (std::min)(bFrozen ? fr : m_nExtentRows, RowAt(clip.bottom - oy) + 1);
		const int saved = dc.SaveDC();
		dc.IntersectClipRect(&clip);
		for (uint32_t r = r0; r < r1; ++r)
		{
			const int h = RowHeight(r);
			if (h <= 0) continue;
			CRect rc(0, static_cast<int>(oy + RowY(r)), m_nHeaderW, static_cast<int>(oy + RowY(r) + h));
			const bool bSel = r >= sr1 && r <= sr2;
			if (bSel) dc.FillSolidRect(&rc, HeaderSelected());
			dc.FillSolidRect(0, rc.bottom - 1, m_nHeaderW, 1, HeaderLine());
			dc.SetTextColor(bSel ? HeaderSelectedText() : HeaderText());
			CString n;
			n.Format(_T("%u"), r + 1);
			dc.DrawText(n, rc, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
		}
		dc.RestoreDC(saved);
	}
	dc.FillSolidRect(0, m_nHeaderH - 1, rcClient.right, 1, HeaderLine());
	dc.FillSolidRect(m_nHeaderW - 1, 0, 1, rcClient.bottom, HeaderLine());
	// the corner: a triangle, as in Excel (selects everything)
	dc.FillSolidRect(0, 0, m_nHeaderW - 1, m_nHeaderH - 1, HeaderBack());
	dc.SelectObject(pOld);
}

// ------------------------------------------------------------------------------------------------ scrolling

void COfficeView::UpdateGridScrollBars()
{
	if (!m_grid.GetSafeHwnd() || !m_sheet) return;
	const CRect vp = GridViewport();
	const uint32_t fr = (std::min)(m_sheet->frozenRows, m_nExtentRows), fc = (std::min)(m_sheet->frozenCols, m_nExtentCols);
	const long long totalY = RowY(m_nExtentRows) - RowY(fr);
	const int totalX = ColX(m_nExtentCols) - ColX(fc);
	SCROLLINFO si = { sizeof(si), SIF_ALL | SIF_DISABLENOSCROLL };
	si.nMin = 0;
	si.nMax = static_cast<int>((std::min)(totalY, static_cast<long long>(INT_MAX / 2))) - 1;
	si.nPage = static_cast<UINT>((std::max)(1LL, vp.Height() - RowY(fr)));
	si.nPos = m_nScrollY;
	m_grid.SetScrollInfo(SB_VERT, &si, TRUE);
	si.nMax = totalX - 1;
	si.nPage = static_cast<UINT>((std::max)(1, vp.Width() - ColX(fc)));
	si.nPos = m_nScrollX;
	m_grid.SetScrollInfo(SB_HORZ, &si, TRUE);
}

void COfficeView::SetGridScroll(int x, int y)
{
	if (!m_sheet) return;
	const CRect vp = GridViewport();
	const uint32_t fr = (std::min)(m_sheet->frozenRows, m_nExtentRows), fc = (std::min)(m_sheet->frozenCols, m_nExtentCols);
	// scrolling to the end of the grid adds rows and columns (up to Excel's limits)
	const long long maxY0 = RowY(m_nExtentRows) - RowY(fr) - (vp.Height() - RowY(fr));
	if (y > maxY0 && m_nExtentRows < GRID_ROWS) EnsureExtent(RowAt(y + vp.Height()) + 100, 0);
	const int maxX0 = ColX(m_nExtentCols) - ColX(fc) - (vp.Width() - ColX(fc));
	if (x > maxX0 && m_nExtentCols < GRID_COLS) EnsureExtent(0, ColAt(x + vp.Width()) + 10);
	const long long maxY = (std::max)(0LL, RowY(m_nExtentRows) - vp.Height());
	const int maxX = (std::max)(0, ColX(m_nExtentCols) - vp.Width());
	const int nx = (std::max)(0, (std::min)(x, maxX));
	const int ny = static_cast<int>((std::max)(0LL, (std::min)(static_cast<long long>(y), (std::min)(maxY, static_cast<long long>(INT_MAX / 2)))));
	if (nx != m_nScrollX || ny != m_nScrollY)
	{
		m_nScrollX = nx;
		m_nScrollY = ny;
		m_grid.Invalidate(FALSE);
	}
	UpdateGridScrollBars();
}

void COfficeView::EnsureCellVisible(uint32_t row, uint32_t col)
{
	if (!m_sheet) return;
	EnsureExtent(row, col);
	const CRect vp = GridViewport();
	const uint32_t fr = (std::min)(m_sheet->frozenRows, m_nExtentRows), fc = (std::min)(m_sheet->frozenCols, m_nExtentCols);
	const long long frozenH = RowY(fr);
	const int frozenW = ColX(fc);
	long long y = m_nScrollY;
	int x = m_nScrollX;
	if (row >= fr)
	{
		const long long top = RowY(row) - frozenH, bottom = RowY(row + 1) - frozenH, page = vp.Height() - frozenH;
		if (top < y) y = top;
		else if (bottom > y + page) y = (std::min)(top, bottom - page);
	}
	if (col >= fc)
	{
		const int left = ColX(col) - frozenW, right = ColX(col + 1) - frozenW, page = vp.Width() - frozenW;
		if (left < x) x = left;
		else if (right > x + page) x = (std::min)(left, right - page);
	}
	SetGridScroll(x, static_cast<int>((std::min)(y, static_cast<long long>(INT_MAX / 2))));
}

// ------------------------------------------------------------------------------------------------ selection

void COfficeView::ApplyInitialScroll()
{
	// from the top left corner, only as far as the active cell needs (computed again for each new grid size until the
	// user scrolls or selects: a grid laid out small at first must not keep the scroll that size needed)
	if (!m_sheet) return;
	m_nScrollX = m_nScrollY = 0;
	UpdateGridScrollBars();
	EnsureCellVisible(m_selRow, m_selCol);
}

void COfficeView::SelectCell(uint32_t row, uint32_t col, bool bExtend)
{
	if (!m_sheet) return;
	m_bInitialScroll = false;
	row = (std::min)(row, GRID_ROWS - 1);
	col = (std::min)(col, GRID_COLS - 1);
	m_selRow = row;
	m_selCol = col;
	if (!bExtend) { m_anchorRow = row; m_anchorCol = col; }
	EnsureCellVisible(row, col);
	UpdateFormulaBar();
	m_grid.Invalidate(FALSE);
}

void COfficeView::SelectRange(uint32_t r1, uint32_t c1, uint32_t r2, uint32_t c2, bool bScroll)
{
	if (!m_sheet) return;
	m_bInitialScroll = false;
	m_anchorRow = (std::min)(r1, GRID_ROWS - 1);
	m_anchorCol = (std::min)(c1, GRID_COLS - 1);
	m_selRow = (std::min)(r2, GRID_ROWS - 1);
	m_selCol = (std::min)(c2, GRID_COLS - 1);
	if (bScroll) EnsureCellVisible(m_anchorRow, m_anchorCol);
	UpdateFormulaBar();
	m_grid.Invalidate(FALSE);
}

void COfficeView::JumpToEdge(uint32_t& row, uint32_t& col, int dRow, int dCol) const
{
	// Ctrl+arrow: to the edge of the data block, or to the next value, or to the end of the grid
	const Sheet& sheet = *m_sheet;
	auto has = [&](long long r, long long c) { return r >= 0 && c >= 0 && !IsEmptyCell(sheet.FindCell(static_cast<uint32_t>(r), static_cast<uint32_t>(c))); };
	long long r = row, c = col;
	const long long maxR = dRow > 0 ? (std::max)(static_cast<long long>(sheet.usedRows), r + 1) : 0, maxC = dCol > 0 ? (std::max)(static_cast<long long>(sheet.usedCols), c + 1) : 0;
	const bool bHere = has(r, c), bNext = has(r + dRow, c + dCol);
	if (bHere && bNext)
	{
		while (has(r + dRow, c + dCol)) { r += dRow; c += dCol; }
	}
	else
	{
		r += dRow;
		c += dCol;
		while (r >= 0 && c >= 0 && !has(r, c) && (dRow <= 0 || r < maxR) && (dCol <= 0 || c < maxC)) { r += dRow; c += dCol; }
		if (r < 0) r = 0;
		if (c < 0) c = 0;
		if (!has(r, c)) { if (dRow > 0) r = GRID_ROWS - 1; if (dCol > 0) c = GRID_COLS - 1; }
	}
	row = static_cast<uint32_t>((std::min)(r, static_cast<long long>(GRID_ROWS - 1)));
	col = static_cast<uint32_t>((std::min)(c, static_cast<long long>(GRID_COLS - 1)));
}

void COfficeView::MoveSelection(int dRow, int dCol, bool bExtend, bool bJump)
{
	if (!m_sheet) return;
	uint32_t row = m_selRow, col = m_selCol;
	if (bJump) JumpToEdge(row, col, dRow > 0 ? 1 : (dRow < 0 ? -1 : 0), dCol > 0 ? 1 : (dCol < 0 ? -1 : 0));
	else
	{
		// from a merged range: past its edge
		if (const Range* m = m_sheet->MergeAt(row, col))
		{
			if (dRow > 0) row = m->r2; else if (dRow < 0) row = m->r1;
			if (dCol > 0) col = m->c2; else if (dCol < 0) col = m->c1;
		}
		long long r = static_cast<long long>(row) + dRow, c = static_cast<long long>(col) + dCol;
		r = (std::max)(0LL, (std::min)(r, static_cast<long long>(GRID_ROWS - 1)));
		c = (std::max)(0LL, (std::min)(c, static_cast<long long>(GRID_COLS - 1)));
		// hidden rows and columns are passed over
		while (dRow && r > 0 && r < GRID_ROWS - 1 && static_cast<uint32_t>(r) < m_nExtentRows && IsHiddenRow(static_cast<uint32_t>(r))) r += dRow > 0 ? 1 : -1;
		while (dCol && c > 0 && c < GRID_COLS - 1 && static_cast<uint32_t>(c) < m_nExtentCols && IsHiddenCol(static_cast<uint32_t>(c))) c += dCol > 0 ? 1 : -1;
		row = static_cast<uint32_t>(r);
		col = static_cast<uint32_t>(c);
	}
	SelectCell(row, col, bExtend);
}

void COfficeView::UpdateFormulaBar()
{
	if (!m_editAddress.GetSafeHwnd()) return;
	if (!m_sheet || !m_book)
	{
		m_editAddress.SetWindowText(_T(""));
		m_editFormula.SetWindowText(_T(""));
		m_staticNote.SetWindowText(_T(""));
		return;
	}
	const uint32_t r1 = (std::min)(m_anchorRow, m_selRow), r2 = (std::max)(m_anchorRow, m_selRow);
	const uint32_t c1 = (std::min)(m_anchorCol, m_selCol), c2 = (std::max)(m_anchorCol, m_selCol);
	CString address;
	const Range* merge = m_sheet->MergeAt(m_anchorRow, m_anchorCol);
	const bool bSingle = (r1 == r2 && c1 == c2) || (merge && merge->r1 == r1 && merge->c1 == c1 && merge->r2 == r2 && merge->c2 == c2);
	if (bSingle) address = W(Address(m_anchorRow, m_anchorCol));
	else if (r1 == 0 && r2 == GRID_ROWS - 1) address.Format(_T("%s:%s"), W(ColumnName(c1)).GetString(), W(ColumnName(c2)).GetString());
	else if (c1 == 0 && c2 == GRID_COLS - 1) address.Format(_T("%u:%u"), r1 + 1, r2 + 1);
	else address = W(Address(r1, c1)) + _T(":") + W(Address(r2, c2));
	if (::GetFocus() != m_editAddress.GetSafeHwnd()) m_editAddress.SetWindowText(address);
	uint32_t row = m_anchorRow, col = m_anchorCol;
	if (merge) { row = merge->r1; col = merge->c1; }
	CString value;
	if (const Cell* cell = m_sheet->FindCell(row, col))
	{
		std::wstring formula = FormulaText(*m_sheet, row, *cell);
		std::wstring text = formula.empty() ? CellText(*m_book, *m_sheet, *cell) : formula;
		std::replace_if(text.begin(), text.end(), [](wchar_t ch) { return ch == L'\n' || ch == L'\r'; }, L' ');
		if (text.size() > 32767) text.resize(32767);
		value = W(text);
		if (!formula.empty() && (cell->flags & FLAG_NO_VALUE)) value += CString(_T("      ")) + Loc::T("office.no_stored_result", L"(no stored result: the viewer does not calculate)");
	}
	m_editFormula.SetWindowText(value);
	std::wstring note = m_sheet->Comment(row, col);
	if (!note.empty())
	{
		std::replace_if(note.begin(), note.end(), [](wchar_t ch) { return ch == L'\n' || ch == L'\r'; }, L' ');
		if (note.size() > 400) note = note.substr(0, 400) + L"...";
		note = Loc::W("office.note", L"Note: {1}", note);
	}
	const bool bHadNote = m_staticNote.GetWindowTextLength() > 0;
	m_staticNote.SetWindowText(W(note));
	if (bHadNote != !note.empty()) RecalcLayout();
}

void COfficeView::GoToAddress(const CString& strAddress)
{
	if (!m_book) return;
	std::wstring text = Office::Trim(S(strAddress));
	int sheetIndex = m_nSheet;
	const size_t bang = text.rfind(L'!');
	if (bang != std::wstring::npos)
	{
		std::wstring name = text.substr(0, bang);
		text = text.substr(bang + 1);
		if (name.size() >= 2 && name.front() == L'\'' && name.back() == L'\'')
		{
			name = name.substr(1, name.size() - 2);
			for (size_t p = 0; (p = name.find(L"''", p)) != std::wstring::npos; ++p) name.erase(p, 1);
		}
		sheetIndex = -1;
		for (size_t i = 0; i < m_book->sheets.size(); ++i) if (_wcsicmp(m_book->sheets[i].name.c_str(), name.c_str()) == 0) sheetIndex = static_cast<int>(i);
	}
	uint32_t r1 = 0, c1 = 0, r2 = 0, c2 = 0;
	bool ok = sheetIndex >= 0;
	const size_t colon = text.find(L':');
	if (ok)
	{
		if (colon == std::wstring::npos) { ok = ParseAddress(text, r1, c1); r2 = r1; c2 = c1; }
		else ok = ParseAddress(text.substr(0, colon), r1, c1) && ParseAddress(text.substr(colon + 1), r2, c2);
	}
	if (!ok)
	{
		Msg::Show("Office.Address.Invalid", { { L"address", strAddress } });
		UpdateFormulaBar();
		return;
	}
	if (sheetIndex != m_nSheet)
	{
		m_bPendingSelect = true;
		m_pendingRow = r1; m_pendingCol = c1; m_pendingRow2 = r2; m_pendingCol2 = c2;
		ShowSheet(sheetIndex);
	}
	else SelectRange(r1, c1, r2, c2, true);
	m_grid.SetFocus();
}

// ------------------------------------------------------------------------------------------------ copy, links, menu

void COfficeView::CopyCells()
{
	if (!m_sheet || !m_book) return;
	bool bTruncated = false;
	unsigned long long nCells = 0;
	const std::wstring text = SelectionTsv(bTruncated, nCells);
	CopyText(W(text));
	if (bTruncated) Msg::Show("Office.Copy.Truncated", { { L"count", Thousands(nCells) } });
}

std::wstring COfficeView::SelectionTsv(bool& bTruncated, unsigned long long& nCells) const
{
	bTruncated = false;
	nCells = 0;
	if (!m_sheet || !m_book) return std::wstring();
	uint32_t r1 = (std::min)(m_anchorRow, m_selRow), r2 = (std::max)(m_anchorRow, m_selRow);
	uint32_t c1 = (std::min)(m_anchorCol, m_selCol), c2 = (std::max)(m_anchorCol, m_selCol);
	if (const Range* m = m_sheet->MergeAt(m_anchorRow, m_anchorCol)) { if (r1 == r2 && c1 == c2) { r1 = m->r1; c1 = m->c1; r2 = m->r1; c2 = m->c1; } }
	// whole rows and columns: the used part only
	if (m_sheet->usedRows > 0) r2 = (std::min)(r2, m_sheet->usedRows - 1); else r2 = r1;
	if (m_sheet->usedCols > 0) c2 = (std::min)(c2, m_sheet->usedCols - 1); else c2 = c1;
	if (r2 < r1) r2 = r1;
	if (c2 < c1) c2 = c1;
	if (r1 == r2 && c1 == c2)
	{
		nCells = 1;
		return CellDisplay(r1, c1);
	}
	const uint64_t width = static_cast<uint64_t>(c2) - c1 + 1;
	uint64_t rows = static_cast<uint64_t>(r2) - r1 + 1;
	if (rows * width > MAX_COPY_CELLS) { rows = (std::max)(1ull, MAX_COPY_CELLS / width); bTruncated = true; }
	std::wstring out;
	out.reserve(static_cast<size_t>((std::min)(rows * width * 8, static_cast<uint64_t>(MAX_COPY_CHARS))));
	auto it = std::lower_bound(m_sheet->rows.begin(), m_sheet->rows.end(), r1, [](const Row& row, uint32_t r) { return row.index < r; });
	for (uint64_t i = 0; i < rows; ++i)
	{
		const uint32_t r = static_cast<uint32_t>(r1 + i);
		while (it != m_sheet->rows.end() && it->index < r) ++it;
		const Row* row = it != m_sheet->rows.end() && it->index == r ? &*it : nullptr;
		auto cell = row ? std::lower_bound(row->cells.begin(), row->cells.end(), c1, [](const Cell& x, uint32_t c) { return x.col < c; }) : std::vector<Cell>::const_iterator();
		for (uint32_t c = c1; c <= c2; ++c)
		{
			if (c > c1) out += L'\t';
			if (row && cell != row->cells.end() && cell->col == c)
			{
				out += TsvField(FormatCell(*m_book, *m_sheet, *cell).text);
				++cell;
			}
		}
		out += L"\r\n";
		if (out.size() > MAX_COPY_CHARS) { bTruncated = true; rows = i + 1; break; }
	}
	nCells = rows * width;
	return out;
}

void COfficeView::OpenCellLink(uint32_t row, uint32_t col)
{
	if (!m_sheet) return;
	const Link* link = m_sheet->LinkAt(row, col);
	if (!link) return;
	if (!link->address.empty()) OpenExternalLink(link->address);
	else if (!link->location.empty()) GoToAddress(W(link->location));
}

void COfficeView::SetExcelZoom(double zoom)
{
	if (!m_sheet) { m_excelZoom = zoom; return; }
	const uint32_t fr = (std::min)(m_sheet->frozenRows, m_nExtentRows), fc = (std::min)(m_sheet->frozenCols, m_nExtentCols);
	const uint32_t topRow = RowAt(RowY(fr) + m_nScrollY), leftCol = ColAt(ColX(fc) + m_nScrollX);
	m_excelZoom = (std::max)(0.25, (std::min)(4.0, zoom));
	ClearFonts();
	PrepareGeometry();
	m_nScrollY = static_cast<int>((std::min)(RowY(topRow) - RowY(fr), static_cast<long long>(INT_MAX / 2)));
	m_nScrollX = ColX(leftCol) - ColX(fc);
	UpdateGridScrollBars();
	SetGridScroll(m_nScrollX, m_nScrollY);
	m_grid.Invalidate(FALSE);
	m_toolbar.Invalidate(FALSE);
}

void COfficeView::ShowGridMenu(CPoint ptScreen)
{
	if (!m_sheet) return;
	const Link* link = m_sheet->LinkAt(m_anchorRow, m_anchorCol);
	enum { CMD_COPY = 1, CMD_SELECT_ALL, CMD_GOTO, CMD_FIND, CMD_OPEN_LINK, CMD_COPY_LINK, CMD_FORMULA_BAR, CMD_GRIDLINES, CMD_ZOOM_IN, CMD_ZOOM_OUT, CMD_ZOOM_RESET, CMD_INFO };
	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING, CMD_COPY, Loc::T("office.copy", L"&Copy\tCtrl+C"));
	menu.AppendMenu(MF_STRING, CMD_SELECT_ALL, Loc::T("office.select_all", L"Select &All\tCtrl+A"));
	menu.AppendMenu(MF_STRING, CMD_GOTO, Loc::T("office.go_to", L"&Go To...\tCtrl+G"));
	menu.AppendMenu(MF_STRING, CMD_FIND, Loc::T("office.find", L"&Find...\tCtrl+F"));
	if (link)
	{
		menu.AppendMenu(MF_SEPARATOR);
		menu.AppendMenu(MF_STRING, CMD_OPEN_LINK, Loc::T("office.open_link", L"&Open Link..."));
		if (!link->address.empty()) menu.AppendMenu(MF_STRING, CMD_COPY_LINK, Loc::T("office.copy_link_address", L"Copy &Link Address"));
	}
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (m_bFormulaBar ? MF_CHECKED : 0), CMD_FORMULA_BAR, Loc::T("office.formula_bar", L"Formula &Bar"));
	menu.AppendMenu(MF_STRING | (m_bGridLines ? MF_CHECKED : 0), CMD_GRIDLINES, Loc::T("office.grid_lines", L"Grid &Lines"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, CMD_ZOOM_IN, Loc::T("office.zoom_in", L"Zoom &In\tCtrl+Plus"));
	menu.AppendMenu(MF_STRING, CMD_ZOOM_OUT, Loc::T("office.zoom_out", L"Zoom O&ut\tCtrl+Minus"));
	menu.AppendMenu(MF_STRING, CMD_ZOOM_RESET, Loc::T("office.actual_size", L"Actual Si&ze\tCtrl+0"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, CMD_INFO, Loc::T("office.document_information_2", L"Document &Information..."));
	const int cmd = static_cast<int>(menu.TrackPopupMenu(TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_LEFTALIGN, ptScreen.x, ptScreen.y, this));
	switch (cmd)
	{
	case CMD_COPY: CopyCells(); break;
	case CMD_SELECT_ALL: OnEditSelectAll(); break;
	case CMD_GOTO: Execute(ID_OFFICE_GOTO); break;
	case CMD_FIND: ShowFindBar(true); break;
	case CMD_OPEN_LINK: OpenCellLink(m_anchorRow, m_anchorCol); break;
	case CMD_COPY_LINK: if (link) CopyText(W(link->address)); break;
	case CMD_FORMULA_BAR: Execute(ID_OFFICE_FORMULA_BAR); break;
	case CMD_GRIDLINES: Execute(ID_OFFICE_GRIDLINES); break;
	case CMD_ZOOM_IN: Execute(ID_OFFICE_ZOOM_IN); break;
	case CMD_ZOOM_OUT: Execute(ID_OFFICE_ZOOM_OUT); break;
	case CMD_ZOOM_RESET: Execute(ID_OFFICE_ZOOM_RESET); break;
	case CMD_INFO: Execute(ID_OFFICE_INFO); break;
	}
}
