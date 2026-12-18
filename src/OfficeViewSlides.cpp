/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Office document tab, PowerPoint part: the current slide (drawn on the worker thread at the size it is shown),
// thumbnails drawn when they come into view (bounded cache), speaker notes, search across slides.

#include "stdafx.h"
#include "Messages.h"
#include "Log.h"
#include "OfficeDoc.h"
#include "OfficeView.h"
#include "OfficeViewCommon.h"
#include "AppSettings.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using namespace OfficeViewCommon;
using namespace Office::Slides;

namespace
{
	constexpr int MAX_RENDER_WIDTH = 4096;

	// draws one slide on the worker thread
	bool RenderSlide(const Presentation& pres, int index, const RenderOptions& options, const Office::CancelFlag& cancel, OfficeViewer::Result& r)
	{
		auto slide = std::make_shared<Slide>();
		Office::Status st;
		if (!LoadSlide(pres, static_cast<size_t>(index), cancel, *slide, st))
		{
			if (st.error == Office::Error::Cancelled) return false;
			slide = std::make_shared<Slide>();
			slide->number = index + 1;
			slide->warnings.push_back(Loc::F("office.slide_could_not_be_read", L"Slide {1} could not be read: {2}", std::to_wstring(index + 1), st.detail));
		}
		auto bitmap = std::make_shared<Office::Bitmap>();
		RenderResult result;
		Renderer& renderer = OfficeViewer::ThreadRenderer();
		if (!renderer.Ok() || !renderer.Render(pres, *slide, options, cancel, *bitmap, result))
		{
			if (Office::IsCancelled(cancel)) return false;
			bitmap.reset();
			r.warnings.push_back(Loc::F("office.slide_could_not_be_drawn", L"Slide {1} could not be drawn.", std::to_wstring(index + 1)));
		}
		r.index = index;
		r.width = options.width;
		r.slide = slide;
		r.bitmap = bitmap;
		r.matches = result.matches;
		for (const auto& w : result.warnings) r.warnings.push_back(w);
		return true;
	}

	size_t BitmapBytes(const Office::Bitmap* b) { return b ? b->pixels.size() + sizeof(Office::Bitmap) : 0; }
}

// ================================================================================================ canvas

BEGIN_MESSAGE_MAP(COfficeSlideCanvas, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_VSCROLL()
	ON_WM_HSCROLL()
	ON_WM_MOUSEWHEEL()
	ON_WM_LBUTTONDOWN()
	ON_WM_KEYDOWN()
	ON_WM_GETDLGCODE()
	ON_WM_CONTEXTMENU()
	ON_WM_TIMER()
END_MESSAGE_MAP()

void COfficeSlideCanvas::OnPaint()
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
	m_pView->PaintSlide(dc, rc);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOld);
}

void COfficeSlideCanvas::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	COfficeView& v = *m_pView;
	v.UpdateSlideScrollBars();
	// drawn again at the new size after a pause (meanwhile the current picture is stretched)
	if (v.m_slideBitmap && abs(v.SlideRenderWidth() - v.m_nSlideBitmapWidth) > 2) v.SetTimer(TIMER_SLIDE_RENDER, 150, nullptr);
	Invalidate(FALSE);
}

void COfficeSlideCanvas::OnVScroll(UINT nSBCode, UINT, CScrollBar*)
{
	COfficeView& v = *m_pView;
	CRect rc;
	GetClientRect(&rc);
	SCROLLINFO si = { sizeof(si), SIF_ALL };
	if (!GetScrollInfo(SB_VERT, &si)) return;
	int y = v.m_nSlideScrollY;
	switch (nSBCode)
	{
	case SB_LINEUP: y -= static_cast<int>(40 * v.m_dpi); break;
	case SB_LINEDOWN: y += static_cast<int>(40 * v.m_dpi); break;
	case SB_PAGEUP: y -= rc.Height(); break;
	case SB_PAGEDOWN: y += rc.Height(); break;
	case SB_TOP: y = 0; break;
	case SB_BOTTOM: y = si.nMax; break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: y = si.nTrackPos; break;
	default: return;
	}
	v.m_nSlideScrollY = (std::max)(0, (std::min)(y, si.nMax - static_cast<int>(si.nPage) + 1));
	v.UpdateSlideScrollBars();
	Invalidate(FALSE);
}

void COfficeSlideCanvas::OnHScroll(UINT nSBCode, UINT, CScrollBar*)
{
	COfficeView& v = *m_pView;
	CRect rc;
	GetClientRect(&rc);
	SCROLLINFO si = { sizeof(si), SIF_ALL };
	if (!GetScrollInfo(SB_HORZ, &si)) return;
	int x = v.m_nSlideScrollX;
	switch (nSBCode)
	{
	case SB_LINELEFT: x -= static_cast<int>(40 * v.m_dpi); break;
	case SB_LINERIGHT: x += static_cast<int>(40 * v.m_dpi); break;
	case SB_PAGELEFT: x -= rc.Width(); break;
	case SB_PAGERIGHT: x += rc.Width(); break;
	case SB_LEFT: x = 0; break;
	case SB_RIGHT: x = si.nMax; break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: x = si.nTrackPos; break;
	default: return;
	}
	v.m_nSlideScrollX = (std::max)(0, (std::min)(x, si.nMax - static_cast<int>(si.nPage) + 1));
	v.UpdateSlideScrollBars();
	Invalidate(FALSE);
}

BOOL COfficeSlideCanvas::OnMouseWheel(UINT nFlags, short zDelta, CPoint)
{
	COfficeView& v = *m_pView;
	if (nFlags & MK_CONTROL) { v.Zoom(zDelta > 0 ? 1 : -1); return TRUE; }
	CRect rc;
	GetClientRect(&rc);
	const CRect slide = v.SlideRect();
	if (slide.Height() > rc.Height() + 1)
	{
		// zoomed in: the wheel moves the slide; at its end, the next slide
		const int before = v.m_nSlideScrollY;
		OnVScroll(zDelta > 0 ? SB_LINEUP : SB_LINEDOWN, 0, nullptr);
		OnVScroll(zDelta > 0 ? SB_LINEUP : SB_LINEDOWN, 0, nullptr);
		if (v.m_nSlideScrollY != before) return TRUE;
	}
	v.m_nWheel += zDelta;
	while (v.m_nWheel >= WHEEL_DELTA) { v.m_nWheel -= WHEEL_DELTA; if (v.m_nSlide > 0) v.ShowSlide(v.m_nSlide - 1); }
	while (v.m_nWheel <= -WHEEL_DELTA) { v.m_nWheel += WHEEL_DELTA; if (v.m_pres && v.m_nSlide + 1 < static_cast<int>(v.m_pres->slides.size())) v.ShowSlide(v.m_nSlide + 1); }
	return TRUE;
}

void COfficeSlideCanvas::OnLButtonDown(UINT nFlags, CPoint pt)
{
	SetFocus();
	CWnd::OnLButtonDown(nFlags, pt);
}

void COfficeSlideCanvas::OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	COfficeView& v = *m_pView;
	if (!v.m_pres) return;
	const int last = static_cast<int>(v.m_pres->slides.size()) - 1;
	switch (nChar)
	{
	case VK_RIGHT: case VK_DOWN: case VK_NEXT: case VK_SPACE: case 'N': if (v.m_nSlide < last) v.ShowSlide(v.m_nSlide + 1); return;
	case VK_LEFT: case VK_UP: case VK_PRIOR: case VK_BACK: case 'P': if (v.m_nSlide > 0) v.ShowSlide(v.m_nSlide - 1); return;
	case VK_HOME: v.ShowSlide(0); return;
	case VK_END: v.ShowSlide(last); return;
	case VK_APPS: { CRect rc; GetClientRect(&rc); CPoint p = rc.CenterPoint(); ClientToScreen(&p); OnContextMenu(this, p); return; }
	case VK_F10: if (::GetKeyState(VK_SHIFT) & 0x8000) { OnKeyDown(VK_APPS, nRepCnt, nFlags); return; } break;
	}
	CWnd::OnKeyDown(nChar, nRepCnt, nFlags);
}

void COfficeSlideCanvas::OnContextMenu(CWnd*, CPoint pt)
{
	COfficeView& v = *m_pView;
	if (!v.m_pres) return;
	if (pt.x == -1 && pt.y == -1) { OnKeyDown(VK_APPS, 1, 0); return; }
	enum { CMD_COPY_TEXT = 1, CMD_COPY_PICTURE, CMD_FIND, CMD_PREVIOUS, CMD_NEXT, CMD_ZOOM_IN, CMD_ZOOM_OUT, CMD_FIT, CMD_THUMBNAILS, CMD_NOTES, CMD_INFO };
	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING | (v.m_slide ? 0 : MF_GRAYED), CMD_COPY_TEXT, Loc::T("office.copy_slide_text", L"&Copy Slide Text\tCtrl+C"));
	menu.AppendMenu(MF_STRING | (v.m_slideBitmap && v.m_nSlideBitmapIndex == v.m_nSlide ? 0 : MF_GRAYED), CMD_COPY_PICTURE, Loc::T("office.copy_slide_as_picture", L"Copy Slide as &Picture"));
	menu.AppendMenu(MF_STRING, CMD_FIND, Loc::T("office.find", L"&Find...\tCtrl+F"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (v.IsCommandEnabled(ID_OFFICE_SLIDE_PREVIOUS) ? 0 : MF_GRAYED), CMD_PREVIOUS, Loc::T("office.previous_slide", L"Pre&vious Slide\tPage Up"));
	menu.AppendMenu(MF_STRING | (v.IsCommandEnabled(ID_OFFICE_SLIDE_NEXT) ? 0 : MF_GRAYED), CMD_NEXT, Loc::T("office.next_slide", L"&Next Slide\tPage Down"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, CMD_ZOOM_IN, Loc::T("office.zoom_in", L"Zoom &In\tCtrl+Plus"));
	menu.AppendMenu(MF_STRING, CMD_ZOOM_OUT, Loc::T("office.zoom_out", L"Zoom O&ut\tCtrl+Minus"));
	menu.AppendMenu(MF_STRING | (v.m_slideZoom == 0 ? MF_CHECKED : 0), CMD_FIT, Loc::T("office.fit_slide", L"Fit &Slide"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (v.m_bThumbnails ? MF_CHECKED : 0), CMD_THUMBNAILS, Loc::T("office.slide_thumbnails_2", L"Slide &Thumbnails"));
	menu.AppendMenu(MF_STRING | (v.m_bNotes ? MF_CHECKED : 0), CMD_NOTES, Loc::T("office.speaker_notes_2", L"Speaker N&otes"));
	menu.AppendMenu(MF_STRING, CMD_INFO, Loc::T("office.document_information_2", L"Document &Information..."));
	const int cmd = static_cast<int>(menu.TrackPopupMenu(TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_LEFTALIGN, pt.x, pt.y, this));
	switch (cmd)
	{
	case CMD_COPY_TEXT: v.Execute(ID_OFFICE_COPY); break;
	case CMD_COPY_PICTURE: v.Execute(ID_OFFICE_COPY_PICTURE); break;
	case CMD_FIND: v.ShowFindBar(true); break;
	case CMD_PREVIOUS: v.Execute(ID_OFFICE_SLIDE_PREVIOUS); break;
	case CMD_NEXT: v.Execute(ID_OFFICE_SLIDE_NEXT); break;
	case CMD_ZOOM_IN: v.Execute(ID_OFFICE_ZOOM_IN); break;
	case CMD_ZOOM_OUT: v.Execute(ID_OFFICE_ZOOM_OUT); break;
	case CMD_FIT: v.Execute(ID_OFFICE_ZOOM_FIT); break;
	case CMD_THUMBNAILS: v.Execute(ID_OFFICE_THUMBNAILS); break;
	case CMD_NOTES: v.Execute(ID_OFFICE_NOTES); break;
	case CMD_INFO: v.Execute(ID_OFFICE_INFO); break;
	}
}

void COfficeSlideCanvas::OnTimer(UINT_PTR nIDEvent) { CWnd::OnTimer(nIDEvent); }

// ================================================================================================ thumbnails

BEGIN_MESSAGE_MAP(COfficeThumbnails, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_VSCROLL()
	ON_WM_MOUSEWHEEL()
	ON_WM_LBUTTONUP()
END_MESSAGE_MAP()

void COfficeThumbnails::Layout()
{
	m_rects.clear();
	const COfficeView& v = *m_pView;
	if (!v.m_pres || !GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	const int pad = static_cast<int>(10 * v.m_dpi), number = static_cast<int>(24 * v.m_dpi);
	const int w = (std::max)(static_cast<int>(40 * v.m_dpi), rc.Width() - number - 2 * pad);
	const double aspect = v.m_pres->widthEmu > 0 ? v.m_pres->heightEmu / v.m_pres->widthEmu : 0.5625;
	const int h = (std::max)(8, static_cast<int>(w * aspect + 0.5));
	int y = pad;
	m_rects.reserve(v.m_pres->slides.size());
	for (size_t i = 0; i < v.m_pres->slides.size(); ++i)
	{
		m_rects.push_back(CRect(number + pad, y, number + pad + w, y + h));
		y += h + pad + pad / 2;
	}
	UpdateScrollBar();
}

void COfficeThumbnails::UpdateScrollBar()
{
	CRect rc;
	GetClientRect(&rc);
	const int total = ListHeight();
	m_nScroll = (std::max)(0, (std::min)(m_nScroll, total - rc.Height()));
	SCROLLINFO si = { sizeof(si), SIF_ALL | SIF_DISABLENOSCROLL, 0, (std::max)(0, total - 1), static_cast<UINT>((std::max)(1, rc.Height())), m_nScroll, 0 };
	SetScrollInfo(SB_VERT, &si, TRUE);
}

void COfficeThumbnails::EnsureVisible(int nSlide)
{
	if (nSlide < 0 || nSlide >= static_cast<int>(m_rects.size())) return;
	CRect rc;
	GetClientRect(&rc);
	const CRect& r = m_rects[nSlide];
	const int pad = static_cast<int>(8 * m_pView->m_dpi);
	if (r.top - pad < m_nScroll) m_nScroll = r.top - pad;
	else if (r.bottom + pad > m_nScroll + rc.Height()) m_nScroll = r.bottom + pad - rc.Height();
	UpdateScrollBar();
	Invalidate(FALSE);
}

void COfficeThumbnails::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	const int nOld = m_rects.empty() ? 0 : m_rects[0].Width();
	Layout();
	if (!m_rects.empty() && nOld != m_rects[0].Width()) EnsureVisible(m_pView->m_nSlide);
	Invalidate(FALSE);
}

void COfficeThumbnails::OnPaint()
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
	m_pView->PaintThumbnails(dc, rc);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOld);
}

void COfficeThumbnails::OnVScroll(UINT nSBCode, UINT, CScrollBar*)
{
	CRect rc;
	GetClientRect(&rc);
	SCROLLINFO si = { sizeof(si), SIF_ALL };
	GetScrollInfo(SB_VERT, &si);
	const int step = m_rects.empty() ? 40 : m_rects[0].Height() / 2;
	switch (nSBCode)
	{
	case SB_LINEUP: m_nScroll -= step; break;
	case SB_LINEDOWN: m_nScroll += step; break;
	case SB_PAGEUP: m_nScroll -= rc.Height(); break;
	case SB_PAGEDOWN: m_nScroll += rc.Height(); break;
	case SB_TOP: m_nScroll = 0; break;
	case SB_BOTTOM: m_nScroll = ListHeight(); break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: m_nScroll = si.nTrackPos; break;
	default: return;
	}
	UpdateScrollBar();
	Invalidate(FALSE);
}

BOOL COfficeThumbnails::OnMouseWheel(UINT, short zDelta, CPoint)
{
	const int step = m_rects.empty() ? 40 : m_rects[0].Height();
	m_nScroll -= zDelta * step / WHEEL_DELTA;
	UpdateScrollBar();
	Invalidate(FALSE);
	return TRUE;
}

void COfficeThumbnails::OnLButtonUp(UINT, CPoint pt)
{
	const CPoint p(pt.x, pt.y + m_nScroll);
	for (size_t i = 0; i < m_rects.size(); ++i)
	{
		CRect r = m_rects[i];
		r.left = 0;
		r.InflateRect(0, static_cast<int>(4 * m_pView->m_dpi));
		if (!r.PtInRect(p)) continue;
		m_pView->ShowSlide(static_cast<int>(i));
		m_pView->m_canvas.SetFocus();
		return;
	}
}

// ================================================================================================ view

void COfficeView::ShowSlide(int nSlide)
{
	if (!m_pres || m_pres->slides.empty()) return;
	nSlide = (std::max)(0, (std::min)(nSlide, static_cast<int>(m_pres->slides.size()) - 1));
	if (nSlide != m_nSlide)
	{
		m_nSlideScrollX = m_nSlideScrollY = 0;
		m_bMessageBarClosed = false;
	}
	m_nSlide = nSlide;
	m_nSlideHighlightCurrent = -1;   // FindInSlides sets the current match after this
	if (m_nSlideBitmapIndex != nSlide) { m_slide.reset(); m_slideWarnings.clear(); m_editNotes.SetWindowText(_T("")); }
	// drawn on the next pass of the message loop (several slide changes in a row: only the last one is drawn)
	SetTimer(TIMER_SLIDE_RENDER, 1, nullptr);
	if (m_bThumbnails) m_thumbs.EnsureVisible(nSlide);
	UpdateSlideScrollBars();
	UpdateMessageBar();
	m_canvas.Invalidate(FALSE);
	m_thumbs.Invalidate(FALSE);
	m_toolbar.Invalidate(FALSE);
}

int COfficeView::SlideRenderWidth() const
{
	return (std::max)(16, (std::min)(MAX_RENDER_WIDTH, static_cast<int>(SlideRect().Width())));
}

CRect COfficeView::SlideRect() const
{
	CRect rc;
	if (m_canvas.GetSafeHwnd()) m_canvas.GetClientRect(&rc);
	if (!m_pres || rc.IsRectEmpty()) return CRect();
	const int margin = static_cast<int>(20 * m_dpi);
	const double aspect = m_pres->widthEmu > 0 ? m_pres->heightEmu / m_pres->widthEmu : 0.5625;
	double w;
	if (m_slideZoom > 0) w = m_pres->widthEmu / 914400.0 * 96 * m_dpi * m_slideZoom;
	else w = (std::min)(static_cast<double>(rc.Width() - 2 * margin), (rc.Height() - 2 * margin) / aspect);
	w = (std::max)(16.0, w);
	const int iw = static_cast<int>(w + 0.5), ih = static_cast<int>(w * aspect + 0.5);
	const int x = iw + 2 * margin <= rc.Width() ? (rc.Width() - iw) / 2 : margin - m_nSlideScrollX;
	const int y = ih + 2 * margin <= rc.Height() ? (rc.Height() - ih) / 2 : margin - m_nSlideScrollY;
	return CRect(x, y, x + iw, y + ih);
}

void COfficeView::UpdateSlideScrollBars()
{
	if (!m_canvas.GetSafeHwnd()) return;
	CRect rc;
	m_canvas.GetClientRect(&rc);
	const CRect slide = SlideRect();
	const int margin = static_cast<int>(20 * m_dpi);
	const int totalW = slide.Width() + 2 * margin, totalH = slide.Height() + 2 * margin;
	const bool bH = m_slideZoom > 0 && totalW > rc.Width(), bV = m_slideZoom > 0 && totalH > rc.Height();
	m_nSlideScrollX = bH ? (std::max)(0, (std::min)(m_nSlideScrollX, totalW - static_cast<int>(rc.Width()))) : 0;
	m_nSlideScrollY = bV ? (std::max)(0, (std::min)(m_nSlideScrollY, totalH - static_cast<int>(rc.Height()))) : 0;
	SCROLLINFO si = { sizeof(si), SIF_ALL, 0, totalW - 1, static_cast<UINT>((std::max)(1, rc.Width())), m_nSlideScrollX, 0 };
	m_canvas.ShowScrollBar(SB_HORZ, bH);
	if (bH) m_canvas.SetScrollInfo(SB_HORZ, &si, TRUE);
	si.nMax = totalH - 1;
	si.nPage = static_cast<UINT>((std::max)(1, rc.Height()));
	si.nPos = m_nSlideScrollY;
	m_canvas.ShowScrollBar(SB_VERT, bV);
	if (bV) m_canvas.SetScrollInfo(SB_VERT, &si, TRUE);
}

void COfficeView::SetSlideZoom(double zoom)
{
	m_slideZoom = zoom <= 0 ? 0 : (std::max)(0.25, (std::min)(4.0, zoom));
	UpdateSlideScrollBars();
	UpdateSlideScrollBars();   // a scroll bar shown or hidden changes the client size
	m_canvas.Invalidate(FALSE);
	m_toolbar.Invalidate(FALSE);
	SetTimer(TIMER_SLIDE_RENDER, 120, nullptr);
}

void COfficeView::RequestSlideImage()
{
	if (!m_pres || m_state != State::Ready) return;
	const unsigned id = ++*m_slideLatest;
	std::shared_ptr<OfficeViewer::Sink> sink = m_sink;
	std::shared_ptr<Presentation> pres = m_pres;
	std::shared_ptr<std::atomic<unsigned>> latest = m_slideLatest;
	Office::CancelFlag cancel = m_cancel;
	const unsigned generation = m_sink->generation;
	const int index = m_nSlide;
	RenderOptions options;
	options.width = SlideRenderWidth();
	options.highlight = S(m_strFind).empty() || !m_bFindBar ? std::wstring() : S(m_strFind);
	options.currentMatch = m_nSlideHighlightCurrent;
	m_strSlideHighlight = options.highlight;
	OfficeViewer::Submit([sink, pres, latest, cancel, generation, index, options, id]()
	{
		if (sink->closed || sink->generation != generation || latest->load() != id) return;   // an older request
		OfficeViewer::Result r;
		r.kind = OfficeViewer::ResultKind::SlideImage;
		r.generation = generation;
		const auto t0 = std::chrono::steady_clock::now();
		if (!RenderSlide(*pres, index, options, cancel, r)) return;
		r.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		r.query = options.highlight;
		sink->Deliver(std::move(r));
	}, true);
}

void COfficeView::OnSlideImage(OfficeViewer::Result& r)
{
	if (r.index != m_nSlide) return;   // the user went on meanwhile (its own request follows)
	m_slide = r.slide;
	if (r.bitmap)
	{
		m_slideBitmap = r.bitmap;
		m_nSlideBitmapIndex = r.index;
		m_nSlideBitmapWidth = r.width;
	}
	m_slideWarnings.clear();
	if (m_slide) for (const auto& w : m_slide->warnings) m_slideWarnings.push_back(w);
	for (const auto& w : r.warnings) if (std::find(m_slideWarnings.begin(), m_slideWarnings.end(), w) == m_slideWarnings.end()) m_slideWarnings.push_back(w);
	CString notes = m_slide ? W(m_slide->notes) : CString();
	notes.Replace(_T("\r\n"), _T("\n"));
	notes.Replace(_T("\n"), _T("\r\n"));
	m_editNotes.SetWindowText(notes.IsEmpty() ? CString(Loc::T("office.this_slide_has_no_speaker_notes", L"(This slide has no speaker notes.)")) : notes);
	// a thumbnail from the slide when there is none yet
	if (r.bitmap && !m_thumbCache.count(r.index) && m_bThumbnails) RequestThumbnail(r.index);
	UpdateMessageBar();
	m_canvas.Invalidate(FALSE);
	m_toolbar.Invalidate(FALSE);
}

void COfficeView::RequestThumbnail(int nSlide)
{
	if (!m_pres || m_thumbPending.count(nSlide) || m_thumbs.m_rects.empty()) return;
	m_thumbPending.insert(nSlide);
	std::shared_ptr<OfficeViewer::Sink> sink = m_sink;
	std::shared_ptr<Presentation> pres = m_pres;
	Office::CancelFlag cancel = m_cancel;
	const unsigned generation = m_sink->generation;
	RenderOptions options;
	options.width = (std::max)(16, (std::min)(1024, static_cast<int>(m_thumbs.m_rects[0].Width())));
	OfficeViewer::Submit([sink, pres, cancel, generation, nSlide, options]()
	{
		if (sink->closed || sink->generation != generation) return;
		OfficeViewer::Result r;
		r.kind = OfficeViewer::ResultKind::Thumbnail;
		r.generation = generation;
		if (!RenderSlide(*pres, nSlide, options, cancel, r)) return;
		r.slide.reset();   // the model is not kept for thumbnails
		sink->Deliver(std::move(r));
	}, false);
}

void COfficeView::OnThumbnail(OfficeViewer::Result& r)
{
	m_thumbPending.erase(r.index);
	if (!r.bitmap) return;
	auto it = m_thumbCache.find(r.index);
	if (it != m_thumbCache.end()) m_nThumbBytes -= BitmapBytes(it->second.bitmap.get());
	Thumb& t = m_thumbCache[r.index];
	t.bitmap = r.bitmap;
	t.use = ++m_nUse;
	m_nThumbBytes += BitmapBytes(r.bitmap.get());
	// bounded cache: the thumbnails seen least recently are dropped (drawn again when they come into view)
	const size_t limit = static_cast<size_t>((std::max)(16, (std::min)(1024, AppSettingMgr.m_nOfficeCacheMB))) * 1024 * 1024;
	while (m_nThumbBytes > limit && m_thumbCache.size() > 1)
	{
		auto victim = m_thumbCache.end();
		for (auto c = m_thumbCache.begin(); c != m_thumbCache.end(); ++c)
			if (c->first != m_nSlide && (victim == m_thumbCache.end() || c->second.use < victim->second.use)) victim = c;
		if (victim == m_thumbCache.end()) break;
		m_nThumbBytes -= BitmapBytes(victim->second.bitmap.get());
		m_thumbCache.erase(victim);
	}
	m_thumbs.Invalidate(FALSE);
	if (r.index == m_nSlide && m_nSlideBitmapIndex != m_nSlide) m_canvas.Invalidate(FALSE);
}

void COfficeView::PaintSlide(CDC& dc, const CRect& rcClient)
{
	dc.FillSolidRect(&rcClient, ViewerBackground());
	if (!m_pres) return;
	const CRect r = SlideRect();
	if (r.IsRectEmpty()) return;
	// shadow
	FillAlpha(dc, CRect(r.left + 2, r.top + 3, r.right + 3, r.bottom + 4), RGB(0, 0, 0), IsDark() ? 90 : 45);
	if (m_slideBitmap && m_nSlideBitmapIndex == m_nSlide) DrawBitmap(dc, *m_slideBitmap, r);
	else
	{
		auto t = m_thumbCache.find(m_nSlide);
		if (t != m_thumbCache.end() && t->second.bitmap) DrawBitmap(dc, *t->second.bitmap, r);   // until the slide is drawn
		else
		{
			dc.FillSolidRect(&r, RGB(255, 255, 255));
			dc.SetBkMode(TRANSPARENT);
			dc.SetTextColor(RGB(120, 120, 120));
			CFont* pOld = dc.SelectObject(&m_fontPanel);
			dc.DrawText(Loc::T("office.drawing_the_slide", L"Drawing the slide..."), CRect(r), DT_SINGLELINE | DT_CENTER | DT_VCENTER);
			dc.SelectObject(pOld);
		}
	}
	// marks over the slide: hidden slide
	if (m_slide && m_nSlideBitmapIndex == m_nSlide && m_slide->hidden)
	{
		CFont* pOld = dc.SelectObject(&m_fontPanel);
		const CString label = Loc::T("office.hidden_slide_not_shown_in_a_slide_show", L"Hidden slide (not shown in a slide show)");
		CSize size = dc.GetTextExtent(label);
		CRect box(r.left + 8, r.top + 8, r.left + 8 + size.cx + 16, r.top + 8 + size.cy + 8);
		FillAlpha(dc, box, RGB(0, 0, 0), 150);
		dc.SetBkMode(TRANSPARENT);
		dc.SetTextColor(RGB(255, 255, 255));
		dc.DrawText(label, box, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
		dc.SelectObject(pOld);
	}
}

void COfficeView::PaintThumbnails(CDC& dc, const CRect& rcClient)
{
	dc.FillSolidRect(&rcClient, BarBackground());
	dc.FillSolidRect(rcClient.right - 1, 0, 1, rcClient.Height(), BarLine());
	if (!m_pres) return;
	if (m_thumbs.m_rects.size() != m_pres->slides.size()) m_thumbs.Layout();
	const int scroll = m_thumbs.m_nScroll;
	CFont* pOld = dc.SelectObject(&m_findBar.m_font);
	dc.SetBkMode(TRANSPARENT);
	const int frame = (std::max)(2, static_cast<int>(2 * m_dpi + 0.5));
	int firstVisible = -1, lastVisible = -1;
	for (size_t i = 0; i < m_thumbs.m_rects.size(); ++i)
	{
		CRect r = m_thumbs.m_rects[i];
		r.OffsetRect(0, -scroll);
		if (r.bottom < 0) continue;
		if (r.top > rcClient.bottom) break;
		if (firstVisible < 0) firstVisible = static_cast<int>(i);
		lastVisible = static_cast<int>(i);
		const bool bCurrent = static_cast<int>(i) == m_nSlide;
		if (bCurrent) dc.FillSolidRect(r.left - frame - 1, r.top - frame - 1, r.Width() + 2 * frame + 2, r.Height() + 2 * frame + 2, Accent());
		auto t = m_thumbCache.find(static_cast<int>(i));
		if (t != m_thumbCache.end() && t->second.bitmap)
		{
			t->second.use = ++m_nUse;
			DrawBitmap(dc, *t->second.bitmap, r);
		}
		else dc.FillSolidRect(&r, AppTheme::Mix(THEME_COLOR(Surface), THEME_COLOR(Foreground), 8));   // not drawn yet
		if (!bCurrent) dc.Draw3dRect(&r, BarLine(), BarLine());
		// match count of a search
		CString number;
		number.Format(_T("%u"), static_cast<unsigned>(i + 1));
		dc.SetTextColor(bCurrent ? Accent() : BarSecondaryText());
		dc.DrawText(number, CRect(0, r.top, r.left - static_cast<int>(6 * m_dpi), r.top + static_cast<int>(20 * m_dpi)), DT_SINGLELINE | DT_RIGHT | DT_TOP);
		if (i < m_slideMatchCounts.size() && m_slideMatchCounts[i] > 0)
		{
			CRect dot(r.right - static_cast<int>(18 * m_dpi), r.top + 3, r.right - 3, r.top + static_cast<int>(16 * m_dpi));
			dc.FillSolidRect(&dot, RGB(255, 196, 0));
			dc.SetTextColor(RGB(0, 0, 0));
			CString n;
			n.Format(_T("%d"), (std::min)(99, m_slideMatchCounts[i]));
			dc.DrawText(n, dot, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
		}
	}
	dc.SelectObject(pOld);
	// thumbnails come into view: drawn now (and those just below, for scrolling)
	if (firstVisible >= 0)
	{
		const int count = lastVisible - firstVisible + 1;
		for (int i = firstVisible; i <= (std::min)(static_cast<int>(m_pres->slides.size()) - 1, lastVisible + count); ++i)
		{
			auto t = m_thumbCache.find(i);
			const bool bStale = t != m_thumbCache.end() && t->second.bitmap && abs(t->second.bitmap->width - m_thumbs.m_rects[0].Width()) > m_thumbs.m_rects[0].Width() / 4;
			if (t == m_thumbCache.end() || bStale) RequestThumbnail(i);
		}
	}
}

void COfficeView::CopySlidePicture()
{
	if (!m_slideBitmap || m_nSlideBitmapIndex != m_nSlide) return;
	const Office::Bitmap& b = *m_slideBitmap;
	const size_t bytes = static_cast<size_t>(b.width) * b.height * 4;
	HGLOBAL h = ::GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + bytes);
	if (!h) { Msg::Show("Office.Copy.Picture.Failed"); return; }
	BYTE* p = static_cast<BYTE*>(::GlobalLock(h));
	if (!p) { ::GlobalFree(h); Msg::Show("Office.Copy.Picture.Failed"); return; }
	BITMAPINFOHEADER* bi = reinterpret_cast<BITMAPINFOHEADER*>(p);
	ZeroMemory(bi, sizeof(*bi));
	bi->biSize = sizeof(*bi);
	bi->biWidth = b.width;
	bi->biHeight = b.height;   // bottom-up
	bi->biPlanes = 1;
	bi->biBitCount = 32;
	bi->biCompression = BI_RGB;
	BYTE* dst = p + sizeof(*bi);
	for (int y = 0; y < b.height; ++y)
	{
		const uint8_t* s = b.pixels.data() + static_cast<size_t>(b.height - 1 - y) * b.width * 4;
		BYTE* d = dst + static_cast<size_t>(y) * b.width * 4;
		for (int x = 0; x < b.width; ++x, s += 4, d += 4)
		{
			// premultiplied over white
			const int inv = 255 - s[3];
			d[0] = static_cast<BYTE>((std::min)(255, s[0] + inv));
			d[1] = static_cast<BYTE>((std::min)(255, s[1] + inv));
			d[2] = static_cast<BYTE>((std::min)(255, s[2] + inv));
			d[3] = 255;
		}
	}
	::GlobalUnlock(h);
	bool ok = false;
	if (::OpenClipboard(m_hWnd))
	{
		::EmptyClipboard();
		ok = ::SetClipboardData(CF_DIB, h) != nullptr;
		::CloseClipboard();
	}
	if (!ok) { ::GlobalFree(h); Msg::Show("Office.Copy.Picture.Failed"); }
}

void COfficeView::FindInSlides(int nDirection)
{
	if (!m_pres) return;
	const std::wstring query = S(m_strFind);
	if (nDirection == 0)
	{
		const unsigned id = ++*m_searchLatest;
		m_slideMatchCounts.clear();
		m_nMatchCurrent = 0;
		if (query.empty())
		{
			m_nMatchCount = 0;
			UpdateFindStatus();
			m_thumbs.Invalidate(FALSE);
			RequestSlideImage();
			return;
		}
		m_nMatchCount = -1;   // searching
		UpdateFindStatus();
		std::shared_ptr<OfficeViewer::Sink> sink = m_sink;
		std::shared_ptr<Presentation> pres = m_pres;
		std::shared_ptr<std::atomic<unsigned>> latest = m_searchLatest;
		Office::CancelFlag cancel = m_cancel;
		const unsigned generation = m_sink->generation;
		OfficeViewer::Submit([sink, pres, latest, cancel, generation, query, id]()
		{
			OfficeViewer::Result r;
			r.kind = OfficeViewer::ResultKind::SearchSlides;
			r.generation = generation;
			r.query = query;
			r.matches = 2;   // after the search: the first match from the current slide
			r.counts.assign(pres->slides.size(), 0);
			for (size_t i = 0; i < pres->slides.size(); ++i)
			{
				if (sink->closed || sink->generation != generation || latest->load() != id) return;   // a newer search
				Slide slide;
				Office::Status st;
				if (LoadSlide(*pres, i, cancel, slide, st)) r.counts[i] = CountMatches(slide, query);
			}
			sink->Deliver(std::move(r));
		}, false);
		return;
	}
	int total = 0;
	for (int n : m_slideMatchCounts) total += n;
	m_nMatchCount = total;
	if (total == 0) { m_nMatchCurrent = 0; UpdateFindStatus(); m_thumbs.Invalidate(FALSE); RequestSlideImage(); return; }
	int g = 0;   // 0-based index of the match among all slides
	if (nDirection == 2)
	{
		int before = 0;
		for (int i = 0; i < m_nSlide && i < static_cast<int>(m_slideMatchCounts.size()); ++i) before += m_slideMatchCounts[i];
		g = before < total ? before : 0;   // the first match on or after the current slide, else the first one
	}
	else if (nDirection > 0) g = m_nMatchCurrent % total;
	else g = m_nMatchCurrent <= 1 ? total - 1 : m_nMatchCurrent - 2;
	int slide = 0, local = g;
	while (slide < static_cast<int>(m_slideMatchCounts.size()) && local >= m_slideMatchCounts[slide]) local -= m_slideMatchCounts[slide++];
	m_nMatchCurrent = g + 1;
	if (slide != m_nSlide) ShowSlide(slide);
	m_nSlideHighlightCurrent = local;
	m_canvas.Invalidate(FALSE);
	SetTimer(TIMER_SLIDE_RENDER, 1, nullptr);
	m_thumbs.Invalidate(FALSE);
	UpdateFindStatus();
}
