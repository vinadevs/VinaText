/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "../../resource.h"
#include "PromptSectionPanel.h"
#include "../../AppTheme.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

BEGIN_MESSAGE_MAP(CPromptSectionPanel, CWnd)
	ON_WM_CREATE()
	ON_WM_SIZE()
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_MOUSEMOVE()
	ON_WM_LBUTTONUP()
	ON_WM_CAPTURECHANGED()
	ON_WM_CONTEXTMENU()
	ON_NOTIFY(LVN_ITEMCHANGED, 2, &CPromptSectionPanel::OnItemChanged)
	ON_NOTIFY(LVN_BEGINLABELEDIT, 2, &CPromptSectionPanel::OnBeginLabelEdit)
	ON_NOTIFY(LVN_ENDLABELEDIT, 2, &CPromptSectionPanel::OnEndLabelEdit)
	ON_NOTIFY(LVN_BEGINDRAG, 2, &CPromptSectionPanel::OnBeginDrag)
	ON_NOTIFY(NM_CUSTOMDRAW, 2, &CPromptSectionPanel::OnCustomDraw)
END_MESSAGE_MAP()

BOOL CPromptSectionPanel::Create(CWnd* pParent, UINT nID)
{
	return CWnd::CreateEx(WS_EX_CONTROLPARENT, AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), _T(""), WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, CRect(0, 0, 0, 0), pParent, nID);
}

int CPromptSectionPanel::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CWnd::OnCreate(lpCreateStruct) == -1) return -1;
	m_font.CreatePointFont(90, _T("Segoe UI"));
	LOGFONT lf;
	m_font.GetLogFont(&lf);
	lf.lfWeight = FW_SEMIBOLD;
	m_fontBold.CreateFontIndirect(&lf);
	m_bar.Create(this, 1);
	m_bar.onCommand = [this](UINT nID, CPoint) { if (onCommand) onCommand(nID); };
	m_bar.isEnabled = [this](UINT nID) { return !isEnabled || isEnabled(nID); };
	std::vector<CPromptBar::Item> items;
	auto button = [&items](UINT nID, const char* icon, LPCTSTR tip) { CPromptBar::Item i; i.nID = nID; i.szIcon = icon; i.tip = tip; items.push_back(i); };
	button(ID_PROMPT_ADD_SECTION, "file.new", Loc::T("prompt.add_a_section", L"Add a Section"));
	button(ID_PROMPT_DUPLICATE, "edit.duplicate", Loc::T("prompt.duplicate_ctrl_d", L"Duplicate (Ctrl+D)"));
	button(ID_PROMPT_REMOVE, "explorer.delete", Loc::T("prompt.remove_delete", L"Remove (Delete)"));
	items.push_back(CPromptBar::Item());
	button(ID_PROMPT_MOVE_UP, "selection.moveLineUp", Loc::T("prompt.move_up_alt_up", L"Move Up (Alt+Up)"));
	button(ID_PROMPT_MOVE_DOWN, "selection.moveLineDown", Loc::T("prompt.move_down_alt_down", L"Move Down (Alt+Down)"));
	m_bar.Set(std::move(items));
	m_list.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_NOCOLUMNHEADER | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_EDITLABELS | LVS_SHAREIMAGELISTS, CRect(0, 0, 10, 10), this, 2);
	m_list.SetFont(&m_font);
	m_list.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_CHECKBOXES | LVS_EX_LABELTIP);
	m_list.InsertColumn(0, Loc::T("prompt.section", L"Section"), LVCFMT_LEFT, 200);
	m_list.InsertColumn(1, Loc::T("prompt.note", L"Note"), LVCFMT_RIGHT, 60);
	ApplyTheme();
	return 0;
}

// the check boxes in the colors of the theme (state images 1 and 2); they also set the height of the rows
void CPromptSectionPanel::UpdateChecks()
{
	const DialogPalette p = DialogPalette::Current();
	const float k = PromptUI::DpiScale(this);
	auto px = [k](int n) { return static_cast<int>(n * k); };
	const COLORREF back = p.highContrast ? p.back : THEME_COLOR(PanelBackground);
	// the boxes the list made for itself (LVS_EX_CHECKBOXES) belong to nobody once ours replace them
	CImageList* pOldChecks = m_list.SetImageList(nullptr, LVSIL_STATE);
	if (pOldChecks && pOldChecks->m_hImageList != m_checks.m_hImageList) ::ImageList_Destroy(pOldChecks->m_hImageList);
	m_checks.DeleteImageList();
	m_checks.Create(px(22), px(24), ILC_COLOR32, 2, 0);
	CClientDC screen(this);
	for (int i = 0; i < 2; ++i)
	{
		CDC dc;
		dc.CreateCompatibleDC(&screen);
		CBitmap bmp;
		bmp.CreateCompatibleBitmap(&screen, px(22), px(24));
		CBitmap* pOld = dc.SelectObject(&bmp);
		dc.FillSolidRect(0, 0, px(22), px(24), back);
		const CRect box(px(3), px(4), px(19), px(20));
		DialogTheme::FillRound(dc, box, px(5), i ? p.accent : p.field, i ? p.accent : p.secondary);
		if (i)
		{
			CPen pen(PS_SOLID, (std::max)(1, px(2)), p.accentText);
			CPen* pOldPen = dc.SelectObject(&pen);
			const POINT pts[3] = { { box.left + px(4), box.top + px(8) }, { box.left + px(7), box.top + px(11) }, { box.left + px(12), box.top + px(5) } };
			dc.Polyline(pts, 3);
			dc.SelectObject(pOldPen);
		}
		dc.SelectObject(pOld);
		m_checks.Add(&bmp, RGB(0, 0, 0));
	}
	m_list.SetImageList(&m_checks, LVSIL_STATE);
}

void CPromptSectionPanel::ApplyTheme()
{
	if (!m_list.GetSafeHwnd()) return;
	const DialogPalette p = DialogPalette::Current();
	const COLORREF back = p.highContrast ? p.back : THEME_COLOR(PanelBackground), text = p.highContrast ? p.text : THEME_COLOR(PanelForeground);
	::SetWindowTheme(m_list.m_hWnd, p.dark && !p.highContrast ? L"DarkMode_Explorer" : L"Explorer", nullptr);
	m_list.SetBkColor(back);
	m_list.SetTextBkColor(back);
	m_list.SetTextColor(text);
	UpdateChecks();
	m_bar.Invalidate(FALSE);
	m_list.Invalidate();
}

void CPromptSectionPanel::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (!m_list.GetSafeHwnd() || cx <= 0) return;
	const float k = PromptUI::DpiScale(this);
	const int bar = static_cast<int>(34 * k), note = static_cast<int>(56 * k);
	m_bar.MoveWindow(0, 0, cx, bar);
	m_list.MoveWindow(0, bar, cx, (std::max)(0, cy - bar));
	CRect rc;
	m_list.GetClientRect(&rc);
	m_list.SetColumnWidth(0, (std::max)(40, rc.Width() - note));
	m_list.SetColumnWidth(1, note);
}

void CPromptSectionPanel::SetRows(std::vector<Row>&& rows, int nSelect)
{
	m_bUpdating = true;
	const bool bSame = rows.size() == m_rows.size();
	m_rows = std::move(rows);
	m_list.SetRedraw(FALSE);
	if (!bSame) m_list.DeleteAllItems();
	for (int i = 0; i < static_cast<int>(m_rows.size()); ++i)
	{
		const Row& r = m_rows[i];
		if (!bSame) m_list.InsertItem(i, r.text);
		else if (m_list.GetItemText(i, 0) != r.text) m_list.SetItemText(i, 0, r.text);
		if (m_list.GetItemText(i, 1) != r.note) m_list.SetItemText(i, 1, r.note);
		const UINT state = CanMove(r) ? INDEXTOSTATEIMAGEMASK(r.checked ? 2 : 1) : 0;   // no box: not something to turn off
		if (m_list.GetItemState(i, LVIS_STATEIMAGEMASK) != state) m_list.SetItemState(i, state, LVIS_STATEIMAGEMASK);
	}
	if (nSelect >= 0 && nSelect < static_cast<int>(m_rows.size()) && nSelect != Selected())
	{
		m_list.SetItemState(nSelect, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		m_list.EnsureVisible(nSelect, FALSE);
	}
	m_list.SetRedraw(TRUE);
	m_list.Invalidate();
	m_bar.Invalidate(FALSE);
	m_bUpdating = false;
}

int CPromptSectionPanel::Selected() const { return m_list.GetNextItem(-1, LVNI_SELECTED); }

bool CPromptSectionPanel::HasFocus() const { return ::GetFocus() == m_list.m_hWnd; }

void CPromptSectionPanel::BeginRename()
{
	const int i = Selected();
	if (i < 0 || !CanMove(m_rows[i])) return;
	m_list.SetFocus();
	m_list.EditLabel(i);
}

void CPromptSectionPanel::OnItemChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	const NMLISTVIEW* p = reinterpret_cast<NMLISTVIEW*>(pNMHDR);
	*pResult = 0;
	if (m_bUpdating || !(p->uChanged & LVIF_STATE) || p->iItem < 0 || p->iItem >= static_cast<int>(m_rows.size())) return;
	const UINT was = p->uOldState & LVIS_STATEIMAGEMASK, is = p->uNewState & LVIS_STATEIMAGEMASK;
	if (was != is && is)
	{
		if (!CanMove(m_rows[p->iItem])) { m_list.SetItemState(p->iItem, 0, LVIS_STATEIMAGEMASK); return; }   // Space on a row without a box
		const bool on = is == INDEXTOSTATEIMAGEMASK(2);
		if (on != m_rows[p->iItem].checked && onCheck) onCheck(p->iItem, on);
		return;
	}
	if ((p->uNewState & LVIS_SELECTED) && !(p->uOldState & LVIS_SELECTED) && onSelect) onSelect();
}

void CPromptSectionPanel::OnBeginLabelEdit(NMHDR* pNMHDR, LRESULT* pResult)
{
	const int i = reinterpret_cast<NMLVDISPINFO*>(pNMHDR)->item.iItem;
	*pResult = i < 0 || i >= static_cast<int>(m_rows.size()) || !CanMove(m_rows[i]);
	if (*pResult) return;
	if (CEdit* pEdit = m_list.GetEditControl()) pEdit->SetLimitText(200);
}

void CPromptSectionPanel::OnEndLabelEdit(NMHDR* pNMHDR, LRESULT* pResult)
{
	const NMLVDISPINFO* p = reinterpret_cast<NMLVDISPINFO*>(pNMHDR);
	*pResult = FALSE;   // the document changes, then the row
	if (!p->item.pszText || p->item.iItem < 0 || p->item.iItem >= static_cast<int>(m_rows.size())) return;
	CString s(p->item.pszText);
	s.Trim();
	if (!s.IsEmpty() && s != m_rows[p->item.iItem].text && onRename) onRename(p->item.iItem, s);
}

// =============================================================================================== drag and drop

void CPromptSectionPanel::OnBeginDrag(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;
	const int i = reinterpret_cast<NMLISTVIEW*>(pNMHDR)->iItem;
	if (i < 0 || i >= static_cast<int>(m_rows.size()) || !CanMove(m_rows[i])) return;
	m_nDrag = i;
	m_nDrop = -1;
	SetCapture();
}

// the gap nearest to the mouse, among the rows of the same kind
int CPromptSectionPanel::DropTarget(CPoint pt) const
{
	int first = -1, last = -1;
	for (int i = 0; i < static_cast<int>(m_rows.size()); ++i) if (m_rows[i].kind == m_rows[m_nDrag].kind) { if (first < 0) first = i; last = i; }
	CRect rc;
	for (int i = first; i <= last; ++i)
	{
		m_list.GetItemRect(i, &rc, LVIR_BOUNDS);
		if (pt.y < rc.CenterPoint().y) return i;
	}
	return last + 1;
}

void CPromptSectionPanel::OnMouseMove(UINT nFlags, CPoint pt)
{
	if (m_nDrag >= 0)
	{
		CPoint inList(pt);
		ClientToScreen(&inList);
		m_list.ScreenToClient(&inList);
		CRect rc;
		m_list.GetClientRect(&rc);
		if (inList.y < 0) m_list.Scroll(CSize(0, -20));
		else if (inList.y > rc.bottom) m_list.Scroll(CSize(0, 20));
		const int n = DropTarget(inList);
		if (n != m_nDrop) { m_nDrop = n; m_list.Invalidate(); }
		::SetCursor(::LoadCursor(nullptr, IDC_SIZENS));
	}
	CWnd::OnMouseMove(nFlags, pt);
}

void CPromptSectionPanel::EndDrag(bool bDrop)
{
	const int from = m_nDrag, to = m_nDrop;
	m_nDrag = m_nDrop = -1;
	if (GetCapture() == this) ReleaseCapture();
	m_list.Invalidate();
	if (bDrop && from >= 0 && to >= 0 && to != from && to != from + 1 && onMove) onMove(from, to > from ? to - 1 : to);
}

void CPromptSectionPanel::OnLButtonUp(UINT nFlags, CPoint pt)
{
	if (m_nDrag >= 0) EndDrag(true);
	CWnd::OnLButtonUp(nFlags, pt);
}

void CPromptSectionPanel::OnCaptureChanged(CWnd* pWnd)
{
	if (m_nDrag >= 0) EndDrag(false);
	CWnd::OnCaptureChanged(pWnd);
}

// ====================================================================================================== drawing

void CPromptSectionPanel::OnCustomDraw(NMHDR* pNMHDR, LRESULT* pResult)
{
	NMLVCUSTOMDRAW* p = reinterpret_cast<NMLVCUSTOMDRAW*>(pNMHDR);
	*pResult = CDRF_DODEFAULT;
	const int i = static_cast<int>(p->nmcd.dwItemSpec);
	switch (p->nmcd.dwDrawStage)
	{
	case CDDS_PREPAINT: *pResult = CDRF_NOTIFYITEMDRAW | (m_nDrop >= 0 ? CDRF_NOTIFYPOSTPAINT : 0); return;
	case CDDS_ITEMPREPAINT: *pResult = CDRF_NOTIFYSUBITEMDRAW; return;
	case CDDS_ITEMPREPAINT | CDDS_SUBITEM:
	{
		if (i < 0 || i >= static_cast<int>(m_rows.size())) return;
		const DialogPalette c = DialogPalette::Current();
		if (c.highContrast) return;
		const Row& r = m_rows[i];
		const COLORREF text = THEME_COLOR(PanelForeground);
		p->clrText = p->iSubItem == 1 ? (r.state == 2 ? THEME_COLOR(Error) : r.state == 1 ? THEME_COLOR(Warning) : c.secondary) : !r.checked ? c.secondary : text;
		::SelectObject(p->nmcd.hdc, r.kind == Kind::Details || r.kind == Kind::ContextPage ? m_fontBold : m_font);
		*pResult = CDRF_NEWFONT;
		return;
	}
	case CDDS_POSTPAINT:
	{
		CRect rc;
		if (m_rows.empty()) return;
		m_list.GetItemRect((std::min)(m_nDrop, static_cast<int>(m_rows.size()) - 1), &rc, LVIR_BOUNDS);
		const int y = m_nDrop < static_cast<int>(m_rows.size()) ? rc.top : rc.bottom;
		CDC::FromHandle(p->nmcd.hdc)->FillSolidRect(rc.left, (std::max)(0, y - 1), rc.Width(), 2, DialogPalette::Current().accent);
		return;
	}
	}
}

void CPromptSectionPanel::OnContextMenu(CWnd*, CPoint pt)
{
	if (pt.x == -1)
	{
		CRect rc(0, 0, 0, 0);
		const int i = Selected();
		if (i >= 0) m_list.GetItemRect(i, &rc, LVIR_LABEL);
		pt = CPoint(rc.left, rc.bottom);
		m_list.ClientToScreen(&pt);
	}
	m_ptMenu = pt;
	if (onContextMenu) onContextMenu();
}

BOOL CPromptSectionPanel::PreTranslateMessage(MSG* pMsg)
{
	if (IsRenaming())
	{
		// the edit box of the list: Enter, Escape and the editing keys are its own
		if (pMsg->message == WM_KEYDOWN && (pMsg->wParam == VK_RETURN || pMsg->wParam == VK_ESCAPE)) { ::TranslateMessage(pMsg); ::DispatchMessage(pMsg); return TRUE; }
		return PromptUI::DispatchEditKey(pMsg) ? TRUE : CWnd::PreTranslateMessage(pMsg);
	}
	if (pMsg->hwnd != m_list.m_hWnd || (pMsg->message != WM_KEYDOWN && pMsg->message != WM_SYSKEYDOWN)) return CWnd::PreTranslateMessage(pMsg);
	if (m_nDrag >= 0 && pMsg->wParam == VK_ESCAPE) { EndDrag(false); return TRUE; }
	const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0, bShift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0, bAlt = (::GetKeyState(VK_MENU) & 0x8000) != 0;
	UINT nID = 0;
	switch (pMsg->wParam)
	{
	case VK_F2: if (!bCtrl && !bShift && !bAlt) { BeginRename(); return TRUE; } break;
	case VK_DELETE: if (!bCtrl && !bAlt) nID = ID_PROMPT_REMOVE; break;
	case 'D': if (bCtrl && !bShift && !bAlt) nID = ID_PROMPT_DUPLICATE; break;
	case VK_UP: if (bAlt && !bCtrl && !bShift) nID = ID_PROMPT_MOVE_UP; break;
	case VK_DOWN: if (bAlt && !bCtrl && !bShift) nID = ID_PROMPT_MOVE_DOWN; break;
	}
	if (nID) { if (onCommand && (!isEnabled || isEnabled(nID))) onCommand(nID); return TRUE; }
	return CWnd::PreTranslateMessage(pMsg);
}
