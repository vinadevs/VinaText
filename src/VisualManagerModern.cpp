/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "VisualManagerModern.h"
#include "AppTheme.h"
#include "AppSettings.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

IMPLEMENT_DYNCREATE(CVisualManagerModern, CMFCVisualManagerVS2008)

using AppTheme::Role;
using AppTheme::Mix;

namespace
{
	COLORREF C(Role r) { return ThemeMgr.Color(r); }

	// MFC's glyphs in the colors of the theme. CMenuImages::SetColor loads the glyphs again for every color and
	// changes them with GetPixel and SetPixel, which took a fifth of the start of VinaText; here they are loaded once
	// and colored in the memory of the bitmap. The result is the same.
	struct MenuGlyphs : CMenuImages
	{
		struct Set { CMFCToolBarImages* images; IMAGE_STATE state; COLORREF color; };

		static void SetColors(COLORREF black, COLORREF gray, COLORREF darkGray, COLORREF lightGray, COLORREF white)
		{
			const Set sets[] = { { &m_ImagesGray, ImageGray, gray }, { &m_ImagesDkGray, ImageDkGray, darkGray }, { &m_ImagesLtGray, ImageLtGray, lightGray },
				{ &m_ImagesWhite, ImageWhite, white }, { &m_ImagesBlack2, ImageBlack2, black }, { &m_ImagesBlack, ImageBlack, black } };
			if (SetFast(sets, _countof(sets))) return;
			for (const Set& s : sets) SetColor(s.state, s.color);
		}

	private:
		static bool SetFast(const Set* sets, size_t count)
		{
			if (CMFCToolBarImages::IsRTL() || !GetGlobalData()->Is32BitIcons()) return false;
			CMFCToolBarImages source;
			source.SetImageSize(CSize(9, 9));                 // the glyphs of MFC
			if (!source.Load(IDB_AFXBARRES_MENU_IMAGES24)) return false;
			source.SetTransparentColor(RGB(255, 0, 255));
			DIBSECTION dib = {};
			if (::GetObject(source.GetImageWell(), sizeof(dib), &dib) != sizeof(dib) || !dib.dsBm.bmBits || dib.dsBm.bmBitsPixel < 24) return false;
			for (size_t i = 0; i < count; i++)
			{
				CMFCToolBarImages& images = *sets[i].images;
				images.Initialize();
				CMFCToolBarImages colored;
				source.CopyTo(colored);
				if (!Recolor(colored.GetImageWell(), sets[i].color)) return false;
				colored.SmoothResize(GetGlobalData()->GetRibbonImageScale());
				images.Clear();
				colored.CopyTo(images);
			}
			return true;
		}

		// the black pixels in another color
		static bool Recolor(HBITMAP bitmap, COLORREF color)
		{
			DIBSECTION dib = {};
			if (::GetObject(bitmap, sizeof(dib), &dib) != sizeof(dib) || !dib.dsBm.bmBits) return false;
			::GdiFlush();
			const int size = dib.dsBm.bmBitsPixel / 8;
			for (int y = 0; y < abs(dib.dsBm.bmHeight); y++)
			{
				BYTE* p = static_cast<BYTE*>(dib.dsBm.bmBits) + static_cast<size_t>(y) * dib.dsBm.bmWidthBytes;
				for (int x = 0; x < dib.dsBm.bmWidth; x++, p += size)
				{
					if (p[0] | p[1] | p[2]) continue;
					p[0] = GetBValue(color); p[1] = GetGValue(color); p[2] = GetRValue(color);
				}
			}
			return true;
		}
	};
}

CVisualManagerModern::CVisualManagerModern()
{
	OnUpdateSystemColors();
}

COLORREF CVisualManagerModern::ToolbarFace()
{
	return C(Role::ToolbarBackground);
}

void CVisualManagerModern::SetBrush(CBrush& brush, COLORREF color)
{
	brush.DeleteObject();
	brush.CreateSolidBrush(color);
}

void CVisualManagerModern::OnUpdateSystemColors()
{
	// MFC's shared colors: the parts of MFC that this class does not draw read them
	AFX_GLOBAL_DATA* g = GetGlobalData();
	g->UpdateSysColors();
	const COLORREF face = C(Role::Surface), text = C(Role::Foreground), window = C(Role::Background), border = C(Role::Border);
	g->clrBtnFace = g->clrBarFace = face;
	g->clrBtnText = g->clrBarText = text;
	g->clrWindow = g->clrBarWindow = window;
	g->clrWindowText = text;
	g->clrMenuText = C(Role::MenuForeground);
	g->clrGrayedText = C(Role::ForegroundDisabled);
	g->clrHilite = C(Role::SelectionBackground);
	g->clrTextHilite = C(Role::SelectionForeground);
	g->clrBtnShadow = g->clrBarShadow = border;
	g->clrBtnDkShadow = g->clrBarDkShadow = border;
	g->clrBtnHilite = g->clrBarHilite = face;            // no 3D edges
	g->clrBtnLight = g->clrBarLight = Mix(face, text, 6);
	g->clrWindowFrame = border;
	g->clrActiveCaption = g->clrActiveCaptionGradient = C(Role::PanelHeaderActiveBackground);
	g->clrInactiveCaption = g->clrInactiveCaptionGradient = C(Role::PanelHeaderBackground);
	g->clrCaptionText = C(Role::PanelHeaderActiveForeground);
	g->clrInactiveCaptionText = C(Role::PanelHeaderForeground);
	g->clrActiveBorder = g->clrInactiveBorder = border;
	g->clrHotLinkNormalText = g->clrHotLinkHoveredText = C(Role::Accent);
	SetBrush(g->brBtnFace, face);
	SetBrush(g->brBarFace, face);
	SetBrush(g->brWindow, window);
	SetBrush(g->brHilite, g->clrHilite);
	SetBrush(g->brLight, g->clrBtnLight);
	SetBrush(g->brActiveCaption, g->clrActiveCaption);
	SetBrush(g->brInactiveCaption, g->clrInactiveCaption);

	CMFCVisualManagerVS2008::OnUpdateSystemColors();

	// the colors of the base classes (flat: both ends of every gradient are the same)
	const COLORREF menu = C(Role::MenuBackground);
	m_clrBarBkgnd = face;
	m_clrMenuLight = m_clrMenuRarelyUsed = menu;
	m_clrHighlight = C(Role::MenuHoverBackground);
	m_clrHighlightDn = C(Role::ToolbarPressed);
	m_clrHighlightChecked = C(Role::ToolbarChecked);
	m_clrPressedButtonBorder = m_clrMenuItemBorder = m_clrHighlight;
	m_clrMenuBorder = C(Role::MenuBorder);
	m_clrPaneBorder = C(Role::StatusSeparator);
	m_clrSeparator = C(Role::Separator);
	m_clrInactiveTabText = C(Role::TabInactiveForeground);
	m_clrBarGradientDark = m_clrBarGradientLight = face;
	m_clrToolBarGradientDark = m_clrToolBarGradientLight = C(Role::ToolbarBackground);
	m_clrToolBarGradientVertDark = m_clrToolBarGradientVertLight = C(Role::ToolbarBackground);
	m_clrCustomizeButtonGradientDark = m_clrCustomizeButtonGradientLight = C(Role::ToolbarBackground);
	m_clrToolBarBottomLine = m_colorToolBarCornerTop = m_colorToolBarCornerBottom = C(Role::ToolbarBackground);
	m_clrToolbarDisabled = C(Role::ForegroundDisabled);
	m_clrHighlightMenuItem = m_clrHighlight;
	m_clrHighlightGradientLight = m_clrHighlightGradientDark = m_clrHighlight;
	m_clrHighlightDnGradientLight = m_clrHighlightDnGradientDark = m_clrHighlightDn;
	m_clrHighlightCheckedGradientLight = m_clrHighlightCheckedGradientDark = m_clrHighlightChecked;
	CMFCVisualManagerOffice2003::m_clrGripper = CMFCVisualManagerOfficeXP::m_clrGripper = C(Role::ToolbarGripper);
	m_clrCaptionBarGradientLight = m_clrCaptionBarGradientDark = face;
	m_colorActiveTabBorder = C(Role::TabBorder);
	SetBrush(m_brBarBkgnd, face);
	SetBrush(m_brMenuLight, menu);
	SetBrush(m_brMenuRarelyUsed, menu);
	SetBrush(m_brHighlight, m_clrHighlight);
	SetBrush(m_brHighlightDn, m_clrHighlightDn);
	SetBrush(m_brHighlightChecked, m_clrHighlightChecked);
	SetBrush(m_brTabBack, C(Role::TabBarBackground));
	SetBrush(m_brFace, face);
	SetBrush(m_brFloatToolBarBorder, C(Role::Border));
	SetBrush(m_brMenuButtonDroppedDown, menu);
	SetBrush(m_brMenuItemCheckedHighlight, m_clrHighlight);
	m_penSeparator.DeleteObject();
	m_penSeparator.CreatePen(PS_SOLID, 1, m_clrSeparator);
	m_penMenuItemBorder.DeleteObject();
	m_penMenuItemBorder.CreatePen(PS_SOLID, 1, m_clrHighlight);
	m_penActiveTabBorder.DeleteObject();
	m_penActiveTabBorder.CreatePen(PS_SOLID, 1, m_colorActiveTabBorder);

	// MFC's glyphs (menu arrows and checks, tab scroll and close buttons, panel pins): the theme's text colors
	MenuGlyphs::SetColors(text, C(Role::ForegroundDisabled), C(Role::ForegroundSecondary), C(Role::ForegroundDisabled), C(Role::MenuHoverForeground));
}

bool CVisualManagerModern::IsFlatToolbar(CBasePane* pBar)
{
	return pBar && pBar->IsKindOf(RUNTIME_CLASS(CMFCToolBar)) && !pBar->IsKindOf(RUNTIME_CLASS(CMFCMenuBar))
		&& !pBar->IsKindOf(RUNTIME_CLASS(CMFCPopupMenuBar));
}

bool CVisualManagerModern::IsMenuBar(CBasePane* pBar)
{
	return pBar && pBar->IsKindOf(RUNTIME_CLASS(CMFCMenuBar));
}

void CVisualManagerModern::FillRounded(CDC* pDC, const CRect& rect, COLORREF fill, COLORREF border)
{
	Gdiplus::Graphics g(pDC->GetSafeHdc());
	g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	const float radius = static_cast<float>((std::max)(3, rect.Height() / 6));
	const Gdiplus::RectF r(static_cast<float>(rect.left) + 0.5f, static_cast<float>(rect.top) + 0.5f,
		static_cast<float>(rect.Width()) - 1.f, static_cast<float>(rect.Height()) - 1.f);
	Gdiplus::GraphicsPath path;
	const float d = radius * 2;
	path.AddArc(r.X, r.Y, d, d, 180, 90);
	path.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
	path.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
	path.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
	path.CloseFigure();
	Gdiplus::SolidBrush brush(Gdiplus::Color(255, GetRValue(fill), GetGValue(fill), GetBValue(fill)));
	g.FillPath(&brush, &path);
	if (border != CLR_NONE)
	{
		Gdiplus::Pen pen(Gdiplus::Color(255, GetRValue(border), GetGValue(border), GetBValue(border)), 1.f);
		g.DrawPath(&pen, &path);
	}
}

// bars and toolbars ----------------------------------------------------------------------------------------------

void CVisualManagerModern::OnFillBarBackground(CDC* pDC, CBasePane* pBar, CRect rectClient, CRect rectClip, BOOL bNCArea)
{
	const CRect rc = rectClip.IsRectEmpty() ? rectClient : rectClip;
	if (IsFlatToolbar(pBar)) { pDC->FillSolidRect(rc, C(Role::ToolbarBackground)); return; }
	if (IsMenuBar(pBar)) { pDC->FillSolidRect(rc, C(Role::MenuBarBackground)); return; }
	if (pBar && pBar->IsKindOf(RUNTIME_CLASS(CMFCPopupMenuBar))) { pDC->FillSolidRect(rc, C(Role::MenuBackground)); return; }
	if (pBar && pBar->IsKindOf(RUNTIME_CLASS(CMFCStatusBar))) { pDC->FillSolidRect(rc, C(Role::StatusBackground)); return; }
	if (pBar && pBar->IsKindOf(RUNTIME_CLASS(CDockablePane))) { pDC->FillSolidRect(rc, C(Role::PanelBackground)); return; }
	pDC->FillSolidRect(rc, C(Role::FrameBackground));
}

void CVisualManagerModern::OnDrawPaneBorder(CDC* pDC, CBasePane* pBar, CRect& rect)
{
	if (IsFlatToolbar(pBar) || IsMenuBar(pBar))
	{
		pDC->FillSolidRect(rect, IsMenuBar(pBar) ? C(Role::MenuBarBackground) : C(Role::ToolbarBackground)); // no 3D border
		return;
	}
	CMFCVisualManagerVS2008::OnDrawPaneBorder(pDC, pBar, rect);
}

void CVisualManagerModern::OnDrawBarGripper(CDC* pDC, CRect rectGripper, BOOL bHorz, CBasePane* pBar)
{
	if (!IsFlatToolbar(pBar) && !IsMenuBar(pBar))
	{
		CMFCVisualManagerVS2008::OnDrawBarGripper(pDC, rectGripper, bHorz, pBar);
		return;
	}
	// two columns of small dots
	const COLORREF clr = C(Role::ToolbarGripper);
	const int dot = (std::max)(1, MulDiv(2, GetGlobalData()->GetRibbonImageScale() > 1.0 ? 3 : 2, 2) - 1);
	const int step = dot * 2 + 1;
	if (bHorz)
	{
		const int x = rectGripper.CenterPoint().x - dot;
		for (int y = rectGripper.top + step; y + dot <= rectGripper.bottom - step; y += step)
		{
			pDC->FillSolidRect(x, y, dot, dot, clr);
			pDC->FillSolidRect(x + step - dot, y, dot, dot, clr);
		}
	}
	else
	{
		const int y = rectGripper.CenterPoint().y - dot;
		for (int x = rectGripper.left + step; x + dot <= rectGripper.right - step; x += step)
		{
			pDC->FillSolidRect(x, y, dot, dot, clr);
			pDC->FillSolidRect(x, y + step - dot, dot, dot, clr);
		}
	}
}

void CVisualManagerModern::OnFillButtonInterior(CDC* pDC, CMFCToolBarButton* pButton, CRect rect, CMFCVisualManager::AFX_BUTTON_STATE state)
{
	CMFCToolBar* pBar = pButton ? DYNAMIC_DOWNCAST(CMFCToolBar, pButton->GetParentWnd()) : nullptr;
	if (IsMenuBar(pBar))
	{
		// a top-level menu (File, Edit, ...): highlighted under the mouse and while its menu is open
		const bool dropped = pButton->IsDroppedDown() != FALSE;
		if (state == ButtonsIsHighlighted || state == ButtonsIsPressed || dropped)
		{
			CRect r = rect;
			r.DeflateRect(1, 2);
			FillRounded(pDC, r, dropped ? C(Role::MenuHoverBackground) : C(Role::Hover), CLR_NONE);
		}
		return;
	}
	if (!IsFlatToolbar(pBar))
	{
		CMFCVisualManagerVS2008::OnFillButtonInterior(pDC, pButton, rect, state);
		return;
	}
	CRect r = rect;
	r.DeflateRect(1, 1);
	const bool checked = (pButton->m_nStyle & TBBS_CHECKED) != 0;
	const bool disabled = (pButton->m_nStyle & TBBS_DISABLED) != 0;
	const COLORREF checkedFill = C(Role::ToolbarChecked), checkedBorder = C(Role::ToolbarCheckedBorder);
	if (state == ButtonsIsPressed && !disabled)
		FillRounded(pDC, r, checked ? Mix(checkedFill, C(Role::Foreground), 10) : C(Role::ToolbarPressed), CLR_NONE);
	else if (state == ButtonsIsHighlighted && !disabled)
		FillRounded(pDC, r, checked ? Mix(checkedFill, C(Role::Foreground), 5) : C(Role::ToolbarHover), checked ? checkedBorder : CLR_NONE);
	else if (checked)
		FillRounded(pDC, r, checkedFill, checkedBorder);
}

void CVisualManagerModern::OnDrawButtonBorder(CDC* pDC, CMFCToolBarButton* pButton, CRect rect, CMFCVisualManager::AFX_BUTTON_STATE state)
{
	CMFCToolBar* pBar = pButton ? DYNAMIC_DOWNCAST(CMFCToolBar, pButton->GetParentWnd()) : nullptr;
	if (IsFlatToolbar(pBar) || IsMenuBar(pBar)) return; // the rounded interior is the whole highlight
	CMFCVisualManagerVS2008::OnDrawButtonBorder(pDC, pButton, rect, state);
}

void CVisualManagerModern::OnDrawSeparator(CDC* pDC, CBasePane* pBar, CRect rect, BOOL bIsHoriz)
{
	const bool popup = pBar && pBar->IsKindOf(RUNTIME_CLASS(CMFCPopupMenuBar));
	if (!IsFlatToolbar(pBar) && !popup)
	{
		CMFCVisualManagerVS2008::OnDrawSeparator(pDC, pBar, rect, bIsHoriz);
		return;
	}
	const COLORREF clr = popup ? C(Role::MenuSeparator) : C(Role::ToolbarSeparator);
	if (popup)
	{
		// a full-width line in a menu (the image column is not drawn)
		const int y = rect.CenterPoint().y;
		pDC->FillSolidRect(rect.left + 4, y, rect.Width() - 8, 1, clr);
	}
	else if (bIsHoriz)
	{
		const int x = rect.CenterPoint().x;
		const int margin = rect.Height() / 5;
		pDC->FillSolidRect(x, rect.top + margin, 1, rect.Height() - margin * 2, clr);
	}
	else
	{
		const int y = rect.CenterPoint().y;
		const int margin = rect.Width() / 5;
		pDC->FillSolidRect(rect.left + margin, y, rect.Width() - margin * 2, 1, clr);
	}
}

COLORREF CVisualManagerModern::GetToolbarButtonTextColor(CMFCToolBarButton* pButton, CMFCVisualManager::AFX_BUTTON_STATE state)
{
	if (pButton && (pButton->m_nStyle & TBBS_DISABLED)) return C(Role::ForegroundDisabled);
	CMFCToolBar* pBar = pButton ? DYNAMIC_DOWNCAST(CMFCToolBar, pButton->GetParentWnd()) : nullptr;
	if (IsMenuBar(pBar) && pButton->IsDroppedDown()) return C(Role::MenuHoverForeground);
	return C(Role::Foreground);
}

// menus -----------------------------------------------------------------------------------------------------------

void CVisualManagerModern::OnDrawMenuBorder(CDC* pDC, CMFCPopupMenu* /*pMenu*/, CRect rect)
{
	pDC->Draw3dRect(rect, C(Role::MenuBorder), C(Role::MenuBorder));
	rect.DeflateRect(1, 1);
	pDC->Draw3dRect(rect, C(Role::MenuBackground), C(Role::MenuBackground));
}

void CVisualManagerModern::OnHighlightMenuItem(CDC* pDC, CMFCToolBarMenuButton* /*pButton*/, CRect rect, COLORREF& clrText)
{
	CRect r = rect;
	r.DeflateRect(2, 0);
	FillRounded(pDC, r, C(Role::MenuHoverBackground), CLR_NONE);
	clrText = C(Role::MenuHoverForeground);
}

COLORREF CVisualManagerModern::GetMenuItemTextColor(CMFCToolBarMenuButton* /*pButton*/, BOOL bHighlighted, BOOL bDisabled)
{
	if (bDisabled) return C(Role::MenuDisabledForeground);
	return bHighlighted ? C(Role::MenuHoverForeground) : C(Role::MenuForeground);
}

void CVisualManagerModern::OnFillMenuImageRect(CDC* pDC, CMFCToolBarButton* pButton, CRect rect, CMFCVisualManager::AFX_BUTTON_STATE state)
{
	// the icon of a menu item that is switched on gets a frame, like a checked toolbar button
	if (pButton && (pButton->m_nStyle & TBBS_CHECKED))
	{
		CRect r = rect;
		r.DeflateRect(1, 1);
		FillRounded(pDC, r, C(Role::ToolbarChecked), C(Role::ToolbarCheckedBorder));
	}
	(void)state;
}

void CVisualManagerModern::OnDrawMenuCheck(CDC* pDC, CMFCToolBarMenuButton* pButton, CRect rect, BOOL bHighlight, BOOL bIsRadio)
{
	const bool disabled = pButton && (pButton->m_nStyle & TBBS_DISABLED);
	CRect r = rect;
	r.DeflateRect(1, 1);
	FillRounded(pDC, r, bHighlight ? Mix(C(Role::MenuHoverBackground), C(Role::Accent), 25) : C(Role::ToolbarChecked), CLR_NONE);
	// the glyph is drawn in the color of ImageBlack (the menu text) or ImageGray (disabled)
	CMenuImages::Draw(pDC, bIsRadio ? CMenuImages::IdRadio : CMenuImages::IdCheck, rect, disabled ? CMenuImages::ImageGray : CMenuImages::ImageBlack);
}

// tabs --------------------------------------------------------------------------------------------------------------

void CVisualManagerModern::OnEraseTabsArea(CDC* pDC, CRect rect, const CMFCBaseTabCtrl* /*pTabWnd*/)
{
	pDC->FillSolidRect(rect, C(Role::TabBarBackground));
}

BOOL CVisualManagerModern::OnEraseTabsFrame(CDC* pDC, CRect rect, const CMFCBaseTabCtrl* pTabWnd)
{
	pDC->FillSolidRect(rect, pTabWnd && pTabWnd->IsMDITab() ? C(Role::TabActiveBackground) : C(Role::PanelBackground));
	return TRUE;
}

void CVisualManagerModern::OnDrawTab(CDC* pDC, CRect rectTab, int iTab, BOOL bIsActive, const CMFCBaseTabCtrl* pTabWnd)
{
	const bool hover = pTabWnd->GetHighlightedTab() == iTab;
	const bool top = pTabWnd->GetLocation() == CMFCBaseTabCtrl::LOCATION_TOP;
	COLORREF back = bIsActive ? C(Role::TabActiveBackground) : hover ? C(Role::TabHoverBackground) : C(Role::TabInactiveBackground);
	pDC->FillSolidRect(rectTab, back);

	// the line on the active tab: the theme's color, or the "Active tab color" setting when it is not the default gray
	if (bIsActive)
	{
		COLORREF line = C(Role::TabIndicator);
		const COLORREF chosen = static_cast<COLORREF>(AppSettingMgr.m_ActiveTabColor);
		if (pTabWnd->IsMDITab() && chosen != RGB(230, 230, 230)) line = chosen;
		const int h = (std::max)(2, MulDiv(2, GetGlobalData()->GetRibbonImageScale() > 1.0 ? 3 : 2, 2));
		if (top) pDC->FillSolidRect(rectTab.left, rectTab.top, rectTab.Width(), h, line);
		else pDC->FillSolidRect(rectTab.left, rectTab.bottom - h, rectTab.Width(), h, line);
	}
	// a thin line between tabs
	pDC->FillSolidRect(rectTab.right - 1, rectTab.top + 4, 1, (std::max)(0, rectTab.Height() - 8), C(Role::TabBorder));

	const COLORREF text = GetTabTextColor(pTabWnd, iTab, bIsActive);
	pDC->SetTextColor(text);
	pDC->SetBkMode(TRANSPARENT);
	OnDrawTabContent(pDC, rectTab, iTab, bIsActive, pTabWnd, text);
}

void CVisualManagerModern::OnDrawTabCloseButton(CDC* pDC, CRect rect, const CMFCBaseTabCtrl* /*pTabWnd*/, BOOL bIsHighlighted, BOOL bIsPressed, BOOL bIsDisabled)
{
	if ((bIsHighlighted || bIsPressed) && !bIsDisabled)
		FillRounded(pDC, rect, bIsPressed ? C(Role::ToolbarPressed) : C(Role::ToolbarHover), CLR_NONE);
	CMenuImages::Draw(pDC, CMenuImages::IdClose, rect, bIsDisabled ? CMenuImages::ImageGray : CMenuImages::ImageBlack);
}

void CVisualManagerModern::OnEraseTabsButton(CDC* pDC, CRect rect, CMFCButton* pButton, CMFCBaseTabCtrl* /*pWndTab*/)
{
	pDC->FillSolidRect(rect, C(Role::TabBarBackground));
	if (pButton && (pButton->IsHighlighted() || pButton->IsPressed()))
		FillRounded(pDC, rect, pButton->IsPressed() ? C(Role::ToolbarPressed) : C(Role::ToolbarHover), CLR_NONE);
}

void CVisualManagerModern::OnDrawTabsButtonBorder(CDC* /*pDC*/, CRect& /*rect*/, CMFCButton* /*pButton*/, UINT /*uiState*/, CMFCBaseTabCtrl* /*pWndTab*/)
{
	// flat: no border
}

COLORREF CVisualManagerModern::GetTabTextColor(const CMFCBaseTabCtrl* /*pTabWnd*/, int /*iTab*/, BOOL bIsActive)
{
	return bIsActive ? C(Role::TabActiveForeground) : C(Role::TabInactiveForeground);
}

void CVisualManagerModern::GetTabFrameColors(const CMFCBaseTabCtrl* pTabWnd, COLORREF& clrDark, COLORREF& clrBlack, COLORREF& clrHighlight,
	COLORREF& clrFace, COLORREF& clrDarkShadow, COLORREF& clrLight, CBrush*& pbrFace, CBrush*& pbrBlack)
{
	CMFCVisualManagerVS2008::GetTabFrameColors(pTabWnd, clrDark, clrBlack, clrHighlight, clrFace, clrDarkShadow, clrLight, pbrFace, pbrBlack);
	clrDark = clrBlack = clrDarkShadow = C(Role::TabBorder);
	clrHighlight = clrLight = clrFace = C(Role::TabBarBackground);
	pbrFace = &m_brTabBack;
}

// panels and floating windows -------------------------------------------------------------------------------------

COLORREF CVisualManagerModern::OnDrawPaneCaption(CDC* pDC, CDockablePane* /*pBar*/, BOOL bActive, CRect rectCaption, CRect /*rectButtons*/)
{
	pDC->FillSolidRect(rectCaption, bActive ? C(Role::PanelHeaderActiveBackground) : C(Role::PanelHeaderBackground));
	pDC->FillSolidRect(rectCaption.left, rectCaption.bottom - 1, rectCaption.Width(), 1, C(Role::PanelBorder));
	return bActive ? C(Role::PanelHeaderActiveForeground) : C(Role::PanelHeaderForeground);
}

void CVisualManagerModern::OnDrawCaptionButton(CDC* pDC, CMFCCaptionButton* pButton, BOOL /*bActive*/, BOOL bHorz, BOOL bMaximized, BOOL bDisabled, int nImageID)
{
	const CRect rc = pButton->GetRect();
	if (!bDisabled && (pButton->m_bPushed || pButton->m_bFocused))
		FillRounded(pDC, rc, pButton->m_bPushed ? C(Role::ToolbarPressed) : C(Role::ToolbarHover), CLR_NONE);
	const CMenuImages::IMAGES_IDS id = nImageID == -1 ? pButton->GetIconID(bHorz, bMaximized) : static_cast<CMenuImages::IMAGES_IDS>(nImageID);
	CMenuImages::Draw(pDC, id, rc, bDisabled ? CMenuImages::ImageGray : CMenuImages::ImageBlack);
}

COLORREF CVisualManagerModern::OnFillMiniFrameCaption(CDC* pDC, CRect rectCaption, CPaneFrameWnd* /*pFrameWnd*/, BOOL bActive)
{
	pDC->FillSolidRect(rectCaption, bActive ? C(Role::PanelHeaderActiveBackground) : C(Role::PanelHeaderBackground));
	return bActive ? C(Role::PanelHeaderActiveForeground) : C(Role::PanelHeaderForeground);
}

void CVisualManagerModern::OnDrawMiniFrameBorder(CDC* pDC, CPaneFrameWnd* /*pFrameWnd*/, CRect rectBorder, CRect rectBorderSize)
{
	const COLORREF face = C(Role::Surface), border = C(Role::PanelBorder);
	CRect r = rectBorder;
	for (int i = 0; i < (std::max)(1L, rectBorderSize.left); ++i)
	{
		pDC->Draw3dRect(r, i == 0 ? border : face, i == 0 ? border : face);
		r.DeflateRect(1, 1);
	}
}

void CVisualManagerModern::OnDrawPaneDivider(CDC* pDC, CPaneDivider* /*pSlider*/, CRect rect, BOOL /*bAutoHideMode*/)
{
	pDC->FillSolidRect(rect, C(Role::FrameBackground));
}

void CVisualManagerModern::OnFillAutoHideButtonBackground(CDC* pDC, CRect rect, CMFCAutoHideButton* /*pButton*/)
{
	pDC->FillSolidRect(rect, C(Role::Surface));
}

void CVisualManagerModern::OnDrawAutoHideButtonBorder(CDC* pDC, CRect rectBounds, CRect /*rectBorderSize*/, CMFCAutoHideButton* /*pButton*/)
{
	pDC->Draw3dRect(rectBounds, C(Role::Border), C(Role::Border));
}

COLORREF CVisualManagerModern::GetAutoHideButtonTextColor(CMFCAutoHideButton* /*pButton*/)
{
	return C(Role::Foreground);
}

// main window -------------------------------------------------------------------------------------------------------

BOOL CVisualManagerModern::OnEraseMDIClientArea(CDC* pDC, CRect rectClient)
{
	pDC->FillSolidRect(rectClient, C(Role::MdiBackground));
	return TRUE;
}

void CVisualManagerModern::OnFillSplitterBackground(CDC* pDC, CSplitterWndEx* /*pSplitterWnd*/, CRect rect)
{
	pDC->FillSolidRect(rect, C(Role::Surface));
}

void CVisualManagerModern::OnDrawSplitterBorder(CDC* pDC, CSplitterWndEx* /*pSplitterWnd*/, CRect rect)
{
	pDC->Draw3dRect(rect, C(Role::Separator), C(Role::Separator));
}

void CVisualManagerModern::OnDrawSplitterBox(CDC* pDC, CSplitterWndEx* /*pSplitterWnd*/, CRect& rect)
{
	pDC->FillSolidRect(rect, C(Role::Surface));
}

// status bar --------------------------------------------------------------------------------------------------------

void CVisualManagerModern::OnDrawStatusBarPaneBorder(CDC* pDC, CMFCStatusBar* /*pBar*/, CRect rectPane, UINT /*uiID*/, UINT nStyle)
{
	if (nStyle & SBPS_NOBORDERS) return;
	// a short line at the right of the pane
	const int margin = rectPane.Height() / 4;
	pDC->FillSolidRect(rectPane.right - 1, rectPane.top + margin, 1, rectPane.Height() - margin * 2, C(Role::StatusSeparator));
}

COLORREF CVisualManagerModern::GetStatusBarPaneTextColor(CMFCStatusBar* /*pStatusBar*/, CMFCStatusBarPaneInfo* pPane)
{
	if (pPane && (pPane->nStyle & SBPS_DISABLED)) return C(Role::ForegroundDisabled);
	if (pPane && pPane->clrText != static_cast<COLORREF>(-1)) return pPane->clrText;
	return C(Role::StatusForeground);
}

void CVisualManagerModern::OnDrawStatusBarSizeBox(CDC* pDC, CMFCStatusBar* /*pStatBar*/, CRect rectSizeBox)
{
	// three diagonal rows of dots
	const COLORREF clr = C(Role::ForegroundDisabled);
	const int dot = 2, step = 4;
	for (int row = 0; row < 3; ++row)
		for (int col = 0; col <= row; ++col)
			pDC->FillSolidRect(rectSizeBox.right - step * (col + 1), rectSizeBox.bottom - step * (3 - row), dot, dot, clr);
}

// list headers and tooltips -----------------------------------------------------------------------------------------

void CVisualManagerModern::OnFillHeaderCtrlBackground(CMFCHeaderCtrl* /*pCtrl*/, CDC* pDC, CRect rect)
{
	pDC->FillSolidRect(rect, C(Role::PanelHeaderBackground));
}

void CVisualManagerModern::OnDrawHeaderCtrlBorder(CMFCHeaderCtrl* /*pCtrl*/, CDC* pDC, CRect& rect, BOOL bIsPressed, BOOL bIsHighlighted)
{
	if (bIsPressed || bIsHighlighted) pDC->FillSolidRect(rect, bIsPressed ? C(Role::ToolbarPressed) : C(Role::Hover));
	pDC->FillSolidRect(rect.right - 1, rect.top + 3, 1, (std::max)(0, rect.Height() - 6), C(Role::Separator));
	pDC->FillSolidRect(rect.left, rect.bottom - 1, rect.Width(), 1, C(Role::Separator));
}

BOOL CVisualManagerModern::GetToolTipInfo(CMFCToolTipInfo& params, UINT /*nType*/)
{
	params.m_bBoldLabel = TRUE;
	params.m_bDrawDescription = TRUE;
	params.m_bDrawIcon = TRUE;
	params.m_bRoundedCorners = FALSE;
	params.m_bDrawSeparator = FALSE;
	params.m_clrFill = params.m_clrFillGradient = C(Role::TooltipBackground);
	params.m_clrText = C(Role::TooltipForeground);
	params.m_clrBorder = C(Role::TooltipBorder);
	return TRUE;
}

void CVisualManagerModern::OnFillToolTip(CDC* pDC, CMFCToolTipCtrl* /*pToolTip*/, CRect rect, COLORREF& clrText, COLORREF& clrLine)
{
	pDC->FillSolidRect(rect, C(Role::TooltipBackground));
	clrText = C(Role::TooltipForeground);
	clrLine = C(Role::TooltipBorder);
}
