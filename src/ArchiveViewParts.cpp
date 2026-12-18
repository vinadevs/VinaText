/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// The archive tab: its bars, the preview pane, the layout and the colors.

#include "stdafx.h"
#include "ResourceText.h"
#include "LanguageUI.h"
#include "VinaTextApp.h"
#include "ArchiveDoc.h"
#include "ArchiveView.h"
#include "OfficeViewCommon.h"
#include "AppSettings.h"
#include "IconManager.h"
#include "AppTheme.h"
#include "DialogTheme.h"
#include <uxtheme.h>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using namespace OfficeViewCommon;

// ================================================================================================ bars

BEGIN_MESSAGE_MAP(CArchiveBar, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSELEAVE()
	ON_WM_LBUTTONUP()
	ON_WM_SIZE()
	ON_WM_CTLCOLOR()
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CArchiveBar::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT CArchiveBar::OnLanguageChanged(WPARAM, LPARAM)
{
	for (Item& i : m_items) { LanguageUI::Retext(i.text); LanguageUI::Retext(i.tip); }
	Relayout();
	return 0;
}

void CArchiveBar::Set(std::vector<Item>&& items)
{
	m_items = std::move(items);
	m_nHot = -1;
	if (GetSafeHwnd()) { Relayout(); Invalidate(FALSE); }
}

void CArchiveBar::Relayout()
{
	if (!GetSafeHwnd()) return;
	if (!m_font.GetSafeHandle()) m_font.CreatePointFont(90, _T("Segoe UI"));
	if (!m_tips.GetSafeHwnd()) m_tips.Create(this, TTS_ALWAYSTIP | TTS_NOPREFIX);
	CRect rc;
	GetClientRect(&rc);
	CClientDC dc(this);
	CFont* pOld = dc.SelectObject(&m_font);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	auto px = [k](int n) { return static_cast<int>(n * k); };
	for (int i = 1; i <= m_nTips; ++i) m_tips.DelTool(this, i);
	m_nTips = 0;
	const int right = rc.right - m_nReserveRight - (m_strRight.IsEmpty() ? px(6) : dc.GetTextExtent(m_strRight).cx + px(24));
	const int height = (std::min)(static_cast<int>(rc.Height()) - 2, px(28)), top = (rc.Height() - height) / 2;
	for (Item& item : m_items)
	{
		switch (item.kind)
		{
		case Separator: item.rect = CRect(0, 0, px(9), 0); break;
		case Arrow: item.rect = CRect(0, 0, dc.GetTextExtent(item.text).cx + px(6), 0); break;
		case Button: item.rect = CRect(0, 0, item.szIcon ? px(28) : dc.GetTextExtent(item.text).cx + px(16), 0); break;
		case Crumb: item.rect = CRect(0, 0, (std::min)(static_cast<int>(dc.GetTextExtent(item.text).cx), px(260)) + px(12), 0); break;
		case Text: item.rect = CRect(0, 0, dc.GetTextExtent(item.text).cx + px(12), 0); break;
		}
	}
	// a long path keeps its end: the parts after the archive that do not fit are left out
	size_t first = 1;
	if (m_items.size() > 2 && m_items[0].kind == Crumb)
	{
		auto total = [&] { int w = px(6) + m_items[0].rect.Width(); for (size_t i = first; i < m_items.size(); ++i) w += m_items[i].rect.Width(); return w; };
		while (first + 2 < m_items.size() && total() > right) first += 2;
	}
	int x = px(6);
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		Item& item = m_items[i];
		if (i >= 1 && i < first) { item.rect.SetRectEmpty(); continue; }
		int w = item.rect.Width();
		if (item.kind == Text || item.kind == Crumb) w = (std::max)(0, (std::min)(w, right - x));
		item.rect = CRect(x, top, x + w, top + height);
		x += w + (item.kind == Button ? px(2) : 0);
		if (!item.tip.IsEmpty() && m_tips.GetSafeHwnd()) m_tips.AddTool(this, item.tip, item.rect, ++m_nTips);
	}
	dc.SelectObject(pOld);
}

void CArchiveBar::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	Relayout();
	Invalidate(FALSE);
}

BOOL CArchiveBar::PreTranslateMessage(MSG* pMsg)
{
	if (m_tips.GetSafeHwnd()) m_tips.RelayEvent(pMsg);
	return CWnd::PreTranslateMessage(pMsg);
}

BOOL CArchiveBar::OnCommand(WPARAM wParam, LPARAM lParam)
{
	if (LOWORD(wParam) == ArchiveViewer::ID_SEARCH_EDIT && HIWORD(wParam) == EN_CHANGE)
	{
		m_pView->SetTimer(ArchiveViewer::TIMER_SEARCH, 250, nullptr);   // searched after a short pause
		return TRUE;
	}
	return CWnd::OnCommand(wParam, lParam);
}

HBRUSH CArchiveBar::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	return nCtlColor == CTLCOLOR_EDIT || nCtlColor == CTLCOLOR_STATIC ? InputBrush(pDC, nCtlColor, pWnd) : CWnd::OnCtlColor(pDC, pWnd, nCtlColor);
}

void CArchiveBar::OnPaint()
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
	const bool bMessage = m_pView && this == &m_pView->m_message;
	const COLORREF back = bMessage ? NoticeBackground() : BarBackground();
	dc.FillSolidRect(&rc, back);
	dc.FillSolidRect(rc.left, m_bTopLine ? rc.top : rc.bottom - 1, rc.Width(), 1, BarLine());
	CFont* pOldFont = dc.SelectObject(&m_font);
	dc.SetBkMode(TRANSPARENT);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int iconPx = static_cast<int>(20 * k);
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		const Item& item = m_items[i];
		if (item.rect.IsRectEmpty()) continue;
		if (item.kind == Separator) { dc.FillSolidRect(item.rect.CenterPoint().x, item.rect.top + 4, 1, item.rect.Height() - 8, BarLine()); continue; }
		const bool bClick = item.kind == Button || item.kind == Crumb;
		const bool bEnabled = item.kind != Button || (m_pView && m_pView->IsCommandEnabled(item.nID));
		const bool bChecked = item.kind == Button && m_pView && m_pView->IsCommandChecked(item.nID);
		const bool bHot = static_cast<int>(i) == m_nHot && bEnabled && bClick;
		const COLORREF fill = bChecked ? BarChecked() : (bHot ? BarHot() : back);
		if (bChecked || bHot) DialogTheme::FillRound(dc, item.rect, static_cast<int>(6 * k), fill, fill);
		if (item.szIcon)
		{
			if (HICON hIcon = IconMgr.GetIcon(item.szIcon, iconPx, fill))
			{
				const CPoint at(item.rect.CenterPoint().x - iconPx / 2, item.rect.CenterPoint().y - iconPx / 2);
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
			continue;
		}
		dc.SetTextColor(bMessage ? NoticeText() : (!bEnabled || item.kind == Arrow ? BarSecondaryText() : BarText()));
		CRect rcText = item.rect;
		if (item.kind == Text || item.kind == Crumb) rcText.DeflateRect(static_cast<int>(6 * k), 0);
		dc.DrawText(item.text, rcText, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | (item.kind == Text || item.kind == Crumb ? DT_LEFT : DT_CENTER));
	}
	if (!m_strRight.IsEmpty())
	{
		CRect rcText = rc;
		rcText.right -= m_nReserveRight + static_cast<int>(10 * k);
		dc.SetTextColor(BarSecondaryText());
		dc.DrawText(m_strRight, rcText, DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_NOPREFIX);
	}
	dc.SelectObject(pOldFont);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOldBmp);
}

void CArchiveBar::OnMouseMove(UINT nFlags, CPoint pt)
{
	int nHot = -1;
	for (size_t i = 0; i < m_items.size(); ++i) if ((m_items[i].kind == Button || m_items[i].kind == Crumb) && m_items[i].rect.PtInRect(pt)) nHot = static_cast<int>(i);
	if (nHot != m_nHot)
	{
		m_nHot = nHot;
		Invalidate(FALSE);
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
		::TrackMouseEvent(&tme);
	}
	CWnd::OnMouseMove(nFlags, pt);
}

void CArchiveBar::OnMouseLeave()
{
	m_nHot = -1;
	Invalidate(FALSE);
}

void CArchiveBar::OnLButtonUp(UINT nFlags, CPoint pt)
{
	CWnd::OnLButtonUp(nFlags, pt);
	for (const Item& item : m_items)
	{
		if ((item.kind != Button && item.kind != Crumb) || !item.rect.PtInRect(pt)) continue;
		const UINT nID = item.nID;   // the command may replace the items
		if (m_pView) m_pView->Execute(nID);
		return;
	}
}

// ================================================================================================ preview pane

BEGIN_MESSAGE_MAP(CArchivePreview, CWnd)
	ON_WM_CREATE()
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_CTLCOLOR()
END_MESSAGE_MAP()

int CArchivePreview::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CWnd::OnCreate(lpCreateStruct) == -1) return -1;
	m_font.CreatePointFont(90, _T("Segoe UI"));
	LOGFONT lf = {};
	m_font.GetLogFont(&lf);
	lf.lfWeight = FW_SEMIBOLD;
	m_fontBold.CreateFontIndirect(&lf);
	m_fontText.CreatePointFont(95, _T("Consolas"));
	// the text of an entry: read-only, as everything here
	m_edit.Create(WS_CHILD | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_NOHIDESEL, CRect(0, 0, 10, 10), this, 1);
	m_edit.SetFont(&m_fontText);
	m_edit.SetLimitText(0);
	m_edit.SetTabStops(16);            // four characters
	m_edit.SetMargins(6, 6);
	return 0;
}

void CArchivePreview::Show(const CString& strTitle, const CString& strInfo, const CString& strNote)
{
	m_strTitle = strTitle;
	m_strInfo = strInfo;
	m_strNote = strNote;
	m_image.reset();
	m_bText = false;
	if (m_edit.GetWindowTextLength()) m_edit.SetWindowText(_T(""));   // nothing of the entry before stays
	Relayout();
	Invalidate(FALSE);
}

void CArchivePreview::ShowText(const CString& strText)
{
	m_bText = true;
	m_strNote.Empty();
	m_edit.SetWindowText(strText);
	Relayout();
	Invalidate(FALSE);
}

void CArchivePreview::ShowImage(const Img::PixelsPtr& pixels)
{
	m_image = pixels;
	m_strNote.Empty();
	Invalidate(FALSE);
}

void CArchivePreview::Relayout()
{
	if (!m_edit.GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	CClientDC dc(this);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int pad = static_cast<int>(10 * k);
	m_rcContent = CRect(rc.left + pad, rc.top + static_cast<int>(84 * k), rc.right - pad, rc.bottom - pad);
	if (m_rcContent.bottom < m_rcContent.top) m_rcContent.bottom = m_rcContent.top;
	m_edit.MoveWindow(&m_rcContent);
	m_edit.ShowWindow(m_bText ? SW_SHOWNA : SW_HIDE);
}

void CArchivePreview::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	Relayout();
	Invalidate(FALSE);
}

HBRUSH CArchivePreview::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	return nCtlColor == CTLCOLOR_EDIT || nCtlColor == CTLCOLOR_STATIC ? InputBrush(pDC, CTLCOLOR_EDIT, pWnd) : CWnd::OnCtlColor(pDC, pWnd, nCtlColor);
}

void CArchivePreview::OnPaint()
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
	dc.FillSolidRect(&rc, THEME_COLOR(PanelBackground));
	dc.SetBkMode(TRANSPARENT);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int pad = static_cast<int>(10 * k);
	CFont* pOldFont = dc.SelectObject(&m_fontBold);
	dc.SetTextColor(THEME_COLOR(PanelForeground));
	CRect rcText(rc.left + pad, rc.top + static_cast<int>(8 * k), rc.right - pad, rc.top + static_cast<int>(28 * k));
	dc.DrawText(m_strTitle, rcText, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
	dc.SelectObject(&m_font);
	dc.SetTextColor(BarSecondaryText());
	rcText = CRect(rc.left + pad, rc.top + static_cast<int>(29 * k), rc.right - pad, rc.top + static_cast<int>(80 * k));
	dc.DrawText(m_strInfo, rcText, DT_WORDBREAK | ResourceText::WrapFlag(m_strInfo) | DT_END_ELLIPSIS | DT_NOPREFIX);
	if (!m_strNote.IsEmpty()) dc.DrawText(m_strNote, CRect(m_rcContent.left, m_rcContent.top + static_cast<int>(6 * k), m_rcContent.right, m_rcContent.bottom), DT_WORDBREAK | ResourceText::WrapFlag(m_strNote) | DT_NOPREFIX);
	if (m_image && m_image->width && m_image->height && !m_rcContent.IsRectEmpty())
	{
		const double scale = (std::min)((std::min)(static_cast<double>(m_rcContent.Width()) / m_image->width, static_cast<double>(m_rcContent.Height()) / m_image->height), static_cast<double>(k));
		const int w = (std::max)(1, static_cast<int>(m_image->width * scale)), h = (std::max)(1, static_cast<int>(m_image->height * scale));
		BITMAPINFO bi = {};
		bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
		bi.bmiHeader.biWidth = m_image->width;
		bi.bmiHeader.biHeight = -static_cast<LONG>(m_image->height);
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		void* pBits = nullptr;
		HBITMAP hBitmap = ::CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &pBits, nullptr, 0);
		if (hBitmap && pBits)
		{
			for (UINT y = 0; y < m_image->height; ++y) memcpy(static_cast<BYTE*>(pBits) + static_cast<size_t>(y) * m_image->width * 4, m_image->data.get() + static_cast<size_t>(y) * m_image->stride, static_cast<size_t>(m_image->width) * 4);
			CDC mem;
			mem.CreateCompatibleDC(&dc);
			HGDIOBJ hOld = ::SelectObject(mem, hBitmap);
			const int old = dc.SetStretchBltMode(HALFTONE);
			::SetBrushOrgEx(dc, 0, 0, nullptr);
			BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
			::AlphaBlend(dc, m_rcContent.left + (m_rcContent.Width() - w) / 2, m_rcContent.top, w, h, mem, 0, 0, m_image->width, m_image->height, bf);
			dc.SetStretchBltMode(old);
			::SelectObject(mem, hOld);
		}
		if (hBitmap) ::DeleteObject(hBitmap);
	}
	if (m_bText)
	{
		CRect rcFrame = m_rcContent;
		rcFrame.InflateRect(1, 1);
		dc.Draw3dRect(&rcFrame, THEME_COLOR(InputBorder), THEME_COLOR(InputBorder));
	}
	dc.SelectObject(pOldFont);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOldBmp);
}

// ================================================================================================ view: parts

bool CArchiveView::CreateParts()
{
	using namespace ArchiveViewer;
	ModifyStyle(0, WS_CLIPCHILDREN);
	{
		CClientDC dc(this);
		m_dpi = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	}
	m_font.CreatePointFont(90, _T("Segoe UI"));
	m_nTreeWidth = static_cast<int>(240 * m_dpi);
	m_nPreviewWidth = static_cast<int>(340 * m_dpi);
	const CString strClass = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(nullptr, IDC_ARROW));
	const CRect rc(0, 0, 10, 10);
	const struct { CArchiveBar* pBar; UINT nID; DWORD dwStyle; } bars[] = { { &m_toolbar, ID_TOOLBAR, WS_VISIBLE }, { &m_address, ID_ADDRESS, WS_VISIBLE }, { &m_options, ID_OPTIONS, 0 }, { &m_status, ID_STATUS, WS_VISIBLE }, { &m_message, ID_MESSAGE, 0 } };
	for (const auto& b : bars)
	{
		b.pBar->m_pView = this;
		if (!b.pBar->Create(strClass, _T("ArchiveBar"), WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | b.dwStyle, rc, this, b.nID)) return false;
	}
	m_status.m_bTopLine = true;
	if (!m_search.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, rc, &m_address, ID_SEARCH_EDIT)) return false;
	m_search.SetFont(&m_font);
	m_search.SetCueBanner(Loc::T("archive.search_in_archive_ctrl_f", L"Search in archive (Ctrl+F)"), TRUE);
	m_search.SetLimitText(1000);
	m_search.SetMargins(4, 4);
	if (!m_tree.Create(WS_CHILD | WS_TABSTOP | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_FULLROWSELECT | TVS_DISABLEDRAGDROP, rc, this, ID_TREE)) return false;
	if (!m_list.Create(WS_CHILD | WS_TABSTOP | LVS_REPORT | LVS_OWNERDATA | LVS_SHOWSELALWAYS | LVS_SHAREIMAGELISTS, rc, this, ID_LIST)) return false;
	m_tree.SetFont(&m_font);
	m_list.SetFont(&m_font);
	m_list.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_HEADERDRAGDROP | LVS_EX_LABELTIP);
	m_preview.m_pView = this;
	if (!m_preview.Create(strClass, _T("ArchivePreview"), WS_CHILD | WS_CLIPCHILDREN, rc, this, ID_PREVIEW)) return false;
	m_button.Create(Loc::T("common.cancel", L"Cancel"), WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON, rc, this, ID_BUTTON1);
	m_button2.Create(Loc::T("archive.enter_password", L"Enter Password..."), WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON, rc, this, ID_BUTTON2);
	m_button.SetFont(&m_font);
	m_button2.SetFont(&m_font);
	BuildColumns();
	ApplyTheme();
	return true;
}

// colors and icons only: the archive is not read again
void CArchiveView::ApplyTheme()
{
	m_nThemeGeneration = ThemeMgr.Generation();
	if (CImageList* pImages = IconMgr.FileImageList())
	{
		m_tree.SetImageList(pImages, TVSIL_NORMAL);
		m_list.SetImageList(pImages, LVSIL_SMALL);
	}
	const bool bDark = ThemeMgr.IsDark() && !ThemeMgr.IsHighContrast();
	for (CWnd* p : { static_cast<CWnd*>(&m_tree), static_cast<CWnd*>(&m_list) }) ::SetWindowTheme(p->m_hWnd, bDark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
	for (CButton* p : { &m_button, &m_button2 }) ::SetWindowTheme(p->m_hWnd, bDark ? L"DarkMode_Explorer" : nullptr, nullptr);
	m_iconCache.clear();
	const COLORREF back = THEME_COLOR(PanelBackground), text = THEME_COLOR(PanelForeground);
	m_tree.SetBkColor(back);
	m_tree.SetTextColor(text);
	m_list.SetBkColor(back);
	m_list.SetTextBkColor(back);
	m_list.SetTextColor(text);
	RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

void CArchiveView::UpdateBars()
{
	if (!m_toolbar.GetSafeHwnd()) return;
	if (m_toolbar.m_items.empty())
	{
		std::vector<CArchiveBar::Item> items;
		auto button = [&items](UINT nID, const char* szIcon, LPCTSTR szTip) { items.push_back({ nID, CArchiveBar::Button, szIcon, _T(""), szTip }); };
		auto separator = [&items]() { items.push_back({ 0, CArchiveBar::Separator, nullptr, _T(""), _T("") }); };
		button(ID_ARCHIVE_BACK, "explorer.back", Loc::T("archive.back_alt_left", L"Back (Alt+Left)"));
		button(ID_ARCHIVE_FORWARD, "explorer.forward", Loc::T("archive.forward_alt_right", L"Forward (Alt+Right)"));
		button(ID_ARCHIVE_PARENT, "selection.moveLineUp", Loc::T("archive.parent_folder_backspace", L"Parent Folder (Backspace)"));
		button(ID_ARCHIVE_ROOT, "explorer.root", Loc::T("archive.top_of_the_archive_alt_home", L"Top of the Archive (Alt+Home)"));
		separator();
		button(ID_ARCHIVE_REFRESH, "explorer.refresh", Loc::T("archive.refresh_f5", L"Refresh (F5)"));
		button(ID_ARCHIVE_SEARCH, "search.find", Loc::T("archive.search_ctrl_f", L"Search (Ctrl+F)"));
		separator();
		button(ID_ARCHIVE_TOGGLE_TREE, "view.explorer", Loc::T("archive.folder_tree", L"Folder Tree"));
		button(ID_ARCHIVE_TOGGLE_PREVIEW, "window.splitVertical", Loc::T("archive.preview_pane", L"Preview Pane"));
		button(ID_ARCHIVE_PROPERTIES, "explorer.properties", Loc::T("archive.properties_alt_enter", L"Properties (Alt+Enter)"));
		separator();
		button(ID_ARCHIVE_CANCEL, "media.stop", Loc::T("archive.cancel_loading_esc", L"Cancel Loading (Esc)"));
		m_toolbar.Set(std::move(items));
	}
	else m_toolbar.Invalidate(FALSE);
	if (m_bSearch)
	{
		std::vector<CArchiveBar::Item> items;
		auto button = [&items](UINT nID, const CString& strText, LPCTSTR szTip) { items.push_back({ nID, CArchiveBar::Button, nullptr, strText, szTip }); };
		button(ID_ARCHIVE_SEARCH_CASE, Loc::T("archive.match_case", L"Match Case"), Loc::T("archive.uppercase_and_lowercase_letters_are_different", L"Uppercase and lowercase letters are different"));
		button(ID_ARCHIVE_SEARCH_HERE, Loc::T("archive.current_folder", L"Current Folder"), Loc::T("archive.search_only_in_the_current_folder_and_below", L"Search only in the current folder and below"));
		const LPCTSTR types[] = { Loc::T("archive.all", L"All"), Loc::T("common.folders", L"Folders"), Loc::T("archive.text", L"Text"), Loc::T("archive.images", L"Images"), Loc::T("archive.documents", L"Documents"), Loc::T("archive.audio_and_video", L"Audio and video"), Loc::T("archive.archives", L"Archives"), Loc::T("common.encrypted", L"Encrypted") };
		button(ID_ARCHIVE_SEARCH_TYPE, Loc::F("archive.type", L"Type: {1}  \x25BE", types[static_cast<int>(m_query.filter)]), Loc::T("archive.show_only_one_type", L"Show only one type"));
		button(ID_ARCHIVE_SEARCH_CLOSE, Loc::T("archive.close_search", L"Close Search"), Loc::T("archive.back_to_the_folder_esc", L"Back to the folder (Esc)"));
		m_options.Set(std::move(items));
	}
}

void CArchiveView::UpdateMessage()
{
	CString s, strAction = Loc::T("common.details", L"Details");
	UINT nID = ID_ARCHIVE_PROPERTIES_ARCHIVE;
	if (m_state == State::Ready && m_index && !m_bMessageClosed)
	{
		if (m_bChanged) { s = Loc::T("archive.the_archive_was_changed_or_removed_by_another", L"The archive was changed or removed by another program. What you see is from before."); nID = ID_ARCHIVE_REFRESH; strAction = Loc::T("archive.reload", L"Reload"); }
		else if (!m_index->props.warnings.empty()) s = m_index->props.warnings[0].c_str();
		else if (AppSettingMgr.m_nArchiveLargeEntries > 0 && m_index->Entries().size() >= static_cast<size_t>(AppSettingMgr.m_nArchiveLargeEntries)) s = Loc::T("archive.this_is_a_large_archive_sorting_and_searching", L"This is a large archive: sorting and searching can take a moment.");
	}
	std::vector<CArchiveBar::Item> items;
	if (!s.IsEmpty())
	{
		items.push_back({ ID_ARCHIVE_CLOSE_MESSAGE, CArchiveBar::Button, nullptr, _T("✕"), Loc::T("common.close", L"Close") });
		items.push_back({ nID, CArchiveBar::Button, nullptr, strAction, _T("") });
		items.push_back({ 0, CArchiveBar::Text, nullptr, s, _T("") });
	}
	m_message.Set(std::move(items));
	RecalcLayout();
}

void CArchiveView::RecalcLayout()
{
	if (!m_preview.GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	auto px = [this](int n) { return static_cast<int>(n * m_dpi); };
	const int width = rc.Width();
	int y = 0;
	auto place = [&](CWnd& wnd, bool bShow, int height)
	{
		wnd.ShowWindow(bShow ? SW_SHOWNA : SW_HIDE);
		if (!bShow) return;
		wnd.MoveWindow(0, y, width, height);
		y += height;
	};
	place(m_toolbar, true, px(34));
	const int search = (std::max)(px(60), (std::min)(px(260), width / 2));
	m_address.m_nReserveRight = search + px(8);
	place(m_address, true, px(32));
	m_search.MoveWindow(width - search - px(8), px(4), search, px(23));
	place(m_options, m_bSearch && m_state == State::Ready, px(32));
	place(m_message, !m_message.m_items.empty() && m_state == State::Ready, px(30));
	const int statusTop = (std::max)(y, rc.Height() - px(26));
	m_status.MoveWindow(0, statusTop, width, px(26));
	m_rcPanel = CRect(0, y, width, statusTop);

	const bool bReady = m_state == State::Ready;
	const int edge = px(5), smallest = px(120);
	int left = 0, right = width;
	const bool bTree = bReady && m_bTree && width > 3 * smallest, bPreview = bReady && m_bPreview && width > 3 * smallest;
	m_rcTreeEdge.SetRectEmpty();
	m_rcPreviewEdge.SetRectEmpty();
	if (bTree)
	{
		const int w = (std::max)(smallest, (std::min)(m_nTreeWidth, width - 2 * smallest));
		m_tree.MoveWindow(0, y, w, statusTop - y);
		m_rcTreeEdge = CRect(w, y, w + edge, statusTop);
		left = w + edge;
	}
	if (bPreview)
	{
		const int w = (std::max)(smallest, (std::min)(m_nPreviewWidth, width - left - smallest - edge));
		m_preview.MoveWindow(width - w, y, w, statusTop - y);
		m_rcPreviewEdge = CRect(width - w - edge, y, width - w, statusTop);
		right = width - w - edge;
	}
	if (bReady) m_list.MoveWindow(left, y, right - left, statusTop - y);
	m_tree.ShowWindow(bTree ? SW_SHOWNA : SW_HIDE);
	m_preview.ShowWindow(bPreview ? SW_SHOWNA : SW_HIDE);
	m_list.ShowWindow(bReady ? SW_SHOWNA : SW_HIDE);

	// loading, failed or waiting for the password: a line of text and a button
	const CPoint c = m_rcPanel.CenterPoint();
	const int w1 = px(110), w2 = px(140), h = px(28), top = c.y + px(40);
	m_button.SetWindowText(m_state == State::Loading ? Loc::T("common.cancel", L"Cancel") : Loc::T("common.try_again", L"Try Again"));
	const bool bPassword = m_state == State::NeedsPassword;
	if (bPassword) m_button2.MoveWindow(c.x - w2 / 2, top, w2, h);
	else m_button.MoveWindow(c.x - w1 / 2, top, w1, h);
	m_button.ShowWindow(!bReady && !bPassword ? SW_SHOWNA : SW_HIDE);
	m_button2.ShowWindow(bPassword ? SW_SHOWNA : SW_HIDE);
	Invalidate(FALSE);
}

void CArchiveView::OnSize(UINT nType, int cx, int cy)
{
	CViewBase::OnSize(nType, cx, cy);
	if (cx > 0 && cy > 0) RecalcLayout();
}

void CArchiveView::OnPaint()
{
	CPaintDC dc(this);
	if (m_state == State::Ready)
	{
		dc.FillSolidRect(m_rcTreeEdge, BarBackground());
		dc.FillSolidRect(m_rcPreviewEdge, BarBackground());
		return;
	}
	dc.FillSolidRect(m_rcPanel, ViewerBackground());
	const CString strName(GetArchiveDocument() ? ::PathFindFileName(GetArchiveDocument()->DisplayPath().c_str()) : L"");
	CString title, detail;
	switch (m_state)
	{
	case State::Loading: title = Loc::F("archive.reading", L"Reading {1}", strName); break;
	case State::NeedsPassword: title = strName; detail = m_failure.error == Archive::Error::WrongPassword ? Loc::T("archive.the_password_is_wrong", L"The password is wrong.") : Loc::T("archive.the_names_of_the_files_in_this_archive_are", L"The names of the files in this archive are encrypted. Enter the password to see them."); break;
	default: title = m_failure.error == Archive::Error::Cancelled ? Loc::T("archive.cancelled", L"Cancelled") : Loc::F("archive.unable_to_open", L"Unable to open {1}", strName); detail = m_failure.error == Archive::Error::Cancelled ? _T("") : m_failure.detail.c_str(); break;
	}
	CFont* pOld = dc.SelectObject(&m_font);
	dc.SetBkMode(TRANSPARENT);
	const CPoint c = m_rcPanel.CenterPoint();
	const int w = (std::min)(m_rcPanel.Width() - 40, static_cast<int>(560 * m_dpi));
	auto px = [this](int n) { return static_cast<int>(n * m_dpi); };
	dc.SetTextColor(BarText());
	dc.DrawText(title, CRect(c.x - w / 2, c.y - px(50), c.x + w / 2, c.y - px(24)), DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
	dc.SetTextColor(BarSecondaryText());
	dc.DrawText(detail, CRect(c.x - w / 2, c.y - px(20), c.x + w / 2, c.y + px(36)), DT_CENTER | DT_WORDBREAK | ResourceText::WrapFlag(detail) | DT_NOPREFIX | DT_END_ELLIPSIS);
	dc.SelectObject(pOld);
}

// the edges between the panes

void CArchiveView::OnLButtonDown(UINT nFlags, CPoint pt)
{
	m_nDrag = m_rcTreeEdge.PtInRect(pt) ? 1 : (m_rcPreviewEdge.PtInRect(pt) ? 2 : 0);
	if (m_nDrag) SetCapture();
	CViewBase::OnLButtonDown(nFlags, pt);
}

void CArchiveView::OnMouseMove(UINT nFlags, CPoint pt)
{
	if (m_nDrag && GetCapture() != this) m_nDrag = 0;
	if (m_nDrag)
	{
		if (m_nDrag == 1) m_nTreeWidth = pt.x;
		else m_nPreviewWidth = m_rcPanel.right - pt.x;
		RecalcLayout();
		UpdateWindow();
	}
	CViewBase::OnMouseMove(nFlags, pt);
}

void CArchiveView::OnLButtonUp(UINT nFlags, CPoint pt)
{
	if (m_nDrag) { m_nDrag = 0; ReleaseCapture(); }
	CViewBase::OnLButtonUp(nFlags, pt);
}

BOOL CArchiveView::OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message)
{
	CPoint pt;
	::GetCursorPos(&pt);
	ScreenToClient(&pt);
	if (pWnd == this && (m_nDrag || m_rcTreeEdge.PtInRect(pt) || m_rcPreviewEdge.PtInRect(pt)))
	{
		::SetCursor(::LoadCursor(nullptr, IDC_SIZEWE));
		return TRUE;
	}
	return CViewBase::OnSetCursor(pWnd, nHitTest, message);
}
