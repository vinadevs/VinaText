/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "ResourceText.h"
#include "LanguageUI.h"
#include "Messages.h"
#include "Log.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "PdfDoc.h"
#include "PdfView.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "TemporarySettings.h"
#include "IconManager.h"

#pragma comment(lib, "msimg32.lib")
#pragma comment(lib, "Normaliz.lib")

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
	constexpr UINT WM_PDF_ENGINE_RESULTS = WM_APP + 0x320;
	constexpr UINT TIMER_SEARCH_DEBOUNCE = 1;
	constexpr UINT TIMER_AUTOSCROLL = 2;
	constexpr int TOOLBAR_ICON = 20;
	constexpr long long CLIP_THRESHOLD_PIXELS = 12ll * 1024 * 1024;   // above: render the visible part only
	const float ZOOM_PRESETS[] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f, 3.0f, 4.0f };
	constexpr float ZOOM_MIN = 0.1f, ZOOM_MAX = 8.0f;
	enum { IDC_SEARCH_EDIT = 101, IDC_SEARCH_PREV, IDC_SEARCH_NEXT, IDC_SEARCH_CASE, IDC_SEARCH_WORD, IDC_SEARCH_CLOSE, IDC_SEARCH_STATUS, IDC_PAGE_EDIT, IDC_OUTLINE_TREE };

	bool IsDark() { return !(IS_LIGHT_THEME); }
	COLORREF ViewerBackground() { return IsDark() ? RGB(40, 40, 42) : RGB(228, 228, 230); }
	COLORREF BarBackground() { return IsDark() ? RGB(45, 45, 48) : RGB(249, 249, 250); }
	COLORREF BarText() { return IsDark() ? RGB(230, 230, 230) : RGB(32, 32, 32); }
	COLORREF BarHot() { return IsDark() ? RGB(66, 66, 70) : RGB(222, 226, 233); }
	COLORREF BarChecked() { return IsDark() ? RGB(30, 82, 140) : RGB(204, 224, 247); }
	COLORREF BarLine() { return IsDark() ? RGB(70, 70, 74) : RGB(218, 218, 222); }
	COLORREF Accent() { return RGB(0, 120, 212); }

	// translucent rectangle (selection, search results): AlphaBlend of a 1x1 bitmap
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

	CString Key(int nPage, float scale, int nRotation, const CRect& clip, bool bThumbnail)
	{
		CString s;
		s.Format(_T("%c%d|%.5f|%d|%d,%d,%d,%d"), bThumbnail ? 'T' : 'P', nPage, scale, nRotation, clip.left, clip.top, clip.right, clip.bottom);
		return s;
	}

	bool IsWordChar(wchar_t c) { return ::IsCharAlphaNumericW(c) || c == L'_'; }

	// characters whose compatibility form (NFKC) is what people type: CJK radicals that fonts map instead of
	// the ideograph (U+2F47 for U+65E5), compatibility ideographs, presentation forms (ligatures), full-width forms
	bool IsCompatibilityChar(wchar_t c, bool bRadicalsOnly)
	{
		if (c >= 0x2E80 && c <= 0x2FDF) return true;   // CJK radicals supplement, Kangxi radicals
		if (bRadicalsOnly) return false;
		return (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFB00 && c <= 0xFB4F) || (c >= 0xFF00 && c <= 0xFFEF);
	}

	// appends the NFKC form of c (one or more characters)
	void AppendNormalized(std::wstring& out, wchar_t c, bool bRadicalsOnly)
	{
		if (!IsCompatibilityChar(c, bRadicalsOnly)) { out += c; return; }
		wchar_t buffer[8];
		const int n = ::NormalizeString(NormalizationKC, &c, 1, buffer, _countof(buffer));
		if (n > 0) out.append(buffer, n);
		else out += c;
	}

	std::wstring NormalizeForCopy(const std::wstring& s)
	{
		std::wstring out;
		out.reserve(s.size());
		for (wchar_t c : s) AppendNormalized(out, c, true);
		return out;
	}
}

// ===================================================================================================== sink

void PdfViewSink::Notify()
{
	if (bClosed) return;
	bool bPost = false;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (!bNotifyPosted) { bNotifyPosted = true; bPost = true; }
	}
	if (bPost && hWnd) ::PostMessage(hWnd, WM_PDF_ENGINE_RESULTS, 0, 0);
}

PdfViewSink::~PdfViewSink()
{
	for (auto& r : rendered) if (r.hBitmap) ::DeleteObject(r.hBitmap);
}

// ================================================================================================== toolbar

BEGIN_MESSAGE_MAP(CPdfToolbar, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSELEAVE()
	ON_WM_LBUTTONUP()
	ON_WM_SIZE()
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CPdfToolbar::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT CPdfToolbar::OnLanguageChanged(WPARAM, LPARAM)
{
	LanguageUI::RetextItems(m_items);
	Relayout();
	return 0;
}

void CPdfToolbar::Build()
{
	m_items =
	{
		{ ID_PDF_OPEN, "file.open", nullptr, Loc::T("pdf.open_file_ctrl_o", L"Open File (Ctrl+O)"), 0 },
		{ ID_PDF_TOGGLE_SIDEBAR, "view.bookmarks", nullptr, Loc::T("pdf.thumbnails_and_bookmarks", L"Thumbnails and Bookmarks"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_PDF_FIND_TEXT, "search.find", nullptr, Loc::T("pdf.find_text_ctrl_f", L"Find Text (Ctrl+F)"), 0 },
		{ ID_PDF_TOOL_SELECT, nullptr, Loc::T("pdf.select", L"Select"), Loc::T("pdf.select_text", L"Select Text"), 0 },
		{ ID_PDF_TOOL_HAND, nullptr, Loc::T("pdf.hand", L"Hand"), Loc::T("pdf.hand_tool_drag_to_pan", L"Hand Tool (drag to pan)"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_PDF_MINIMUM_DOCUMENT, "nav.first", nullptr, Loc::T("pdf.first_page_ctrl_home", L"First Page (Ctrl+Home)"), 0 },
		{ ID_PDF_PAGING_DECREMENT, "media.previous", nullptr, Loc::T("pdf.previous_page", L"Previous Page"), 0 },
		{ ID_PDF_PAGE_BOX, nullptr, nullptr, Loc::T("pdf.page_number_ctrl_g", L"Page Number (Ctrl+G)"), 2 },
		{ ID_PDF_PAGE_COUNT, nullptr, nullptr, nullptr, 4 },
		{ ID_PDF_PAGING_INCREMENT, "media.next", nullptr, Loc::T("pdf.next_page", L"Next Page"), 0 },
		{ ID_PDF_MAXIMUM_DOCUMENT, "nav.last", nullptr, Loc::T("pdf.last_page_ctrl_end", L"Last Page (Ctrl+End)"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_PDF_ZOOM_DECREMENT, "view.zoomOut", nullptr, Loc::T("pdf.zoom_out_ctrl_minus", L"Zoom Out (Ctrl+Minus)"), 0 },
		{ ID_PDF_ZOOM_MENU, nullptr, nullptr, Loc::T("pdf.zoom", L"Zoom"), 3 },
		{ ID_PDF_ZOOM_INCREMENT, "view.zoomIn", nullptr, Loc::T("pdf.zoom_in_ctrl_plus", L"Zoom In (Ctrl+Plus)"), 0 },
		{ ID_PDF_ZOOM_FIT_PAGE, "view.zoomFit", nullptr, Loc::T("pdf.fit_page", L"Fit Page"), 0 },
		{ ID_PDF_ZOOM_FIT_WIDTH, nullptr, Loc::T("pdf.width", L"Width"), Loc::T("pdf.fit_width", L"Fit Width"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_PDF_ROTATE_LEFT, "image.rotateLeft", nullptr, Loc::T("pdf.rotate_left", L"Rotate Left"), 0 },
		{ ID_PDF_ROTATE_RIGHT, "image.rotateRight", nullptr, Loc::T("pdf.rotate_right", L"Rotate Right"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_PDF_FULLSCREEN, "view.fullScreen", nullptr, Loc::T("pdf.full_screen_f11", L"Full Screen (F11)"), 0 },
	};
	m_font.CreatePointFont(90, _T("Segoe UI"));
	m_editPage.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_CENTER | ES_NUMBER | ES_AUTOHSCROLL, CRect(0, 0, 10, 10), this, IDC_PAGE_EDIT);
	m_editPage.SetFont(&m_font);
	m_tips.Create(this, TTS_ALWAYSTIP);
	Relayout();
}

void CPdfToolbar::Relayout()
{
	CClientDC dc(this);
	CFont* pOld = dc.SelectObject(&m_font);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	m_nHeight = static_cast<int>(34 * k);
	const int button = static_cast<int>(28 * k);
	const int top = (m_nHeight - button) / 2;
	int x = static_cast<int>(6 * k);
	for (int i = 0; i < m_tips.GetToolCount(); ) m_tips.DelTool(this, static_cast<UINT_PTR>(i + 1)), ++i;
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		Item& item = m_items[i];
		int w = button;
		if (item.nKind == 1) w = static_cast<int>(9 * k);
		else if (item.nKind == 2) w = static_cast<int>(48 * k);
		else if (item.nKind == 3) w = static_cast<int>(64 * k);
		else if (item.nKind == 4) w = dc.GetTextExtent(_T("/ 99999")).cx + static_cast<int>(6 * k);
		else if (item.szText) w = dc.GetTextExtent(item.szText).cx + static_cast<int>(16 * k);
		item.rect = CRect(x, top, x + w, top + button);
		if (item.nKind == 2) m_editPage.MoveWindow(item.rect.left, item.rect.top + static_cast<int>(3 * k), item.rect.Width(), item.rect.Height() - static_cast<int>(6 * k));
		if (item.szTip) m_tips.AddTool(this, item.szTip, item.rect, static_cast<UINT_PTR>(i + 1));
		x += w + static_cast<int>(2 * k);
	}
	dc.SelectObject(pOld);
	Invalidate();
}

void CPdfToolbar::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
}

void CPdfToolbar::OnPaint()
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
	dc.FillSolidRect(rc.left, rc.bottom - 1, rc.Width(), 1, BarLine());
	CFont* pOldFont = dc.SelectObject(&m_font);
	dc.SetBkMode(TRANSPARENT);
	dc.SetTextColor(BarText());
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int iconPx = static_cast<int>(TOOLBAR_ICON * k);
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		const Item& item = m_items[i];
		if (item.nKind == 1)
		{
			dc.FillSolidRect(item.rect.CenterPoint().x, item.rect.top + 4, 1, item.rect.Height() - 8, BarLine());
			continue;
		}
		if (item.nKind == 2) continue;
		if (item.nKind == 4)
		{
			CString s;
			s.Format(_T("/ %d"), m_pView && m_pView->m_pdf ? m_pView->m_pdf->PageCount() : 0);
			dc.DrawText(s, CRect(item.rect), DT_SINGLELINE | DT_VCENTER | DT_LEFT);
			continue;
		}
		const bool bChecked = m_pView && m_pView->IsCommandChecked(item.nID);
		const bool bHot = static_cast<int>(i) == m_nHot;
		if (bChecked || bHot)
		{
			CBrush brush(bChecked ? BarChecked() : BarHot());
			CBrush* pOldBrush = dc.SelectObject(&brush);
			CPen pen(PS_SOLID, 1, bChecked ? BarChecked() : BarHot());
			CPen* pOldPen = dc.SelectObject(&pen);
			dc.RoundRect(item.rect, CPoint(static_cast<int>(6 * k), static_cast<int>(6 * k)));
			dc.SelectObject(pOldPen);
			dc.SelectObject(pOldBrush);
		}
		if (item.nKind == 3)
		{
			CString s;
			s.Format(_T("%d%% ▾"), m_pView ? static_cast<int>(m_pView->m_zoom * 100 + 0.5f) : 100);
			CRect box = item.rect;
			dc.Draw3dRect(box, BarLine(), BarLine());
			dc.DrawText(s, box, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
			continue;
		}
		if (item.szIcon)
		{
			HICON hIcon = IconMgr.GetIcon(item.szIcon, iconPx, bChecked ? BarChecked() : (bHot ? BarHot() : BarBackground()));
			if (hIcon) ::DrawIconEx(dc.GetSafeHdc(), item.rect.CenterPoint().x - iconPx / 2, item.rect.CenterPoint().y - iconPx / 2, hIcon, iconPx, iconPx, 0, nullptr, DI_NORMAL);
		}
		else if (item.szText)
		{
			dc.DrawText(item.szText, CRect(item.rect), DT_SINGLELINE | DT_VCENTER | DT_CENTER);
		}
	}
	dc.SelectObject(pOldFont);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOldBmp);
}

void CPdfToolbar::OnMouseMove(UINT nFlags, CPoint pt)
{
	int nHot = -1;
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		if (m_items[i].nKind != 1 && m_items[i].nKind != 2 && m_items[i].nKind != 4 && m_items[i].rect.PtInRect(pt)) nHot = static_cast<int>(i);
	}
	if (nHot != m_nHot)
	{
		m_nHot = nHot;
		Invalidate(FALSE);
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
		::TrackMouseEvent(&tme);
	}
	CWnd::OnMouseMove(nFlags, pt);
}

void CPdfToolbar::OnMouseLeave()
{
	m_nHot = -1;
	Invalidate(FALSE);
}

void CPdfToolbar::OnLButtonUp(UINT nFlags, CPoint pt)
{
	for (const Item& item : m_items)
	{
		if (item.nKind == 1 || item.nKind == 2 || item.nKind == 4 || !item.rect.PtInRect(pt)) continue;
		if (item.nKind == 3)
		{
			CPoint ptMenu(item.rect.left, item.rect.bottom);
			ClientToScreen(&ptMenu);
			m_pView->ShowZoomMenu(ptMenu);
		}
		else m_pView->Execute(item.nID);
		break;
	}
	CWnd::OnLButtonUp(nFlags, pt);
}

BOOL CPdfToolbar::PreTranslateMessage(MSG* pMsg)
{
	if (m_tips.GetSafeHwnd()) m_tips.RelayEvent(pMsg);
	return CWnd::PreTranslateMessage(pMsg);
}

// =================================================================================================== canvas

BEGIN_MESSAGE_MAP(CPdfCanvas, CWnd)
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
	ON_WM_SETCURSOR()
	ON_WM_CONTEXTMENU()
	ON_WM_TIMER()
END_MESSAGE_MAP()

void CPdfCanvas::OnPaint()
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
	m_pView->PaintCanvas(dc, rc);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOld);
}

void CPdfCanvas::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (m_pView && m_pView->m_pdf) m_pView->LayoutPages(true);
}

void CPdfCanvas::OnVScroll(UINT nSBCode, UINT nPos, CScrollBar*)
{
	CRect rc = m_pView->ViewportRect();
	int y = m_pView->m_nScrollY;
	SCROLLINFO si = { sizeof(si), SIF_TRACKPOS };
	GetScrollInfo(SB_VERT, &si);
	switch (nSBCode)
	{
	case SB_LINEUP: y -= 48; break;
	case SB_LINEDOWN: y += 48; break;
	case SB_PAGEUP: y -= rc.Height() - 48; break;
	case SB_PAGEDOWN: y += rc.Height() - 48; break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: y = si.nTrackPos; break;
	case SB_TOP: y = 0; break;
	case SB_BOTTOM: y = m_pView->m_nContentHeight; break;
	}
	m_pView->SetScroll(m_pView->m_nScrollX, y);
}

void CPdfCanvas::OnHScroll(UINT nSBCode, UINT nPos, CScrollBar*)
{
	CRect rc = m_pView->ViewportRect();
	int x = m_pView->m_nScrollX;
	SCROLLINFO si = { sizeof(si), SIF_TRACKPOS };
	GetScrollInfo(SB_HORZ, &si);
	switch (nSBCode)
	{
	case SB_LINELEFT: x -= 48; break;
	case SB_LINERIGHT: x += 48; break;
	case SB_PAGELEFT: x -= rc.Width() - 48; break;
	case SB_PAGERIGHT: x += rc.Width() - 48; break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: x = si.nTrackPos; break;
	}
	m_pView->SetScroll(x, m_pView->m_nScrollY);
}

BOOL CPdfCanvas::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	if (nFlags & MK_CONTROL)
	{
		ScreenToClient(&pt);
		const float factor = zDelta > 0 ? 1.1f : 1.0f / 1.1f;
		m_pView->SetZoom(m_pView->m_zoom * factor, CPdfView::ZOOM_CUSTOM, &pt);
		return TRUE;
	}
	// existing setting: wheel speed (fraction of the view height)
	const double factor = AppSettingMgr.m_dPdfViewerWheelScrollFactor > 0 ? AppSettingMgr.m_dPdfViewerWheelScrollFactor : 0.08;
	const int step = (std::max)(24, static_cast<int>(m_pView->ViewportRect().Height() * factor * 1.5));
	if (nFlags & MK_SHIFT) m_pView->SetScroll(m_pView->m_nScrollX - zDelta * step / WHEEL_DELTA, m_pView->m_nScrollY);
	else m_pView->SetScroll(m_pView->m_nScrollX, m_pView->m_nScrollY - zDelta * step / WHEEL_DELTA);
	return TRUE;
}

void CPdfCanvas::OnMouseHWheel(UINT, short zDelta, CPoint)
{
	m_pView->SetScroll(m_pView->m_nScrollX + zDelta * 48 / WHEEL_DELTA, m_pView->m_nScrollY);
}

void CPdfCanvas::OnLButtonDown(UINT nFlags, CPoint pt)
{
	SetFocus();
	SetCapture();
	CPdfView* v = m_pView;
	if (v->m_bHandTool)
	{
		v->m_bPanning = true;
		v->m_ptPanStart = pt;
		v->m_nPanScrollX = v->m_nScrollX;
		v->m_nPanScrollY = v->m_nScrollY;
		::SetCursor(::LoadCursor(nullptr, IDC_SIZEALL));
		return;
	}
	v->m_ptPanStart = pt;
	CPdfView::TextPos pos;
	if (v->HitTestText(v->ClientToDoc(pt), pos, true))
	{
		if (nFlags & MK_SHIFT && v->m_selAnchor.nPage >= 0) v->m_selFocus = pos;
		else v->m_selAnchor = v->m_selFocus = pos;
		v->m_bSelecting = true;
	}
	else
	{
		v->m_selAnchor = v->m_selFocus = CPdfView::TextPos();
	}
	Invalidate(FALSE);
}

void CPdfCanvas::OnLButtonUp(UINT nFlags, CPoint pt)
{
	CPdfView* v = m_pView;
	const bool bWasSelecting = v->m_bSelecting;
	v->m_bSelecting = false;
	v->m_bPanning = false;
	KillTimer(TIMER_AUTOSCROLL);
	if (GetCapture() == this) ReleaseCapture();
	// a click (no drag) on a link follows it
	if (!v->m_bHandTool && abs(pt.x - v->m_ptPanStart.x) < 4 && abs(pt.y - v->m_ptPanStart.y) < 4)
	{
		int nPage = -1;
		if (const Pdf::Link* pLink = v->LinkAt(v->ClientToDoc(pt), nPage))
		{
			v->m_selAnchor = v->m_selFocus = CPdfView::TextPos();
			const Pdf::Link link = *pLink;
			v->FollowLink(link);
		}
		else if (bWasSelecting && v->m_selAnchor.nPage == v->m_selFocus.nPage && v->m_selAnchor.nIndex == v->m_selFocus.nIndex)
		{
			v->m_selAnchor = v->m_selFocus = CPdfView::TextPos();
		}
	}
	Invalidate(FALSE);
	CWnd::OnLButtonUp(nFlags, pt);
}

void CPdfCanvas::OnLButtonDblClk(UINT, CPoint pt)
{
	CPdfView* v = m_pView;
	if (v->m_bHandTool) return;
	CPdfView::TextPos pos;
	if (!v->HitTestText(v->ClientToDoc(pt), pos, false)) return;
	auto it = v->m_texts.find(pos.nPage);
	if (it == v->m_texts.end()) return;
	const std::wstring& text = it->second->text;
	int i = (std::min)(pos.nIndex, static_cast<int>(text.size()) - 1);
	if (i < 0) return;
	if (!IsWordChar(text[i]) && i > 0 && IsWordChar(text[i - 1])) --i;
	int s = i, e = i + 1;
	if (IsWordChar(text[i]))
	{
		while (s > 0 && IsWordChar(text[s - 1])) --s;
		while (e < static_cast<int>(text.size()) && IsWordChar(text[e])) ++e;
	}
	v->m_selAnchor = { pos.nPage, s };
	v->m_selFocus = { pos.nPage, e };
	Invalidate(FALSE);
}

void CPdfCanvas::OnMouseMove(UINT nFlags, CPoint pt)
{
	CPdfView* v = m_pView;
	if (v->m_bPanning)
	{
		v->SetScroll(v->m_nPanScrollX - (pt.x - v->m_ptPanStart.x), v->m_nPanScrollY - (pt.y - v->m_ptPanStart.y));
		return;
	}
	if (v->m_bSelecting)
	{
		CRect rc;
		GetClientRect(&rc);
		if (!rc.PtInRect(pt)) SetTimer(TIMER_AUTOSCROLL, 50, nullptr);
		else KillTimer(TIMER_AUTOSCROLL);
		CPdfView::TextPos pos;
		if (v->HitTestText(v->ClientToDoc(pt), pos, true))
		{
			v->m_selFocus = pos;
			Invalidate(FALSE);
		}
	}
	CWnd::OnMouseMove(nFlags, pt);
}

void CPdfCanvas::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == TIMER_AUTOSCROLL && m_pView->m_bSelecting)
	{
		CPoint pt;
		::GetCursorPos(&pt);
		ScreenToClient(&pt);
		CRect rc;
		GetClientRect(&rc);
		int dy = 0, dx = 0;
		if (pt.y < rc.top) dy = pt.y - rc.top;
		else if (pt.y > rc.bottom) dy = pt.y - rc.bottom;
		if (pt.x < rc.left) dx = pt.x - rc.left;
		else if (pt.x > rc.right) dx = pt.x - rc.right;
		m_pView->SetScroll(m_pView->m_nScrollX + dx, m_pView->m_nScrollY + dy);
		CPdfView::TextPos pos;
		if (m_pView->HitTestText(m_pView->ClientToDoc(pt), pos, true)) m_pView->m_selFocus = pos;
		Invalidate(FALSE);
		return;
	}
	CWnd::OnTimer(nIDEvent);
}

BOOL CPdfCanvas::OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message)
{
	if (nHitTest != HTCLIENT) return CWnd::OnSetCursor(pWnd, nHitTest, message);
	CPdfView* v = m_pView;
	CPoint pt;
	::GetCursorPos(&pt);
	ScreenToClient(&pt);
	LPCTSTR cursor = IDC_ARROW;
	if (v->m_bHandTool) cursor = v->m_bPanning ? IDC_SIZEALL : IDC_HAND;
	else
	{
		int nPage = -1;
		CPdfView::TextPos pos;
		if (v->LinkAt(v->ClientToDoc(pt), nPage)) cursor = IDC_HAND;
		else if (v->HitTestText(v->ClientToDoc(pt), pos, false)) cursor = IDC_IBEAM;
	}
	::SetCursor(::LoadCursor(nullptr, cursor));
	return TRUE;
}

void CPdfCanvas::OnContextMenu(CWnd*, CPoint pt)
{
	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING | (m_pView->HasSelection() ? 0 : MF_GRAYED), ID_EDIT_COPY, Loc::T("pdf.copy", L"Copy\tCtrl+C"));
	menu.AppendMenu(MF_STRING, ID_EDIT_SELECT_ALL, Loc::T("pdf.select_all", L"Select All\tCtrl+A"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ID_PDF_FIND_TEXT, Loc::T("pdf.find", L"Find...\tCtrl+F"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ID_PDF_PAGING_DECREMENT, Loc::T("pdf.previous_page", L"Previous Page"));
	menu.AppendMenu(MF_STRING, ID_PDF_PAGING_INCREMENT, Loc::T("pdf.next_page", L"Next Page"));
	menu.AppendMenu(MF_STRING, ID_PDF_GOTO_PAGE, Loc::T("pdf.go_to_page", L"Go to Page...\tCtrl+G"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ID_PDF_ZOOM_INCREMENT, Loc::T("pdf.zoom_in", L"Zoom In\tCtrl+Plus"));
	menu.AppendMenu(MF_STRING, ID_PDF_ZOOM_DECREMENT, Loc::T("pdf.zoom_out", L"Zoom Out\tCtrl+Minus"));
	menu.AppendMenu(MF_STRING | (m_pView->m_zoomMode == CPdfView::ZOOM_FIT_PAGE ? MF_CHECKED : 0), ID_PDF_ZOOM_FIT_PAGE, Loc::T("pdf.fit_page", L"Fit Page"));
	menu.AppendMenu(MF_STRING | (m_pView->m_zoomMode == CPdfView::ZOOM_FIT_WIDTH ? MF_CHECKED : 0), ID_PDF_ZOOM_FIT_WIDTH, Loc::T("pdf.fit_width", L"Fit Width"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ID_PDF_ROTATE_LEFT, Loc::T("pdf.rotate_left", L"Rotate Left"));
	menu.AppendMenu(MF_STRING, ID_PDF_ROTATE_RIGHT, Loc::T("pdf.rotate_right", L"Rotate Right"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (m_pView->m_bHandTool ? 0 : MF_CHECKED), ID_PDF_TOOL_SELECT, Loc::T("pdf.select_text", L"Select Text"));
	menu.AppendMenu(MF_STRING | (m_pView->m_bHandTool ? MF_CHECKED : 0), ID_PDF_TOOL_HAND, Loc::T("pdf.hand_tool", L"Hand Tool"));
	IconMgr.ApplyToMenu(menu.GetSafeHmenu());
	if (pt.x == -1 && pt.y == -1) { CRect rc; GetWindowRect(&rc); pt = rc.CenterPoint(); }
	const UINT nCmd = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, this);
	if (nCmd == ID_EDIT_COPY) m_pView->CopySelection();
	else if (nCmd == ID_EDIT_SELECT_ALL) m_pView->SelectAll();
	else if (nCmd) m_pView->Execute(nCmd);
}

// ================================================================================================== sidebar

BEGIN_MESSAGE_MAP(CPdfSidebar, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_VSCROLL()
	ON_WM_MOUSEWHEEL()
	ON_WM_LBUTTONUP()
	ON_NOTIFY(TVN_SELCHANGED, IDC_OUTLINE_TREE, &CPdfSidebar::OnTreeSelChanged)
END_MESSAGE_MAP()

void CPdfSidebar::SetTab(int nTab)
{
	m_nTab = nTab;
	CRect rc;
	GetClientRect(&rc);
	m_tree.MoveWindow(0, m_nHeaderHeight, rc.Width(), (std::max)(0, rc.Height() - m_nHeaderHeight));
	m_tree.ShowWindow(m_nTab == 1 && m_tree.GetCount() > 0 ? SW_SHOW : SW_HIDE);
	ShowScrollBar(SB_VERT, m_nTab == 0);
	UpdateScrollBar();
	Invalidate();
}

void CPdfSidebar::LayoutThumbnails()
{
	m_thumbRects.clear();
	CRect rc;
	GetClientRect(&rc);
	if (!m_pView || !m_pView->m_pdf) return;
	const int width = (std::max)(40, rc.Width() - 48);
	int y = 10;
	for (int i = 0; i < m_pView->m_pdf->PageCount(); ++i)
	{
		const Pdf::PageSize size = Pdf::RotatedSize(m_pView->m_pdf->Page(i), m_pView->m_nRotation);
		const int h = (std::max)(20, static_cast<int>(width * size.height / size.width));
		const int x = (rc.Width() - width) / 2;
		m_thumbRects.push_back(CRect(x, y, x + width, y + h));
		y += h + 30;
	}
	UpdateScrollBar();
}

void CPdfSidebar::UpdateScrollBar()
{
	CRect rc;
	GetClientRect(&rc);
	const int view = (std::max)(1, rc.Height() - m_nHeaderHeight);
	m_nScroll = (std::max)(0, (std::min)(m_nScroll, ListHeight() - view));
	SCROLLINFO si = { sizeof(si), SIF_ALL | SIF_DISABLENOSCROLL, 0, (std::max)(0, ListHeight() - 1), static_cast<UINT>(view), m_nScroll };
	SetScrollInfo(SB_VERT, &si, TRUE);
}

void CPdfSidebar::EnsureVisible(int nPage)
{
	if (nPage < 0 || nPage >= static_cast<int>(m_thumbRects.size())) return;
	CRect rc;
	GetClientRect(&rc);
	const int view = rc.Height() - m_nHeaderHeight;
	const CRect& item = m_thumbRects[nPage];
	if (item.top - 10 < m_nScroll) m_nScroll = item.top - 10;
	else if (item.bottom + 24 > m_nScroll + view) m_nScroll = item.bottom + 24 - view;
	UpdateScrollBar();
	Invalidate(FALSE);
}

void CPdfSidebar::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (m_tree.GetSafeHwnd()) m_tree.MoveWindow(0, m_nHeaderHeight, cx, (std::max)(0, cy - m_nHeaderHeight));
	LayoutThumbnails();
	Invalidate(FALSE);
}

void CPdfSidebar::OnPaint()
{
	CPaintDC paint(this);
	CRect rc;
	GetClientRect(&rc);
	CDC dc;
	dc.CreateCompatibleDC(&paint);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&paint, rc.Width(), rc.Height());
	CBitmap* pOld = dc.SelectObject(&bmp);
	dc.FillSolidRect(&rc, BarBackground());
	CFont* pOldFont = dc.SelectObject(&m_pView->m_toolbar.m_font);
	dc.SetBkMode(TRANSPARENT);
	// header: two tabs
	const CRect tab1(0, 0, rc.Width() / 2, m_nHeaderHeight), tab2(rc.Width() / 2, 0, rc.Width(), m_nHeaderHeight);
	for (int t = 0; t < 2; ++t)
	{
		const CRect& r = t == 0 ? tab1 : tab2;
		dc.SetTextColor(BarText());
		dc.DrawText(t == 0 ? Loc::T("pdf.pages", L"Pages") : Loc::T("pdf.bookmarks", L"Bookmarks"), CRect(r), DT_SINGLELINE | DT_VCENTER | DT_CENTER);
		if (m_nTab == t) dc.FillSolidRect(r.left + 8, r.bottom - 3, r.Width() - 16, 3, Accent());
	}
	dc.FillSolidRect(0, m_nHeaderHeight - 1, rc.Width(), 1, BarLine());
	if (m_nTab == 0 && m_pView->m_pdf)
	{
		CRgn clip;
		clip.CreateRectRgn(0, m_nHeaderHeight, rc.Width(), rc.Height());
		dc.SelectClipRgn(&clip);
		const int top = m_nScroll, bottom = m_nScroll + rc.Height();
		for (int i = 0; i < static_cast<int>(m_thumbRects.size()); ++i)
		{
			CRect r = m_thumbRects[i];
			if (r.bottom + 24 < top || r.top > bottom) continue;
			r.OffsetRect(0, m_nHeaderHeight - m_nScroll);
			if (i == m_pView->m_nCurrentPage)
			{
				CRect frame = r;
				frame.InflateRect(4, 4);
				dc.FillSolidRect(&frame, Accent());
			}
			dc.FillSolidRect(&r, RGB(255, 255, 255));
			bool bDrawn = false;
			for (auto& entry : m_pView->m_thumbs)
			{
				if (entry.nPage == i && entry.nRotation == m_pView->m_nRotation && entry.nWidth == r.Width())
				{
					CDC mem;
					mem.CreateCompatibleDC(&dc);
					HGDIOBJ old = mem.SelectObject(entry.hBitmap);
					dc.BitBlt(r.left, r.top, (std::min)(r.Width(), entry.nWidth), (std::min)(r.Height(), entry.nHeight), &mem, 0, 0, SRCCOPY);
					mem.SelectObject(old);
					entry.nLastUse = ++m_pView->m_nUseCounter;
					bDrawn = true;
					break;
				}
			}
			if (!bDrawn) m_pView->RequestThumbnail(i, r.Width());
			CString label;
			label.Format(_T("%d"), i + 1);
			dc.SetTextColor(BarText());
			dc.DrawText(label, CRect(r.left, r.bottom + 4, r.right, r.bottom + 24), DT_SINGLELINE | DT_CENTER | DT_TOP);
		}
		dc.SelectClipRgn(nullptr);
	}
	else if (m_nTab == 1 && m_tree.GetCount() == 0)
	{
		dc.SetTextColor(BarText());
		dc.DrawText(Loc::T("pdf.this_document_has_no_bookmarks", L"This document has no bookmarks."), CRect(8, m_nHeaderHeight + 12, rc.Width() - 8, m_nHeaderHeight + 60), DT_WORDBREAK | ResourceText::WrapFlag(Loc::T("pdf.this_document_has_no_bookmarks", L"This document has no bookmarks.")) | DT_CENTER);
	}
	dc.SelectObject(pOldFont);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOld);
}

void CPdfSidebar::OnVScroll(UINT nSBCode, UINT, CScrollBar*)
{
	CRect rc;
	GetClientRect(&rc);
	SCROLLINFO si = { sizeof(si), SIF_TRACKPOS };
	GetScrollInfo(SB_VERT, &si);
	switch (nSBCode)
	{
	case SB_LINEUP: m_nScroll -= 40; break;
	case SB_LINEDOWN: m_nScroll += 40; break;
	case SB_PAGEUP: m_nScroll -= rc.Height(); break;
	case SB_PAGEDOWN: m_nScroll += rc.Height(); break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: m_nScroll = si.nTrackPos; break;
	}
	UpdateScrollBar();
	Invalidate(FALSE);
}

BOOL CPdfSidebar::OnMouseWheel(UINT, short zDelta, CPoint)
{
	if (m_nTab != 0) return FALSE;
	m_nScroll -= zDelta * 120 / WHEEL_DELTA;
	UpdateScrollBar();
	Invalidate(FALSE);
	return TRUE;
}

void CPdfSidebar::OnLButtonUp(UINT nFlags, CPoint pt)
{
	if (pt.y < m_nHeaderHeight)
	{
		CRect rc;
		GetClientRect(&rc);
		SetTab(pt.x < rc.Width() / 2 ? 0 : 1);
		return;
	}
	if (m_nTab == 0)
	{
		const CPoint ptList(pt.x, pt.y - m_nHeaderHeight + m_nScroll);
		for (int i = 0; i < static_cast<int>(m_thumbRects.size()); ++i)
		{
			CRect r = m_thumbRects[i];
			r.bottom += 24;
			if (r.PtInRect(ptList)) { m_pView->ScrollToPage(i); break; }
		}
	}
	CWnd::OnLButtonUp(nFlags, pt);
}

void CPdfSidebar::OnTreeSelChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	NMTREEVIEW* pTree = reinterpret_cast<NMTREEVIEW*>(pNMHDR);
	const int nPage = static_cast<int>(pTree->itemNew.lParam);
	if (nPage >= 0 && (pTree->action == TVC_BYMOUSE || pTree->action == TVC_BYKEYBOARD)) m_pView->ScrollToPage(nPage);
	*pResult = 0;
}

// =============================================================================================== search bar

BEGIN_MESSAGE_MAP(CPdfSearchBar, CWnd)
	ON_WM_PAINT()
	ON_WM_SIZE()
	ON_WM_CTLCOLOR()
END_MESSAGE_MAP()

void CPdfSearchBar::Relayout()
{
	CRect rc;
	GetClientRect(&rc);
	CClientDC dc(this);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int h = static_cast<int>(24 * k), top = (rc.Height() - h) / 2, b = static_cast<int>(28 * k);
	int x = static_cast<int>(8 * k);
	const int statusW = static_cast<int>(110 * k);
	const int editW = (std::max)(static_cast<int>(80 * k), rc.Width() - x - statusW - 5 * b - static_cast<int>(24 * k));
	m_edit.MoveWindow(x, top, editW, h); x += editW + 4;
	m_status.MoveWindow(x, top + static_cast<int>(4 * k), statusW, h - static_cast<int>(4 * k)); x += statusW;
	m_prev.MoveWindow(x, top, b, h); x += b + 2;
	m_next.MoveWindow(x, top, b, h); x += b + 6;
	m_case.MoveWindow(x, top, b, h); x += b + 2;
	m_word.MoveWindow(x, top, b, h); x += b + 6;
	m_close.MoveWindow(x, top, b, h);
}

void CPdfSearchBar::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (m_edit.GetSafeHwnd()) Relayout();
}

void CPdfSearchBar::OnPaint()
{
	CPaintDC dc(this);
	CRect rc;
	GetClientRect(&rc);
	dc.FillSolidRect(&rc, BarBackground());
	dc.Draw3dRect(&rc, BarLine(), BarLine());
}

HBRUSH CPdfSearchBar::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	if (nCtlColor == CTLCOLOR_STATIC)
	{
		static CBrush brush;
		static COLORREF last = CLR_INVALID;
		if (last != BarBackground()) { brush.DeleteObject(); brush.CreateSolidBrush(BarBackground()); last = BarBackground(); }
		pDC->SetBkColor(BarBackground());
		pDC->SetTextColor(BarText());
		return brush;
	}
	return CWnd::OnCtlColor(pDC, pWnd, nCtlColor);
}

BOOL CPdfSearchBar::OnCommand(WPARAM wParam, LPARAM lParam)
{
	switch (LOWORD(wParam))
	{
	case IDC_SEARCH_EDIT:
		if (HIWORD(wParam) == EN_CHANGE) m_pView->SetTimer(TIMER_SEARCH_DEBOUNCE, 250, nullptr);
		return TRUE;
	case IDC_SEARCH_PREV: m_pView->FindNext(false); return TRUE;
	case IDC_SEARCH_NEXT: m_pView->FindNext(true); return TRUE;
	case IDC_SEARCH_CASE:
	case IDC_SEARCH_WORD:
		m_pView->m_bMatchCase = m_case.GetCheck() == BST_CHECKED;
		m_pView->m_bWholeWord = m_word.GetCheck() == BST_CHECKED;
		m_pView->StartSearch();
		m_edit.SetFocus();
		return TRUE;
	case IDC_SEARCH_CLOSE: m_pView->ShowSearchBar(false); return TRUE;
	}
	return CWnd::OnCommand(wParam, lParam);
}

// ===================================================================================================== view

IMPLEMENT_DYNCREATE(CPdfView, CViewBase)

BEGIN_MESSAGE_MAP(CPdfView, CViewBase)
	ON_WM_CREATE()
	ON_WM_DESTROY()
	ON_WM_SIZE()
	ON_WM_SETFOCUS()
	ON_WM_ERASEBKGND()
	ON_WM_PAINT()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_MOUSEMOVE()
	ON_WM_SETCURSOR()
	ON_WM_TIMER()
	ON_MESSAGE(WM_PDF_ENGINE_RESULTS, &CPdfView::OnEngineResults)
	// read-only: nothing can be saved, edited or printed through the editor commands
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE, OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_AS, OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_A_COPY_AS, OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT_PREVIEW, OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT, OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CUT, OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PASTE, OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_UNDO, OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REDO, OnDisableUpdate)
	ON_COMMAND(ID_EDIT_COPY, &CPdfView::OnEditCopy)
	ON_COMMAND_EX(ID_VIEW_ZOOM_IN, &CPdfView::OnViewZoom)
	ON_COMMAND_EX(ID_VIEW_ZOOM_OUT, &CPdfView::OnViewZoom)
	ON_COMMAND_EX(ID_VIEW_ZOOM_RESET, &CPdfView::OnViewZoom)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_IN, &CPdfView::OnUpdateViewZoom)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_OUT, &CPdfView::OnUpdateViewZoom)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_RESET, &CPdfView::OnUpdateViewZoom)
	ON_COMMAND(ID_QUICK_SEARCH, &CPdfView::OnQuickSearch)
	ON_UPDATE_COMMAND_UI(ID_QUICK_SEARCH, &CPdfView::OnUpdateQuickSearch)
	ON_UPDATE_COMMAND_UI(ID_EDIT_COPY, &CPdfView::OnUpdateEditCopy)
	ON_COMMAND(ID_EDIT_SELECT_ALL, &CPdfView::OnEditSelectAll)
	ON_COMMAND_RANGE(ID_PDF_FIND_TEXT, ID_PDF_ZOOM_ONE_TO_ONE, &CPdfView::OnCommandRange)
	ON_UPDATE_COMMAND_UI_RANGE(ID_PDF_FIND_TEXT, ID_PDF_ZOOM_ONE_TO_ONE, &CPdfView::OnUpdateCommandRange)
	ON_COMMAND_RANGE(ID_PDF_ZOOM_FIT_PAGE, ID_PDF_ZOOM_PRESET_LAST, &CPdfView::OnCommandRange)
	ON_UPDATE_COMMAND_UI_RANGE(ID_PDF_ZOOM_FIT_PAGE, ID_PDF_ZOOM_PRESET_LAST, &CPdfView::OnUpdateCommandRange)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_ENCODING, &CPdfView::OnUpdateIndicatorEncoding)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CURRENT_LANGUAGE, &CPdfView::OnUpdateIndicatorLanguage)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CARET_INFO, &CPdfView::OnUpdateIndicatorCaret)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_MATCHEDS, &CPdfView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_MODE, &CPdfView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_INDENTATION, &CPdfView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_EOL, &CPdfView::OnUpdateIndicatorEmpty)
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CPdfView::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT CPdfView::OnLanguageChanged(WPARAM, LPARAM)
{
	RecalcLayout();
	return 0;
}

#ifdef _DEBUG
void CPdfView::AssertValid() const { CViewBase::AssertValid(); }
void CPdfView::Dump(CDumpContext& dc) const { CViewBase::Dump(dc); }
#endif

CPdfView::~CPdfView()
{
	ClearCaches();
}

int CPdfView::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CViewBase::OnCreate(lpCreateStruct) == -1) return -1;
	ModifyStyle(0, WS_CLIPCHILDREN);
	CClientDC dc(this);
	m_dpiScale = dc.GetDeviceCaps(LOGPIXELSX) / 72.0f;
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	m_nSidebarWidth = static_cast<int>(190 * k);
	m_nSpacing = (std::max)(0, (std::min)(64, AppSettingMgr.m_nPdfPageSpacing));
	m_bSidebar = AppSettingMgr.m_bPdfShowSidebar != FALSE;
	m_zoomMode = AppSettingMgr.m_nPdfDefaultZoom == 1 ? ZOOM_FIT_PAGE : (AppSettingMgr.m_nPdfDefaultZoom == 2 ? ZOOM_CUSTOM : ZOOM_FIT_WIDTH);
	m_sink = std::make_shared<PdfViewSink>();
	m_sink->hWnd = m_hWnd;

	m_toolbar.m_pView = this;
	m_toolbar.Create(AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(nullptr, IDC_ARROW)), _T("PdfToolbar"), WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, CRect(0, 0, 10, 10), this, 1);
	m_toolbar.Build();
	m_canvas.m_pView = this;
	m_canvas.CreateEx(0, AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(nullptr, IDC_ARROW)), _T("PdfPages"), WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP | WS_CLIPSIBLINGS, CRect(0, 0, 10, 10), this, 2);
	m_sidebar.m_pView = this;
	m_sidebar.CreateEx(0, AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), _T("PdfSidebar"), WS_CHILD | WS_VSCROLL | WS_CLIPCHILDREN, CRect(0, 0, 10, 10), this, 3);
	m_sidebar.m_nHeaderHeight = static_cast<int>(28 * k);
	m_sidebar.m_tree.Create(WS_CHILD | TVS_HASBUTTONS | TVS_HASLINES | TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_FULLROWSELECT, CRect(0, 0, 10, 10), &m_sidebar, IDC_OUTLINE_TREE);
	m_sidebar.m_tree.SetFont(&m_toolbar.m_font);

	m_searchBar.m_pView = this;
	m_searchBar.Create(AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), _T("PdfSearch"), WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, CRect(0, 0, 10, 10), this, 4);
	m_searchBar.m_font.CreatePointFont(90, _T("Segoe UI"));
	m_searchBar.m_edit.CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), _T(""), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, CRect(0, 0, 10, 10), &m_searchBar, IDC_SEARCH_EDIT);
	m_searchBar.m_edit.SetCueBanner(Loc::T("pdf.find_in_document", L"Find in document"));
	m_searchBar.m_status.Create(_T(""), WS_CHILD | WS_VISIBLE | SS_CENTER, CRect(0, 0, 10, 10), &m_searchBar, IDC_SEARCH_STATUS);
	m_searchBar.m_prev.Create(_T("↑"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), &m_searchBar, IDC_SEARCH_PREV);
	m_searchBar.m_next.Create(_T("↓"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), &m_searchBar, IDC_SEARCH_NEXT);
	m_searchBar.m_case.Create(_T("Aa"), WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | BS_PUSHLIKE, CRect(0, 0, 10, 10), &m_searchBar, IDC_SEARCH_CASE);
	m_searchBar.m_word.Create(_T("W"), WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | BS_PUSHLIKE, CRect(0, 0, 10, 10), &m_searchBar, IDC_SEARCH_WORD);
	m_searchBar.m_close.Create(_T("✕"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), &m_searchBar, IDC_SEARCH_CLOSE);
	for (CWnd* pWnd : { static_cast<CWnd*>(&m_searchBar.m_edit), static_cast<CWnd*>(&m_searchBar.m_status), static_cast<CWnd*>(&m_searchBar.m_prev), static_cast<CWnd*>(&m_searchBar.m_next),
		static_cast<CWnd*>(&m_searchBar.m_case), static_cast<CWnd*>(&m_searchBar.m_word), static_cast<CWnd*>(&m_searchBar.m_close) }) pWnd->SetFont(&m_searchBar.m_font);
	m_bMatchCase = AppSettingMgr.m_bPdfSearchMatchCase != FALSE;
	m_searchBar.m_case.SetCheck(m_bMatchCase ? BST_CHECKED : BST_UNCHECKED);
	return 0;
}

void CPdfView::OnDestroy()
{
	// outstanding engine work: results are dropped, bitmaps freed by the sink
	if (m_sink)
	{
		m_sink->bClosed = true;
		++m_sink->nRenderGeneration;
		++m_sink->nSearchGeneration;
	}
	ClearCaches();
	m_texts.clear();
	m_pdf.reset();   // the document closes on the engine thread once no task uses it
	CViewBase::OnDestroy();
}

BOOL CPdfView::OnEraseBkgnd(CDC*) { return TRUE; }

void CPdfView::OnPaint()
{
	CPaintDC dc(this);
	CRect rc;
	GetClientRect(&rc);
	dc.FillSolidRect(&rc, BarLine());   // splitter between sidebar and pages
}

void CPdfView::OnSize(UINT nType, int cx, int cy)
{
	CViewBase::OnSize(nType, cx, cy);
	RecalcLayout();
}

void CPdfView::RecalcLayout()
{
	if (!m_toolbar.GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	const int tb = m_toolbar.m_nHeight;
	m_toolbar.MoveWindow(0, 0, rc.Width(), tb);
	int left = 0;
	if (m_bSidebar && m_pdf)
	{
		m_nSidebarWidth = (std::max)(80, (std::min)(m_nSidebarWidth, rc.Width() / 2));
		m_sidebar.MoveWindow(0, tb, m_nSidebarWidth, (std::max)(0, rc.Height() - tb));
		m_sidebar.ShowWindow(SW_SHOW);
		left = m_nSidebarWidth + 4;
	}
	else m_sidebar.ShowWindow(SW_HIDE);
	m_canvas.MoveWindow(left, tb, (std::max)(0, rc.Width() - left), (std::max)(0, rc.Height() - tb));
	if (m_bSearchBar)
	{
		CClientDC dc(this);
		const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
		const int w = (std::min)(static_cast<int>(520 * k), rc.Width() - left - 24), h = static_cast<int>(36 * k);
		m_searchBar.SetWindowPos(&CWnd::wndTop, rc.right - w - 24, tb + 6, w, h, SWP_SHOWWINDOW);
	}
	else m_searchBar.ShowWindow(SW_HIDE);
}

CRect CPdfView::ViewportRect() const
{
	CRect rc;
	if (m_canvas.GetSafeHwnd()) m_canvas.GetClientRect(&rc);
	return rc;
}

// ---------------------------------------------------------------------------------------- document loading

CString CPdfView::GetPdfPath() const
{
	return m_pDocument ? m_pDocument->GetPathName() : CString();
}

void CPdfView::OnInitialUpdate()
{
	if (m_pdf)
	{
		// the frame calls OnInitialUpdate again for "Reload"
		ReloadDocument();
		return;
	}
	CViewBase::OnInitialUpdate();
	OnDocumentLoaded();
	UpdateFileLastWriteTime(GetPdfPath());
}

void CPdfView::UpdatePreviewFileContent()
{
	OnDocumentLoaded();
	UpdateFileLastWriteTime(GetPdfPath());
}

void CPdfView::ReloadDocument()
{
	CPdfDoc* pDoc = dynamic_cast<CPdfDoc*>(GetDocument());
	if (!pDoc) return;
	if (pDoc->Load(GetPdfPath(), TRUE)) OnDocumentLoaded();
	UpdateFileLastWriteTime(GetPdfPath());
}

void CPdfView::OnDocumentLoaded()
{
	CPdfDoc* pDoc = dynamic_cast<CPdfDoc*>(GetDocument());
	std::shared_ptr<Pdf::Document> pdf = pDoc ? pDoc->GetPdf() : nullptr;
	const bool bReload = m_pdf && pdf && m_pdf != pdf && pdf->PageCount() > 0;
	const int nKeepPage = m_nCurrentPage;
	// everything that belongs to the previous document goes away
	++m_sink->nRenderGeneration;
	++m_sink->nSearchGeneration;
	ClearCaches();
	m_texts.clear();
	m_textPending.clear();
	m_matches.clear();
	m_nCurrentMatch = -1;
	m_selAnchor = m_selFocus = TextPos();
	m_pdf = pdf;
	m_bHasTextLayer = true;
	if (!bReload)
	{
		m_nRotation = 0;
		m_nScrollX = m_nScrollY = 0;
		m_nCurrentPage = 0;
		m_zoomMode = AppSettingMgr.m_nPdfDefaultZoom == 1 ? ZOOM_FIT_PAGE : (AppSettingMgr.m_nPdfDefaultZoom == 2 ? ZOOM_CUSTOM : ZOOM_FIT_WIDTH);
		m_zoom = 1.0f;
	}
	// outline
	m_sidebar.m_tree.DeleteAllItems();
	if (m_pdf)
	{
		std::shared_ptr<Pdf::Document> doc = m_pdf;
		const std::vector<Pdf::OutlineItem> outline = Pdf::Engine::Get().Call([doc]() { return doc->Outline(); });
		std::function<void(const std::vector<Pdf::OutlineItem>&, HTREEITEM)> add = [&](const std::vector<Pdf::OutlineItem>& items, HTREEITEM parent)
		{
			for (const auto& item : items)
			{
				const CString title = item.title.empty() ? CString(Loc::T("pdf.untitled", L"(untitled)")) : CString(item.title.c_str());
				HTREEITEM h = m_sidebar.m_tree.InsertItem(TVIF_TEXT | TVIF_PARAM, title, 0, 0, 0, 0, static_cast<LPARAM>(item.page), parent, TVI_LAST);
				add(item.children, h);
			}
		};
		add(outline, TVI_ROOT);
	}
	m_toolbar.Invalidate();
	RecalcLayout();
	m_sidebar.LayoutThumbnails();
	m_sidebar.SetTab(m_sidebar.m_nTab);
	LayoutPages(false);
	if (bReload) ScrollToPage((std::min)(nKeepPage, m_pdf->PageCount() - 1));
	if (!m_strQuery.IsEmpty()) StartSearch();
	m_canvas.Invalidate(FALSE);
	if (m_pdf && !TemporarySettings.m_bIsReloadByPreviewMode)
	{
		Log::Write(Log::Level::Info, Log::Component::Pdf, AfxCStringFormat(_T("%s: %d page(s)%s."), (LPCTSTR)GetPdfPath(), m_pdf->PageCount(), m_pdf->CanCopyText() ? _T("") : _T(", copying text not permitted by the document")));
	}
}

// ------------------------------------------------------------------------------------------------ layout

float CPdfView::FitZoom(ZoomMode mode) const
{
	if (!m_pdf || m_pdf->PageCount() == 0) return 1.0f;
	const CRect rc = ViewportRect();
	const int scrollbar = ::GetSystemMetrics(SM_CXVSCROLL);
	float maxWidth = 1;
	for (int i = 0; i < m_pdf->PageCount(); ++i) maxWidth = (std::max)(maxWidth, Pdf::RotatedSize(m_pdf->Page(i), m_nRotation).width);
	const float availW = static_cast<float>((std::max)(50, rc.Width() + (m_nContentHeight > rc.Height() ? 0 : -scrollbar) - 2 * m_nSpacing - 8));
	float zoom = availW / (maxWidth * m_dpiScale);
	if (mode == ZOOM_FIT_PAGE)
	{
		const Pdf::PageSize page = Pdf::RotatedSize(m_pdf->Page((std::max)(0, m_nCurrentPage)), m_nRotation);
		const float availH = static_cast<float>((std::max)(50, rc.Height() - 2 * m_nSpacing));
		zoom = (std::min)(availW / (page.width * m_dpiScale), availH / (page.height * m_dpiScale));
	}
	return (std::max)(ZOOM_MIN, (std::min)(ZOOM_MAX, zoom));
}

void CPdfView::LayoutPages(bool bKeepPosition)
{
	if (!m_pdf) { m_pageRects.clear(); m_nContentWidth = m_nContentHeight = 0; UpdateScrollBars(); return; }
	// position to keep: page and point within it
	int nAnchorPage = m_nCurrentPage;
	float anchorY = 0;
	if (bKeepPosition && nAnchorPage >= 0 && nAnchorPage < static_cast<int>(m_pageRects.size()))
	{
		const CRect& r = m_pageRects[nAnchorPage];
		anchorY = (m_nScrollY - r.top) / (std::max)(1.0f, RenderScale());
	}
	if (m_zoomMode != ZOOM_CUSTOM) m_zoom = FitZoom(m_zoomMode);
	const float s = RenderScale();
	const CRect rc = ViewportRect();
	int maxW = 0;
	for (int i = 0; i < m_pdf->PageCount(); ++i) maxW = (std::max)(maxW, static_cast<int>(Pdf::RotatedSize(m_pdf->Page(i), m_nRotation).width * s + 0.5f));
	m_nContentWidth = (std::max)(maxW + 2 * m_nSpacing, rc.Width());
	m_pageRects.resize(m_pdf->PageCount());
	int y = m_nSpacing;
	for (int i = 0; i < m_pdf->PageCount(); ++i)
	{
		const Pdf::PageSize size = Pdf::RotatedSize(m_pdf->Page(i), m_nRotation);
		const int w = (std::max)(1, static_cast<int>(size.width * s + 0.5f)), h = (std::max)(1, static_cast<int>(size.height * s + 0.5f));
		const int x = (m_nContentWidth - w) / 2;
		m_pageRects[i] = CRect(x, y, x + w, y + h);
		y += h + m_nSpacing;
	}
	m_nContentHeight = y;
	UpdateScrollBars();
	UpdateCurrentPage();
	if (bKeepPosition && nAnchorPage >= 0 && nAnchorPage < static_cast<int>(m_pageRects.size()))
	{
		SetScroll(m_nScrollX, m_pageRects[nAnchorPage].top + static_cast<int>(anchorY * s));
	}
	else SetScroll(m_nScrollX, m_nScrollY);
	m_toolbar.Invalidate(FALSE);
	m_canvas.Invalidate(FALSE);
}

void CPdfView::UpdateScrollBars()
{
	if (!m_canvas.GetSafeHwnd()) return;
	const CRect rc = ViewportRect();
	SCROLLINFO si = { sizeof(si), SIF_ALL, 0, (std::max)(0, m_nContentHeight - 1), static_cast<UINT>((std::max)(1, rc.Height())), m_nScrollY };
	m_canvas.SetScrollInfo(SB_VERT, &si, TRUE);
	SCROLLINFO sh = { sizeof(sh), SIF_ALL, 0, (std::max)(0, m_nContentWidth - 1), static_cast<UINT>((std::max)(1, rc.Width())), m_nScrollX };
	m_canvas.SetScrollInfo(SB_HORZ, &sh, TRUE);
}

void CPdfView::SetScroll(int x, int y)
{
	const CRect rc = ViewportRect();
	x = (std::max)(0, (std::min)(x, m_nContentWidth - rc.Width()));
	y = (std::max)(0, (std::min)(y, m_nContentHeight - rc.Height()));
	if (x != m_nScrollX || y != m_nScrollY)
	{
		m_nScrollX = x;
		m_nScrollY = y;
		m_canvas.SetScrollPos(SB_VERT, y);
		m_canvas.SetScrollPos(SB_HORZ, x);
		m_canvas.Invalidate(FALSE);
	}
	UpdateCurrentPage();
}

void CPdfView::UpdateCurrentPage()
{
	if (m_pageRects.empty()) return;
	const CRect rc = ViewportRect();
	const int probe = m_nScrollY + rc.Height() / 3;
	int nPage = static_cast<int>(m_pageRects.size()) - 1;
	for (int i = 0; i < static_cast<int>(m_pageRects.size()); ++i)
	{
		if (m_pageRects[i].bottom + m_nSpacing / 2 >= probe) { nPage = i; break; }
	}
	if (m_nScrollY + rc.Height() >= m_nContentHeight - 1 && m_nScrollY > 0) nPage = static_cast<int>(m_pageRects.size()) - 1;
	if (nPage != m_nCurrentPage)
	{
		m_nCurrentPage = nPage;
		m_sidebar.EnsureVisible(nPage);
		m_sidebar.Invalidate(FALSE);
	}
	if (m_toolbar.GetSafeHwnd() && m_pdf)
	{
		// state as window text: read by screen readers (and by the automated tests)
		CString state, old;
		state.Format(_T("Page %d / %d, Zoom %d%%, Rotation %d"), m_nCurrentPage + 1, m_pdf->PageCount(), static_cast<int>(m_zoom * 100 + 0.5f), m_nRotation * 90);
		m_toolbar.GetWindowText(old);
		if (old != state) m_toolbar.SetWindowText(state);
	}
	if (m_toolbar.m_editPage.GetSafeHwnd() && ::GetFocus() != m_toolbar.m_editPage.GetSafeHwnd())
	{
		CString s, cur;
		s.Format(_T("%d"), m_nCurrentPage + 1);
		m_toolbar.m_editPage.GetWindowText(cur);
		if (cur != s) m_toolbar.m_editPage.SetWindowText(s);
	}
}

void CPdfView::ScrollToPage(int nPage, float yPoints)
{
	if (nPage < 0 || nPage >= static_cast<int>(m_pageRects.size())) return;
	SetScroll(m_nScrollX, m_pageRects[nPage].top - m_nSpacing / 2 + static_cast<int>(yPoints * RenderScale()));
	m_nCurrentPage = nPage;   // the page asked for, even when the end of the document is reached
	m_sidebar.EnsureVisible(nPage);
	m_sidebar.Invalidate(FALSE);
	UpdateCurrentPage();
}

void CPdfView::ScrollRectIntoView(const CRect& rcDoc)
{
	const CRect rc = ViewportRect();
	int x = m_nScrollX, y = m_nScrollY;
	if (rcDoc.top < y + 40 || rcDoc.bottom > y + rc.Height() - 40) y = rcDoc.top - rc.Height() / 3;
	if (rcDoc.left < x || rcDoc.right > x + rc.Width()) x = rcDoc.left - rc.Width() / 4;
	SetScroll(x, y);
}

void CPdfView::SetZoom(float zoom, ZoomMode mode, CPoint* pAnchorClient)
{
	if (!m_pdf) return;
	zoom = (std::max)(ZOOM_MIN, (std::min)(ZOOM_MAX, zoom));
	// point under the mouse (or the view center) stays in place
	CPoint anchor = pAnchorClient ? *pAnchorClient : ViewportRect().CenterPoint();
	const CPoint docBefore = ClientToDoc(anchor);
	int nPage = PageAtDocPoint(docBefore, true);
	float px = 0, py = 0;
	const bool bAnchored = nPage >= 0 && DocToPage(nPage, docBefore, px, py);
	m_zoomMode = mode;
	if (mode == ZOOM_CUSTOM) m_zoom = zoom;
	++m_sink->nRenderGeneration;   // pending renders at the old scale are dropped
	m_pending.clear();
	LayoutPages(!bAnchored);
	if (bAnchored)
	{
		const CRect r = PageRectToDoc(nPage, Pdf::RectF{ px, py, px, py });
		SetScroll(r.left - anchor.x, r.top - anchor.y);
	}
	m_toolbar.Invalidate(FALSE);
}

void CPdfView::Rotate(int nDelta)
{
	if (!m_pdf) return;
	const int nPage = m_nCurrentPage;
	m_nRotation = (m_nRotation + nDelta + 4) & 3;
	++m_sink->nRenderGeneration;
	m_pending.clear();
	ClearCaches();   // page and thumbnail bitmaps depend on the rotation
	m_sidebar.LayoutThumbnails();
	LayoutPages(false);
	ScrollToPage(nPage);
	m_sidebar.Invalidate(FALSE);
}

int CPdfView::PageAtDocPoint(CPoint pt, bool bNearest) const
{
	int best = -1, bestDist = INT_MAX;
	for (int i = 0; i < static_cast<int>(m_pageRects.size()); ++i)
	{
		const CRect& r = m_pageRects[i];
		if (r.PtInRect(pt)) return i;
		if (!bNearest) continue;
		const int dy = pt.y < r.top ? r.top - pt.y : (pt.y > r.bottom ? pt.y - r.bottom : 0);
		if (dy < bestDist) { bestDist = dy; best = i; }
		if (r.top > pt.y && dy > bestDist) break;
	}
	return best;
}

bool CPdfView::DocToPage(int nPage, CPoint ptDoc, float& x, float& y) const
{
	if (!m_pdf || nPage < 0 || nPage >= static_cast<int>(m_pageRects.size())) return false;
	const CRect& r = m_pageRects[nPage];
	const float s = RenderScale();
	Pdf::UnrotatePoint(m_pdf->Page(nPage), m_nRotation, (ptDoc.x - r.left) / s, (ptDoc.y - r.top) / s, x, y);
	return true;
}

CRect CPdfView::PageRectToDoc(int nPage, const Pdf::RectF& rect) const
{
	if (!m_pdf || nPage < 0 || nPage >= static_cast<int>(m_pageRects.size())) return CRect();
	const Pdf::RectF rr = Pdf::RotateRect(m_pdf->Page(nPage), m_nRotation, rect);
	const CRect& r = m_pageRects[nPage];
	const float s = RenderScale();
	return CRect(r.left + static_cast<int>(floor(rr.l * s)), r.top + static_cast<int>(floor(rr.t * s)), r.left + static_cast<int>(ceil(rr.r * s)), r.top + static_cast<int>(ceil(rr.b * s)));
}

// --------------------------------------------------------------------------------------------- rendering

void CPdfView::ClearCaches()
{
	for (auto& e : m_cache) ::DeleteObject(e.hBitmap);
	for (auto& e : m_thumbs) ::DeleteObject(e.hBitmap);
	m_cache.clear();
	m_thumbs.clear();
	m_nCacheBytes = m_nThumbBytes = 0;
	m_pending.clear();
}

void CPdfView::TrimCache(std::vector<CacheEntry>& cache, size_t& nBytes, size_t nBudget, int nProtectFirst, int nProtectLast)
{
	while (nBytes > nBudget && !cache.empty())
	{
		int victim = -1;
		for (int i = 0; i < static_cast<int>(cache.size()); ++i)
		{
			if (cache[i].nPage >= nProtectFirst && cache[i].nPage <= nProtectLast) continue;   // visible pages stay
			if (victim < 0 || cache[i].nLastUse < cache[victim].nLastUse) victim = i;
		}
		if (victim < 0) break;
		nBytes -= cache[victim].nBytes;
		::DeleteObject(cache[victim].hBitmap);
		cache.erase(cache.begin() + victim);
	}
}

const CPdfView::CacheEntry* CPdfView::FindBitmap(int nPage, const CRect& visible, bool& bExact)
{
	bExact = false;
	const float s = RenderScale();
	CacheEntry* best = nullptr;
	for (auto& e : m_cache)
	{
		if (e.nPage != nPage || e.nRotation != m_nRotation) continue;
		if (fabs(e.scale - s) < 0.0001f)
		{
			CRect inter;
			inter.IntersectRect(e.clip, visible);
			if (inter == visible) { e.nLastUse = ++m_nUseCounter; bExact = true; return &e; }
		}
		else if (e.clip.left == 0 && e.clip.top == 0 && (!best || fabs(e.scale - s) < fabs(best->scale - s))) best = &e;   // whole page at another scale
	}
	if (best) best->nLastUse = ++m_nUseCounter;
	return best;
}

void CPdfView::RequestRender(int nPage, const CRect& clip, int nPriority)
{
	if (!m_pdf) return;
	const float s = RenderScale();
	const CString key = Key(nPage, s, m_nRotation, clip, false);
	if (m_pending.count(std::wstring(key))) return;
	m_pending.insert(std::wstring(key));
	std::shared_ptr<Pdf::Document> doc = m_pdf;
	std::shared_ptr<PdfViewSink> sink = m_sink;
	const unsigned gen = sink->nRenderGeneration;
	const int nRotation = m_nRotation;
	const CRect rcClip = clip;
	Pdf::Engine::Get().Post([doc, sink, gen, nPage, s, nRotation, rcClip]()
	{
		PdfViewSink::Rendered r = { nullptr, nPage, 0, 0, s, nRotation, rcClip, false, gen };
		if (!sink->bClosed && gen == sink->nRenderGeneration)   // obsolete requests are skipped
		{
			RECT clipRect = rcClip;
			r.hBitmap = doc->Render(nPage, s, nRotation, &clipRect, r.nWidth, r.nHeight);
			// the text of a rendered page is needed for selection, links and highlights
			auto text = doc->Text(nPage);
			std::lock_guard<std::mutex> lock(sink->mutex);
			sink->texts.push_back({ nPage, text });
		}
		{
			std::lock_guard<std::mutex> lock(sink->mutex);
			sink->rendered.push_back(r);
		}
		sink->Notify();
	}, nPriority);
}

void CPdfView::RequestThumbnail(int nPage, int nWidth)
{
	if (!m_pdf) return;
	const Pdf::PageSize size = Pdf::RotatedSize(m_pdf->Page(nPage), m_nRotation);
	const float s = nWidth / size.width;
	const CString key = Key(nPage, s, m_nRotation, CRect(), true);
	if (m_pending.count(std::wstring(key))) return;
	m_pending.insert(std::wstring(key));
	std::shared_ptr<Pdf::Document> doc = m_pdf;
	std::shared_ptr<PdfViewSink> sink = m_sink;
	const unsigned gen = sink->nRenderGeneration;
	const int nRotation = m_nRotation;
	Pdf::Engine::Get().Post([doc, sink, gen, nPage, s, nRotation]()
	{
		PdfViewSink::Rendered r = { nullptr, nPage, 0, 0, s, nRotation, RECT{ 0, 0, 0, 0 }, true, gen };
		if (!sink->bClosed) r.hBitmap = doc->Render(nPage, s, nRotation, nullptr, r.nWidth, r.nHeight);
		{
			std::lock_guard<std::mutex> lock(sink->mutex);
			sink->rendered.push_back(r);
		}
		sink->Notify();
	}, Pdf::Engine::PRIORITY_THUMBNAIL);
}

void CPdfView::RequestText(int nPage)
{
	if (!m_pdf || m_texts.count(nPage) || m_textPending.count(nPage)) return;
	m_textPending.insert(nPage);
	std::shared_ptr<Pdf::Document> doc = m_pdf;
	std::shared_ptr<PdfViewSink> sink = m_sink;
	Pdf::Engine::Get().Post([doc, sink, nPage]()
	{
		if (sink->bClosed) return;
		auto text = doc->Text(nPage);
		{
			std::lock_guard<std::mutex> lock(sink->mutex);
			sink->texts.push_back({ nPage, text });
		}
		sink->Notify();
	}, Pdf::Engine::PRIORITY_TEXT);
}

std::shared_ptr<const Pdf::PageText> CPdfView::PageTextNow(int nPage)
{
	auto it = m_texts.find(nPage);
	if (it != m_texts.end()) return it->second;
	if (!m_pdf || nPage < 0 || nPage >= m_pdf->PageCount()) return nullptr;
	std::shared_ptr<Pdf::Document> doc = m_pdf;
	auto text = Pdf::Engine::Get().Call([doc, nPage]() { return doc->Text(nPage); });
	m_texts[nPage] = text;
	return text;
}

LRESULT CPdfView::OnEngineResults(WPARAM, LPARAM)
{
	std::vector<PdfViewSink::Rendered> rendered;
	std::vector<std::pair<int, std::shared_ptr<const Pdf::PageText>>> texts;
	std::vector<Pdf::Match> matches;
	unsigned nMatchGeneration = 0;
	int nSearched = 0;
	bool bDone = false;
	{
		std::lock_guard<std::mutex> lock(m_sink->mutex);
		m_sink->bNotifyPosted = false;
		rendered.swap(m_sink->rendered);
		texts.swap(m_sink->texts);
		matches.swap(m_sink->matches);
		nMatchGeneration = m_sink->nMatchGeneration;
		nSearched = m_sink->nSearchedPages;
		bDone = m_sink->bSearchDone;
	}
	bool bRepaintPages = false, bRepaintThumbs = false;
	const unsigned gen = m_sink->nRenderGeneration;
	for (auto& r : rendered)
	{
		const CString key = Key(r.nPage, r.scale, r.nRotation, CRect(r.clip), r.bThumbnail);
		m_pending.erase(std::wstring(key));
		if (!r.hBitmap) continue;
		if (r.nRotation != m_nRotation || (!r.bThumbnail && r.nGeneration != gen) || !m_pdf)
		{
			::DeleteObject(r.hBitmap);   // outdated result
			continue;
		}
		CacheEntry e = { r.hBitmap, r.nPage, r.scale, r.nRotation, CRect(r.clip), r.nWidth, r.nHeight, static_cast<size_t>(r.nWidth) * r.nHeight * 4, ++m_nUseCounter };
		if (r.bThumbnail)
		{
			m_thumbs.push_back(e);
			m_nThumbBytes += e.nBytes;
			TrimCache(m_thumbs, m_nThumbBytes, static_cast<size_t>((std::max)(4, AppSettingMgr.m_nPdfThumbnailCacheMB)) << 20, -1, -1);
			bRepaintThumbs = true;
		}
		else
		{
			if (e.clip.IsRectEmpty()) e.clip = CRect(0, 0, r.nWidth, r.nHeight);
			m_cache.push_back(e);
			m_nCacheBytes += e.nBytes;
			bRepaintPages = true;
		}
	}
	for (auto& t : texts)
	{
		m_texts[t.first] = t.second;
		m_textPending.erase(t.first);
		bRepaintPages = true;
	}
	// bounded: keep the text of pages near the current one, of the selection and of the current match
	while (m_texts.size() > 96)
	{
		auto farthest = m_texts.begin();
		for (auto it = m_texts.begin(); it != m_texts.end(); ++it)
		{
			if (abs(it->first - m_nCurrentPage) > abs(farthest->first - m_nCurrentPage)) farthest = it;
		}
		if (abs(farthest->first - m_nCurrentPage) < 8) break;
		m_texts.erase(farthest);
	}
	if (nMatchGeneration == m_nSearchGeneration && m_nSearchGeneration != 0)
	{
		m_matches.insert(m_matches.end(), matches.begin(), matches.end());
		m_nSearchedPages = nSearched;
		m_bSearchDone = bDone;
		if (m_bWantFirstMatch && !m_matches.empty())
		{
			// first match at or after the current page, or the first one once everything was searched
			int nFirst = -1;
			for (int i = 0; i < static_cast<int>(m_matches.size()); ++i) if (m_matches[i].page >= m_nCurrentPage) { nFirst = i; break; }
			if (nFirst < 0 && m_bSearchDone) nFirst = 0;
			if (nFirst >= 0)
			{
				m_bWantFirstMatch = false;
				m_nCurrentMatch = nFirst - 1;
				FindNext(true);
			}
		}
		UpdateSearchStatus();
		bRepaintPages = true;
	}
	if (bRepaintPages) m_canvas.Invalidate(FALSE);
	if (bRepaintThumbs) m_sidebar.Invalidate(FALSE);
	return 0;
}

void CPdfView::PaintCanvas(CDC& dc, const CRect& rcClient)
{
	dc.FillSolidRect(&rcClient, ViewerBackground());
	if (!m_pdf || m_pageRects.empty()) return;
	const CRect viewDoc(m_nScrollX, m_nScrollY, m_nScrollX + rcClient.Width(), m_nScrollY + rcClient.Height());
	int nFirst = -1, nLast = -1;
	bool bAllExact = true;
	CDC mem;
	mem.CreateCompatibleDC(&dc);
	const float s = RenderScale();
	TextPos selA, selB;
	SelectionRange(selA, selB);
	for (int i = 0; i < static_cast<int>(m_pageRects.size()); ++i)
	{
		const CRect& page = m_pageRects[i];
		if (page.bottom < viewDoc.top) continue;
		if (page.top > viewDoc.bottom) break;
		if (nFirst < 0) nFirst = i;
		nLast = i;
		CRect r = page;
		r.OffsetRect(-m_nScrollX, -m_nScrollY);
		// shadow and paper
		dc.FillSolidRect(r.left + 2, r.top + 3, r.Width(), r.Height(), IsDark() ? RGB(20, 20, 20) : RGB(186, 186, 190));
		dc.FillSolidRect(&r, RGB(255, 255, 255));
		// part of the page on screen, in page pixels
		CRect visible;
		visible.IntersectRect(page, viewDoc);
		visible.OffsetRect(-page.left, -page.top);
		const long long pixels = static_cast<long long>(page.Width()) * page.Height();
		CRect need = (pixels > CLIP_THRESHOLD_PIXELS) ? visible : CRect(0, 0, page.Width(), page.Height());
		bool bExact = false;
		const CacheEntry* e = FindBitmap(i, need, bExact);
		if (e)
		{
			HGDIOBJ old = mem.SelectObject(e->hBitmap);
			if (bExact)
			{
				dc.BitBlt(r.left + e->clip.left, r.top + e->clip.top, e->nWidth, e->nHeight, &mem, 0, 0, SRCCOPY);
			}
			else
			{
				// another scale while the exact one renders: stretched
				dc.SetStretchBltMode(HALFTONE);
				::SetBrushOrgEx(dc.GetSafeHdc(), 0, 0, nullptr);
				dc.StretchBlt(r.left, r.top, r.Width(), r.Height(), &mem, 0, 0, e->nWidth, e->nHeight, SRCCOPY);
			}
			mem.SelectObject(old);
		}
		if (!bExact)
		{
			bAllExact = false;
			CRect clip = need;
			if (pixels > CLIP_THRESHOLD_PIXELS)
			{
				// visible part plus a margin, on a 256 px grid so that small scrolls reuse it
				clip.InflateRect(512, 512);
				clip.left &= ~255; clip.top &= ~255;
				clip.right = (clip.right + 255) & ~255; clip.bottom = (clip.bottom + 255) & ~255;
				clip.IntersectRect(clip, CRect(0, 0, page.Width(), page.Height()));
			}
			RequestRender(i, clip, Pdf::Engine::PRIORITY_VISIBLE);
		}
		// search results and selection
		auto it = m_texts.find(i);
		if (it == m_texts.end()) RequestText(i);
		else
		{
			for (int m = 0; m < static_cast<int>(m_matches.size()); ++m)
			{
				const Pdf::Match& match = m_matches[m];
				if (match.page != i) continue;
				for (CRect hr : RangeRects(i, match.start, match.start + match.length))
				{
					hr.OffsetRect(-m_nScrollX, -m_nScrollY);
					FillAlpha(dc, hr, m == m_nCurrentMatch ? RGB(255, 140, 0) : RGB(255, 225, 0), m == m_nCurrentMatch ? 150 : 110);
				}
			}
			if (selA.nPage >= 0 && i >= selA.nPage && i <= selB.nPage)
			{
				const int start = i == selA.nPage ? selA.nIndex : 0;
				const int end = i == selB.nPage ? selB.nIndex : static_cast<int>(it->second->text.size());
				for (CRect hr : RangeRects(i, start, end))
				{
					hr.OffsetRect(-m_nScrollX, -m_nScrollY);
					FillAlpha(dc, hr, RGB(0, 120, 215), 90);
				}
			}
		}
	}
	// prefetch the pages around the visible ones once these are sharp
	if (bAllExact && nFirst >= 0 && AppSettingMgr.m_bPdfPrefetch)
	{
		for (int i : { nLast + 1, nFirst - 1 })
		{
			if (i < 0 || i >= static_cast<int>(m_pageRects.size())) continue;
			const CRect& page = m_pageRects[i];
			if (static_cast<long long>(page.Width()) * page.Height() > CLIP_THRESHOLD_PIXELS) continue;
			bool bExact = false;
			FindBitmap(i, CRect(0, 0, page.Width(), page.Height()), bExact);
			if (!bExact) RequestRender(i, CRect(0, 0, page.Width(), page.Height()), Pdf::Engine::PRIORITY_PREFETCH);
		}
	}
	TrimCache(m_cache, m_nCacheBytes, static_cast<size_t>((std::max)(16, AppSettingMgr.m_nPdfPageCacheMB)) << 20, nFirst, nLast);
}

// ----------------------------------------------------------------------------------- selection and links

bool CPdfView::HitTestText(CPoint ptDoc, TextPos& pos, bool bNearest)
{
	const int nPage = PageAtDocPoint(ptDoc, bNearest);
	if (nPage < 0) return false;
	float x = 0, y = 0;
	if (!DocToPage(nPage, ptDoc, x, y)) return false;
	auto it = m_texts.find(nPage);
	std::shared_ptr<const Pdf::PageText> text;
	if (it != m_texts.end()) text = it->second;
	else if (bNearest) text = PageTextNow(nPage);   // selection needs it now
	if (!text || text->boxes.empty()) return false;
	int best = -1;
	float bestDist = FLT_MAX;
	for (int i = 0; i < static_cast<int>(text->boxes.size()); ++i)
	{
		const Pdf::RectF& b = text->boxes[i];
		if (b.IsEmpty()) continue;
		const float dx = x < b.l ? b.l - x : (x > b.r ? x - b.r : 0);
		const float dy = y < b.t ? b.t - y : (y > b.b ? y - b.b : 0);
		const float d = dx * dx + 4 * dy * dy;   // prefer the same line
		if (d < bestDist) { bestDist = d; best = i; }
		if (d == 0) break;
	}
	if (best < 0) return false;
	if (!bNearest && bestDist > 9.0f) return false;   // not on text (3 points)
	const Pdf::RectF& b = text->boxes[best];
	pos.nPage = nPage;
	pos.nIndex = best + (x > (b.l + b.r) / 2 ? 1 : 0);
	return true;
}

void CPdfView::SelectionRange(TextPos& a, TextPos& b) const
{
	a = m_selAnchor;
	b = m_selFocus;
	if (a.nPage < 0 || b.nPage < 0) { a = b = TextPos(); return; }
	if (b.nPage < a.nPage || (b.nPage == a.nPage && b.nIndex < a.nIndex)) std::swap(a, b);
}

bool CPdfView::HasSelection() const
{
	TextPos a, b;
	SelectionRange(a, b);
	return a.nPage >= 0 && (a.nPage != b.nPage || a.nIndex != b.nIndex);
}

std::vector<CRect> CPdfView::RangeRects(int nPage, int nStart, int nEnd) const
{
	std::vector<CRect> rects;
	auto it = m_texts.find(nPage);
	if (it == m_texts.end()) return rects;
	const auto& boxes = it->second->boxes;
	nStart = (std::max)(0, nStart);
	nEnd = (std::min)(nEnd, static_cast<int>(boxes.size()));
	Pdf::RectF line;
	bool bLine = false;
	for (int i = nStart; i < nEnd; ++i)
	{
		const Pdf::RectF& b = boxes[i];
		if (b.IsEmpty()) continue;
		// same line: vertical overlap and continuing to the right
		if (bLine && b.t < line.b && b.b > line.t && b.l >= line.l - 1.0f)
		{
			line.l = (std::min)(line.l, b.l); line.r = (std::max)(line.r, b.r);
			line.t = (std::min)(line.t, b.t); line.b = (std::max)(line.b, b.b);
		}
		else
		{
			if (bLine) rects.push_back(PageRectToDoc(nPage, line));
			line = b;
			bLine = true;
		}
	}
	if (bLine) rects.push_back(PageRectToDoc(nPage, line));
	return rects;
}

void CPdfView::CopySelection()
{
	if (!m_pdf || !HasSelection()) return;
	if (!m_pdf->CanCopyText())
	{
		Msg::Show("Pdf.Copy.NotPermitted");
		return;
	}
	TextPos a, b;
	SelectionRange(a, b);
	CWaitCursor wait;
	std::wstring out;
	for (int p = a.nPage; p <= b.nPage; ++p)
	{
		auto text = PageTextNow(p);
		if (!text) continue;
		const int start = p == a.nPage ? a.nIndex : 0;
		const int end = p == b.nPage ? b.nIndex : static_cast<int>(text->text.size());
		if (end > start) out.append(text->text, start, end - start);
		if (p != b.nPage && !out.empty() && out.back() != L'\n') out += L"\r\n";
	}
	out = NormalizeForCopy(out);
	if (out.empty() || !OpenClipboard()) return;
	::EmptyClipboard();
	HGLOBAL h = ::GlobalAlloc(GMEM_MOVEABLE, (out.size() + 1) * sizeof(wchar_t));
	if (h)
	{
		memcpy(::GlobalLock(h), out.c_str(), (out.size() + 1) * sizeof(wchar_t));
		::GlobalUnlock(h);
		if (!::SetClipboardData(CF_UNICODETEXT, h)) ::GlobalFree(h);
	}
	::CloseClipboard();
}

void CPdfView::SelectAll()
{
	if (!m_pdf) return;
	CWaitCursor wait;
	auto last = PageTextNow(m_pdf->PageCount() - 1);
	m_selAnchor = { 0, 0 };
	m_selFocus = { m_pdf->PageCount() - 1, last ? static_cast<int>(last->text.size()) : 0 };
	m_canvas.Invalidate(FALSE);
}

const Pdf::Link* CPdfView::LinkAt(CPoint ptDoc, int& nPage) const
{
	nPage = PageAtDocPoint(ptDoc, false);
	if (nPage < 0) return nullptr;
	auto it = m_texts.find(nPage);
	if (it == m_texts.end()) return nullptr;
	float x = 0, y = 0;
	if (!DocToPage(nPage, ptDoc, x, y)) return nullptr;
	for (const auto& link : it->second->links)
	{
		if (x >= link.rect.l && x <= link.rect.r && y >= link.rect.t && y <= link.rect.b) return &link;
	}
	return nullptr;
}

void CPdfView::FollowLink(const Pdf::Link& link)
{
	if (link.page >= 0)
	{
		ScrollToPage(link.page);
		return;
	}
	const CString uri(link.uri.c_str());
	const CString lower = CString(uri).MakeLower();
	// external links are only opened after confirmation, and only web / mail addresses
	if (lower.Left(7) != _T("http://") && lower.Left(8) != _T("https://") && lower.Left(7) != _T("mailto:"))
	{
		Msg::Show("Pdf.Link.Unsupported", { { L"link", uri } });
		return;
	}
	if (IDYES == Msg::Show("Pdf.Link.Confirm", { { L"link", uri } }))
	{
		::ShellExecute(m_hWnd, _T("open"), uri, nullptr, nullptr, SW_SHOWNORMAL);
	}
}

// ------------------------------------------------------------------------------------------------- search

void CPdfView::ShowSearchBar(bool bShow)
{
	m_bSearchBar = bShow;
	RecalcLayout();
	if (bShow)
	{
		m_searchBar.Relayout();
		m_searchBar.m_edit.SetFocus();
		m_searchBar.m_edit.SetSel(0, -1);
	}
	else
	{
		++m_sink->nSearchGeneration;   // stops a running search
		m_nSearchGeneration = 0;
		m_matches.clear();
		m_nCurrentMatch = -1;
		m_strQuery.Empty();
		m_canvas.SetFocus();
		m_canvas.Invalidate(FALSE);
	}
}

namespace
{
	// matches of a query in a page text; line breaks count as one space
	void FindInPage(const Pdf::PageText& text, const std::wstring& query, bool bMatchCase, bool bWholeWord, int nPage, std::vector<Pdf::Match>& out)
	{
		std::wstring norm;
		std::vector<int> map;
		norm.reserve(text.text.size());
		map.reserve(text.text.size());
		for (int i = 0; i < static_cast<int>(text.text.size()); ++i)
		{
			wchar_t c = text.text[i];
			if (c == L'\r' || c == L'\n' || c == L'\t' || c == 0xA0)
			{
				if (!norm.empty() && norm.back() == L' ') continue;
				c = L' ';
			}
			const size_t before = norm.size();
			AppendNormalized(norm, c, false);
			for (size_t k = before; k < norm.size(); ++k) map.push_back(i);
		}
		std::wstring q;
		for (wchar_t c : query) AppendNormalized(q, c, false);
		if (!bMatchCase && !norm.empty())
		{
			::CharLowerBuffW(&norm[0], static_cast<DWORD>(norm.size()));
			::CharLowerBuffW(&q[0], static_cast<DWORD>(q.size()));
		}
		if (q.empty()) return;
		for (size_t pos = norm.find(q); pos != std::wstring::npos; pos = norm.find(q, pos + 1))
		{
			if (bWholeWord)
			{
				const bool bStart = pos == 0 || !IsWordChar(norm[pos - 1]);
				const bool bEnd = pos + q.size() >= norm.size() || !IsWordChar(norm[pos + q.size()]);
				if (!bStart || !bEnd) continue;
			}
			const int start = map[pos];
			const int end = map[pos + q.size() - 1] + 1;
			out.push_back({ nPage, start, end - start });
			pos += q.size() - 1;
		}
	}

	struct SearchJob : std::enable_shared_from_this<SearchJob>
	{
		std::shared_ptr<Pdf::Document> doc;
		std::shared_ptr<PdfViewSink> sink;
		unsigned gen = 0;
		std::wstring query;
		bool bMatchCase = false, bWholeWord = false;
		void Run(int nPage)
		{
			if (sink->bClosed || gen != sink->nSearchGeneration) return;   // cancelled: another query or closed
			std::vector<Pdf::Match> found;
			auto text = doc->Text(nPage);
			if (text) FindInPage(*text, query, bMatchCase, bWholeWord, nPage, found);
			const bool bLast = nPage + 1 >= doc->PageCount();
			{
				std::lock_guard<std::mutex> lock(sink->mutex);
				if (sink->nMatchGeneration != gen) { sink->matches.clear(); sink->nMatchGeneration = gen; }
				sink->matches.insert(sink->matches.end(), found.begin(), found.end());
				sink->nSearchedPages = nPage + 1;
				sink->bSearchDone = bLast;
			}
			sink->Notify();
			if (!bLast)
			{
				auto self = shared_from_this();
				Pdf::Engine::Get().Post([self, nPage]() { self->Run(nPage + 1); }, Pdf::Engine::PRIORITY_SEARCH);
			}
		}
	};
}

void CPdfView::StartSearch()
{
	CString query;
	m_searchBar.m_edit.GetWindowText(query);
	m_strQuery = query;
	m_matches.clear();
	m_nCurrentMatch = -1;
	m_nSearchedPages = 0;
	m_bSearchDone = false;
	m_nSearchGeneration = ++m_sink->nSearchGeneration;   // the previous search stops at its next page
	if (query.IsEmpty() || !m_pdf)
	{
		m_bSearchDone = true;
		m_nSearchGeneration = 0;
		UpdateSearchStatus();
		m_canvas.Invalidate(FALSE);
		return;
	}
	m_bWantFirstMatch = true;
	{
		std::lock_guard<std::mutex> lock(m_sink->mutex);
		m_sink->matches.clear();
		m_sink->nMatchGeneration = m_nSearchGeneration;
		m_sink->nSearchedPages = 0;
		m_sink->bSearchDone = false;
	}
	auto job = std::make_shared<SearchJob>();
	job->doc = m_pdf;
	job->sink = m_sink;
	job->gen = m_nSearchGeneration;
	job->query = std::wstring(query.GetString());
	job->bMatchCase = m_bMatchCase;
	job->bWholeWord = m_bWholeWord;
	Pdf::Engine::Get().Post([job]() { job->Run(0); }, Pdf::Engine::PRIORITY_SEARCH);
	UpdateSearchStatus();
	m_canvas.Invalidate(FALSE);
}

void CPdfView::FindNext(bool bForward)
{
	if (m_matches.empty())
	{
		CString query;
		m_searchBar.m_edit.GetWindowText(query);
		if (query != m_strQuery || m_nSearchGeneration == 0) StartSearch();
		return;
	}
	const int n = static_cast<int>(m_matches.size());
	m_nCurrentMatch = bForward ? (m_nCurrentMatch + 1) % n : (m_nCurrentMatch - 1 + n) % n;   // wraps around
	const Pdf::Match& match = m_matches[m_nCurrentMatch];
	if (!m_texts.count(match.page)) PageTextNow(match.page);
	std::vector<CRect> rects = RangeRects(match.page, match.start, match.start + match.length);
	if (!rects.empty()) ScrollRectIntoView(rects.front());
	else ScrollToPage(match.page);
	UpdateSearchStatus();
	m_canvas.Invalidate(FALSE);
}

void CPdfView::UpdateSearchStatus()
{
	CString s;
	if (m_strQuery.IsEmpty()) s.Empty();
	else if (m_matches.empty() && m_bSearchDone)
	{
		bool bNoText = true;
		for (auto& t : m_texts) if (!t.second->text.empty()) { bNoText = false; break; }
		s = bNoText ? Loc::T("pdf.no_text_layer", L"No text layer") : Loc::T("pdf.no_results", L"No results");
	}
	else if (!m_bSearchDone) s.Format(_T("%d  (%d%%)"), static_cast<int>(m_matches.size()), m_pdf && m_pdf->PageCount() ? m_nSearchedPages * 100 / m_pdf->PageCount() : 0);
	else s = Loc::F("common.of", L"{1} of {2}", m_nCurrentMatch + 1, static_cast<int>(m_matches.size()));
	CString cur;
	m_searchBar.m_status.GetWindowText(cur);
	if (cur != s) m_searchBar.m_status.SetWindowText(s);
}

// --------------------------------------------------------------------------------------------- commands

void CPdfView::GoToPageFromBox()
{
	CString s;
	m_toolbar.m_editPage.GetWindowText(s);
	const int n = _ttoi(s);
	if (m_pdf && n >= 1 && n <= m_pdf->PageCount()) ScrollToPage(n - 1);
	else ::MessageBeep(MB_ICONWARNING);
	m_canvas.SetFocus();   // first: the page box is only refreshed when it does not have the focus
	UpdateCurrentPage();   // an invalid number is replaced by the current page
}

void CPdfView::ShowZoomMenu(CPoint ptScreen)
{
	CMenu menu;
	menu.CreatePopupMenu();
	for (int i = 0; i < _countof(ZOOM_PRESETS); ++i)
	{
		CString s;
		s.Format(_T("%d%%"), static_cast<int>(ZOOM_PRESETS[i] * 100));
		const bool bChecked = m_zoomMode == ZOOM_CUSTOM && fabs(m_zoom - ZOOM_PRESETS[i]) < 0.001f;
		menu.AppendMenu(MF_STRING | (bChecked ? MF_CHECKED : 0), ID_PDF_ZOOM_PRESET_FIRST + i, s);
	}
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ID_PDF_ZOOM_ONE_TO_ONE, Loc::T("pdf.actual_size", L"Actual Size\tCtrl+0"));
	menu.AppendMenu(MF_STRING | (m_zoomMode == ZOOM_FIT_PAGE ? MF_CHECKED : 0), ID_PDF_ZOOM_FIT_PAGE, Loc::T("pdf.fit_page", L"Fit Page"));
	menu.AppendMenu(MF_STRING | (m_zoomMode == ZOOM_FIT_WIDTH ? MF_CHECKED : 0), ID_PDF_ZOOM_FIT_WIDTH, Loc::T("pdf.fit_width", L"Fit Width"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (m_nRotation ? 0 : MF_GRAYED), ID_PDF_ROTATE_RESET, Loc::T("pdf.reset_rotation", L"Reset Rotation"));
	const UINT nCmd = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, ptScreen.x, ptScreen.y, this);
	if (nCmd) Execute(nCmd);
}

bool CPdfView::IsCommandChecked(UINT nID) const
{
	switch (nID)
	{
	case ID_PDF_TOGGLE_SIDEBAR: return m_bSidebar;
	case ID_PDF_FIND_TEXT: return m_bSearchBar;
	case ID_PDF_TOOL_SELECT: return !m_bHandTool;
	case ID_PDF_TOOL_HAND: return m_bHandTool;
	case ID_PDF_ZOOM_FIT_PAGE: return m_zoomMode == ZOOM_FIT_PAGE;
	case ID_PDF_ZOOM_FIT_WIDTH: return m_zoomMode == ZOOM_FIT_WIDTH;
	}
	return false;
}

void CPdfView::Execute(UINT nID)
{
	if (!m_pdf && nID != ID_PDF_OPEN) return;
	const int nLast = m_pdf ? m_pdf->PageCount() - 1 : 0;
	switch (nID)
	{
	case ID_PDF_OPEN: AfxGetMainWnd()->PostMessage(WM_COMMAND, ID_FILE_OPEN); break;
	case ID_PDF_FIND_TEXT: ShowSearchBar(true); break;
	case ID_PDF_FIND_NEXT: FindNext(true); break;
	case ID_PDF_FIND_PREVIOUS: FindNext(false); break;
	case ID_PDF_GOTO_PAGE: m_toolbar.m_editPage.SetFocus(); m_toolbar.m_editPage.SetSel(0, -1); break;
	case ID_PDF_PAGING_DECREMENT: ScrollToPage((std::max)(0, m_nCurrentPage - 1)); break;
	case ID_PDF_PAGING_INCREMENT: ScrollToPage((std::min)(nLast, m_nCurrentPage + 1)); break;
	case ID_PDF_MINIMUM_DOCUMENT: ScrollToPage(0); break;
	case ID_PDF_MAXIMUM_DOCUMENT: ScrollToPage(nLast); break;
	case ID_PDF_ZOOM_INCREMENT:
	{
		float next = m_zoom * 1.25f;
		for (float z : ZOOM_PRESETS) if (z > m_zoom * 1.01f) { next = z; break; }
		SetZoom(next, ZOOM_CUSTOM);
		break;
	}
	case ID_PDF_ZOOM_DECREMENT:
	{
		float next = m_zoom / 1.25f;
		for (int i = _countof(ZOOM_PRESETS) - 1; i >= 0; --i) if (ZOOM_PRESETS[i] < m_zoom * 0.99f) { next = ZOOM_PRESETS[i]; break; }
		SetZoom(next, ZOOM_CUSTOM);
		break;
	}
	case ID_PDF_ZOOM_ONE_TO_ONE: SetZoom(1.0f, ZOOM_CUSTOM); break;
	case ID_PDF_ZOOM_FIT_WIDTH: SetZoom(m_zoom, ZOOM_FIT_WIDTH); break;
	case ID_PDF_ZOOM_FIT_PAGE: SetZoom(m_zoom, ZOOM_FIT_PAGE); break;
	case ID_PDF_ROTATE_LEFT: Rotate(-1); break;
	case ID_PDF_ROTATE_RIGHT: Rotate(1); break;
	case ID_PDF_ROTATE_RESET: Rotate(-m_nRotation); break;
	case ID_PDF_TOGGLE_SIDEBAR: m_bSidebar = !m_bSidebar; RecalcLayout(); m_sidebar.LayoutThumbnails(); break;
	case ID_PDF_TOOL_SELECT: m_bHandTool = false; break;
	case ID_PDF_TOOL_HAND: m_bHandTool = true; m_selAnchor = m_selFocus = TextPos(); m_canvas.Invalidate(FALSE); break;
	case ID_PDF_FULLSCREEN: AfxGetMainWnd()->PostMessage(WM_COMMAND, ID_EDITOR_FULL_SCREEN_MODE); break;
	default:
		if (nID >= ID_PDF_ZOOM_PRESET_FIRST && nID <= ID_PDF_ZOOM_PRESET_LAST && nID - ID_PDF_ZOOM_PRESET_FIRST < _countof(ZOOM_PRESETS))
			SetZoom(ZOOM_PRESETS[nID - ID_PDF_ZOOM_PRESET_FIRST], ZOOM_CUSTOM);
		break;
	}
	m_toolbar.Invalidate(FALSE);
}

void CPdfView::OnCommandRange(UINT nID) { Execute(nID); }

void CPdfView::OnUpdateCommandRange(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(m_pdf != nullptr);
	pCmdUI->SetCheck(IsCommandChecked(pCmdUI->m_nID));
}

void CPdfView::OnDisableUpdate(CCmdUI* pCmdUI) { pCmdUI->Enable(FALSE); }
void CPdfView::OnEditCopy() { CopySelection(); }
void CPdfView::OnUpdateEditCopy(CCmdUI* pCmdUI) { pCmdUI->Enable(HasSelection()); }
void CPdfView::OnEditSelectAll() { SelectAll(); }

void CPdfView::OnUpdateIndicatorEncoding(CCmdUI* pCmdUI) { pCmdUI->SetText(Loc::T("pdf.pdf_read_only", L"PDF (read-only)")); pCmdUI->Enable(TRUE); }

void CPdfView::OnUpdateIndicatorLanguage(CCmdUI* pCmdUI)
{
	CString s;
	if (m_pdf) s = Loc::F("pdf.page", L"Page {1} / {2}", m_nCurrentPage + 1, m_pdf->PageCount());
	pCmdUI->SetText(s);
	pCmdUI->Enable(TRUE);
}

void CPdfView::OnUpdateIndicatorCaret(CCmdUI* pCmdUI)
{
	CString s;
	if (m_pdf)
	{
		const Pdf::PageSize size = m_pdf->Page(m_nCurrentPage);
		s = Loc::F("pdf.zoom_and_size", L"Zoom {1}%   {2} x {3} mm", static_cast<int>(m_zoom * 100 + 0.5f), Loc::Decimal(size.width * 25.4 / 72, 0), Loc::Decimal(size.height * 25.4 / 72, 0));
		if (m_nRotation) s += CString(_T("   ")) + Loc::T("pdf.rotated", L"rotated");
	}
	pCmdUI->SetText(s);
	pCmdUI->Enable(TRUE);
}

void CPdfView::OnUpdateIndicatorEmpty(CCmdUI* pCmdUI) { pCmdUI->SetText(_T("")); pCmdUI->Enable(TRUE); }

// --------------------------------------------------------------------------------------- keyboard, mouse

BOOL CPdfView::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message == WM_KEYDOWN)
	{
		const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
		const bool bShift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
		const HWND hFocus = ::GetFocus();
		const bool bInSearch = hFocus == m_searchBar.m_edit.GetSafeHwnd();
		const bool bInPageBox = hFocus == m_toolbar.m_editPage.GetSafeHwnd();
		const bool bInTree = hFocus == m_sidebar.m_tree.GetSafeHwnd();
		switch (pMsg->wParam)
		{
		case 'F': if (bCtrl) { ShowSearchBar(true); return TRUE; } break;
		case VK_F3: FindNext(!bShift); return TRUE;
		case VK_RETURN:
			if (bInSearch) { FindNext(!bShift); return TRUE; }
			if (bInPageBox) { GoToPageFromBox(); return TRUE; }
			break;
		case VK_ESCAPE:
			if (m_bSearchBar) { ShowSearchBar(false); return TRUE; }
			if (bInPageBox) { UpdateCurrentPage(); m_canvas.SetFocus(); return TRUE; }
			break;
		case VK_F11: Execute(ID_PDF_FULLSCREEN); return TRUE;
		case 'G': if (bCtrl) { Execute(ID_PDF_GOTO_PAGE); return TRUE; } break;
		}
		if (!bInSearch && !bInPageBox && !bInTree)
		{
			const CRect rc = ViewportRect();
			switch (pMsg->wParam)
			{
			case 'C': if (bCtrl) { CopySelection(); return TRUE; } break;
			case 'A': if (bCtrl) { SelectAll(); return TRUE; } break;
			case VK_OEM_PLUS: case VK_ADD: if (bCtrl) { Execute(ID_PDF_ZOOM_INCREMENT); return TRUE; } break;
			case VK_OEM_MINUS: case VK_SUBTRACT: if (bCtrl) { Execute(ID_PDF_ZOOM_DECREMENT); return TRUE; } break;
			case '0': case VK_NUMPAD0: if (bCtrl) { Execute(ID_PDF_ZOOM_ONE_TO_ONE); return TRUE; } break;
			case VK_HOME: if (bCtrl || !bShift) { ScrollToPage(0); return TRUE; } break;
			case VK_END: if (m_pdf) { ScrollToPage(m_pdf->PageCount() - 1); SetScroll(m_nScrollX, bCtrl ? m_nContentHeight : m_nScrollY); return TRUE; } break;
			case VK_PRIOR: SetScroll(m_nScrollX, m_nScrollY - (rc.Height() - 48)); return TRUE;
			case VK_NEXT: case VK_SPACE: SetScroll(m_nScrollX, m_nScrollY + (rc.Height() - 48)); return TRUE;
			case VK_UP: SetScroll(m_nScrollX, m_nScrollY - 48); return TRUE;
			case VK_DOWN: SetScroll(m_nScrollX, m_nScrollY + 48); return TRUE;
			case VK_LEFT: SetScroll(m_nScrollX - 48, m_nScrollY); return TRUE;
			case VK_RIGHT: SetScroll(m_nScrollX + 48, m_nScrollY); return TRUE;
			}
		}
	}
	return CViewBase::PreTranslateMessage(pMsg);
}

void CPdfView::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == TIMER_SEARCH_DEBOUNCE)
	{
		KillTimer(TIMER_SEARCH_DEBOUNCE);
		StartSearch();
		return;
	}
	CViewBase::OnTimer(nIDEvent);
}

// splitter between the sidebar and the pages (the view's own client area)
void CPdfView::OnLButtonDown(UINT nFlags, CPoint pt)
{
	if (m_bSidebar && pt.x >= m_nSidebarWidth - 2 && pt.x <= m_nSidebarWidth + 6)
	{
		m_bSplitterDrag = true;
		SetCapture();
	}
	CViewBase::OnLButtonDown(nFlags, pt);
}

void CPdfView::OnMouseMove(UINT nFlags, CPoint pt)
{
	if (m_bSplitterDrag)
	{
		m_nSidebarWidth = pt.x;
		RecalcLayout();
		m_sidebar.LayoutThumbnails();
	}
	CViewBase::OnMouseMove(nFlags, pt);
}

void CPdfView::OnLButtonUp(UINT nFlags, CPoint pt)
{
	if (m_bSplitterDrag)
	{
		m_bSplitterDrag = false;
		ReleaseCapture();
	}
	CViewBase::OnLButtonUp(nFlags, pt);
}

BOOL CPdfView::OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message)
{
	if (pWnd == this && nHitTest == HTCLIENT && m_bSidebar)
	{
		::SetCursor(::LoadCursor(nullptr, IDC_SIZEWE));
		return TRUE;
	}
	return CViewBase::OnSetCursor(pWnd, nHitTest, message);
}

void CPdfView::OnSetFocus(CWnd* pOldWnd)
{
	CViewBase::OnSetFocus(pOldWnd);
	if (m_canvas.GetSafeHwnd()) m_canvas.SetFocus();
	if (!m_bIsWatchFileProcessing) WatchFileSystemState();
}

// -------------------------------------------------------------------------------------- file monitoring

void CPdfView::UpdateFileLastWriteTime(const CString& strFilePath)
{
	WIN32_FILE_ATTRIBUTE_DATA attributes;
	if (!strFilePath.IsEmpty() && ::GetFileAttributesEx(strFilePath, GetFileExInfoStandard, &attributes))
	{
		m_FileSystemTime = attributes.ftLastWriteTime;
		m_bDocumentReadOnly = (attributes.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
	}
}

int CPdfView::WatchFileSystemState()
{
	m_bIsWatchFileProcessing = TRUE;
	int nFileState = 0;
	CBaseDoc* pDoc = GetBaseDocument();
	const CString strFile = pDoc ? pDoc->GetPathName() : CString();
	if (!pDoc || strFile.IsEmpty() || pDoc->IsVirtual() || (pDoc->IsPreviewMode() && PathFileExists(strFile)))
	{
		m_bIsWatchFileProcessing = FALSE;
		return FILE_SYSTEM_STATE::FILE_UNCHANGED;
	}
	WIN32_FILE_ATTRIBUTE_DATA attributes;
	if (!PathFileExists(strFile))
	{
		Msg::Show("File.External.Deleted", { { L"file", strFile } });
		AppUtils::CloseDeletedDocument(this, strFile);
		return FILE_SYSTEM_STATE::FILE_DELETED;
	}
	if (::GetFileAttributesEx(strFile, GetFileExInfoStandard, &attributes) && ::CompareFileTime(&m_FileSystemTime, &attributes.ftLastWriteTime) != 0)
	{
		// the PDF was changed by another program: read it again, keeping the page and the zoom
		nFileState |= FILE_SYSTEM_STATE::FILE_CONTENT_MODIFIED;
		m_FileSystemTime = attributes.ftLastWriteTime;
		Log::Write(Log::Level::Info, Log::Component::Pdf, strFile + _T(" was changed by another program, reloaded"));
		ReloadDocument();
	}
	m_bIsWatchFileProcessing = FALSE;
	return nFileState;
}

UINT CPdfView::ViewZoomCommand(UINT nID)
{
	switch (nID)
	{
	case ID_VIEW_ZOOM_IN: return ID_PDF_ZOOM_INCREMENT;
	case ID_VIEW_ZOOM_OUT: return ID_PDF_ZOOM_DECREMENT;
	case ID_VIEW_ZOOM_RESET: return ID_PDF_ZOOM_ONE_TO_ONE;
	default: return 0;
	}
}

BOOL CPdfView::OnViewZoom(UINT nID)
{
	const UINT nCommand = ViewZoomCommand(nID);
	if (nCommand) OnCommandRange(nCommand);
	return TRUE;
}

void CPdfView::OnUpdateViewZoom(CCmdUI* pCmdUI)
{
	// the state of the viewer command; no check mark (these are actions)
	const UINT nID = pCmdUI->m_nID;
	pCmdUI->m_nID = ViewZoomCommand(nID);
	OnUpdateCommandRange(pCmdUI);
	pCmdUI->m_nID = nID;
	pCmdUI->SetCheck(0);
}

// toolbar Find and Document > Search > Find: the search bar of the PDF viewer (same as Ctrl+F)
void CPdfView::OnQuickSearch()
{
	OnCommandRange(ID_PDF_FIND_TEXT);
}

void CPdfView::OnUpdateQuickSearch(CCmdUI* pCmdUI)
{
	const UINT nID = pCmdUI->m_nID;
	pCmdUI->m_nID = ID_PDF_FIND_TEXT;
	OnUpdateCommandRange(pCmdUI);
	pCmdUI->m_nID = nID;
	pCmdUI->SetCheck(0);
}
