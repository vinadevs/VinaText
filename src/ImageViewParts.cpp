/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Image viewer chrome: toolbar, canvas input, filmstrip, information panel, edit panel, full screen window.

#include "stdafx.h"
#include "ResourceText.h"
#include "LanguageUI.h"
#include "VinaTextApp.h"
#include "ImageDoc.h"
#include "ImageView.h"
#include "AppSettings.h"
#include "IconManager.h"

#pragma comment(lib, "msimg32.lib")

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
	constexpr UINT WM_IMAGE_RESULTS = WM_APP + 0x330;
	constexpr int TOOLBAR_ICON = 20;

	float DpiScale(CWnd* pWnd)
	{
		CClientDC dc(pWnd);
		return dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	}

	void FillAlpha(CDC& dc, const CRect& rc, COLORREF color, BYTE alpha)
	{
		if (rc.IsRectEmpty()) return;
		CDC mem;
		mem.CreateCompatibleDC(&dc);
		CBitmap bmp;
		bmp.CreateCompatibleBitmap(&dc, 1, 1);
		CBitmap* pOld = mem.SelectObject(&bmp);
		mem.SetPixelV(0, 0, color);
		BLENDFUNCTION bf = { AC_SRC_OVER, 0, alpha, 0 };
		::AlphaBlend(dc.GetSafeHdc(), rc.left, rc.top, rc.Width(), rc.Height(), mem.GetSafeHdc(), 0, 0, 1, 1, bf);
		mem.SelectObject(pOld);
	}

	// double-buffered painting helper
	struct BufferedDC
	{
		CPaintDC paint;
		CDC dc;
		CBitmap bmp;
		CBitmap* pOld = nullptr;
		CRect rc;
		explicit BufferedDC(CWnd* pWnd) : paint(pWnd)
		{
			pWnd->GetClientRect(&rc);
			dc.CreateCompatibleDC(&paint);
			bmp.CreateCompatibleBitmap(&paint, (std::max)(1, rc.Width()), (std::max)(1, rc.Height()));
			pOld = dc.SelectObject(&bmp);
		}
		~BufferedDC()
		{
			paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
			dc.SelectObject(pOld);
		}
	};
}

// ================================================================================================= colors

namespace ImageUi
{
	bool IsDark() { return !(IS_LIGHT_THEME); }
	COLORREF BarBackground() { return IsDark() ? RGB(43, 43, 43) : RGB(249, 249, 249); }
	COLORREF BarText() { return IsDark() ? RGB(235, 235, 235) : RGB(28, 28, 28); }
	COLORREF BarSubText() { return IsDark() ? RGB(160, 160, 160) : RGB(96, 96, 96); }
	COLORREF BarHot() { return IsDark() ? RGB(62, 62, 64) : RGB(232, 232, 236); }
	COLORREF BarChecked() { return IsDark() ? RGB(30, 72, 120) : RGB(204, 224, 247); }
	COLORREF BarLine() { return IsDark() ? RGB(64, 64, 66) : RGB(222, 222, 226); }
	COLORREF Accent() { return RGB(0, 103, 192); }
	COLORREF PanelBackground() { return IsDark() ? RGB(38, 38, 38) : RGB(243, 243, 243); }

	void DrawButton(CDC& dc, const CRect& rc, const CString& text, bool bHot, bool bChecked, bool bAccent, bool bEnabled, float k)
	{
		COLORREF fill = bAccent ? Accent() : (bChecked ? BarChecked() : (bHot ? BarHot() : (IsDark() ? RGB(52, 52, 54) : RGB(255, 255, 255))));
		if (bAccent && bHot) fill = RGB(0, 90, 170);
		CBrush brush(fill);
		CPen pen(PS_SOLID, 1, bAccent ? fill : BarLine());
		CBrush* pOldBrush = dc.SelectObject(&brush);
		CPen* pOldPen = dc.SelectObject(&pen);
		dc.RoundRect(rc, CPoint(static_cast<int>(6 * k), static_cast<int>(6 * k)));
		dc.SelectObject(pOldPen);
		dc.SelectObject(pOldBrush);
		dc.SetBkMode(TRANSPARENT);
		dc.SetTextColor(!bEnabled ? BarSubText() : (bAccent ? RGB(255, 255, 255) : BarText()));
		CRect r = rc;
		dc.DrawText(text, r, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_END_ELLIPSIS);
	}
}

using namespace ImageUi;

// =================================================================================================== sink

void ImageViewSink::Notify()
{
	if (bClosed) return;
	bool bPost = false;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (!bNotifyPosted) { bNotifyPosted = true; bPost = true; }
	}
	if (bPost && hWnd) ::PostMessage(hWnd, WM_IMAGE_RESULTS, 0, 0);
}

// ================================================================================================ toolbar

BEGIN_MESSAGE_MAP(CImageToolbar, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSELEAVE()
	ON_WM_LBUTTONUP()
	ON_WM_SIZE()
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CImageToolbar::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT CImageToolbar::OnLanguageChanged(WPARAM, LPARAM)
{
	LanguageUI::RetextItems(m_items);
	Relayout();
	return 0;
}

void CImageToolbar::Build()
{
	m_items =
	{
		{ ID_IMAGE_OPEN, "file.open", nullptr, Loc::T("image.open_image_ctrl_o", L"Open Image (Ctrl+O)"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_IMAGE_PREVIOUS, "explorer.back", nullptr, Loc::T("image.previous_image_left", L"Previous Image (Left)"), 0 },
		{ 0, nullptr, nullptr, Loc::T("image.position_in_the_folder", L"Position in the folder"), 3 },
		{ ID_IMAGE_NEXT, "explorer.forward", nullptr, Loc::T("image.next_image_right", L"Next Image (Right)"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_IMAGE_ZOOM_OUT, "view.zoomOut", nullptr, Loc::T("image.zoom_out_ctrl_minus", L"Zoom Out (Ctrl+Minus)"), 0 },
		{ ID_IMAGE_ZOOM_MENU, nullptr, nullptr, Loc::T("image.zoom", L"Zoom"), 2 },
		{ ID_IMAGE_ZOOM_IN, "view.zoomIn", nullptr, Loc::T("image.zoom_in_ctrl_plus", L"Zoom In (Ctrl+Plus)"), 0 },
		{ ID_IMAGE_ZOOM_FIT, "view.zoomFit", nullptr, Loc::T("image.fit_window_ctrl_9", L"Fit Window (Ctrl+9)"), 0 },
		{ ID_IMAGE_ZOOM_ACTUAL, "view.zoomReset", nullptr, Loc::T("image.actual_size_ctrl_0", L"Actual Size (Ctrl+0)"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_IMAGE_LEFT_ROTATE, "image.rotateLeft", nullptr, Loc::T("image.rotate_left_ctrl_l_view_only", L"Rotate Left (Ctrl+L, view only)"), 0 },
		{ ID_IMAGE_RIGHT_ROTATE, "image.rotateRight", nullptr, Loc::T("image.rotate_right_ctrl_r_view_only", L"Rotate Right (Ctrl+R, view only)"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_IMAGE_EDIT, "image.adjust", nullptr, Loc::T("image.edit_image_ctrl_e", L"Edit Image (Ctrl+E)"), 0 },
		{ ID_IMAGE_CROP, "image.crop", nullptr, Loc::T("image.crop_and_rotate", L"Crop and Rotate"), 0 },
		{ ID_IMAGE_RESIZE, "image.resize", nullptr, Loc::T("image.resize_image", L"Resize Image"), 0 },
		{ 0, nullptr, nullptr, nullptr, 4 },
		{ ID_IMAGE_SLIDESHOW, "image.slideshow", nullptr, Loc::T("image.slideshow", L"Slideshow"), 0 },
		{ ID_IMAGE_FULLSCREEN, "view.fullScreen", nullptr, Loc::T("image.full_screen_f11", L"Full Screen (F11)"), 0 },
		{ ID_IMAGE_INFO, "status.info", nullptr, Loc::T("image.image_information_ctrl_i", L"Image Information (Ctrl+I)"), 0 },
		{ ID_IMAGE_FILMSTRIP, "image.filmstrip", nullptr, Loc::T("image.filmstrip", L"Filmstrip"), 0 },
		{ ID_IMAGE_DELETE, "explorer.delete", nullptr, Loc::T("image.delete_delete", L"Delete (Delete)"), 0 },
		{ ID_IMAGE_MORE, "image.more", nullptr, Loc::T("image.more_options", L"More Options"), 0 },
	};
	m_font.CreatePointFont(90, _T("Segoe UI"));
	m_tips.Create(this, TTS_ALWAYSTIP);
	Relayout();
}

void CImageToolbar::Relayout()
{
	if (!GetSafeHwnd()) return;
	CClientDC dc(this);
	CFont* pOld = dc.SelectObject(&m_font);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	m_nHeight = static_cast<int>(40 * k);
	CRect rcClient;
	GetClientRect(&rcClient);
	const int button = static_cast<int>(32 * k);
	const int top = (m_nHeight - button) / 2;
	const int gap = static_cast<int>(2 * k);
	auto width = [&](const Item& item) -> int
	{
		switch (item.nKind)
		{
		case 1: return static_cast<int>(9 * k);
		case 2: return dc.GetTextExtent(_T("8888% \x25BE")).cx + static_cast<int>(14 * k);
		case 3: return dc.GetTextExtent(_T("88888 / 88888")).cx + static_cast<int>(8 * k);
		case 4: return 0;
		}
		return item.szIcon ? button : dc.GetTextExtent(item.szText).cx + static_cast<int>(16 * k);
	};
	int fixed = static_cast<int>(12 * k);
	for (const Item& item : m_items) fixed += width(item) + gap;
	const int spring = (std::max)(0, rcClient.Width() - fixed);
	int x = static_cast<int>(6 * k);
	const bool bTips = m_tips.GetSafeHwnd() != nullptr;   // the first WM_SIZE arrives before Build creates the tooltip
	if (bTips) for (int i = m_tips.GetToolCount(); i > 0; --i) m_tips.DelTool(this, static_cast<UINT_PTR>(i));
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		Item& item = m_items[i];
		const int w = item.nKind == 4 ? spring : width(item);
		item.rect = CRect(x, top, x + w, top + button);
		if (item.szTip && bTips) m_tips.AddTool(this, item.szTip, item.rect, static_cast<UINT_PTR>(i + 1));
		x += w + gap;
	}
	dc.SelectObject(pOld);
	Invalidate(FALSE);
}

void CImageToolbar::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	Relayout();
}

void CImageToolbar::OnPaint()
{
	BufferedDC b(this);
	CDC& dc = b.dc;
	dc.FillSolidRect(&b.rc, BarBackground());
	dc.FillSolidRect(b.rc.left, b.rc.bottom - 1, b.rc.Width(), 1, BarLine());
	CFont* pOldFont = dc.SelectObject(&m_font);
	dc.SetBkMode(TRANSPARENT);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int iconPx = static_cast<int>(TOOLBAR_ICON * k);
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		const Item& item = m_items[i];
		if (item.nKind == 1) { dc.FillSolidRect(item.rect.CenterPoint().x, item.rect.top + static_cast<int>(6 * k), 1, item.rect.Height() - static_cast<int>(12 * k), BarLine()); continue; }
		if (item.nKind == 4) continue;
		if (item.nKind == 3)
		{
			dc.SetTextColor(BarSubText());
			CString s = m_pView ? m_pView->m_strFolder.IsEmpty() ? CString() : CString() : CString();
			if (m_pView && m_pView->m_bFolderListed && m_pView->m_nIndex >= 0) s.Format(_T("%d / %d"), m_pView->m_nIndex + 1, static_cast<int>(m_pView->m_files.size()));
			CRect r = item.rect;
			dc.DrawText(s, r, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
			continue;
		}
		const bool bEnabled = m_pView && m_pView->IsCommandEnabled(item.nID);
		const bool bChecked = m_pView && m_pView->IsCommandChecked(item.nID);
		const bool bHot = static_cast<int>(i) == m_nHot && bEnabled;
		const COLORREF back = bChecked ? BarChecked() : (bHot ? BarHot() : BarBackground());
		if (bChecked || bHot)
		{
			CBrush brush(back);
			CPen pen(PS_SOLID, 1, back);
			CBrush* pOldBrush = dc.SelectObject(&brush);
			CPen* pOldPen = dc.SelectObject(&pen);
			dc.RoundRect(item.rect, CPoint(static_cast<int>(6 * k), static_cast<int>(6 * k)));
			dc.SelectObject(pOldPen);
			dc.SelectObject(pOldBrush);
		}
		if (item.nKind == 2)
		{
			CString s;
			s.Format(_T("%d%% \x25BE"), m_pView ? static_cast<int>(m_pView->m_zoom * 100 + 0.5f) : 100);
			dc.SetTextColor(bEnabled ? BarText() : BarSubText());
			CRect r = item.rect;
			dc.DrawText(s, r, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
			continue;
		}
		HICON hIcon = item.szIcon ? IconMgr.GetIcon(item.szIcon, iconPx, back) : nullptr;
		if (hIcon)
		{
			const CPoint c = item.rect.CenterPoint();
			::DrawIconEx(dc.GetSafeHdc(), c.x - iconPx / 2, c.y - iconPx / 2, hIcon, iconPx, iconPx, 0, nullptr, DI_NORMAL);
			if (!bEnabled) FillAlpha(dc, CRect(c.x - iconPx / 2, c.y - iconPx / 2, c.x + iconPx / 2 + 1, c.y + iconPx / 2 + 1), back, 160);
		}
		else if (item.szText)
		{
			dc.SetTextColor(bEnabled ? BarText() : BarSubText());
			CRect r = item.rect;
			dc.DrawText(item.szText, r, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
		}
	}
	dc.SelectObject(pOldFont);
}

void CImageToolbar::OnMouseMove(UINT nFlags, CPoint pt)
{
	int nHot = -1;
	for (size_t i = 0; i < m_items.size(); ++i)
		if ((m_items[i].nKind == 0 || m_items[i].nKind == 2) && m_items[i].rect.PtInRect(pt)) nHot = static_cast<int>(i);
	if (nHot != m_nHot)
	{
		m_nHot = nHot;
		Invalidate(FALSE);
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
		::TrackMouseEvent(&tme);
	}
	if (m_pView && m_pView->m_bFullscreen) m_pView->ShowChrome(true);
	CWnd::OnMouseMove(nFlags, pt);
}

void CImageToolbar::OnMouseLeave()
{
	m_nHot = -1;
	Invalidate(FALSE);
}

void CImageToolbar::OnLButtonUp(UINT nFlags, CPoint pt)
{
	for (const Item& item : m_items)
	{
		if ((item.nKind != 0 && item.nKind != 2) || !item.rect.PtInRect(pt)) continue;
		if (!m_pView->IsCommandEnabled(item.nID)) break;
		CPoint ptMenu(item.rect.left, item.rect.bottom);
		ClientToScreen(&ptMenu);
		if (item.nID == ID_IMAGE_ZOOM_MENU) m_pView->ShowZoomMenu(ptMenu);
		else if (item.nID == ID_IMAGE_MORE) m_pView->ShowMoreMenu(ptMenu);
		else m_pView->Execute(item.nID);
		break;
	}
	CWnd::OnLButtonUp(nFlags, pt);
}

BOOL CImageToolbar::PreTranslateMessage(MSG* pMsg)
{
	if (m_tips.GetSafeHwnd()) m_tips.RelayEvent(pMsg);
	return CWnd::PreTranslateMessage(pMsg);
}

// ================================================================================================= canvas

BEGIN_MESSAGE_MAP(CImageCanvas, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_MOUSEWHEEL()
	ON_WM_MOUSEHWHEEL()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_LBUTTONDBLCLK()
	ON_WM_MBUTTONDOWN()
	ON_WM_MBUTTONUP()
	ON_WM_MOUSEMOVE()
	ON_WM_SETCURSOR()
	ON_WM_CONTEXTMENU()
	ON_WM_CAPTURECHANGED()
END_MESSAGE_MAP()

void CImageCanvas::OnPaint()
{
	CPaintDC dc(this);   // validates; Direct2D presents itself
	if (m_pView) m_pView->Paint();
}

void CImageCanvas::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (!m_pView) return;
	if (m_pView->m_target) m_pView->m_target->Resize(D2D1::SizeU((std::max)(1, cx), (std::max)(1, cy)));
	if (m_pView->m_zoomMode != CImageView::ZOOM_CUSTOM) m_pView->m_zoom = m_pView->FitZoom(m_pView->m_zoomMode);
	m_pView->ClampCenter();
	Invalidate(FALSE);
}

BOOL CImageCanvas::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	ScreenToClient(&pt);
	if ((nFlags & MK_CONTROL) || AppSettingMgr.m_nImageMouseWheel == 0 || m_pView->m_bEditMode) m_pView->StepZoom(zDelta > 0, &pt);
	else m_pView->Execute(zDelta > 0 ? ID_IMAGE_PREVIOUS : ID_IMAGE_NEXT);
	return TRUE;
}

void CImageCanvas::OnMouseHWheel(UINT, short zDelta, CPoint)
{
	CImageView* v = m_pView;
	v->m_center.x += zDelta * 48.0f / WHEEL_DELTA / v->m_zoom;
	v->ClampCenter();
	Invalidate(FALSE);
}

void CImageCanvas::OnLButtonDown(UINT nFlags, CPoint pt)
{
	SetFocus();
	SetCapture();
	CImageView* v = m_pView;
	if (v->m_bEditMode && (v->m_nEditTab == 0 || v->m_nEditTab == 2)) { v->OnCanvasDown(pt, nFlags); return; }
	v->m_bPanning = true;
	v->m_ptPan = pt;
	v->m_centerPan = v->m_center;
}

void CImageCanvas::OnMButtonDown(UINT, CPoint pt)
{
	SetFocus();
	SetCapture();
	m_pView->m_bPanning = true;
	m_pView->m_ptPan = pt;
	m_pView->m_centerPan = m_pView->m_center;
}

void CImageCanvas::OnMButtonUp(UINT, CPoint)
{
	m_pView->m_bPanning = false;
	if (GetCapture() == this) ReleaseCapture();
}

void CImageCanvas::OnLButtonUp(UINT, CPoint pt)
{
	CImageView* v = m_pView;
	if (v->m_nDrag) v->OnCanvasUp(pt);
	v->m_bPanning = false;
	if (GetCapture() == this) ReleaseCapture();
}

void CImageCanvas::OnCaptureChanged(CWnd* pWnd)
{
	if (pWnd != this && m_pView)
	{
		m_pView->m_bPanning = false;
		if (m_pView->m_nDrag) m_pView->OnCanvasUp(CPoint(-100000, -100000));
	}
	CWnd::OnCaptureChanged(pWnd);
}

void CImageCanvas::OnLButtonDblClk(UINT, CPoint pt)
{
	CImageView* v = m_pView;
	if (v->m_bEditMode || !v->m_shown) return;
	// fit <-> 100 % at the point
	if (v->m_zoomMode == CImageView::ZOOM_FIT && fabsf(v->m_zoom - 1.0f) > 0.01f) v->SetZoom(1.0f, CImageView::ZOOM_CUSTOM, &pt);
	else v->SetZoom(v->FitZoom(CImageView::ZOOM_FIT), CImageView::ZOOM_FIT);
}

void CImageCanvas::OnMouseMove(UINT nFlags, CPoint pt)
{
	CImageView* v = m_pView;
	if (v->m_bFullscreen) v->ShowChrome(true);
	if (v->m_bPanning)
	{
		v->m_center.x = v->m_centerPan.x - (pt.x - v->m_ptPan.x) / v->m_zoom;
		v->m_center.y = v->m_centerPan.y - (pt.y - v->m_ptPan.y) / v->m_zoom;
		v->ClampCenter();
		Invalidate(FALSE);
		return;
	}
	if (v->m_nDrag) v->OnCanvasMove(pt, nFlags);
	CWnd::OnMouseMove(nFlags, pt);
}

BOOL CImageCanvas::OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message)
{
	CImageView* v = m_pView;
	if (nHitTest == HTCLIENT && v)
	{
		CPoint pt;
		::GetCursorPos(&pt);
		ScreenToClient(&pt);
		LPCTSTR cursor = IDC_ARROW;
		if (v->m_bEditMode && v->m_nEditTab == 0)
		{
			static const LPCTSTR handles[] = { IDC_SIZENWSE, IDC_SIZENS, IDC_SIZENESW, IDC_SIZEWE, IDC_SIZENWSE, IDC_SIZENS, IDC_SIZENESW, IDC_SIZEWE };
			const int h = v->CropHandleAt(pt);
			cursor = h >= 3 ? handles[h - 3] : (h == 2 ? IDC_SIZEALL : IDC_CROSS);
		}
		else if (v->m_bEditMode && v->m_nEditTab == 2) cursor = v->m_nMarkTool == 0 ? (v->MarkAt(v->ClientToOriented(pt)) >= 0 ? IDC_SIZEALL : IDC_ARROW) : (v->m_nMarkTool == 6 ? IDC_IBEAM : IDC_CROSS);
		else if (v->m_shown) cursor = IDC_HAND;
		::SetCursor(::LoadCursor(nullptr, cursor));
		return TRUE;
	}
	return CWnd::OnSetCursor(pWnd, nHitTest, message);
}

void CImageCanvas::OnContextMenu(CWnd*, CPoint pt)
{
	CImageView* v = m_pView;
	if (pt.x == -1 && pt.y == -1) { CRect rc; GetWindowRect(&rc); pt = rc.CenterPoint(); }
	CMenu menu;
	menu.CreatePopupMenu();
	auto add = [&](UINT id, LPCTSTR text) { menu.AppendMenu(MF_STRING | (v->IsCommandEnabled(id) ? 0 : MF_GRAYED) | (v->IsCommandChecked(id) ? MF_CHECKED : 0), id, text); };
	auto line = [&]() { menu.AppendMenu(MF_SEPARATOR); };
	if (v->m_bEditMode) { add(ID_IMAGE_EDIT_APPLY, Loc::T("image.apply_edits", L"Apply Edits")); add(ID_IMAGE_EDIT_CANCEL, Loc::T("image.cancel_edits", L"Cancel Edits\tEsc")); line(); }
	add(ID_IMAGE_PREVIOUS, Loc::T("image.previous_image", L"Previous Image\tLeft"));
	add(ID_IMAGE_NEXT, Loc::T("image.next_image", L"Next Image\tRight"));
	line();
	add(ID_IMAGE_ZOOM_IN, Loc::T("image.zoom_in", L"Zoom In\tCtrl+Plus"));
	add(ID_IMAGE_ZOOM_OUT, Loc::T("image.zoom_out", L"Zoom Out\tCtrl+Minus"));
	add(ID_IMAGE_ZOOM_FIT, Loc::T("image.fit_window", L"Fit Window\tCtrl+9"));
	add(ID_IMAGE_ZOOM_ACTUAL, Loc::T("image.actual_size", L"Actual Size\tCtrl+0"));
	line();
	add(ID_IMAGE_LEFT_ROTATE, Loc::T("image.rotate_left_view", L"Rotate Left (View)\tCtrl+L"));
	add(ID_IMAGE_RIGHT_ROTATE, Loc::T("image.rotate_right_view", L"Rotate Right (View)\tCtrl+R"));
	add(ID_IMAGE_MIRROR, Loc::T("image.flip_horizontal_view", L"Flip Horizontal (View)"));
	add(ID_IMAGE_FLIP, Loc::T("image.flip_vertical_view", L"Flip Vertical (View)"));
	add(ID_IMAGE_RETURN_ORIGINAL, Loc::T("image.reset_view", L"Reset View"));
	line();
	add(ID_IMAGE_EDIT, Loc::T("image.edit_image", L"Edit Image...\tCtrl+E"));
	add(ID_IMAGE_CROP, Loc::T("image.crop_and_rotate_2", L"Crop and Rotate..."));
	add(ID_IMAGE_RESIZE, Loc::T("image.resize", L"Resize..."));
	line();
	add(ID_IMAGE_EDIT_COPY, Loc::T("image.copy_image", L"Copy Image\tCtrl+C"));
	add(ID_IMAGE_COPY_PATH, Loc::T("image.copy_file_path", L"Copy File Path"));
	add(ID_IMAGE_OPEN_LOCATION, Loc::T("image.open_file_location", L"Open File Location"));
	add(ID_IMAGE_OPEN_DEFAULT_APP, Loc::T("image.open_with_default_application", L"Open with Default Application"));
	add(ID_IMAGE_RENAME, Loc::T("image.rename", L"Rename...\tF2"));
	line();
	add(ID_IMAGE_DELETE, Loc::T("image.delete", L"Delete\tDelete"));
	line();
	add(ID_IMAGE_SHOW_SYSTEM_MENU, Loc::T("image.windows_context_menu", L"Windows Context Menu"));
	add(ID_IMAGE_INFO, Loc::T("image.image_information_2", L"Image Information\tCtrl+I"));
	IconMgr.ApplyToMenu(menu.GetSafeHmenu());
	menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, v);
}

// ============================================================================================== filmstrip

BEGIN_MESSAGE_MAP(CImageFilmstrip, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_HSCROLL()
	ON_WM_MOUSEWHEEL()
	ON_WM_LBUTTONUP()
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSELEAVE()
END_MESSAGE_MAP()

int CImageFilmstrip::ItemHeight() const
{
	return static_cast<int>((std::max)(40, (std::min)(160, AppSettingMgr.m_nImageThumbnailSize)) * m_pView->m_dpi);
}

int CImageFilmstrip::ItemWidth() const
{
	return ItemHeight() + static_cast<int>(6 * m_pView->m_dpi);
}

int CImageFilmstrip::HitTest(CPoint pt) const
{
	const int w = ItemWidth();
	const int i = (pt.x + m_nScroll) / w;
	return (i >= 0 && i < static_cast<int>(m_pView->m_files.size())) ? i : -1;
}

void CImageFilmstrip::UpdateScrollBar()
{
	CRect rc;
	GetClientRect(&rc);
	const int total = ItemWidth() * static_cast<int>(m_pView->m_files.size());
	m_nScroll = (std::max)(0, (std::min)(m_nScroll, total - rc.Width()));
	SCROLLINFO si = { sizeof(si), SIF_ALL | SIF_DISABLENOSCROLL, 0, (std::max)(0, total - 1), static_cast<UINT>(rc.Width()), m_nScroll, 0 };
	SetScrollInfo(SB_HORZ, &si, TRUE);
}

void CImageFilmstrip::EnsureVisible(int nIndex)
{
	if (nIndex < 0 || !GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	const int w = ItemWidth();
	const int left = nIndex * w;
	if (left < m_nScroll || left + w > m_nScroll + rc.Width()) m_nScroll = left - (rc.Width() - w) / 2;   // centered, like Photos
	UpdateScrollBar();
	Invalidate(FALSE);
}

void CImageFilmstrip::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	UpdateScrollBar();
}

void CImageFilmstrip::OnPaint()
{
	BufferedDC b(this);
	CDC& dc = b.dc;
	dc.FillSolidRect(&b.rc, PanelBackground());
	dc.FillSolidRect(b.rc.left, b.rc.top, b.rc.Width(), 1, BarLine());
	const int n = static_cast<int>(m_pView->m_files.size());
	const int w = ItemWidth(), h = ItemHeight();
	const int pad = static_cast<int>(3 * m_pView->m_dpi);
	const int top = (b.rc.Height() - h) / 2;
	const int first = (std::max)(0, m_nScroll / w), last = (std::min)(n - 1, (m_nScroll + b.rc.Width()) / w);
	// visible thumbnails first, then a few ahead (lazy loading, nothing for the rest of the folder)
	for (int i = first; i <= last; ++i) m_pView->RequestThumbnail(i);
	for (int i = last + 1; i <= (std::min)(n - 1, last + 4); ++i) m_pView->RequestThumbnail(i);
	CDC mem;
	mem.CreateCompatibleDC(&dc);
	for (int i = first; i <= last; ++i)
	{
		const CRect cell(i * w - m_nScroll + pad, top, (i + 1) * w - m_nScroll - pad, top + h);
		if (i == m_nHot) dc.FillSolidRect(&cell, BarHot());
		auto it = m_pView->m_thumbs.find(m_pView->ThumbKey(i));
		if (it != m_pView->m_thumbs.end() && it->second.hBitmap && it->second.pixels)
		{
			const Img::Pixels& p = *it->second.pixels;
			const float f = (std::min)(static_cast<float>(cell.Width() - 4) / p.width, static_cast<float>(cell.Height() - 4) / p.height);
			const int dw = (std::max)(1, static_cast<int>(p.width * f)), dh = (std::max)(1, static_cast<int>(p.height * f));
			const int x = cell.left + (cell.Width() - dw) / 2, y = cell.top + (cell.Height() - dh) / 2;
			HGDIOBJ old = mem.SelectObject(it->second.hBitmap);
			dc.SetStretchBltMode(HALFTONE);
			BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
			::AlphaBlend(dc.GetSafeHdc(), x, y, dw, dh, mem.GetSafeHdc(), 0, 0, p.width, p.height, bf);
			mem.SelectObject(old);
			it->second.nLastUse = ++m_pView->m_nUse;
		}
		else
		{
			CRect r = cell;
			r.DeflateRect(static_cast<int>(8 * m_pView->m_dpi), static_cast<int>(8 * m_pView->m_dpi));
			dc.FillSolidRect(&r, BarHot());
		}
		if (i == m_pView->m_nIndex)
		{
			CPen pen(PS_SOLID, static_cast<int>(3 * m_pView->m_dpi), Accent());
			CPen* pOld = dc.SelectObject(&pen);
			CBrush* pOldBrush = static_cast<CBrush*>(dc.SelectStockObject(NULL_BRUSH));
			dc.Rectangle(cell);
			dc.SelectObject(pOldBrush);
			dc.SelectObject(pOld);
		}
	}
	if (n == 0)
	{
		dc.SetBkMode(TRANSPARENT);
		dc.SetTextColor(BarSubText());
		CRect r = b.rc;
		dc.DrawText(m_pView->m_bFolderListed ? Loc::T("image.no_other_images_in_this_folder", L"No other images in this folder") : Loc::T("image.reading_folder", L"Reading folder..."), r, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
	}
}

void CImageFilmstrip::OnHScroll(UINT nSBCode, UINT, CScrollBar*)
{
	CRect rc;
	GetClientRect(&rc);
	SCROLLINFO si = { sizeof(si), SIF_TRACKPOS };
	GetScrollInfo(SB_HORZ, &si);
	switch (nSBCode)
	{
	case SB_LINELEFT: m_nScroll -= ItemWidth(); break;
	case SB_LINERIGHT: m_nScroll += ItemWidth(); break;
	case SB_PAGELEFT: m_nScroll -= rc.Width(); break;
	case SB_PAGERIGHT: m_nScroll += rc.Width(); break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: m_nScroll = si.nTrackPos; break;
	}
	UpdateScrollBar();
	Invalidate(FALSE);
}

BOOL CImageFilmstrip::OnMouseWheel(UINT, short zDelta, CPoint)
{
	m_nScroll -= zDelta * ItemWidth() / WHEEL_DELTA;
	UpdateScrollBar();
	Invalidate(FALSE);
	return TRUE;
}

void CImageFilmstrip::OnLButtonUp(UINT nFlags, CPoint pt)
{
	const int i = HitTest(pt);
	if (i >= 0 && i != m_pView->m_nIndex) m_pView->GoTo(i);
	CWnd::OnLButtonUp(nFlags, pt);
}

void CImageFilmstrip::OnMouseMove(UINT nFlags, CPoint pt)
{
	const int i = HitTest(pt);
	if (i != m_nHot)
	{
		m_nHot = i;
		Invalidate(FALSE);
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
		::TrackMouseEvent(&tme);
		if (i >= 0) SetWindowText(m_pView->m_files[i].name.c_str());   // accessible name of the hot item
	}
	CWnd::OnMouseMove(nFlags, pt);
}

void CImageFilmstrip::OnMouseLeave()
{
	m_nHot = -1;
	Invalidate(FALSE);
}

// ============================================================================================= info panel

BEGIN_MESSAGE_MAP(CImageInfoPanel, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_MOUSEWHEEL()
	ON_WM_VSCROLL()
	ON_WM_LBUTTONUP()
	ON_WM_MOUSEMOVE()
END_MESSAGE_MAP()

void CImageInfoPanel::OnPaint()
{
	BufferedDC b(this);
	CDC& dc = b.dc;
	const float k = m_pView->m_dpi;
	dc.FillSolidRect(&b.rc, PanelBackground());
	dc.FillSolidRect(b.rc.left, b.rc.top, 1, b.rc.Height(), BarLine());
	dc.SetBkMode(TRANSPARENT);
	const int pad = static_cast<int>(14 * k);
	const int w = b.rc.Width() - 2 * pad;
	int y = static_cast<int>(12 * k) - m_nScroll;
	CFont* pOld = dc.SelectObject(&m_fontBold);
	dc.SetTextColor(BarText());
	dc.TextOut(pad, y, Loc::T("image.information", L"Information"));
	const int lineH = dc.GetTextExtent(_T("Ag")).cy;
	dc.SelectObject(&m_font);
	const CString copy = Loc::T("common.copy", L"Copy");
	const CSize cs = dc.GetTextExtent(copy);
	m_rcCopy = CRect(b.rc.right - pad - cs.cx - static_cast<int>(12 * k), y - static_cast<int>(3 * k), b.rc.right - pad, y + lineH + static_cast<int>(3 * k));
	DrawButton(dc, m_rcCopy, copy, m_bCopyHot, false, false, true, k);
	y += lineH + static_cast<int>(14 * k);
	for (const auto& group : m_pView->InfoGroups())
	{
		dc.SelectObject(&m_fontBold);
		dc.SetTextColor(BarText());
		dc.TextOut(pad, y, group.first);
		y += lineH + static_cast<int>(6 * k);
		dc.SelectObject(&m_font);
		for (const auto& item : group.second)
		{
			dc.SetTextColor(BarSubText());
			dc.TextOut(pad, y, item.label.c_str());
			y += lineH;
			dc.SetTextColor(BarText());
			CRect r(pad, y, pad + w, y + 2000);
			const int hText = dc.DrawText(item.value.c_str(), r, DT_WORDBREAK | ResourceText::WrapFlag(item.value.c_str()) | DT_NOPREFIX | DT_EDITCONTROL | DT_CALCRECT);
			r = CRect(pad, y, pad + w, y + hText);
			dc.DrawText(item.value.c_str(), r, DT_WORDBREAK | ResourceText::WrapFlag(item.value.c_str()) | DT_NOPREFIX | DT_EDITCONTROL);
			y += hText + static_cast<int>(8 * k);
		}
		y += static_cast<int>(8 * k);
	}
	dc.SelectObject(pOld);
	const int content = y + m_nScroll;
	if (content != m_nContentHeight)
	{
		m_nContentHeight = content;
		SCROLLINFO si = { sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS, 0, (std::max)(0, m_nContentHeight - 1), static_cast<UINT>(b.rc.Height()), m_nScroll, 0 };
		SetScrollInfo(SB_VERT, &si, TRUE);
	}
}

void CImageInfoPanel::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	m_nContentHeight = -1;
	Invalidate(FALSE);
}

BOOL CImageInfoPanel::OnMouseWheel(UINT, short zDelta, CPoint)
{
	CRect rc;
	GetClientRect(&rc);
	m_nScroll = (std::max)(0, (std::min)(m_nScroll - zDelta * 60 / WHEEL_DELTA, m_nContentHeight - rc.Height()));
	m_nContentHeight = -1;
	Invalidate(FALSE);
	return TRUE;
}

void CImageInfoPanel::OnVScroll(UINT nSBCode, UINT, CScrollBar*)
{
	CRect rc;
	GetClientRect(&rc);
	SCROLLINFO si = { sizeof(si), SIF_TRACKPOS };
	GetScrollInfo(SB_VERT, &si);
	switch (nSBCode)
	{
	case SB_LINEUP: m_nScroll -= 30; break;
	case SB_LINEDOWN: m_nScroll += 30; break;
	case SB_PAGEUP: m_nScroll -= rc.Height(); break;
	case SB_PAGEDOWN: m_nScroll += rc.Height(); break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: m_nScroll = si.nTrackPos; break;
	}
	m_nScroll = (std::max)(0, (std::min)(m_nScroll, m_nContentHeight - rc.Height()));
	m_nContentHeight = -1;
	Invalidate(FALSE);
}

void CImageInfoPanel::OnLButtonUp(UINT nFlags, CPoint pt)
{
	if (m_rcCopy.PtInRect(pt)) m_pView->Execute(ID_IMAGE_COPY_INFO);
	CWnd::OnLButtonUp(nFlags, pt);
}

void CImageInfoPanel::OnMouseMove(UINT nFlags, CPoint pt)
{
	const bool bHot = m_rcCopy.PtInRect(pt) != FALSE;
	if (bHot != m_bCopyHot) { m_bCopyHot = bHot; Invalidate(FALSE); }
	CWnd::OnMouseMove(nFlags, pt);
}

// ============================================================================================= edit panel

BEGIN_MESSAGE_MAP(CImageEditPanel, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_CTLCOLOR()
	ON_WM_HSCROLL()
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSELEAVE()
	ON_WM_LBUTTONUP()
END_MESSAGE_MAP()

void CImageEditPanel::Create(CImageView* pView, CWnd* pParent)
{
	m_pView = pView;
	CWnd::CreateEx(0, AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), _T("ImageEditPanel"), WS_CHILD | WS_CLIPCHILDREN, CRect(0, 0, 10, 10), pParent, 7);
	m_font.CreatePointFont(90, _T("Segoe UI"));
	m_fontBold.CreateFont(-MulDiv(10, static_cast<int>(96 * pView->m_dpi), 72), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, _T("Segoe UI"));
	const LPCTSTR labels[7] = { Loc::T("image.brightness", L"Brightness"), Loc::T("image.contrast", L"Contrast"), Loc::T("image.saturation", L"Saturation"), Loc::T("image.exposure", L"Exposure"), Loc::T("image.line_width", L"Line width"), Loc::T("image.opacity", L"Opacity"), Loc::T("image.text_size", L"Text size") };
	for (int i = 0; i < 7; ++i)
	{
		m_slider[i].Create(WS_CHILD | TBS_HORZ | TBS_NOTICKS | TBS_BOTH | WS_TABSTOP, CRect(0, 0, 10, 10), this, 100 + i);
		m_rows[i].label = labels[i];
		m_rows[i].nTab = i < 4 ? 1 : 2;
		if (i < 4) m_slider[i].SetRange(-100, 100);
	}
	m_slider[4].SetRange(1, 64);
	m_slider[5].SetRange(10, 100);
	m_slider[6].SetRange(8, 200);
	m_buttons =
	{
		{ CMD_TAB_CROP, Loc::T("image.crop_2", L"Crop"), CRect(), -1 }, { CMD_TAB_ADJUST, Loc::T("image.adjust_2", L"Adjust"), CRect(), -1 }, { CMD_TAB_MARKUP, Loc::T("image.markup_3", L"Markup"), CRect(), -1 },
		{ CMD_RATIO, _T(""), CRect(), 0 },
		{ CMD_ROTATE_LEFT, Loc::T("image.rotate_left", L"\x27F2 Rotate left"), CRect(), 0 }, { CMD_ROTATE_RIGHT, Loc::T("image.rotate_right", L"Rotate right \x27F3"), CRect(), 0 },
		{ CMD_FLIP_H, Loc::T("image.flip_horizontal", L"Flip horizontal"), CRect(), 0 }, { CMD_FLIP_V, Loc::T("image.flip_vertical", L"Flip vertical"), CRect(), 0 },
		{ CMD_RESET_CROP, Loc::T("image.reset_crop", L"Reset crop"), CRect(), 0 },
		{ CMD_GRAYSCALE, Loc::T("image.grayscale", L"Grayscale"), CRect(), 1 }, { CMD_RESET_ADJUST, Loc::T("image.reset_adjustments", L"Reset adjustments"), CRect(), 1 },
		{ CMD_TOOL_FIRST + 0, Loc::T("image.select", L"Select"), CRect(), 2 }, { CMD_TOOL_FIRST + 1, Loc::T("image.pen", L"Pen"), CRect(), 2 }, { CMD_TOOL_FIRST + 2, Loc::T("image.line", L"Line"), CRect(), 2 },
		{ CMD_TOOL_FIRST + 3, Loc::T("image.arrow", L"Arrow"), CRect(), 2 }, { CMD_TOOL_FIRST + 4, Loc::T("image.rectangle", L"Rectangle"), CRect(), 2 }, { CMD_TOOL_FIRST + 5, Loc::T("image.ellipse", L"Ellipse"), CRect(), 2 },
		{ CMD_TOOL_FIRST + 6, Loc::T("image.text_2", L"Text"), CRect(), 2 }, { CMD_COLOR, Loc::T("image.color", L"Color"), CRect(), 2 }, { CMD_DELETE_MARK, Loc::T("image.delete_selected", L"Delete selected"), CRect(), 2 },
		{ CMD_UNDO, Loc::T("image.undo", L"Undo"), CRect(), -1 }, { CMD_REDO, Loc::T("image.redo", L"Redo"), CRect(), -1 }, { CMD_RESET, Loc::T("common.reset", L"Reset"), CRect(), -1 },
		{ CMD_CANCEL, Loc::T("common.cancel", L"Cancel"), CRect(), -1 }, { CMD_APPLY, Loc::T("common.apply", L"Apply"), CRect(), -1 },
	};
	for (auto& s : m_slider) s.SetFont(&m_font);
}

void CImageEditPanel::Relayout()
{
	if (!GetSafeHwnd() || !m_slider[6].GetSafeHwnd()) return;   // the first WM_SIZE arrives before the sliders exist
	CRect rc;
	GetClientRect(&rc);
	const float k = m_pView->m_dpi;
	const int pad = static_cast<int>(14 * k), gap = static_cast<int>(8 * k), bh = static_cast<int>(30 * k), lineH = static_cast<int>(18 * k);
	const int w = rc.Width() - 2 * pad;
	const int tab = m_pView->m_nEditTab;
	auto place = [&](int cmd, int x, int y, int cx) { for (auto& b : m_buttons) if (b.nCmd == cmd) b.rect = CRect(x, y, x + cx, y + bh); };
	for (auto& b : m_buttons) b.rect.SetRectEmpty();
	int y = static_cast<int>(12 * k);
	const int third = (w - 2 * gap) / 3, half = (w - gap) / 2;
	place(CMD_TAB_CROP, pad, y, third);
	place(CMD_TAB_ADJUST, pad + third + gap, y, third);
	place(CMD_TAB_MARKUP, pad + 2 * (third + gap), y, third);
	y += bh + static_cast<int>(18 * k);
	for (int i = 0; i < 7; ++i) { m_slider[i].ShowWindow(SW_HIDE); m_rows[i].rcLabel.SetRectEmpty(); }
	m_rcInfo.SetRectEmpty();
	auto slider = [&](int i)
	{
		m_rows[i].rcLabel = CRect(pad, y, pad + w, y + lineH);
		y += lineH;
		m_slider[i].MoveWindow(pad - static_cast<int>(4 * k), y, w + static_cast<int>(8 * k), static_cast<int>(26 * k));
		m_slider[i].ShowWindow(SW_SHOW);
		y += static_cast<int>(26 * k) + gap;
	};
	if (tab == 0)
	{
		m_rcInfo = CRect(pad, y, pad + w, y + lineH);   // "Aspect ratio"
		y += lineH + static_cast<int>(4 * k);
		place(CMD_RATIO, pad, y, w); y += bh + gap;
		place(CMD_ROTATE_LEFT, pad, y, half); place(CMD_ROTATE_RIGHT, pad + half + gap, y, half); y += bh + gap;
		place(CMD_FLIP_H, pad, y, half); place(CMD_FLIP_V, pad + half + gap, y, half); y += bh + gap;
		place(CMD_RESET_CROP, pad, y, w); y += bh + gap;
	}
	else if (tab == 1)
	{
		for (int i = 0; i < 4; ++i) slider(i);
		place(CMD_GRAYSCALE, pad, y, w); y += bh + gap;
		place(CMD_RESET_ADJUST, pad, y, w); y += bh + gap;
	}
	else
	{
		for (int t = 0; t < 7; ++t) { const int col = t % 2, row = t / 2; place(CMD_TOOL_FIRST + t, pad + col * (half + gap), y + row * (bh + gap), half); }
		y += 4 * (bh + gap);
		place(CMD_COLOR, pad, y, w); y += bh + gap;
		for (int i = 4; i < 7; ++i) slider(i);
		place(CMD_DELETE_MARK, pad, y, w); y += bh + gap;
	}
	// bottom rows
	int yb = rc.bottom - pad - bh;
	place(CMD_CANCEL, pad, yb, half);
	place(CMD_APPLY, pad + half + gap, yb, half);
	yb -= bh + gap;
	place(CMD_UNDO, pad, yb, third);
	place(CMD_REDO, pad + third + gap, yb, third);
	place(CMD_RESET, pad + 2 * (third + gap), yb, third);
	SyncFromState();
	Invalidate(FALSE);
}

void CImageEditPanel::SyncFromState()
{
	if (!GetSafeHwnd() || !m_slider[6].GetSafeHwnd()) return;
	const auto& a = m_pView->m_edit0.adjust;
	m_slider[0].SetPos(static_cast<int>(a.brightness * 100));
	m_slider[1].SetPos(static_cast<int>(a.contrast * 100));
	m_slider[2].SetPos(static_cast<int>(a.saturation * 100));
	m_slider[3].SetPos(static_cast<int>(a.exposure * 50));
	m_slider[4].SetPos(static_cast<int>(m_pView->m_markWidth));
	m_slider[5].SetPos(static_cast<int>(m_pView->m_markOpacity * 100));
	m_slider[6].SetPos(static_cast<int>(m_pView->m_markFont));
	Invalidate(FALSE);
}

CString CImageEditPanel::SliderValueText(int i) const
{
	CString s;
	const int v = const_cast<CSliderCtrl&>(m_slider[i]).GetPos();
	if (i == 3) s.Format(_T("%+.1f EV"), v / 50.0);
	else if (i < 4) s.Format(_T("%+d"), v);
	else if (i == 5) s.Format(_T("%d%%"), v);
	else s.Format(_T("%d px"), v);
	return s;
}

void CImageEditPanel::OnPaint()
{
	BufferedDC b(this);
	CDC& dc = b.dc;
	const float k = m_pView->m_dpi;
	dc.FillSolidRect(&b.rc, PanelBackground());
	dc.FillSolidRect(b.rc.left, b.rc.top, 1, b.rc.Height(), BarLine());
	CFont* pOld = dc.SelectObject(&m_font);
	dc.SetBkMode(TRANSPARENT);
	const int tab = m_pView->m_nEditTab;
	for (int i = 0; i < 7; ++i)
	{
		if (m_rows[i].rcLabel.IsRectEmpty()) continue;
		CRect r = m_rows[i].rcLabel;
		dc.SetTextColor(BarText());
		dc.DrawText(m_rows[i].label, r, DT_SINGLELINE | DT_LEFT | DT_VCENTER);
		dc.SetTextColor(BarSubText());
		dc.DrawText(SliderValueText(i), r, DT_SINGLELINE | DT_RIGHT | DT_VCENTER);
	}
	if (tab == 0 && !m_rcInfo.IsRectEmpty())
	{
		CRect r = m_rcInfo;
		dc.SetTextColor(BarText());
		dc.DrawText(Loc::T("image.aspect_ratio", L"Aspect ratio"), r, DT_SINGLELINE | DT_LEFT | DT_VCENTER);
		const D2D1_RECT_F c = m_pView->CropRect();
		CString s;
		s.Format(_T("%d x %d px"), static_cast<int>(c.right - c.left + 0.5f), static_cast<int>(c.bottom - c.top + 0.5f));
		dc.SetTextColor(BarSubText());
		dc.DrawText(s, r, DT_SINGLELINE | DT_RIGHT | DT_VCENTER);
	}
	const LPCTSTR ratios[] = { Loc::T("image.freeform", L"Freeform"), Loc::T("common.original", L"Original"), Loc::T("image.square_1_1", L"Square (1:1)"), _T("4:3"), _T("3:2"), _T("16:9"), _T("9:16"), _T("4:5") };
	for (size_t i = 0; i < m_buttons.size(); ++i)
	{
		const Button& btn = m_buttons[i];
		if (btn.rect.IsRectEmpty()) continue;
		bool bChecked = false, bEnabled = true, bAccent = false;
		CString text = btn.text;
		switch (btn.nCmd)
		{
		case CMD_TAB_CROP: case CMD_TAB_ADJUST: case CMD_TAB_MARKUP: bChecked = tab == btn.nCmd - CMD_TAB_CROP; break;
		case CMD_RATIO: text.Format(_T("%s \x25BE"), ratios[(std::max)(0, (std::min)(7, m_pView->m_nCropRatio))]); break;
		case CMD_GRAYSCALE: bChecked = m_pView->m_edit0.adjust.grayscale; break;
		case CMD_UNDO: bEnabled = m_pView->m_nEditCurrent > 0; break;
		case CMD_REDO: bEnabled = m_pView->m_nEditCurrent + 1 < m_pView->m_editHistory.size(); break;
		case CMD_DELETE_MARK: bEnabled = m_pView->m_nSelectedMark >= 0; break;
		case CMD_APPLY: bAccent = true; break;
		default:
			if (btn.nCmd >= CMD_TOOL_FIRST && btn.nCmd <= CMD_TOOL_LAST) bChecked = m_pView->m_nMarkTool == btn.nCmd - CMD_TOOL_FIRST;
		}
		DrawButton(dc, btn.rect, text, static_cast<int>(i) == m_nHot && bEnabled, bChecked, bAccent, bEnabled, k);
		if (btn.nCmd == CMD_COLOR)
		{
			const int s = btn.rect.Height() - static_cast<int>(12 * k);
			dc.FillSolidRect(btn.rect.left + static_cast<int>(8 * k), btn.rect.top + static_cast<int>(6 * k), s, s, m_pView->m_markColor);
		}
	}
	dc.SelectObject(pOld);
}

void CImageEditPanel::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	Relayout();
}

HBRUSH CImageEditPanel::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	if (m_brushColor != PanelBackground())
	{
		m_brush.DeleteObject();
		m_brushColor = PanelBackground();
		m_brush.CreateSolidBrush(m_brushColor);
	}
	pDC->SetBkColor(m_brushColor);
	pDC->SetTextColor(BarText());
	return m_brush;
}

void CImageEditPanel::OnHScroll(UINT nSBCode, UINT, CScrollBar* pScrollBar)
{
	CImageView* v = m_pView;
	for (int i = 0; i < 7; ++i)
	{
		if (pScrollBar != reinterpret_cast<CScrollBar*>(&m_slider[i])) continue;
		const int pos = m_slider[i].GetPos();
		auto& a = v->m_edit0.adjust;
		switch (i)
		{
		case 0: a.brightness = pos / 100.0f; break;
		case 1: a.contrast = pos / 100.0f; break;
		case 2: a.saturation = pos / 100.0f; break;
		case 3: a.exposure = pos / 50.0f; break;
		case 4: v->m_markWidth = static_cast<float>(pos); break;
		case 5: v->m_markOpacity = pos / 100.0f; break;
		case 6: v->m_markFont = static_cast<float>(pos); break;
		}
		// the selected mark takes the new style
		if (i >= 4 && v->m_nSelectedMark >= 0 && v->m_nSelectedMark < static_cast<int>(v->m_edit0.marks.size()))
		{
			auto& m = v->m_edit0.marks[v->m_nSelectedMark];
			if (i == 4) m.width = v->m_markWidth; else if (i == 5) m.opacity = v->m_markOpacity; else m.fontSize = v->m_markFont;
		}
		// live preview while dragging; one history step when released
		if (nSBCode == TB_ENDTRACK || nSBCode == TB_THUMBPOSITION || nSBCode == TB_LINEUP || nSBCode == TB_LINEDOWN || nSBCode == TB_PAGEUP || nSBCode == TB_PAGEDOWN || nSBCode == TB_TOP || nSBCode == TB_BOTTOM)
		{
			if (i < 4 || v->m_nSelectedMark >= 0) v->PushEditState();
		}
		InvalidateRect(m_rows[i].rcLabel, FALSE);
		v->m_canvas.Invalidate(FALSE);
		v->UpdateToolbarState();
		break;
	}
}

void CImageEditPanel::OnMouseMove(UINT nFlags, CPoint pt)
{
	int nHot = -1;
	for (size_t i = 0; i < m_buttons.size(); ++i) if (m_buttons[i].rect.PtInRect(pt)) nHot = static_cast<int>(i);
	if (nHot != m_nHot)
	{
		m_nHot = nHot;
		Invalidate(FALSE);
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
		::TrackMouseEvent(&tme);
	}
	CWnd::OnMouseMove(nFlags, pt);
}

void CImageEditPanel::OnMouseLeave()
{
	m_nHot = -1;
	Invalidate(FALSE);
}

BOOL CImageEditPanel::OnCommand(WPARAM wParam, LPARAM lParam)
{
	// WM_COMMAND with CMD_* + COMMAND_BASE runs a panel button (automation, accessibility tools)
	const int cmd = static_cast<int>(LOWORD(wParam)) - COMMAND_BASE;
	if (lParam == 0 && cmd >= CMD_TAB_CROP && cmd <= CMD_APPLY) { RunCommand(cmd, CRect()); return TRUE; }
	return CWnd::OnCommand(wParam, lParam);
}

void CImageEditPanel::OnLButtonUp(UINT nFlags, CPoint pt)
{
	for (const Button& btn : m_buttons)
	{
		if (btn.rect.IsRectEmpty() || !btn.rect.PtInRect(pt)) continue;
		RunCommand(btn.nCmd, btn.rect);
		break;
	}
	CWnd::OnLButtonUp(nFlags, pt);
}

void CImageEditPanel::RunCommand(int nCmd, CRect rcButton)
{
	CImageView* v = m_pView;
	if (rcButton.IsRectEmpty())
	{
		for (const Button& b : m_buttons) if (b.nCmd == nCmd) rcButton = b.rect;
	}
	{
		const Button btn = { nCmd, CString(), rcButton, -1 };
		switch (btn.nCmd)
		{
		case CMD_TAB_CROP: case CMD_TAB_ADJUST: case CMD_TAB_MARKUP: v->m_nEditTab = btn.nCmd - CMD_TAB_CROP; v->m_nSelectedMark = -1; Relayout(); break;
		case CMD_RATIO:
		{
			const LPCTSTR ratios[] = { Loc::T("image.freeform", L"Freeform"), Loc::T("common.original", L"Original"), Loc::T("image.square_1_1", L"Square (1:1)"), _T("4:3"), _T("3:2"), _T("16:9"), _T("9:16"), _T("4:5") };
			CMenu menu;
			menu.CreatePopupMenu();
			for (int i = 0; i < 8; ++i) menu.AppendMenu(MF_STRING | (i == v->m_nCropRatio ? MF_CHECKED : 0), 1000 + i, ratios[i]);
			CPoint p(btn.rect.left, btn.rect.bottom);
			ClientToScreen(&p);
			const int cmd = menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, this);
			if (cmd >= 1000) v->SetCropRatio(cmd - 1000);
			break;
		}
		case CMD_ROTATE_LEFT: v->EditRotate(-1); break;
		case CMD_ROTATE_RIGHT: v->EditRotate(1); break;
		case CMD_FLIP_H: v->EditFlip(false); break;
		case CMD_FLIP_V: v->EditFlip(true); break;
		case CMD_RESET_CROP: v->m_edit0.crop = D2D1::RectF(); v->m_nCropRatio = 0; v->PushEditState(); break;
		case CMD_GRAYSCALE: v->m_edit0.adjust.grayscale = !v->m_edit0.adjust.grayscale; v->PushEditState(); break;
		case CMD_RESET_ADJUST: v->m_edit0.adjust = Img::Adjustments(); v->PushEditState(); SyncFromState(); break;
		case CMD_COLOR:
		{
			static COLORREF custom[16] = {};
			CHOOSECOLOR cc = { sizeof(cc) };
			cc.hwndOwner = m_hWnd;
			cc.rgbResult = v->m_markColor;
			cc.lpCustColors = custom;
			cc.Flags = CC_RGBINIT | CC_FULLOPEN;
			if (::ChooseColor(&cc))
			{
				v->m_markColor = cc.rgbResult;
				if (v->m_nSelectedMark >= 0 && v->m_nSelectedMark < static_cast<int>(v->m_edit0.marks.size())) { v->m_edit0.marks[v->m_nSelectedMark].color = cc.rgbResult; v->PushEditState(); }
			}
			break;
		}
		case CMD_DELETE_MARK:
			if (v->m_nSelectedMark >= 0 && v->m_nSelectedMark < static_cast<int>(v->m_edit0.marks.size()))
			{
				v->m_edit0.marks.erase(v->m_edit0.marks.begin() + v->m_nSelectedMark);
				v->m_nSelectedMark = -1;
				v->PushEditState();
			}
			break;
		case CMD_UNDO: v->EditUndo(); break;
		case CMD_REDO: v->EditRedo(); break;
		case CMD_RESET: v->m_edit0 = CImageView::EditState(); v->m_nCropRatio = 0; v->m_nSelectedMark = -1; v->PushEditState(); SyncFromState(); break;
		case CMD_CANCEL: v->CancelEdit(); return;
		case CMD_APPLY: v->ApplyEdit(); return;
		default:
			if (btn.nCmd >= CMD_TOOL_FIRST && btn.nCmd <= CMD_TOOL_LAST) { v->m_nMarkTool = btn.nCmd - CMD_TOOL_FIRST; v->m_nSelectedMark = -1; }
		}
		Invalidate(FALSE);
		v->m_canvas.Invalidate(FALSE);
		v->UpdateToolbarState();
	}
}

// ============================================================================================ full screen

BEGIN_MESSAGE_MAP(CImageFullscreenWnd, CWnd)
	ON_WM_SIZE()
	ON_WM_ERASEBKGND()
	ON_WM_CLOSE()
	ON_WM_TIMER()
END_MESSAGE_MAP()

BOOL CImageFullscreenWnd::PreTranslateMessage(MSG* pMsg)
{
	// keyboard of the viewer (the full screen window is not a child of the view)
	if (m_pView && m_pView->PreTranslateMessage(pMsg)) return TRUE;
	return CWnd::PreTranslateMessage(pMsg);
}

void CImageFullscreenWnd::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (!m_pView) return;
	m_pView->m_canvas.MoveWindow(0, 0, cx, cy);
	m_pView->m_toolbar.SetWindowPos(&CWnd::wndTop, 0, 0, cx, m_pView->m_toolbar.m_nHeight, SWP_NOACTIVATE | (m_pView->m_bChromeHidden ? SWP_HIDEWINDOW : SWP_SHOWWINDOW));
}

BOOL CImageFullscreenWnd::OnEraseBkgnd(CDC* pDC)
{
	CRect rc;
	GetClientRect(&rc);
	pDC->FillSolidRect(&rc, RGB(0, 0, 0));
	return TRUE;
}

void CImageFullscreenWnd::OnClose()
{
	if (m_pView) m_pView->ToggleFullscreen();
}

void CImageFullscreenWnd::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == 1 && m_pView)
	{
		// the toolbar hides when the mouse rests (not while it is over the toolbar)
		CPoint pt;
		::GetCursorPos(&pt);
		CRect rc;
		m_pView->m_toolbar.GetWindowRect(&rc);
		if (!rc.PtInRect(pt)) m_pView->ShowChrome(false);
		return;
	}
	CWnd::OnTimer(nIDEvent);
}
