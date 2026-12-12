/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "ThemedTabCtrl.h"
#include "DialogTheme.h"
#include "AppTheme.h"
#include "IconManager.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// sent by DialogTheme::NotifyThemeChanged when the application theme changes
static const UINT WM_APP_THEME_CHANGED = DialogTheme::ThemeChangedMessage();

BEGIN_MESSAGE_MAP(CThemedTabCtrl, CTabCtrl)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_MOUSEMOVE()
	ON_MESSAGE(WM_MOUSELEAVE, OnMouseLeave)
	ON_MESSAGE(WM_THEMECHANGED, OnThemeChanged)
	ON_REGISTERED_MESSAGE(WM_APP_THEME_CHANGED, OnAppThemeChanged)
	ON_WM_DESTROY()
	ON_WM_SYSCOLORCHANGE()
END_MESSAGE_MAP()

CThemedTabCtrl::~CThemedTabCtrl()
{
}

void CThemedTabCtrl::PreSubclassWindow()
{
	CTabCtrl::PreSubclassWindow();
	// the pages are children of the control: painting the strip must not paint over them
	// and must not paint over controls placed on top of the strip (the Quick Search close button)
	ModifyStyle(0, WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
	DialogTheme::Register(m_hWnd); // told when the application theme changes
}

void CThemedTabCtrl::SetThemedIcons(const std::vector<std::string>& ids, int logicalSize)
{
	m_iconIds = ids;
	m_nIconSize = logicalSize;
	m_iconBack = CLR_INVALID;
	if (GetSafeHwnd()) EnsureIcons(m_bPane ? DialogPalette::ForPane().back : DialogPalette::Current().back);
}

void CThemedTabCtrl::EnsureIcons(COLORREF back)
{
	if (m_iconIds.empty() || IconMgr.IsClassic() || back == m_iconBack) return;
	m_iconBack = back;
	// the icons pick a color that stands out on this background
	IconMgr.ApplyToImageList(m_themedIcons, m_iconIds, m_nIconSize, back);
	SetImageList(&m_themedIcons); // also gives the tabs room for the icons
}

CRect CThemedTabCtrl::PageRect()
{
	CRect rect;
	if (!GetSafeHwnd()) return rect;
	GetClientRect(&rect);
	CRect display(rect);
	AdjustRect(FALSE, &display);
	rect.top = display.top;
	return rect;
}

int CThemedTabCtrl::HitTab(CPoint point)
{
	TCHITTESTINFO hit = { point, 0 };
	return HitTest(&hit);
}

BOOL CThemedTabCtrl::OnEraseBkgnd(CDC*)
{
	return TRUE; // all painted in OnPaint
}

void CThemedTabCtrl::OnPaint()
{
	CPaintDC paint(this);
	const DialogPalette pal = m_bPane ? DialogPalette::ForPane() : DialogPalette::Current();
	EnsureIcons(pal.back);
	CRect client;
	GetClientRect(&client);
	if (client.IsRectEmpty()) return;

	// drawn in memory, then copied in one piece: no flicker
	CDC dc;
	dc.CreateCompatibleDC(&paint);
	CBitmap bitmap;
	bitmap.CreateCompatibleBitmap(&paint, client.Width(), client.Height());
	CBitmap* pOldBitmap = dc.SelectObject(&bitmap);
	CFont* pOldFont = dc.SelectObject(GetFont());

	const int dpi = static_cast<int>(::GetDpiForWindow(m_hWnd));
	auto S = [dpi](int n) { return ::MulDiv(n, dpi ? dpi : 96, 96); };
	dc.FillSolidRect(client, pal.back);

	const int count = GetItemCount();
	const int selected = GetCurSel();
	const CRect page = PageRect();
	// the line between the tabs and the pages
	CRect line(client.left, page.top - S(1), client.right, page.top);
	dc.FillSolidRect(line, pal.border);

	CImageList* pImages = GetImageList();
	TCHAR text[256];
	dc.SetBkMode(TRANSPARENT);
	for (int i = 0; i < count; ++i)
	{
		CRect tab;
		if (!GetItemRect(i, &tab)) continue;
		tab.bottom = page.top - S(1);
		const bool isSelected = i == selected;
		const bool isHot = i == m_nHot && !isSelected;
		if (isSelected) dc.FillSolidRect(tab, pal.highContrast ? pal.selection : pal.back);
		else if (isHot) dc.FillSolidRect(tab, pal.hover);
		if (isSelected)
		{
			// the selected tab: an accent line at its bottom
			CRect bar(tab.left, tab.bottom - S(2), tab.right, tab.bottom);
			dc.FillSolidRect(bar, pal.accent);
		}

		TCITEM item = {};
		item.mask = TCIF_TEXT | TCIF_IMAGE;
		item.pszText = text;
		item.cchTextMax = _countof(text);
		text[0] = 0;
		GetItem(i, &item);

		// the icon and the text, centered in the tab (the control sized the tab for them)
		int iw = 0, ih = 0;
		IMAGEINFO info = {};
		const bool hasIcon = pImages && item.iImage >= 0 && pImages->GetImageInfo(item.iImage, &info);
		if (hasIcon) { iw = info.rcImage.right - info.rcImage.left; ih = info.rcImage.bottom - info.rcImage.top; }
		const int gap = hasIcon ? S(4) : 0;
		const CSize textSize = dc.GetTextExtent(text, static_cast<int>(_tcslen(text)));
		CRect content(tab);
		content.DeflateRect(S(4), 0);
		const int group = iw + gap + textSize.cx;
		if (group < content.Width()) content.left += (content.Width() - group) / 2;
		if (hasIcon)
		{
			pImages->Draw(&dc, item.iImage, CPoint(content.left, content.top + (content.Height() - ih) / 2), ILD_TRANSPARENT);
			content.left += iw + gap;
		}
		dc.SetTextColor(pal.highContrast && isSelected ? ::GetSysColor(COLOR_HIGHLIGHTTEXT) : (isSelected || isHot ? pal.text : pal.secondary));
		dc.DrawText(text, -1, content, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
	}
	// keyboard focus on the tabs
	if (::GetFocus() == m_hWnd && selected >= 0)
	{
		CRect tab;
		if (GetItemRect(selected, &tab))
		{
			tab.bottom = page.top - S(1);
			tab.DeflateRect(S(2), S(2));
			dc.SetTextColor(pal.text);
			dc.SetBkColor(pal.back);
			dc.DrawFocusRect(tab);
		}
	}

	// only the strip is copied: the pages below are child windows (and clipped anyway)
	paint.BitBlt(0, 0, client.Width(), client.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOldFont);
	dc.SelectObject(pOldBitmap);
}

void CThemedTabCtrl::OnMouseMove(UINT nFlags, CPoint point)
{
	CTabCtrl::OnMouseMove(nFlags, point);
	if (!m_bTracking)
	{
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
		m_bTracking = ::TrackMouseEvent(&tme) != FALSE;
	}
	const int hot = HitTab(point);
	if (hot != m_nHot)
	{
		m_nHot = hot;
		CRect strip;
		GetClientRect(&strip);
		strip.bottom = PageRect().top;
		InvalidateRect(strip, FALSE); // the strip only
	}
}

LRESULT CThemedTabCtrl::OnMouseLeave(WPARAM, LPARAM)
{
	m_bTracking = false;
	if (m_nHot != -1)
	{
		m_nHot = -1;
		CRect strip;
		GetClientRect(&strip);
		strip.bottom = PageRect().top;
		InvalidateRect(strip, FALSE);
	}
	return 0;
}

LRESULT CThemedTabCtrl::OnThemeChanged(WPARAM, LPARAM)
{
	Default();
	Invalidate(FALSE);
	return 0;
}

LRESULT CThemedTabCtrl::OnAppThemeChanged(WPARAM, LPARAM)
{
	m_iconBack = CLR_INVALID; // icons made again for the new background
	Invalidate(FALSE);
	return 0;
}

void CThemedTabCtrl::OnDestroy()
{
	DialogTheme::Unregister(m_hWnd);
	CTabCtrl::OnDestroy();
}

void CThemedTabCtrl::OnSysColorChange()
{
	CTabCtrl::OnSysColorChange();
	m_iconBack = CLR_INVALID;
	Invalidate(FALSE);
}
