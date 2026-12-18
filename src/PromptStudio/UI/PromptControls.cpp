/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "../../LanguageUI.h"
#include "PromptControls.h"
#include "../../OfficeViewCommon.h"
#include "../../IconManager.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using namespace OfficeViewCommon;

namespace PromptUI
{
	CString W(const std::string& utf8) { return CString(Prompt::Widen(utf8).c_str()); }
	std::string N(const CString& s) { return Prompt::Narrow(std::wstring(s)); }
	CString Thousands(size_t n) { return OfficeViewCommon::Thousands(n); }

	float DpiScale(CWnd* pWnd)
	{
		CClientDC dc(pWnd);
		return dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	}

	bool DispatchEditKey(MSG* pMsg)
	{
		if (pMsg->message != WM_KEYDOWN) return false;
		TCHAR cls[16] = {};
		::GetClassName(pMsg->hwnd, cls, _countof(cls));
		if (_tcsicmp(cls, _T("Edit")) != 0) return false;
		const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0, bShift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0, bAlt = (::GetKeyState(VK_MENU) & 0x8000) != 0;
		const WPARAM vk = pMsg->wParam;
		if (bCtrl && !bAlt && !bShift && vk == 'A') { ::SendMessage(pMsg->hwnd, EM_SETSEL, 0, -1); return true; }
		const bool bArrow = vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN || vk == VK_HOME || vk == VK_END || vk == VK_PRIOR || vk == VK_NEXT;
		if (bAlt) return false;
		if (bCtrl ? (vk == 'C' || vk == 'V' || vk == 'X' || vk == VK_INSERT || vk == VK_BACK || vk == VK_DELETE || bArrow)
			: (vk == VK_DELETE || vk == VK_BACK || vk == VK_INSERT || vk == VK_SPACE || vk == VK_RETURN || bArrow))
		{
			::TranslateMessage(pMsg);
			::DispatchMessage(pMsg);
			return true;
		}
		return false;
	}
}

// ====================================================================================================== bar

BEGIN_MESSAGE_MAP(CPromptBar, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSELEAVE()
	ON_WM_LBUTTONUP()
	ON_WM_SIZE()
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CPromptBar::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT CPromptBar::OnLanguageChanged(WPARAM, LPARAM)
{
	for (Item& i : m_items) { LanguageUI::Retext(i.text); LanguageUI::Retext(i.tip); }
	Relayout();
	return 0;
}

BOOL CPromptBar::Create(CWnd* pParent, UINT nID)
{
	return CWnd::Create(AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(nullptr, IDC_ARROW)), _T(""), WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, CRect(0, 0, 0, 0), pParent, nID);
}

void CPromptBar::Set(std::vector<Item>&& items)
{
	m_items = std::move(items);
	m_nHot = -1;
	if (GetSafeHwnd()) { Relayout(); Invalidate(FALSE); }
}

void CPromptBar::SetRight(const CString& s)
{
	if (s == m_strRight) return;
	m_strRight = s;
	if (GetSafeHwnd()) { Relayout(); Invalidate(FALSE); }
}

void CPromptBar::Relayout()
{
	if (!GetSafeHwnd()) return;
	if (!m_font.GetSafeHandle()) m_font.CreatePointFont(90, _T("Segoe UI"));
	if (!m_tips.GetSafeHwnd()) m_tips.Create(this, TTS_ALWAYSTIP | TTS_NOPREFIX);
	CRect rc;
	GetClientRect(&rc);
	CClientDC dc(this);
	CFont* pOld = dc.SelectObject(&m_font);
	const float k = PromptUI::DpiScale(this);
	auto px = [k](int n) { return static_cast<int>(n * k); };
	for (int i = 1; i <= m_nTips; ++i) m_tips.DelTool(this, i);
	m_nTips = 0;
	const int right = rc.right - (m_strRight.IsEmpty() ? px(4) : dc.GetTextExtent(m_strRight).cx + px(16));
	const int height = (std::min)(static_cast<int>(rc.Height()) - 2, px(28)), top = (rc.Height() - height) / 2;
	int x = px(6);
	for (Item& i : m_items)
	{
		const int wText = i.text.IsEmpty() ? 0 : dc.GetTextExtent(i.text).cx;
		int w = !i.nID && i.text.IsEmpty() ? px(9) : !i.nID ? wText + px(12) : i.szIcon ? px(28) + (wText ? wText + px(4) : 0) : wText + px(16);
		if (!i.nID) w = (std::max)(0, (std::min)(w, right - x));   // a long text is cut, a button never
		i.rect = CRect(x, top, x + w, top + height);
		x += w + (i.nID ? px(2) : 0);
		if (!i.tip.IsEmpty() && m_tips.GetSafeHwnd()) m_tips.AddTool(this, i.tip, i.rect, ++m_nTips);
	}
	dc.SelectObject(pOld);
}

void CPromptBar::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	Relayout();
	Invalidate(FALSE);
}

BOOL CPromptBar::PreTranslateMessage(MSG* pMsg)
{
	if (m_tips.GetSafeHwnd()) m_tips.RelayEvent(pMsg);
	return CWnd::PreTranslateMessage(pMsg);
}

void CPromptBar::OnPaint()
{
	CPaintDC paint(this);
	CRect rc;
	GetClientRect(&rc);
	if (rc.IsRectEmpty()) return;
	CDC dc;
	dc.CreateCompatibleDC(&paint);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&paint, rc.Width(), rc.Height());
	CBitmap* pOldBmp = dc.SelectObject(&bmp);
	const COLORREF back = BarBackground();
	dc.FillSolidRect(&rc, back);
	dc.FillSolidRect(rc.left, m_bTopLine ? rc.top : rc.bottom - 1, rc.Width(), 1, BarLine());
	CFont* pOldFont = dc.SelectObject(&m_font);
	dc.SetBkMode(TRANSPARENT);
	const float k = PromptUI::DpiScale(this);
	const int iconPx = static_cast<int>(20 * k);
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		const Item& item = m_items[i];
		if (!item.nID && item.text.IsEmpty()) { dc.FillSolidRect(item.rect.CenterPoint().x, item.rect.top + 4, 1, item.rect.Height() - 8, BarLine()); continue; }
		const bool bEnabled = !item.nID || !isEnabled || isEnabled(item.nID);
		const bool bChecked = item.nID && isChecked && isChecked(item.nID);
		const bool bHot = static_cast<int>(i) == m_nHot && bEnabled;
		const COLORREF fill = bChecked ? BarChecked() : (bHot ? BarHot() : back);
		if (bChecked || bHot) DialogTheme::FillRound(dc, item.rect, static_cast<int>(6 * k), fill, fill);
		CRect text(item.rect);
		if (item.szIcon)
		{
			if (HICON hIcon = IconMgr.GetIcon(item.szIcon, iconPx, fill))
			{
				const CPoint at(item.rect.left + static_cast<int>(4 * k), item.rect.CenterPoint().y - iconPx / 2);
				if (bEnabled) ::DrawIconEx(dc, at.x, at.y, hIcon, iconPx, iconPx, 0, nullptr, DI_NORMAL);
				else
				{
					// disabled: the icon faded into the bar
					CDC mem;
					mem.CreateCompatibleDC(&dc);
					CBitmap icon;
					icon.CreateCompatibleBitmap(&dc, iconPx, iconPx);
					CBitmap* pOldIcon = mem.SelectObject(&icon);
					mem.FillSolidRect(0, 0, iconPx, iconPx, back);
					::DrawIconEx(mem, 0, 0, hIcon, iconPx, iconPx, 0, nullptr, DI_NORMAL);
					BLENDFUNCTION bf = { AC_SRC_OVER, 0, 90, 0 };
					::AlphaBlend(dc, at.x, at.y, iconPx, iconPx, mem, 0, 0, iconPx, iconPx, bf);
					mem.SelectObject(pOldIcon);
				}
			}
			text.left += static_cast<int>(28 * k);
		}
		if (!item.text.IsEmpty())
		{
			dc.SetTextColor(bEnabled && item.nID ? BarText() : BarSecondaryText());
			dc.DrawText(item.text, &text, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | (item.szIcon || !item.nID ? DT_LEFT : DT_CENTER));
		}
	}
	if (!m_strRight.IsEmpty())
	{
		dc.SetTextColor(BarSecondaryText());
		CRect r(rc);
		r.right -= static_cast<int>(8 * k);
		dc.DrawText(m_strRight, &r, DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_NOPREFIX);
	}
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOldFont);
	dc.SelectObject(pOldBmp);
}

int CPromptBar::HitTest(CPoint pt) const
{
	for (size_t i = 0; i < m_items.size(); ++i) if (m_items[i].nID && m_items[i].rect.PtInRect(pt)) return static_cast<int>(i);
	return -1;
}

void CPromptBar::OnMouseMove(UINT nFlags, CPoint pt)
{
	const int nHot = HitTest(pt);
	if (nHot != m_nHot)
	{
		m_nHot = nHot;
		Invalidate(FALSE);
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
		::TrackMouseEvent(&tme);
	}
	CWnd::OnMouseMove(nFlags, pt);
}

void CPromptBar::OnMouseLeave()
{
	m_nHot = -1;
	Invalidate(FALSE);
}

void CPromptBar::OnLButtonUp(UINT nFlags, CPoint pt)
{
	CWnd::OnLButtonUp(nFlags, pt);
	const int i = HitTest(pt);
	if (i < 0) return;
	const UINT nID = m_items[i].nID;   // the command may replace the items
	if (isEnabled && !isEnabled(nID)) return;
	CPoint below(m_items[i].rect.left, m_items[i].rect.bottom);
	ClientToScreen(&below);
	if (onCommand) { auto f = onCommand; f(nID, below); }
}

// ===================================================================================================== grid

BEGIN_MESSAGE_MAP(CPromptGrid, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONDBLCLK()
	ON_WM_CONTEXTMENU()
	ON_WM_VSCROLL()
	ON_WM_KEYDOWN()
	ON_WM_CHAR()
	ON_WM_SETFOCUS()
	ON_WM_KILLFOCUS()
	ON_WM_GETDLGCODE()
	ON_WM_CTLCOLOR()
	ON_EN_CHANGE(1, OnEditChange)
	ON_EN_KILLFOCUS(1, OnEditKillFocus)
END_MESSAGE_MAP()

namespace
{
	constexpr int MAX_VISIBLE_ROWS = 10;
	enum GridMenu { GM_EDIT = 1, GM_INSERT, GM_DELETE, GM_UP, GM_DOWN, GM_COPY, GM_PASTE };
}

BOOL CPromptGrid::Create(CWnd* pParent, UINT nID, const std::vector<CString>& columns, bool bList)
{
	m_columns = columns.empty() ? std::vector<CString>(1) : columns;
	m_bList = bList;
	if (!CWnd::Create(AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(nullptr, IDC_ARROW)), _T(""), WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_VSCROLL, CRect(0, 0, 10, 10), pParent, nID)) return FALSE;
	// several lines: a line end that came with a pasted cell is kept
	m_edit.Create(WS_CHILD | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL, CRect(0, 0, 10, 10), this, 1);
	m_edit.SetLimitText(0);
	UpdateScroll();
	return TRUE;
}

int CPromptGrid::Px(int n) const { return static_cast<int>(n * PromptUI::DpiScale(const_cast<CPromptGrid*>(this))); }

void CPromptGrid::SetPalette(const DialogPalette* pPalette, CFont* pFont)
{
	m_pPalette = pPalette;
	m_pFont = pFont;
	m_brush.DeleteObject();
	m_brush.CreateSolidBrush(pPalette->field);
	m_edit.SetFont(pFont);
	DialogTheme::ThemeControl(m_hWnd, pPalette->dark, L"DarkMode_Explorer");
	Invalidate(FALSE);
}

void CPromptGrid::SetRows(const Rows& rows)
{
	if (rows == m_rows) return;
	const int nOld = WantedHeight();
	m_rows = rows;
	for (auto& r : m_rows) r.resize(m_columns.size());
	m_nRow = (std::min)(m_nRow, static_cast<int>(m_rows.size()));
	if (IsEditing())
	{
		m_bUpdating = true;
		const CString s = m_nRow < static_cast<int>(m_rows.size()) ? m_rows[m_nRow][m_nCol] : CString();
		CString now;
		m_edit.GetWindowText(now);
		if (now != s) { m_edit.SetWindowText(s); m_edit.SetSel(s.GetLength(), s.GetLength()); }
		m_bUpdating = false;
	}
	UpdateScroll();
	Invalidate(FALSE);
	if (onHeight && WantedHeight() != nOld) onHeight();
}

int CPromptGrid::WantedHeight() const
{
	return HeaderHeight() + (std::min)(MAX_VISIBLE_ROWS, static_cast<int>(m_rows.size()) + 1) * RowHeight();
}

int CPromptGrid::ColumnWidth() const
{
	CRect rc;
	GetClientRect(&rc);
	return (std::max)(Px(90), rc.Width() / (std::max)(1, static_cast<int>(m_columns.size())));
}

int CPromptGrid::VisibleRows() const
{
	CRect rc;
	GetClientRect(&rc);
	return (std::max)(1, (rc.Height() - HeaderHeight()) / RowHeight());
}

CRect CPromptGrid::CellRect(int nRow, int nCol) const
{
	CRect rc;
	GetClientRect(&rc);
	const int w = ColumnWidth(), x = (nCol - m_nLeft) * w, y = HeaderHeight() + (nRow - m_nTop) * RowHeight();
	const bool bLast = nCol + 1 == static_cast<int>(m_columns.size());
	return CRect(x, y, bLast ? (std::max)(static_cast<int>(rc.right), x + w) : x + w, y + RowHeight());
}

void CPromptGrid::UpdateScroll()
{
	if (!GetSafeHwnd()) return;
	const int n = static_cast<int>(m_rows.size()) + 1, page = VisibleRows();
	m_nTop = (std::max)(0, (std::min)(m_nTop, n - page));
	SCROLLINFO si = { sizeof(si), SIF_ALL, 0, n - 1, static_cast<UINT>(page), m_nTop, 0 };
	SetScrollInfo(SB_VERT, &si);
}

void CPromptGrid::Go(int nRow, int nCol)
{
	EndEdit();
	m_nRow = (std::max)(0, (std::min)(nRow, static_cast<int>(m_rows.size())));
	m_nCol = (std::max)(0, (std::min)(nCol, static_cast<int>(m_columns.size()) - 1));
	const int page = VisibleRows();
	if (m_nRow < m_nTop) m_nTop = m_nRow;
	if (m_nRow >= m_nTop + page) m_nTop = m_nRow - page + 1;
	CRect rc;
	GetClientRect(&rc);
	const int columns = (std::max)(1, rc.Width() / ColumnWidth());
	if (m_nCol < m_nLeft) m_nLeft = m_nCol;
	if (m_nCol >= m_nLeft + columns) m_nLeft = m_nCol - columns + 1;
	UpdateScroll();
	Invalidate(FALSE);
}

void CPromptGrid::Changed(bool typing, int nOldHeight)
{
	UpdateScroll();
	Invalidate(FALSE);
	if (onHeight && WantedHeight() != nOldHeight) onHeight();
	if (onChange) onChange(typing);
}

void CPromptGrid::BeginEdit(LPCTSTR szText)
{
	CRect rc = CellRect(m_nRow, m_nCol);
	rc.DeflateRect(Px(5), Px(4), Px(3), Px(2));
	m_bUpdating = true;
	const CString s = m_nRow < static_cast<int>(m_rows.size()) ? m_rows[m_nRow][m_nCol] : CString();
	m_edit.SetWindowText(s);
	m_edit.MoveWindow(&rc);
	m_edit.ShowWindow(SW_SHOW);
	m_edit.SetFocus();
	m_edit.SetSel(0, -1);
	m_bUpdating = false;
	if (szText) { m_edit.ReplaceSel(szText); m_edit.SetSel(m_edit.GetWindowTextLength(), m_edit.GetWindowTextLength()); }
	Invalidate(FALSE);
}

void CPromptGrid::EndEdit()
{
	if (!IsEditing()) return;
	const bool bFocus = ::GetFocus() == m_edit.m_hWnd;
	m_edit.ShowWindow(SW_HIDE);
	if (bFocus) SetFocus();
	Invalidate(FALSE);
}

void CPromptGrid::OnEditChange()
{
	if (m_bUpdating || !IsEditing()) return;
	const int nOld = WantedHeight();
	CString s;
	m_edit.GetWindowText(s);
	if (m_nRow == static_cast<int>(m_rows.size()))
	{
		if (s.IsEmpty()) return;
		m_rows.push_back(std::vector<CString>(m_columns.size()));
	}
	m_rows[m_nRow][m_nCol] = s;
	Changed(true, nOld);
}

void CPromptGrid::OnEditKillFocus()
{
	if (IsEditing()) { m_edit.ShowWindow(SW_HIDE); Invalidate(FALSE); }
}

void CPromptGrid::DeleteRow()
{
	EndEdit();
	if (m_nRow >= static_cast<int>(m_rows.size())) return;
	const int nOld = WantedHeight();
	m_rows.erase(m_rows.begin() + m_nRow);
	Changed(false, nOld);
}

void CPromptGrid::InsertRow()
{
	EndEdit();
	const int nOld = WantedHeight();
	m_rows.insert(m_rows.begin() + (std::min)(m_nRow, static_cast<int>(m_rows.size())), std::vector<CString>(m_columns.size()));
	Changed(false, nOld);
	Go(m_nRow, 0);
	BeginEdit();
}

void CPromptGrid::MoveRow(int nBy)
{
	EndEdit();
	const int to = m_nRow + nBy;
	if (m_nRow >= static_cast<int>(m_rows.size()) || to < 0 || to >= static_cast<int>(m_rows.size())) return;
	std::swap(m_rows[m_nRow], m_rows[to]);
	Changed(false, WantedHeight());
	Go(to, m_nCol);
}

BOOL CPromptGrid::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message == WM_KEYDOWN && IsEditing() && pMsg->hwnd == m_edit.m_hWnd)
	{
		const bool bShift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0, bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
		switch (pMsg->wParam)
		{
		case VK_ESCAPE: EndEdit(); return TRUE;
		case VK_RETURN:
			if (m_nRow < static_cast<int>(m_rows.size())) { Go(m_nRow + 1, m_bList ? 0 : m_nCol); BeginEdit(); }
			else EndEdit();
			return TRUE;
		case VK_UP: case VK_DOWN: if (!bCtrl) { Go(m_nRow + (pMsg->wParam == VK_UP ? -1 : 1), m_nCol); BeginEdit(); return TRUE; } break;
		case VK_TAB:
		{
			if (bCtrl) break;
			const int columns = static_cast<int>(m_columns.size());
			int n = m_nRow * columns + m_nCol + (bShift ? -1 : 1);
			const bool bEmptyEnd = m_nRow == static_cast<int>(m_rows.size()) && !bShift;   // nothing entered in the last row: go on to the next control
			if (n < 0 || bEmptyEnd) { EndEdit(); break; }
			Go(n / columns, n % columns);
			BeginEdit();
			return TRUE;
		}
		}
	}
	if (pMsg->message == WM_KEYDOWN && pMsg->hwnd == m_hWnd)
	{
		const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
		// keys of the grid, before the commands of the main window take them
		if (pMsg->wParam == VK_DELETE || pMsg->wParam == VK_F2 || (bCtrl && (pMsg->wParam == 'C' || pMsg->wParam == 'V')))
		{
			SendMessage(WM_KEYDOWN, pMsg->wParam, pMsg->lParam);
			return TRUE;
		}
	}
	if (pMsg->message == WM_SYSKEYDOWN && (pMsg->wParam == VK_UP || pMsg->wParam == VK_DOWN) && (pMsg->hwnd == m_hWnd || pMsg->hwnd == m_edit.m_hWnd))
	{
		MoveRow(pMsg->wParam == VK_UP ? -1 : 1);
		return TRUE;
	}
	return CWnd::PreTranslateMessage(pMsg);
}

void CPromptGrid::OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
	switch (nChar)
	{
	case VK_UP: Go(m_nRow - 1, m_nCol); return;
	case VK_DOWN: Go(m_nRow + 1, m_nCol); return;
	case VK_LEFT: Go(m_nRow, m_nCol - 1); return;
	case VK_RIGHT: Go(m_nRow, m_nCol + 1); return;
	case VK_HOME: Go(bCtrl ? 0 : m_nRow, 0); return;
	case VK_END: Go(bCtrl ? static_cast<int>(m_rows.size()) : m_nRow, static_cast<int>(m_columns.size()) - 1); return;
	case VK_PRIOR: Go(m_nRow - VisibleRows(), m_nCol); return;
	case VK_NEXT: Go(m_nRow + VisibleRows(), m_nCol); return;
	case VK_F2: BeginEdit(); return;
	case VK_DELETE:
		if (bCtrl || m_bList) { DeleteRow(); return; }
		if (m_nRow < static_cast<int>(m_rows.size()) && !m_rows[m_nRow][m_nCol].IsEmpty()) { m_rows[m_nRow][m_nCol].Empty(); Changed(false, WantedHeight()); }
		return;
	case 'C':
		if (bCtrl && m_nRow < static_cast<int>(m_rows.size()))
		{
			CString s;
			for (size_t i = 0; i < m_columns.size(); ++i) s += (i ? _T("\t") : _T("")) + m_rows[m_nRow][i];
			CopyToClipboard(m_hWnd, s);
		}
		return;
	case 'V':
		if (bCtrl && OpenClipboard())
		{
			CString s;
			if (HANDLE h = ::GetClipboardData(CF_UNICODETEXT)) if (const wchar_t* p = static_cast<const wchar_t*>(::GlobalLock(h))) { s = p; ::GlobalUnlock(h); }
			CloseClipboard();
			const int nOld = WantedHeight();
			int at = m_nRow;
			for (const std::string& line : Prompt::Lines(Prompt::ToLf(PromptUI::N(s))))
			{
				if (Prompt::Trim(line).empty()) continue;
				std::vector<CString> row;
				if (m_bList) row.push_back(PromptUI::W(Prompt::Trim(line)));
				else for (const std::string& c : Prompt::Split(line, '\t')) row.push_back(PromptUI::W(c));
				row.resize(m_columns.size());
				m_rows.insert(m_rows.begin() + (std::min)(at, static_cast<int>(m_rows.size())), row);
				++at;
			}
			if (at != m_nRow) { Changed(false, nOld); Go(at, m_nCol); }
		}
		return;
	}
	CWnd::OnKeyDown(nChar, nRepCnt, nFlags);
}

void CPromptGrid::OnChar(UINT nChar, UINT, UINT)
{
	if (nChar == VK_RETURN) { BeginEdit(); return; }
	if (nChar < 32) return;
	const TCHAR s[2] = { static_cast<TCHAR>(nChar), 0 };
	BeginEdit(s);
}

void CPromptGrid::OnSetFocus(CWnd* pOld) { CWnd::OnSetFocus(pOld); Invalidate(FALSE); }
void CPromptGrid::OnKillFocus(CWnd* pNew) { CWnd::OnKillFocus(pNew); Invalidate(FALSE); }

void CPromptGrid::OnLButtonDown(UINT nFlags, CPoint pt)
{
	SetFocus();
	if (pt.y >= HeaderHeight())
	{
		const int nRow = m_nTop + (pt.y - HeaderHeight()) / RowHeight(), nCol = (std::min<int>)(static_cast<int>(m_columns.size()) - 1, m_nLeft + pt.x / ColumnWidth());
		const bool bAgain = nRow == m_nRow && nCol == m_nCol;
		Go(nRow, nCol);
		if (bAgain || nRow >= static_cast<int>(m_rows.size())) BeginEdit();   // the selected cell, or the empty row
	}
	CWnd::OnLButtonDown(nFlags, pt);
}

void CPromptGrid::OnLButtonDblClk(UINT, CPoint pt) { if (pt.y >= HeaderHeight()) BeginEdit(); }

void CPromptGrid::OnContextMenu(CWnd*, CPoint pt)
{
	CPoint client(pt);
	ScreenToClient(&client);
	if (pt.x == -1) { client = CellRect(m_nRow, m_nCol).CenterPoint(); pt = client; ClientToScreen(&pt); }
	else if (client.y >= HeaderHeight()) Go(m_nTop + (client.y - HeaderHeight()) / RowHeight(), (std::min<int>)(static_cast<int>(m_columns.size()) - 1, m_nLeft + client.x / ColumnWidth()));
	SetFocus();
	const bool bRow = m_nRow < static_cast<int>(m_rows.size());
	CMenu menu;
	menu.CreatePopupMenu();
	auto add = [&menu](UINT id, LPCTSTR text, bool bEnabled) { menu.AppendMenu(MF_STRING | (bEnabled ? 0 : MF_GRAYED), id, text); };
	add(GM_EDIT, Loc::T("prompt.edit", L"&Edit\tF2"), true);
	add(GM_INSERT, Loc::T("prompt.insert_row", L"&Insert Row"), true);
	add(GM_DELETE, Loc::T("prompt.delete_row", L"&Delete Row\tCtrl+Delete"), bRow);
	menu.AppendMenu(MF_SEPARATOR);
	add(GM_UP, Loc::T("prompt.move_up", L"Move &Up\tAlt+Up"), bRow && m_nRow > 0);
	add(GM_DOWN, Loc::T("prompt.move_down", L"Move Do&wn\tAlt+Down"), bRow && m_nRow + 1 < static_cast<int>(m_rows.size()));
	menu.AppendMenu(MF_SEPARATOR);
	add(GM_COPY, Loc::T("prompt.copy_row", L"&Copy Row\tCtrl+C"), bRow);
	add(GM_PASTE, Loc::T("prompt.paste_rows", L"&Paste Rows\tCtrl+V"), ::IsClipboardFormatAvailable(CF_UNICODETEXT) != FALSE);
	const int n = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, this);
	switch (n)
	{
	case GM_EDIT: BeginEdit(); break;
	case GM_INSERT: InsertRow(); break;
	case GM_DELETE: DeleteRow(); break;
	case GM_UP: MoveRow(-1); break;
	case GM_DOWN: MoveRow(1); break;
	case GM_COPY: case GM_PASTE:
	{
		// the same code as the keys
		BYTE state[256], changed[256];
		::GetKeyboardState(state);
		memcpy(changed, state, sizeof(state));
		changed[VK_CONTROL] = 0x80;
		::SetKeyboardState(changed);
		OnKeyDown(n == GM_COPY ? 'C' : 'V', 1, 0);
		::SetKeyboardState(state);
		break;
	}
	}
}

void CPromptGrid::OnVScroll(UINT nSBCode, UINT, CScrollBar*)
{
	EndEdit();
	SCROLLINFO si = { sizeof(si), SIF_ALL };
	GetScrollInfo(SB_VERT, &si);
	int n = m_nTop;
	switch (nSBCode)
	{
	case SB_LINEUP: --n; break;
	case SB_LINEDOWN: ++n; break;
	case SB_PAGEUP: n -= VisibleRows(); break;
	case SB_PAGEDOWN: n += VisibleRows(); break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: n = si.nTrackPos; break;
	case SB_TOP: n = 0; break;
	case SB_BOTTOM: n = si.nMax; break;
	}
	m_nTop = n;
	UpdateScroll();
	Invalidate(FALSE);
}

void CPromptGrid::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	UpdateScroll();
	if (IsEditing())
	{
		CRect rc = CellRect(m_nRow, m_nCol);
		rc.DeflateRect(Px(5), Px(4), Px(3), Px(2));
		m_edit.MoveWindow(&rc);
	}
	Invalidate(FALSE);
}

HBRUSH CPromptGrid::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	if (!m_pPalette || m_pPalette->highContrast) return CWnd::OnCtlColor(pDC, pWnd, nCtlColor);
	pDC->SetTextColor(m_pPalette->text);
	pDC->SetBkColor(m_pPalette->field);
	return m_brush;
}

void CPromptGrid::OnPaint()
{
	CPaintDC paint(this);
	CRect rc;
	GetClientRect(&rc);
	if (rc.IsRectEmpty() || !m_pPalette) return;
	const DialogPalette& p = *m_pPalette;
	CDC dc;
	dc.CreateCompatibleDC(&paint);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&paint, rc.Width(), rc.Height());
	CBitmap* pOldBmp = dc.SelectObject(&bmp);
	CFont* pOldFont = dc.SelectObject(m_pFont);
	dc.SetBkMode(TRANSPARENT);
	dc.FillSolidRect(&rc, p.field);
	const bool bFocus = ::GetFocus() == m_hWnd;
	const int columns = static_cast<int>(m_columns.size()), pad = Px(6);
	if (!m_bList)
	{
		dc.FillSolidRect(0, 0, rc.Width(), HeaderHeight(), p.side);
		dc.SetTextColor(p.secondary);
		for (int c = m_nLeft; c < columns; ++c)
		{
			CRect r = CellRect(m_nTop, c);
			if (r.left >= rc.right) break;
			r.top = 0; r.bottom = HeaderHeight();
			r.DeflateRect(pad, 0);
			dc.DrawText(m_columns[c], &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
		}
	}
	const int total = static_cast<int>(m_rows.size()) + 1;
	for (int row = m_nTop; row < total; ++row)
	{
		CRect line = CellRect(row, m_nLeft);
		if (line.top >= rc.bottom) break;
		for (int c = m_nLeft; c < columns; ++c)
		{
			CRect r = CellRect(row, c);
			if (r.left >= rc.right) break;
			const bool bSelected = row == m_nRow && c == m_nCol;
			if (bSelected && bFocus) dc.FillSolidRect(&r, p.selection);
			CString s = row + 1 < total ? m_rows[row][c] : (c == 0 ? CString(Loc::T("prompt.add", L"+ Add")) : CString());
			s.Replace(_T("\r\n"), _T(" \x21B5 "));
			s.Replace(_T("\n"), _T(" \x21B5 "));
			dc.SetTextColor(row + 1 < total ? (p.highContrast && bSelected && bFocus ? p.accentText : p.text) : p.secondary);
			CRect t(r);
			t.DeflateRect(pad, 0);
			dc.DrawText(s, &t, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
			if (c + 1 < columns) dc.FillSolidRect(r.right - 1, r.top, 1, r.Height(), p.border);
		}
		dc.FillSolidRect(0, line.bottom - 1, rc.Width(), 1, DialogTheme::Blend(p.field, p.border, 60));
	}
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOldFont);
	dc.SelectObject(pOldBmp);
}
