/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Office document tab: worker thread, toolbar, find bar, message bar, loading and error panels, commands,
// Document Information, file monitoring. The parts of each kind are in OfficeViewWord/Excel/Slides.cpp.

#include "stdafx.h"
#include "ResourceText.h"
#include "LanguageUI.h"
#include "VirtualFile.h"
#include "Messages.h"
#include "Log.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "OfficeDoc.h"
#include "OfficeView.h"
#include "OfficeViewCommon.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "TemporarySettings.h"
#include "IconManager.h"
#include "AppTheme.h"
#include "DialogBase.h"

#include <condition_variable>
#include <thread>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using namespace OfficeViewCommon;

// ================================================================================================ worker

namespace OfficeViewer
{
	namespace
	{
		struct Worker
		{
			std::mutex mutex;
			std::condition_variable wake;
			std::deque<std::function<void()>> urgent, normal;
			std::thread thread;
			std::thread::id id;
			bool stop = false;
			bool started = false;
			std::unique_ptr<Office::Slides::Renderer> renderer;   // worker thread only (Direct2D factories are per thread)

			void Run()
			{
				// COM for WIC, Direct2D and XmlLite (multithreaded apartment: no window, no message loop)
				::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
				for (;;)
				{
					std::function<void()> task;
					{
						std::unique_lock<std::mutex> lock(mutex);
						wake.wait(lock, [this] { return stop || !urgent.empty() || !normal.empty(); });
						if (stop) break;
						std::deque<std::function<void()>>& q = urgent.empty() ? normal : urgent;
						task = std::move(q.front());
						q.pop_front();
					}
					try { task(); }
					catch (const std::bad_alloc&) {}   // the task reported nothing: its view shows no result for it
				}
				renderer.reset();   // before COM is released
				::CoUninitialize();
			}
		};

		Worker& TheWorker()
		{
			static Worker* w = new Worker();   // kept until exit (Shutdown joins the thread)
			return *w;
		}
	}

	void Submit(std::function<void()> task, bool bUrgent)
	{
		Worker& w = TheWorker();
		std::lock_guard<std::mutex> lock(w.mutex);
		if (w.stop) return;
		if (!w.started)
		{
			w.started = true;
			w.thread = std::thread([&w] { w.Run(); });
			w.id = w.thread.get_id();
		}
		// thumbnails and searches queue behind the visible content; the urgent queue is small
		(bUrgent ? w.urgent : w.normal).push_back(std::move(task));
		w.wake.notify_one();
	}

	void Shutdown()
	{
		Worker& w = TheWorker();
		{
			std::lock_guard<std::mutex> lock(w.mutex);
			w.stop = true;
			w.urgent.clear();
			w.normal.clear();
		}
		w.wake.notify_all();
		if (w.thread.joinable()) w.thread.join();
	}

	bool IsWorkerThread() { return std::this_thread::get_id() == TheWorker().id; }

	Office::Slides::Renderer& ThreadRenderer()
	{
		Worker& w = TheWorker();
		ASSERT(IsWorkerThread());
		if (!w.renderer) w.renderer.reset(new Office::Slides::Renderer());
		return *w.renderer;
	}

	void Sink::Deliver(Result&& r)
	{
		if (closed) return;
		std::lock_guard<std::mutex> lock(mutex);
		if (closed) return;
		results.push_back(std::move(r));
		if (!posted && hWnd)
		{
			posted = true;
			::PostMessage(hWnd, WM_OFFICE_RESULTS, 0, 0);
		}
	}
}

// ================================================================================================ helpers

namespace OfficeViewCommon
{
	bool IsDark() { return ThemeMgr.IsDark(); }
	// the viewer's own parts (bars, headers, tabs) take their colors from the theme; the document keeps its own
	COLORREF BarBackground() { return THEME_COLOR(ToolbarBackground); }
	COLORREF BarText() { return THEME_COLOR(Foreground); }
	COLORREF BarSecondaryText() { return THEME_COLOR(ForegroundSecondary); }
	COLORREF BarHot() { return THEME_COLOR(ToolbarHover); }
	COLORREF BarChecked() { return THEME_COLOR(ToolbarChecked); }
	COLORREF BarLine() { return THEME_COLOR(ToolbarSeparator); }
	COLORREF ViewerBackground() { return THEME_COLOR(MdiBackground); }
	COLORREF NoticeBackground() { return AppTheme::Mix(THEME_COLOR(Surface), THEME_COLOR(Warning), IsDark() ? 28 : 22); }
	COLORREF NoticeText() { return THEME_COLOR(Foreground); }
	COLORREF Accent() { return THEME_COLOR(Accent); }
	COLORREF InputBack() { return THEME_COLOR(InputBackground); }
	COLORREF InputText() { return THEME_COLOR(InputForeground); }
	COLORREF ReadOnlyInputBack() { return AppTheme::Mix(THEME_COLOR(InputBackground), THEME_COLOR(ToolbarBackground), 50); }

	HBRUSH InputBrush(CDC* pDC, UINT nCtlColor, CWnd* pWnd)
	{
		// edit boxes of the viewer (find, address, formula, notes): editable ones as inputs, read-only ones set back
		static CBrush edit, readOnly;
		static COLORREF lastEdit = CLR_INVALID, lastReadOnly = CLR_INVALID;
		if (lastEdit != InputBack()) { edit.DeleteObject(); edit.CreateSolidBrush(InputBack()); lastEdit = InputBack(); }
		if (lastReadOnly != ReadOnlyInputBack()) { readOnly.DeleteObject(); readOnly.CreateSolidBrush(ReadOnlyInputBack()); lastReadOnly = ReadOnlyInputBack(); }
		const bool bEdit = nCtlColor == CTLCOLOR_EDIT;
		pDC->SetTextColor(pWnd && !pWnd->IsWindowEnabled() ? BarSecondaryText() : InputText());
		pDC->SetBkColor(bEdit ? InputBack() : ReadOnlyInputBack());
		return bEdit ? edit : readOnly;
	}

	CString W(const std::wstring& s) { return CString(s.c_str(), static_cast<int>(s.size())); }
	std::wstring S(const CString& s) { return std::wstring(s.GetString(), s.GetLength()); }

	std::wstring TakeString(LPWSTR p)
	{
		std::wstring s = p ? p : L"";
		if (p) ::CoTaskMemFree(p);
		return s;
	}

	bool StartsWith(const std::wstring& s, const wchar_t* prefix)
	{
		const size_t n = wcslen(prefix);
		return s.size() >= n && _wcsnicmp(s.c_str(), prefix, n) == 0;
	}

	CString Thousands(unsigned long long n)
	{
		CString s;
		s.Format(_T("%llu"), n);
		for (int i = s.GetLength() - 3; i > 0; i -= 3) s.Insert(i, _T(','));
		return s;
	}

	CString SizeText(unsigned long long bytes)
	{
		CString s;
		if (bytes >= 1024ull * 1024 * 1024) s = (Loc::Decimal(bytes / (1024.0 * 1024 * 1024), 1) + L" GB").c_str();
		else if (bytes >= 1024ull * 1024) s = (Loc::Decimal(bytes / (1024.0 * 1024), 1) + L" MB").c_str();
		else if (bytes >= 1024) s = (Loc::Decimal(bytes / 1024.0, 1) + L" KB").c_str();
		else s = Loc::F("office.bytes", L"{1} bytes", bytes);
		return s;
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

	void DrawBitmap(CDC& dc, const Office::Bitmap& b, const CRect& dest)
	{
		if (b.Empty() || dest.IsRectEmpty()) return;
		BITMAPINFO bi = {};
		bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
		bi.bmiHeader.biWidth = b.width;
		bi.bmiHeader.biHeight = -b.height;
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		const int old = dc.SetStretchBltMode(dest.Width() == b.width && dest.Height() == b.height ? COLORONCOLOR : HALFTONE);
		::SetBrushOrgEx(dc.GetSafeHdc(), 0, 0, nullptr);
		::StretchDIBits(dc.GetSafeHdc(), dest.left, dest.top, dest.Width(), dest.Height(), 0, 0, b.width, b.height, b.pixels.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
		dc.SetStretchBltMode(old);
	}

	bool IsWebAddress(const std::wstring& a)
	{
		return StartsWith(a, L"https://") || StartsWith(a, L"http://") || StartsWith(a, L"mailto:");
	}
}

// ================================================================================================ toolbar

BEGIN_MESSAGE_MAP(COfficeToolbar, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSELEAVE()
	ON_WM_LBUTTONUP()
	ON_WM_SIZE()
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &COfficeToolbar::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT COfficeToolbar::OnLanguageChanged(WPARAM, LPARAM)
{
	LanguageUI::RetextItems(m_items);
	Relayout();
	return 0;
}

void COfficeToolbar::Build(Office::Kind kind)
{
	m_items.clear();
	m_items.push_back({ ID_OFFICE_FIND, "search.find", nullptr, Loc::T("office.find_ctrl_f", L"Find (Ctrl+F)"), 0 });
	m_items.push_back({ ID_OFFICE_FIND_PREVIOUS, "media.previous", nullptr, Loc::T("office.previous_match_shift_f3", L"Previous Match (Shift+F3)"), 0 });
	m_items.push_back({ ID_OFFICE_FIND_NEXT, "media.next", nullptr, Loc::T("office.next_match_f3", L"Next Match (F3)"), 0 });
	m_items.push_back({ 0, nullptr, nullptr, nullptr, 1 });
	m_items.push_back({ ID_OFFICE_COPY, nullptr, Loc::T("common.copy", L"Copy"), Loc::T("office.copy_ctrl_c", L"Copy (Ctrl+C)"), 3 });
	if (kind == Office::Kind::Excel) m_items.push_back({ ID_OFFICE_GOTO, nullptr, Loc::T("office.go_to_button", L"Go To"), Loc::T("office.go_to_cell_ctrl_g", L"Go To Cell (Ctrl+G)"), 3 });
	if (kind == Office::Kind::PowerPoint)
	{
		m_items.push_back({ 0, nullptr, nullptr, nullptr, 1 });
		m_items.push_back({ ID_OFFICE_SLIDE_FIRST, "nav.first", nullptr, Loc::T("office.first_slide_home", L"First Slide (Home)"), 0 });
		m_items.push_back({ ID_OFFICE_SLIDE_PREVIOUS, "media.previous", nullptr, Loc::T("office.previous_slide_page_up", L"Previous Slide (Page Up)"), 0 });
		m_items.push_back({ ID_OFFICE_SLIDE_NEXT, "media.next", nullptr, Loc::T("office.next_slide_page_down", L"Next Slide (Page Down)"), 0 });
		m_items.push_back({ ID_OFFICE_SLIDE_LAST, "nav.last", nullptr, Loc::T("office.last_slide_end", L"Last Slide (End)"), 0 });
		m_items.push_back({ ID_OFFICE_THUMBNAILS, "view.bookmarks", nullptr, Loc::T("office.slide_thumbnails", L"Slide Thumbnails"), 0 });
		m_items.push_back({ ID_OFFICE_NOTES, nullptr, Loc::T("office.notes", L"Notes"), Loc::T("office.speaker_notes", L"Speaker Notes"), 3 });
	}
	m_items.push_back({ 0, nullptr, nullptr, nullptr, 1 });
	m_items.push_back({ ID_OFFICE_ZOOM_OUT, "view.zoomOut", nullptr, Loc::T("office.zoom_out_ctrl_minus", L"Zoom Out (Ctrl+Minus)"), 0 });
	m_items.push_back({ ID_OFFICE_ZOOM_RESET, nullptr, nullptr, Loc::T("office.actual_size_ctrl_0", L"Actual Size (Ctrl+0)"), 2 });
	m_items.push_back({ ID_OFFICE_ZOOM_IN, "view.zoomIn", nullptr, Loc::T("office.zoom_in_ctrl_plus", L"Zoom In (Ctrl+Plus)"), 0 });
	m_items.push_back({ ID_OFFICE_ZOOM_FIT, "view.zoomFit", nullptr, kind == Office::Kind::PowerPoint ? Loc::T("office.fit_slide_2", L"Fit Slide") : Loc::T("office.fit_width", L"Fit Width"), 0 });
	m_items.push_back({ 0, nullptr, nullptr, nullptr, 1 });
	m_items.push_back({ ID_OFFICE_RELOAD, "file.reload", nullptr, Loc::T("office.reload_f5", L"Reload (F5)"), 0 });
	m_items.push_back({ ID_OFFICE_INFO, nullptr, Loc::T("office.info", L"Info"), Loc::T("office.document_information", L"Document Information"), 3 });
	if (!m_font.GetSafeHandle()) m_font.CreatePointFont(90, _T("Segoe UI"));
	if (!m_tips.GetSafeHwnd()) m_tips.Create(this, TTS_ALWAYSTIP);
	Relayout();
}

void COfficeToolbar::Relayout()
{
	if (!GetSafeHwnd()) return;
	CClientDC dc(this);
	CFont* pOld = dc.SelectObject(&m_font);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	m_nHeight = static_cast<int>(34 * k);
	const int button = static_cast<int>(28 * k);
	const int top = (m_nHeight - button) / 2;
	int x = static_cast<int>(6 * k);
	for (UINT_PTR id : m_tipIds) m_tips.DelTool(this, id);
	m_tipIds.clear();
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		Item& item = m_items[i];
		int w = button;
		if (item.nKind == 1) w = static_cast<int>(9 * k);
		else if (item.nKind == 2) w = dc.GetTextExtent(_T("400%")).cx + static_cast<int>(14 * k);
		else if (item.szText) w = dc.GetTextExtent(item.szText).cx + static_cast<int>(16 * k);
		item.rect = CRect(x, top, x + w, top + button);
		if (item.szTip && m_tips.GetSafeHwnd())
		{
			m_tips.AddTool(this, item.szTip, item.rect, static_cast<UINT_PTR>(i + 1));
			m_tipIds.push_back(static_cast<UINT_PTR>(i + 1));
		}
		x += w + static_cast<int>(2 * k);
	}
	dc.SelectObject(pOld);
	Invalidate(FALSE);
}

void COfficeToolbar::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	Invalidate(FALSE);
}

BOOL COfficeToolbar::PreTranslateMessage(MSG* pMsg)
{
	if (m_tips.GetSafeHwnd()) m_tips.RelayEvent(pMsg);
	return CWnd::PreTranslateMessage(pMsg);
}

void COfficeToolbar::OnPaint()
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
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int iconPx = static_cast<int>(20 * k);
	int right = 0;
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		const Item& item = m_items[i];
		right = (std::max)(right, static_cast<int>(item.rect.right));
		if (item.nKind == 1)
		{
			dc.FillSolidRect(item.rect.CenterPoint().x, item.rect.top + 4, 1, item.rect.Height() - 8, BarLine());
			continue;
		}
		const bool bEnabled = m_pView && m_pView->IsCommandEnabled(item.nID);
		const bool bChecked = m_pView && m_pView->IsCommandChecked(item.nID);
		const bool bHot = static_cast<int>(i) == m_nHot && bEnabled;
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
		dc.SetTextColor(bEnabled ? BarText() : BarSecondaryText());
		if (item.nKind == 2)
		{
			CString s;
			s.Format(_T("%d%%"), m_pView ? m_pView->ZoomPercent() : 100);
			dc.DrawText(s, CRect(item.rect), DT_SINGLELINE | DT_VCENTER | DT_CENTER);
			continue;
		}
		if (item.szIcon)
		{
			HICON hIcon = IconMgr.GetIcon(item.szIcon, iconPx, bChecked ? BarChecked() : (bHot ? BarHot() : BarBackground()));
			if (hIcon)
			{
				const int ix = item.rect.CenterPoint().x - iconPx / 2, iy = item.rect.CenterPoint().y - iconPx / 2;
				if (bEnabled) ::DrawIconEx(dc.GetSafeHdc(), ix, iy, hIcon, iconPx, iconPx, 0, nullptr, DI_NORMAL);
				else
				{
					// disabled: the icon faded into the bar (an embossed icon is invisible on a dark bar)
					CDC mem;
					mem.CreateCompatibleDC(&dc);
					CBitmap bmp;
					bmp.CreateCompatibleBitmap(&dc, iconPx, iconPx);
					CBitmap* pOldBmp = mem.SelectObject(&bmp);
					mem.FillSolidRect(0, 0, iconPx, iconPx, BarBackground());
					::DrawIconEx(mem.GetSafeHdc(), 0, 0, hIcon, iconPx, iconPx, 0, nullptr, DI_NORMAL);
					BLENDFUNCTION bf = { AC_SRC_OVER, 0, 90, 0 };
					::AlphaBlend(dc.GetSafeHdc(), ix, iy, iconPx, iconPx, mem.GetSafeHdc(), 0, 0, iconPx, iconPx, bf);
					mem.SelectObject(pOldBmp);
				}
			}
		}
		else if (item.szText) dc.DrawText(item.szText, CRect(item.rect), DT_SINGLELINE | DT_VCENTER | DT_CENTER);
	}
	if (!m_strStatus.IsEmpty())
	{
		CRect rcText(right + static_cast<int>(12 * k), 0, rc.right - static_cast<int>(10 * k), rc.bottom);
		dc.SetTextColor(BarSecondaryText());
		dc.DrawText(m_strStatus, rcText, DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_END_ELLIPSIS | DT_NOPREFIX);
	}
	dc.SelectObject(pOldFont);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOldBmp);
}

void COfficeToolbar::OnMouseMove(UINT nFlags, CPoint pt)
{
	int nHot = -1;
	for (size_t i = 0; i < m_items.size(); ++i) if (m_items[i].nKind != 1 && m_items[i].rect.PtInRect(pt)) nHot = static_cast<int>(i);
	if (nHot != m_nHot)
	{
		m_nHot = nHot;
		Invalidate(FALSE);
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
		::TrackMouseEvent(&tme);
	}
	CWnd::OnMouseMove(nFlags, pt);
}

void COfficeToolbar::OnMouseLeave()
{
	m_nHot = -1;
	Invalidate(FALSE);
}

void COfficeToolbar::OnLButtonUp(UINT nFlags, CPoint pt)
{
	for (const Item& item : m_items)
	{
		if (item.nKind == 1 || !item.rect.PtInRect(pt)) continue;
		if (m_pView && m_pView->IsCommandEnabled(item.nID)) m_pView->Execute(item.nID);
		break;
	}
	CWnd::OnLButtonUp(nFlags, pt);
}

// ================================================================================================ find bar

namespace { enum { IDC_FIND_EDIT = 101, IDC_FIND_PREV, IDC_FIND_NEXT, IDC_FIND_CLOSE, IDC_FIND_STATUS, IDC_CANCEL_BUTTON, IDC_RETRY_BUTTON }; }

BEGIN_MESSAGE_MAP(COfficeFindBar, CWnd)
	ON_WM_PAINT()
	ON_WM_SIZE()
	ON_WM_CTLCOLOR()
END_MESSAGE_MAP()

void COfficeFindBar::Relayout()
{
	if (!m_edit.GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	CClientDC dc(this);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int pad = static_cast<int>(6 * k), h = rc.Height() - 2 * pad, b = static_cast<int>(28 * k), status = static_cast<int>(96 * k);
	int x = rc.right - pad - b;
	m_close.MoveWindow(x, pad, b, h);
	x -= b + 2;
	m_next.MoveWindow(x, pad, b, h);
	x -= b + 2;
	m_prev.MoveWindow(x, pad, b, h);
	x -= status + 4;
	m_status.MoveWindow(x, pad + static_cast<int>(4 * k), status, h - static_cast<int>(4 * k));
	m_edit.MoveWindow(pad, pad, (std::max)(40, x - 2 * pad), h);
}

void COfficeFindBar::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	Relayout();
}

void COfficeFindBar::OnPaint()
{
	CPaintDC dc(this);
	CRect rc;
	GetClientRect(&rc);
	dc.FillSolidRect(&rc, BarBackground());
	dc.Draw3dRect(&rc, BarLine(), BarLine());
}

HBRUSH COfficeFindBar::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	static CBrush brush;
	static COLORREF last = CLR_INVALID;
	if (nCtlColor == CTLCOLOR_STATIC)
	{
		if (last != BarBackground()) { brush.DeleteObject(); brush.CreateSolidBrush(BarBackground()); last = BarBackground(); }
		if (!(pWnd && pWnd->IsKindOf(RUNTIME_CLASS(CEdit))))
		{
			pDC->SetBkColor(BarBackground());
			pDC->SetTextColor(BarText());
			return brush;
		}
	}
	if (nCtlColor == CTLCOLOR_EDIT || nCtlColor == CTLCOLOR_STATIC) return InputBrush(pDC, nCtlColor, pWnd);
	return CWnd::OnCtlColor(pDC, pWnd, nCtlColor);
}

BOOL COfficeFindBar::OnCommand(WPARAM wParam, LPARAM lParam)
{
	switch (LOWORD(wParam))
	{
	case IDC_FIND_PREV: m_pView->Execute(ID_OFFICE_FIND_PREVIOUS); return TRUE;
	case IDC_FIND_NEXT: m_pView->Execute(ID_OFFICE_FIND_NEXT); return TRUE;
	case IDC_FIND_CLOSE: m_pView->ShowFindBar(false); return TRUE;
	case IDC_FIND_EDIT:
		if (HIWORD(wParam) == EN_CHANGE)
		{
			// a new search after a short pause (large workbooks and presentations search on the worker)
			m_pView->SetTimer(OfficeViewCommon::TIMER_FIND, 300, nullptr);
			return TRUE;
		}
		break;
	}
	return CWnd::OnCommand(wParam, lParam);
}

// ================================================================================================ message bar

BEGIN_MESSAGE_MAP(COfficeMessageBar, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_LBUTTONUP()
	ON_WM_SETCURSOR()
END_MESSAGE_MAP()

void COfficeMessageBar::OnPaint()
{
	CPaintDC dc(this);
	CRect rc;
	GetClientRect(&rc);
	dc.FillSolidRect(&rc, NoticeBackground());
	dc.FillSolidRect(rc.left, rc.bottom - 1, rc.Width(), 1, BarLine());
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	CFont* pOld = dc.SelectObject(&m_font);
	dc.SetBkMode(TRANSPARENT);
	dc.SetTextColor(NoticeText());
	m_rcClose = CRect(rc.right - static_cast<int>(28 * k), rc.top, rc.right - static_cast<int>(4 * k), rc.bottom);
	CRect rcText(rc.left + static_cast<int>(10 * k), rc.top, m_rcClose.left - static_cast<int>(6 * k), rc.bottom);
	dc.DrawText(Loc::F("office.details", L"{1}   Details...", m_strText), rcText, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS | DT_NOPREFIX);
	dc.DrawText(_T("✕"), m_rcClose, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
	dc.SelectObject(pOld);
}

void COfficeMessageBar::OnLButtonUp(UINT nFlags, CPoint pt)
{
	if (m_rcClose.PtInRect(pt))
	{
		m_pView->m_bMessageBarClosed = true;
		m_pView->UpdateMessageBar();
	}
	else m_pView->ShowInformation();
	CWnd::OnLButtonUp(nFlags, pt);
}

BOOL COfficeMessageBar::OnSetCursor(CWnd*, UINT, UINT)
{
	::SetCursor(::LoadCursor(nullptr, IDC_HAND));
	return TRUE;
}

// ================================================================================================ information dialog

namespace
{
	class COfficeInfoDlg : public CDlgBase
	{
	public:
		COfficeInfoDlg(const CString& strText) : CDlgBase(IDD_OFFICE_INFO), m_strText(strText) {}
	protected:
		virtual BOOL OnInitDialog()
		{
			CDlgBase::OnInitDialog();
			CString text = m_strText;
			text.Replace(_T("\r\n"), _T("\n"));
			text.Replace(_T("\n"), _T("\r\n"));
			SetDlgItemText(IDC_OFFICE_INFO_TEXT, text);
			GetDlgItem(IDOK)->SetFocus();
			return FALSE;
		}
		virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam)
		{
			if (LOWORD(wParam) == IDC_OFFICE_INFO_COPY)
			{
				OfficeViewCommon::CopyToClipboard(m_hWnd, m_strText);
				return TRUE;
			}
			return CDlgBase::OnCommand(wParam, lParam);
		}
		CString m_strText;
	};
}

namespace OfficeViewCommon
{
	bool CopyToClipboard(HWND hOwner, const CString& strText)
	{
		if (!::OpenClipboard(hOwner)) return false;
		::EmptyClipboard();
		const size_t bytes = (static_cast<size_t>(strText.GetLength()) + 1) * sizeof(wchar_t);
		HGLOBAL h = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
		bool ok = false;
		if (h)
		{
			if (void* p = ::GlobalLock(h))
			{
				memcpy(p, strText.GetString(), bytes);
				::GlobalUnlock(h);
				ok = ::SetClipboardData(CF_UNICODETEXT, h) != nullptr;
			}
			if (!ok) ::GlobalFree(h);
		}
		::CloseClipboard();
		return ok;
	}
}

// ================================================================================================ view

// for the tests (tests/office/app_test.py), also in Release builds: "VinaText.Test.Office". The queries read the
// state of the tab; the actions are the viewer's own commands. Nothing reads or writes the clipboard or the file.
static const UINT WM_TEST_OFFICE = ::RegisterWindowMessage(_T("VinaText.Test.Office"));

namespace
{
	class COfficeProbeCmdUI : public CCmdUI
	{
	public:
		BOOL m_bEnabled = FALSE;
		virtual void Enable(BOOL bOn = TRUE) override { m_bEnabled = bOn; m_bEnableChanged = TRUE; }
		virtual void SetCheck(int) override {}
		virtual void SetRadio(BOOL) override {}
		virtual void SetText(LPCTSTR) override {}
	};
}


IMPLEMENT_DYNCREATE(COfficeView, CViewBase)

BEGIN_MESSAGE_MAP(COfficeView, CViewBase)
	ON_WM_CREATE()
	ON_WM_DESTROY()
	ON_WM_SIZE()
	ON_WM_SETFOCUS()
	ON_WM_ERASEBKGND()
	ON_WM_PAINT()
	ON_WM_TIMER()
	ON_WM_CTLCOLOR()
	ON_MESSAGE(OfficeViewer::WM_OFFICE_RESULTS, &COfficeView::OnWorkerResults)
	ON_MESSAGE(OfficeViewCommon::WM_OFFICE_OPEN_LINKS, &COfficeView::OnOpenLinks)
	ON_MESSAGE(OfficeViewCommon::WM_OFFICE_KEY_COMMAND, &COfficeView::OnKeyCommand)
	ON_MESSAGE(OfficeViewCommon::WM_OFFICE_APP_KEY, &COfficeView::OnAppKey)
	ON_REGISTERED_MESSAGE(WM_TEST_OFFICE, &COfficeView::OnTestQuery)
	ON_BN_CLICKED(IDC_CANCEL_BUTTON, &COfficeView::OnCancelButton)
	ON_BN_CLICKED(IDC_RETRY_BUTTON, &COfficeView::OnRetryButton)
	// read-only: nothing can be saved, edited, replaced, undone or printed
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE, &COfficeView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_AS, &COfficeView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_A_COPY_AS, &COfficeView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT_PREVIEW, &COfficeView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT, &COfficeView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CUT, &COfficeView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PASTE, &COfficeView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PASTE_SPECIAL, &COfficeView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CLEAR, &COfficeView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CLEAR_ALL, &COfficeView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REPLACE, &COfficeView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_UNDO, &COfficeView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REDO, &COfficeView::OnDisableUpdate)
	ON_COMMAND(ID_EDIT_CUT, &COfficeView::OnEditCopy)          // Ctrl+X in a read-only document copies (nothing is removed)
	ON_COMMAND(ID_EDIT_COPY, &COfficeView::OnEditCopy)
	ON_UPDATE_COMMAND_UI(ID_EDIT_COPY, &COfficeView::OnUpdateEditCopy)
	ON_COMMAND(ID_EDIT_SELECT_ALL, &COfficeView::OnEditSelectAll)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SELECT_ALL, &COfficeView::OnUpdateEnabled)
	ON_COMMAND(ID_QUICK_SEARCH, &COfficeView::OnQuickSearch)
	ON_UPDATE_COMMAND_UI(ID_QUICK_SEARCH, &COfficeView::OnUpdateEnabled)
	ON_COMMAND_EX(ID_VIEW_ZOOM_IN, &COfficeView::OnViewZoom)
	ON_COMMAND_EX(ID_VIEW_ZOOM_OUT, &COfficeView::OnViewZoom)
	ON_COMMAND_EX(ID_VIEW_ZOOM_RESET, &COfficeView::OnViewZoom)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_IN, &COfficeView::OnUpdateEnabled)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_OUT, &COfficeView::OnUpdateEnabled)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_RESET, &COfficeView::OnUpdateEnabled)
	ON_COMMAND_RANGE(ID_OFFICE_FIRST_COMMAND, ID_OFFICE_LAST_COMMAND, &COfficeView::OnCommandRange)
	ON_UPDATE_COMMAND_UI_RANGE(ID_OFFICE_FIRST_COMMAND, ID_OFFICE_LAST_COMMAND, &COfficeView::OnUpdateCommandRange)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_ENCODING, &COfficeView::OnUpdateIndicatorEncoding)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CURRENT_LANGUAGE, &COfficeView::OnUpdateIndicatorLanguage)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CARET_INFO, &COfficeView::OnUpdateIndicatorCaret)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_MATCHEDS, &COfficeView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_MODE, &COfficeView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_INDENTATION, &COfficeView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_EOL, &COfficeView::OnUpdateIndicatorEmpty)
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &COfficeView::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT COfficeView::OnLanguageChanged(WPARAM, LPARAM)
{
	m_toolbar.SetStatus(StatusSummary());
	UpdateMessageBar();
	RecalcLayout();
	return 0;
}

#ifdef _DEBUG
void COfficeView::AssertValid() const { CViewBase::AssertValid(); }
void COfficeView::Dump(CDumpContext& dc) const { CViewBase::Dump(dc); }
#endif

COfficeView::COfficeView() : m_alive(std::make_shared<bool>(true)) {}

COfficeView::~COfficeView()
{
	ClearFonts();
}

COfficeDoc* COfficeView::GetOfficeDocument() const { return dynamic_cast<COfficeDoc*>(m_pDocument); }

int COfficeView::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CViewBase::OnCreate(lpCreateStruct) == -1) return -1;
	ModifyStyle(0, WS_CLIPCHILDREN);
	CClientDC dc(this);
	m_dpi = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	m_bDark = IsDark();
	m_sink = std::make_shared<OfficeViewer::Sink>();
	m_sink->hWnd = m_hWnd;
	m_fontPanel.CreatePointFont(100, _T("Segoe UI"));

	m_toolbar.m_pView = this;
	m_toolbar.Create(AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(nullptr, IDC_ARROW)), _T("OfficeToolbar"), WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, CRect(0, 0, 10, 10), this, 1);
	m_messageBar.m_pView = this;
	m_messageBar.Create(AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), _T("OfficeMessage"), WS_CHILD, CRect(0, 0, 10, 10), this, 2);
	m_messageBar.m_font.CreatePointFont(90, _T("Segoe UI"));

	m_findBar.m_pView = this;
	m_findBar.Create(AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), _T("OfficeFind"), WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, CRect(0, 0, 10, 10), this, 3);
	m_findBar.m_font.CreatePointFont(90, _T("Segoe UI"));
	m_findBar.m_edit.CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), _T(""), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, CRect(0, 0, 10, 10), &m_findBar, IDC_FIND_EDIT);
	m_findBar.m_edit.SetCueBanner(Loc::T("office.find_in_document", L"Find in document"));
	m_findBar.m_status.Create(_T(""), WS_CHILD | WS_VISIBLE | SS_CENTER, CRect(0, 0, 10, 10), &m_findBar, IDC_FIND_STATUS);
	m_findBar.m_prev.Create(_T("↑"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), &m_findBar, IDC_FIND_PREV);
	m_findBar.m_next.Create(_T("↓"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), &m_findBar, IDC_FIND_NEXT);
	m_findBar.m_close.Create(_T("✕"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), &m_findBar, IDC_FIND_CLOSE);
	for (CWnd* pWnd : { static_cast<CWnd*>(&m_findBar.m_edit), static_cast<CWnd*>(&m_findBar.m_status), static_cast<CWnd*>(&m_findBar.m_prev),
		static_cast<CWnd*>(&m_findBar.m_next), static_cast<CWnd*>(&m_findBar.m_close) }) pWnd->SetFont(&m_findBar.m_font);

	m_btnCancel.Create(Loc::T("common.cancel", L"Cancel"), WS_CHILD | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDC_CANCEL_BUTTON);
	m_btnRetry.Create(Loc::T("common.try_again", L"Try Again"), WS_CHILD | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDC_RETRY_BUTTON);
	m_btnCancel.SetFont(&m_fontPanel);
	m_btnRetry.SetFont(&m_fontPanel);

	// the parts of every kind are created now; only those of the document's kind are shown
	m_grid.m_pView = this;
	m_grid.CreateEx(0, AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(nullptr, IDC_ARROW)), _T("OfficeGrid"), WS_CHILD | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP | WS_CLIPSIBLINGS, CRect(0, 0, 10, 10), this, 10);
	m_tabs.m_pView = this;
	m_tabs.Create(AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), _T("OfficeSheets"), WS_CHILD, CRect(0, 0, 10, 10), this, 11);
	m_tabs.m_font.CreatePointFont(90, _T("Segoe UI"));
	LOGFONT lf = {};
	m_tabs.m_font.GetLogFont(&lf);
	lf.lfItalic = TRUE;
	m_tabs.m_fontItalic.CreateFontIndirect(&lf);
	m_fontFormula.CreatePointFont(95, _T("Segoe UI"));
	m_editAddress.CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), _T(""), WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL | ES_CENTER, CRect(0, 0, 10, 10), this, 12);
	m_editFormula.CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), _T(""), WS_CHILD | ES_AUTOHSCROLL | ES_READONLY, CRect(0, 0, 10, 10), this, 13);
	m_staticFx.Create(_T("fx"), WS_CHILD | SS_CENTER | SS_CENTERIMAGE, CRect(0, 0, 10, 10), this, 14);
	m_staticNote.Create(_T(""), WS_CHILD | SS_LEFTNOWORDWRAP | SS_CENTERIMAGE | SS_ENDELLIPSIS | SS_NOPREFIX, CRect(0, 0, 10, 10), this, 15);
	for (CWnd* pWnd : { static_cast<CWnd*>(&m_editAddress), static_cast<CWnd*>(&m_editFormula), static_cast<CWnd*>(&m_staticFx), static_cast<CWnd*>(&m_staticNote) }) pWnd->SetFont(&m_fontFormula);
	m_editAddress.SetCueBanner(_T("A1"));
	m_canvas.m_pView = this;
	m_canvas.CreateEx(0, AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(nullptr, IDC_ARROW)), _T("OfficeSlide"), WS_CHILD | WS_TABSTOP | WS_CLIPSIBLINGS, CRect(0, 0, 10, 10), this, 20);
	m_thumbs.m_pView = this;
	m_thumbs.CreateEx(0, AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), _T("OfficeThumbs"), WS_CHILD | WS_VSCROLL, CRect(0, 0, 10, 10), this, 21);
	m_editNotes.CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), _T(""), WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, CRect(0, 0, 10, 10), this, 22);
	m_editNotes.SetFont(&m_fontFormula);

	m_bFormulaBar = AppSettingMgr.m_bOfficeShowFormulaBar != FALSE;
	m_bGridLines = AppSettingMgr.m_bOfficeShowGridLines != FALSE;
	m_bThumbnails = AppSettingMgr.m_bOfficeShowThumbnails != FALSE;
	m_bNotes = AppSettingMgr.m_bOfficeShowNotes != FALSE;
	m_wordZoom = (std::max)(50, (std::min)(300, AppSettingMgr.m_nOfficeWordZoom)) / 100.0;
	m_excelZoom = (std::max)(50, (std::min)(400, AppSettingMgr.m_nOfficeExcelZoom)) / 100.0;
	m_nThumbWidth = static_cast<int>(200 * m_dpi);
	return 0;
}

void COfficeView::OnDestroy()
{
	if (m_cancel) m_cancel->store(true);
	if (m_sink) { m_sink->closed = true; ++m_sink->generation; }
	m_alive.reset();   // WebView2 callbacks still on their way see the view is gone
	CloseBrowser();
	m_sheets.clear();
	m_sheet.reset();
	m_book.reset();
	m_pres.reset();
	m_word.reset();
	m_package.reset();
	m_thumbCache.clear();
	CViewBase::OnDestroy();
}

void COfficeView::OnInitialUpdate()
{
	if (m_package)
	{
		// the frame calls OnInitialUpdate again for "Reload"
		ReloadDocument(true);
		return;
	}
	CViewBase::OnInitialUpdate();
	StartLoad();
}

void COfficeView::UpdatePreviewFileContent()
{
	StartLoad();
}

void COfficeView::ReloadDocument(bool bInteractive)
{
	COfficeDoc* pDoc = GetOfficeDocument();
	if (!pDoc) return;
	// on failure the previous content stays (and the next check tries again: the program writing the file may not be done)
	if (pDoc->Load(pDoc->GetPathName(), bInteractive ? TRUE : FALSE)) StartLoad();
}

void COfficeView::StartLoad()
{
	COfficeDoc* pDoc = GetOfficeDocument();
	if (!pDoc || !pDoc->GetPackage()) return;
	const bool bReload = m_package != nullptr;
	const int nKeepSheet = m_nSheet, nKeepSlide = m_nSlide;
	const uint32_t nKeepRow = m_selRow, nKeepCol = m_selCol;
	if (m_cancel) m_cancel->store(true);
	m_cancel = std::make_shared<std::atomic<bool>>(false);
	const unsigned generation = ++m_sink->generation;
	m_package = pDoc->GetPackage();
	m_kind = m_package->MainKind();
	m_state = State::Loading;
	m_failure = Office::Status();
	m_warnings.clear();
	m_props.reset();
	m_word.reset();
	m_book.reset();
	m_sheet.reset();
	m_sheets.clear();
	m_sheetPending.clear();
	m_pres.reset();
	m_slide.reset();
	m_slideBitmap.reset();
	m_nSlideBitmapIndex = -1;
	m_thumbCache.clear();
	m_thumbPending.clear();
	m_nThumbBytes = 0;
	m_slideMatchCounts.clear();
	m_cellMatches.clear();
	m_nMatchCount = m_nMatchCurrent = 0;
	m_bPageLoaded = false;
	m_nLoadStart = ::GetTickCount64();
	if (!bReload) { m_nSheet = 0; m_nSlide = 0; m_selRow = m_selCol = m_anchorRow = m_anchorCol = 0; m_nScrollX = m_nScrollY = 0; }
	m_bKeepSelection = bReload;
	m_bPendingSelect = false;
	m_toolbar.Build(m_kind);
	UpdateFileLastWriteTime(pDoc->GetPathName());
	RecalcLayout();
	Invalidate();

	std::shared_ptr<OfficeViewer::Sink> sink = m_sink;
	std::shared_ptr<Office::Package> package = m_package;
	Office::CancelFlag cancel = m_cancel;
	const Office::Kind kind = m_kind;
	const std::wstring title = S(CString(::PathFindFileName(pDoc->GetPathName())));
	OfficeViewer::Submit([sink, package, cancel, kind, generation, nKeepSheet, nKeepSlide, bReload]()
	{
		if (sink->closed || sink->generation != generation) return;
		OfficeViewer::Result r;
		r.kind = OfficeViewer::ResultKind::Loaded;
		r.generation = generation;
		const auto t0 = std::chrono::steady_clock::now();
		r.props = std::make_shared<Office::Properties>(Office::ReadProperties(*package));
		switch (kind)
		{
		case Office::Kind::Word:
		{
			auto doc = std::make_shared<Office::Word::Document>();
			if (Office::Word::Convert(*package, cancel, *doc, r.status)) r.word = doc;
			break;
		}
		case Office::Kind::Excel:
		{
			auto book = std::make_shared<Office::Excel::Workbook>();
			if (Office::Excel::LoadWorkbook(package, cancel, *book, r.status))
			{
				r.book = book;
				// the sheet shown first: the one that was shown (reload), else the workbook's active sheet
				int index = bReload ? nKeepSheet : book->activeSheet;
				if (index < 0 || index >= static_cast<int>(book->sheets.size())) index = 0;
				auto sheet = std::make_shared<Office::Excel::Sheet>();
				Office::Status ss;
				r.index = index;
				if (Office::Excel::LoadSheet(*book, index, cancel, *sheet, ss)) r.sheet = sheet;
				else if (ss.error == Office::Error::Cancelled) r.status = ss;
				else
				{
					// shown empty, with a notice (and not asked again)
					r.sheet = std::make_shared<Office::Excel::Sheet>();
					r.warnings.push_back(Loc::F("office.the_sheet_could_not_be_read", L"The sheet \"{1}\" could not be read: {2}", book->sheets[index].name, ss.detail));
				}
			}
			break;
		}
		case Office::Kind::PowerPoint:
		{
			auto pres = std::make_shared<Office::Slides::Presentation>();
			if (Office::Slides::LoadPresentation(package, cancel, *pres, r.status))
			{
				r.pres = pres;
				r.index = bReload ? (std::min)(nKeepSlide, static_cast<int>(pres->slides.size()) - 1) : 0;
				if (r.index < 0) r.index = 0;
			}
			break;
		}
		default:
			r.status.Set(Office::Error::WrongKind, Loc::T("office.the_file_is_not_a_word_excel_or_powerpoint_2", L"The file is not a Word, Excel or PowerPoint document."));
			break;
		}
		r.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		sink->Deliver(std::move(r));
	}, true);
	(void)title;
	(void)nKeepRow;
	(void)nKeepCol;
}

LRESULT COfficeView::OnWorkerResults(WPARAM, LPARAM)
{
	ApplyResults();
	return 0;
}

void COfficeView::ApplyResults()
{
	std::vector<OfficeViewer::Result> results;
	{
		std::lock_guard<std::mutex> lock(m_sink->mutex);
		results.swap(m_sink->results);
		m_sink->posted = false;
	}
	for (OfficeViewer::Result& r : results)
	{
		if (r.generation != m_sink->generation) continue;   // an older document
		switch (r.kind)
		{
		case OfficeViewer::ResultKind::Loaded: OnLoaded(r); break;
		case OfficeViewer::ResultKind::Sheet: OnSheetLoaded(r); break;
		case OfficeViewer::ResultKind::SlideImage: OnSlideImage(r); break;
		case OfficeViewer::ResultKind::Thumbnail: OnThumbnail(r); break;
		case OfficeViewer::ResultKind::Media: OnMedia(r); break;
		case OfficeViewer::ResultKind::SearchSheet:
			if (r.query == S(m_strFind) && r.index == m_nSheet)
			{
				m_cellMatches.swap(r.cells);
				m_nMatchCount = static_cast<int>(m_cellMatches.size());
				m_nMatchCurrent = 0;
				Find(r.matches);   // the direction asked when the search started
			}
			break;
		case OfficeViewer::ResultKind::SearchSlides:
			if (r.query == S(m_strFind))
			{
				m_slideMatchCounts.swap(r.counts);
				m_nMatchCount = 0;
				for (int n : m_slideMatchCounts) m_nMatchCount += n;
				m_nMatchCurrent = 0;
				FindInSlides(r.matches);
			}
			break;
		}
	}
}

void COfficeView::OnLoaded(OfficeViewer::Result& r)
{
	m_dLoadMs = r.milliseconds;
	m_props = r.props;
	if (!r.status.Ok())
	{
		if (r.status.error == Office::Error::Cancelled) { m_state = State::Cancelled; m_failure = r.status; }
		else ShowFailure(r.status);
		RecalcLayout();
		Invalidate();
		return;
	}
	m_state = State::Ready;
	m_warnings = r.warnings;
	COfficeDoc* pDoc = GetOfficeDocument();
	if (m_package && m_package->HasSignature()) m_warnings.push_back(Loc::T("office.the_document_is_digitally_signed_the_viewer", L"The document is digitally signed. The viewer does not check the signature."));
	if (m_package && m_package->SuspiciousEntries() > 0) m_warnings.push_back(Loc::T("office.the_file_contains_entries_with_unsafe_names", L"The file contains entries with unsafe names. They were ignored."));
	if (pDoc && pDoc->FileSize() > static_cast<unsigned long long>((std::max)(1, AppSettingMgr.m_nOfficeLargeFileMB)) * 1024 * 1024)
		m_warnings.push_back(Loc::F("office.this_is_a_large_file_some_actions_can_take", L"This is a large file ({1}): some actions can take a moment.", S(SizeText(pDoc->FileSize()))));
	switch (m_kind)
	{
	case Office::Kind::Word:
		m_word = r.word;
		for (const auto& w : m_word->warnings) m_warnings.push_back(w);
		NavigateWord();
		break;
	case Office::Kind::Excel:
	{
		m_book = r.book;
		for (const auto& w : m_book->warnings) m_warnings.push_back(w);
		if (r.sheet) m_sheets.push_front({ r.index, r.sheet });
		m_nSheet = -1;   // ShowSheet: a new sheet (the selection stays on reload: m_bKeepSelection)
		ShowSheet(r.index);
		break;
	}
	case Office::Kind::PowerPoint:
		m_pres = r.pres;
		for (const auto& w : m_pres->warnings) m_warnings.push_back(w);
		m_thumbs.Layout();
		ShowSlide(r.index);
		break;
	default: break;
	}
	m_toolbar.SetStatus(StatusSummary());
	UpdateMessageBar();
	RecalcLayout();
	Invalidate();
	if (!TemporarySettings.m_bIsReloadByPreviewMode)
	{
		// no path, title or author in the log (the log can be shared in bug reports)
		Log::Writef(Log::Level::Info, Log::Component::Office, _T("%s opened in %.0f ms (%s, %u parts, %s)."), Office::KindName(m_kind), r.milliseconds,
			pDoc ? SizeText(pDoc->FileSize()).GetString() : _T("?"), static_cast<unsigned>(m_package ? m_package->PartNames().size() : 0), StatusSummary().GetString());
	}
	if (m_bFindBar && !m_strFind.IsEmpty()) Find(0);
}

void COfficeView::ShowFailure(const Office::Status& st)
{
	m_state = State::Failed;
	m_failure = st;
	Log::Writef(Log::Level::Warning, Log::Component::Office, _T("%s could not be shown (error %d)."), Office::KindName(m_kind), static_cast<int>(st.error));
	CloseBrowser();
}

CString COfficeView::StatusSummary() const
{
	CString s;
	switch (m_kind)
	{
	case Office::Kind::Word:
		if (m_word) s = Loc::F("office.words_read_only", L"{1} words \x00B7 read-only", Thousands(static_cast<unsigned long long>(m_word->words)).GetString());
		break;
	case Office::Kind::Excel:
		if (m_book) s = Loc::F("office.sheets_read_only", L"{1} {1|sheet|sheets} \x00B7 read-only", static_cast<int>(m_book->sheets.size()));
		break;
	case Office::Kind::PowerPoint:
		if (m_pres) s = Loc::F("office.slides_read_only", L"{1} {1|slide|slides} \x00B7 read-only", static_cast<int>(m_pres->slides.size()));
		break;
	default: break;
	}
	return s;
}

void COfficeView::UpdateMessageBar()
{
	const std::vector<std::wstring> notices = Notices();
	const bool bShow = m_state == State::Ready && !notices.empty() && !m_bMessageBarClosed;
	if (bShow)
	{
		CString s;
		if (notices.size() == 1) s = W(notices[0]);
		else s = Loc::F("office.and_more_notices", L"{1} (and {2} more notices)", W(notices[0]).GetString(), static_cast<int>(notices.size()) - 1);
		m_messageBar.m_strText = s;
	}
	if (bShow != m_bMessageBar)
	{
		m_bMessageBar = bShow;
		RecalcLayout();
	}
	if (m_messageBar.GetSafeHwnd()) m_messageBar.Invalidate(FALSE);
}

// ------------------------------------------------------------------------------------------------ layout

void COfficeView::RecalcLayout()
{
	if (!m_toolbar.GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	int y = 0;
	m_toolbar.MoveWindow(0, 0, rc.Width(), m_toolbar.m_nHeight);
	y += m_toolbar.m_nHeight;
	if (m_bMessageBar)
	{
		const int h = static_cast<int>(26 * m_dpi);
		m_messageBar.MoveWindow(0, y, rc.Width(), h);
		m_messageBar.ShowWindow(SW_SHOW);
		y += h;
	}
	else m_messageBar.ShowWindow(SW_HIDE);
	m_rcContent = CRect(0, y, rc.right, rc.bottom);
	const bool bReady = m_state == State::Ready;
	const bool bWord = bReady && m_kind == Office::Kind::Word;
	const bool bExcel = bReady && m_kind == Office::Kind::Excel;
	const bool bSlides = bReady && m_kind == Office::Kind::PowerPoint;

	// Excel: formula bar, grid, sheet tabs
	if (bExcel)
	{
		int top = y;
		if (m_bFormulaBar)
		{
			const int h = static_cast<int>(28 * m_dpi), pad = static_cast<int>(3 * m_dpi);
			const int addrW = static_cast<int>(96 * m_dpi), fxW = static_cast<int>(28 * m_dpi);
			const int noteW = m_staticNote.GetWindowTextLength() > 0 ? (std::min)(static_cast<int>(320 * m_dpi), rc.Width() / 3) : 0;
			m_editAddress.MoveWindow(pad, top + pad, addrW, h - 2 * pad);
			m_staticFx.MoveWindow(pad + addrW, top + pad, fxW, h - 2 * pad);
			m_editFormula.MoveWindow(pad + addrW + fxW, top + pad, (std::max)(40, rc.Width() - addrW - fxW - noteW - 3 * pad), h - 2 * pad);
			m_staticNote.MoveWindow(rc.Width() - noteW - pad, top + pad, noteW, h - 2 * pad);
			for (CWnd* p : { static_cast<CWnd*>(&m_editAddress), static_cast<CWnd*>(&m_staticFx), static_cast<CWnd*>(&m_editFormula) }) p->ShowWindow(SW_SHOW);
			m_staticNote.ShowWindow(noteW > 0 ? SW_SHOW : SW_HIDE);
			top += h;
		}
		else for (CWnd* p : { static_cast<CWnd*>(&m_editAddress), static_cast<CWnd*>(&m_staticFx), static_cast<CWnd*>(&m_editFormula), static_cast<CWnd*>(&m_staticNote) }) p->ShowWindow(SW_HIDE);
		const int tabsH = static_cast<int>(26 * m_dpi);
		m_grid.MoveWindow(0, top, rc.Width(), (std::max)(0, static_cast<int>(rc.bottom) - top - tabsH));
		m_tabs.MoveWindow(0, rc.bottom - tabsH, rc.Width(), tabsH);
		m_grid.ShowWindow(SW_SHOW);
		m_tabs.ShowWindow(SW_SHOW);
	}
	else
	{
		for (CWnd* p : { static_cast<CWnd*>(&m_grid), static_cast<CWnd*>(&m_tabs), static_cast<CWnd*>(&m_editAddress), static_cast<CWnd*>(&m_staticFx),
			static_cast<CWnd*>(&m_editFormula), static_cast<CWnd*>(&m_staticNote) }) p->ShowWindow(SW_HIDE);
	}

	// PowerPoint: thumbnails, slide, notes
	if (bSlides)
	{
		int left = 0;
		if (m_bThumbnails)
		{
			m_nThumbWidth = (std::max)(static_cast<int>(120 * m_dpi), (std::min)(m_nThumbWidth, rc.Width() / 3));
			m_thumbs.MoveWindow(0, y, m_nThumbWidth, (std::max)(0, static_cast<int>(rc.bottom) - y));
			m_thumbs.ShowWindow(SW_SHOW);
			left = m_nThumbWidth + 1;
		}
		else m_thumbs.ShowWindow(SW_HIDE);
		int bottom = rc.bottom;
		if (m_bNotes)
		{
			const int h = (std::max)(static_cast<int>(80 * m_dpi), static_cast<int>((rc.bottom - y) / 5));
			m_editNotes.MoveWindow(left, rc.bottom - h, rc.Width() - left, h);
			m_editNotes.ShowWindow(SW_SHOW);
			bottom -= h;
		}
		else m_editNotes.ShowWindow(SW_HIDE);
		m_canvas.MoveWindow(left, y, (std::max)(0, rc.Width() - left), (std::max)(0, bottom - y));
		m_canvas.ShowWindow(SW_SHOW);
	}
	else for (CWnd* p : { static_cast<CWnd*>(&m_canvas), static_cast<CWnd*>(&m_thumbs), static_cast<CWnd*>(&m_editNotes) }) p->ShowWindow(SW_HIDE);

	// Word: the browser covers the content area
	if (m_controller)
	{
		RECT bounds = m_rcContent;
		m_controller->put_Bounds(bounds);
		m_controller->put_IsVisible(bWord && !m_bBrowserFailed ? TRUE : FALSE);
	}

	// loading and error panels
	const int bw = static_cast<int>(110 * m_dpi), bh = static_cast<int>(30 * m_dpi);
	const CPoint c = m_rcContent.CenterPoint();
	const bool bLoading = m_state == State::Loading;
	const bool bFailed = m_state == State::Failed || m_state == State::Cancelled || (bWord && m_bBrowserFailed);
	m_btnCancel.MoveWindow(c.x - bw / 2, c.y + static_cast<int>(24 * m_dpi), bw, bh);
	m_btnCancel.ShowWindow(bLoading ? SW_SHOW : SW_HIDE);
	m_btnRetry.MoveWindow(c.x - bw / 2, c.y + static_cast<int>(40 * m_dpi), bw, bh);
	m_btnRetry.ShowWindow(bFailed ? SW_SHOW : SW_HIDE);

	if (m_bFindBar)
	{
		const int w = (std::min)(static_cast<int>(440 * m_dpi), rc.Width() - 24), h = static_cast<int>(36 * m_dpi);
		m_findBar.SetWindowPos(&CWnd::wndTop, rc.right - w - static_cast<int>(20 * m_dpi), y + static_cast<int>(6 * m_dpi), w, h, SWP_SHOWWINDOW);
	}
	else m_findBar.ShowWindow(SW_HIDE);
	Invalidate(FALSE);
}

void COfficeView::OnSize(UINT nType, int cx, int cy)
{
	CViewBase::OnSize(nType, cx, cy);
	RecalcLayout();
}

BOOL COfficeView::OnEraseBkgnd(CDC*) { return TRUE; }

COLORREF COfficeView::ContentBackground() const { return ViewerBackground(); }

void COfficeView::OnPaint()
{
	CPaintDC dc(this);
	if (m_bDark != IsDark())
	{
		// the theme changed: the page around the document follows it
		m_bDark = IsDark();
		if (m_kind == Office::Kind::Word && m_word && m_webview) NavigateWord();
	}
	CRect rc;
	GetClientRect(&rc);
	CRect content = m_rcContent;
	dc.FillSolidRect(&content, ContentBackground());
	PaintPanel(dc);
}

void COfficeView::PaintPanel(CDC& dc)
{
	CString title, detail;
	const bool bWord = m_kind == Office::Kind::Word;
	if (m_state == State::Loading)
	{
		title = m_kind == Office::Kind::Excel ? Loc::T("office.opening_the_excel_workbook", L"Opening the Excel workbook...") : m_kind == Office::Kind::PowerPoint ? Loc::T("office.opening_the_powerpoint_presentation", L"Opening the PowerPoint presentation...") : Loc::T("office.opening_the_word_document", L"Opening the Word document...");
		detail = Loc::T("office.the_document_is_read_in_the_background_you", L"The document is read in the background. You can keep working in other tabs.");
	}
	else if (m_state == State::Cancelled)
	{
		title = Loc::T("office.opening_was_cancelled", L"Opening was cancelled");
		detail = Loc::T("office.choose_try_again_to_read_the_document", L"Choose Try Again to read the document.");
	}
	else if (m_state == State::Failed)
	{
		title = m_kind == Office::Kind::Excel ? Loc::T("office.this_excel_workbook_cannot_be_shown", L"This Excel workbook cannot be shown") : m_kind == Office::Kind::PowerPoint ? Loc::T("office.this_powerpoint_presentation_cannot_be_shown", L"This PowerPoint presentation cannot be shown") : Loc::T("office.this_word_document_cannot_be_shown", L"This Word document cannot be shown");
		detail = W(m_failure.detail);
	}
	else if (bWord && m_bBrowserFailed)
	{
		title = Loc::T("office.word_documents_need_microsoft_edge_webview2", L"Word documents need Microsoft Edge WebView2");
		CString code;
		code = Loc::F("office.webview2_could_not_start_0x_install_or_repair", L"WebView2 could not start (0x{1}). Install or repair the WebView2 Runtime from Microsoft, then choose Try Again.", AfxCStringFormat(_T("%08X"), static_cast<unsigned>(m_hrBrowser)));
		detail = code;
	}
	else if (bWord && !m_bPageLoaded)
	{
		title = Loc::T("office.preparing_the_page", L"Preparing the page...");
	}
	else return;
	CFont* pOld = dc.SelectObject(&m_fontPanel);
	dc.SetBkMode(TRANSPARENT);
	const CPoint c = m_rcContent.CenterPoint();
	const int w = (std::min)(m_rcContent.Width() - 40, static_cast<int>(620 * m_dpi));
	CRect rcTitle(c.x - w / 2, c.y - static_cast<int>(70 * m_dpi), c.x + w / 2, c.y - static_cast<int>(40 * m_dpi));
	dc.SetTextColor(BarText());
	dc.DrawText(title, rcTitle, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
	CRect rcDetail(c.x - w / 2, c.y - static_cast<int>(34 * m_dpi), c.x + w / 2, c.y + static_cast<int>(36 * m_dpi));
	dc.SetTextColor(BarSecondaryText());
	dc.DrawText(detail, rcDetail, DT_CENTER | DT_WORDBREAK | ResourceText::WrapFlag(detail) | DT_NOPREFIX | DT_END_ELLIPSIS);
	dc.SelectObject(pOld);
}

HBRUSH COfficeView::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	if (nCtlColor == CTLCOLOR_STATIC && (pWnd == &m_staticFx || pWnd == &m_staticNote))
	{
		static CBrush brush;
		static COLORREF last = CLR_INVALID;
		if (last != BarBackground()) { brush.DeleteObject(); brush.CreateSolidBrush(BarBackground()); last = BarBackground(); }
		pDC->SetBkColor(BarBackground());
		pDC->SetTextColor(pWnd == &m_staticNote ? THEME_COLOR(Error) : BarSecondaryText());
		return brush;
	}
	if (pWnd == &m_editAddress || pWnd == &m_editFormula || pWnd == &m_editNotes) return InputBrush(pDC, nCtlColor, pWnd);
	return CViewBase::OnCtlColor(pDC, pWnd, nCtlColor);
}

void COfficeView::OnCancelButton()
{
	if (m_state != State::Loading) return;
	if (m_cancel) m_cancel->store(true);
	++m_sink->generation;
	m_state = State::Cancelled;
	m_failure.detail = Loc::T("common.cancelled", L"Cancelled.");
	RecalcLayout();
	Invalidate();
}

void COfficeView::OnRetryButton()
{
	if (m_kind == Office::Kind::Word && m_bBrowserFailed && m_state == State::Ready)
	{
		CloseBrowser();
		m_bBrowserFailed = false;
		CreateBrowser();
		RecalcLayout();
		return;
	}
	ReloadDocument(true);
}

void COfficeView::OnSetFocus(CWnd* pOldWnd)
{
	CViewBase::OnSetFocus(pOldWnd);
	if (m_state == State::Ready)
	{
		if (m_kind == Office::Kind::Excel && m_grid.GetSafeHwnd()) m_grid.SetFocus();
		else if (m_kind == Office::Kind::PowerPoint && m_canvas.GetSafeHwnd()) m_canvas.SetFocus();
		else if (m_kind == Office::Kind::Word && m_controller) m_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
	}
	if (!m_bIsWatchFileProcessing) WatchFileSystemState();
}

void COfficeView::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == TIMER_FIND)
	{
		KillTimer(TIMER_FIND);
		CString s;
		m_findBar.m_edit.GetWindowText(s);
		if (s != m_strFind) { m_strFind = s; Find(0); }
		return;
	}
	if (nIDEvent == TIMER_SLIDE_RENDER)
	{
		KillTimer(TIMER_SLIDE_RENDER);
		RequestSlideImage();
		return;
	}
	CViewBase::OnTimer(nIDEvent);
}

// ------------------------------------------------------------------------------------------------ find

void COfficeView::ShowFindBar(bool bShow)
{
	m_bFindBar = bShow;
	RecalcLayout();
	if (bShow)
	{
		m_findBar.m_edit.SetFocus();
		m_findBar.m_edit.SetSel(0, -1);
	}
	else
	{
		m_strFind.Empty();
		m_nMatchCount = m_nMatchCurrent = 0;
		m_cellMatches.clear();
		m_slideMatchCounts.clear();
		if (m_kind == Office::Kind::Word) RunScript(SCRIPT_CLEAR_FIND);
		if (m_kind == Office::Kind::PowerPoint) { m_strSlideHighlight.clear(); RequestSlideImage(); }
		if (m_kind == Office::Kind::Excel) m_grid.Invalidate(FALSE);
		OnSetFocus(nullptr);
	}
}

void COfficeView::Find(int nDirection)
{
	if (m_state != State::Ready) { UpdateFindStatus(); return; }
	switch (m_kind)
	{
	case Office::Kind::Word:
	{
		if (!m_webview || !m_bPageLoaded) break;
		std::wstring script = Loc::F("office.false", L"{1}({2},false,{3})", std::wstring(SCRIPT_FIND), JsString(m_strFind), std::to_wstring(nDirection));
		std::weak_ptr<bool> alive = m_alive;
		RunScript(script, [this, alive](const std::wstring& json)
		{
			if (alive.expired()) return;
			m_nMatchCount = JsonNumber(json, L"count");
			m_nMatchCurrent = JsonNumber(json, L"cur");
			UpdateFindStatus();
		});
		return;
	}
	case Office::Kind::Excel:
	{
		if (m_strFind.IsEmpty() || !m_sheet) { m_cellMatches.clear(); m_nMatchCount = m_nMatchCurrent = 0; m_grid.Invalidate(FALSE); break; }
		const std::wstring query = S(m_strFind);
		if (nDirection == 0)
		{
			// search the sheet on the worker (formatting every cell of a large sheet takes a while)
			m_nMatchCount = -1;   // searching
			UpdateFindStatus();
			std::shared_ptr<OfficeViewer::Sink> sink = m_sink;
			std::shared_ptr<Office::Excel::Workbook> book = m_book;
			std::shared_ptr<Office::Excel::Sheet> sheet = m_sheet;
			const unsigned generation = m_sink->generation;
			const int index = m_nSheet;
			OfficeViewer::Submit([sink, book, sheet, generation, index, query]()
			{
				if (sink->closed || sink->generation != generation) return;
				std::wstring needle = query;
				CharLowerBuffW(&needle[0], static_cast<DWORD>(needle.size()));
				OfficeViewer::Result r;
				r.kind = OfficeViewer::ResultKind::SearchSheet;
				r.generation = generation;
				r.index = index;
				r.query = query;
				r.matches = 2;   // after the search: select the first match from the active cell
				for (const Office::Excel::Row& row : sheet->rows)
				{
					for (const Office::Excel::Cell& c : row.cells)
					{
						std::wstring text = Office::Excel::FormatCell(*book, *sheet, c).text;
						if (text.empty()) continue;
						CharLowerBuffW(&text[0], static_cast<DWORD>(text.size()));
						if (text.find(needle) != std::wstring::npos) r.cells.push_back({ row.index, c.col });
						if (r.cells.size() >= 100000) break;
					}
					if (r.cells.size() >= 100000 || sink->generation != generation || sink->closed) break;
				}
				sink->Deliver(std::move(r));
			}, false);
			return;
		}
		if (m_cellMatches.empty()) { m_nMatchCurrent = 0; break; }
		// next / previous from the active cell (row-major order)
		const auto key = std::make_pair(m_selRow, m_selCol);
		int index = -1;
		if (nDirection >= 1)
		{
			auto it = std::upper_bound(m_cellMatches.begin(), m_cellMatches.end(), key);
			if (nDirection == 2) it = std::lower_bound(m_cellMatches.begin(), m_cellMatches.end(), key);
			index = it == m_cellMatches.end() ? 0 : static_cast<int>(it - m_cellMatches.begin());
		}
		else
		{
			auto it = std::lower_bound(m_cellMatches.begin(), m_cellMatches.end(), key);
			index = it == m_cellMatches.begin() ? static_cast<int>(m_cellMatches.size()) - 1 : static_cast<int>(it - m_cellMatches.begin()) - 1;
		}
		m_nMatchCurrent = index + 1;
		SelectCell(m_cellMatches[index].first, m_cellMatches[index].second, false);
		break;
	}
	case Office::Kind::PowerPoint:
		FindInSlides(nDirection);
		return;
	default: break;
	}
	UpdateFindStatus();
}

void COfficeView::UpdateFindStatus()
{
	CString s;
	if (m_nMatchCount < 0) s = Loc::T("office.searching", L"Searching...");
	else if (m_strFind.IsEmpty()) s.Empty();
	else if (m_nMatchCount == 0) s = Loc::T("office.no_results", L"No results");
	else s = Loc::F("common.of", L"{1} of {2}", m_nMatchCurrent, m_nMatchCount);
	m_findBar.m_status.SetWindowText(s);
	m_toolbar.Invalidate(FALSE);
}

// ------------------------------------------------------------------------------------------------ commands

bool COfficeView::IsCommandEnabled(UINT nID) const
{
	const bool bReady = m_state == State::Ready;
	switch (nID)
	{
	case ID_OFFICE_RELOAD: return m_state != State::Loading;
	case ID_OFFICE_INFO: return m_package != nullptr;
	case ID_OFFICE_FIND: return bReady;
	case ID_OFFICE_FIND_NEXT: case ID_OFFICE_FIND_PREVIOUS: return bReady && !m_strFind.IsEmpty() && m_nMatchCount > 0;
	case ID_OFFICE_COPY: case ID_OFFICE_SELECT_ALL: return bReady;
	case ID_OFFICE_ZOOM_IN: case ID_OFFICE_ZOOM_OUT: case ID_OFFICE_ZOOM_RESET: case ID_OFFICE_ZOOM_FIT: return bReady;
	case ID_OFFICE_GOTO: case ID_OFFICE_FORMULA_BAR: case ID_OFFICE_GRIDLINES: case ID_OFFICE_OPEN_LINK: return bReady && m_kind == Office::Kind::Excel;
	case ID_OFFICE_SLIDE_FIRST: case ID_OFFICE_SLIDE_PREVIOUS: return bReady && m_kind == Office::Kind::PowerPoint && m_nSlide > 0;
	case ID_OFFICE_SLIDE_NEXT: case ID_OFFICE_SLIDE_LAST: return bReady && m_kind == Office::Kind::PowerPoint && m_pres && m_nSlide + 1 < static_cast<int>(m_pres->slides.size());
	case ID_OFFICE_THUMBNAILS: case ID_OFFICE_NOTES: case ID_OFFICE_COPY_PICTURE: return bReady && m_kind == Office::Kind::PowerPoint;
	default: return false;
	}
}

bool COfficeView::IsCommandChecked(UINT nID) const
{
	switch (nID)
	{
	case ID_OFFICE_FIND: return m_bFindBar;
	case ID_OFFICE_THUMBNAILS: return m_bThumbnails;
	case ID_OFFICE_NOTES: return m_bNotes;
	case ID_OFFICE_FORMULA_BAR: return m_bFormulaBar;
	case ID_OFFICE_GRIDLINES: return m_bGridLines;
	case ID_OFFICE_ZOOM_FIT: return m_kind == Office::Kind::PowerPoint && m_slideZoom == 0;
	default: return false;
	}
}

void COfficeView::OnCommandRange(UINT nID) { if (IsCommandEnabled(nID)) Execute(nID); }

void COfficeView::OnUpdateCommandRange(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(IsCommandEnabled(pCmdUI->m_nID));
	pCmdUI->SetCheck(IsCommandChecked(pCmdUI->m_nID) ? 1 : 0);
}

void COfficeView::Execute(UINT nID)
{
	switch (nID)
	{
	case ID_OFFICE_FIND: ShowFindBar(!m_bFindBar || ::GetFocus() != m_findBar.m_edit.GetSafeHwnd()); break;
	case ID_OFFICE_FIND_NEXT: Find(1); break;
	case ID_OFFICE_FIND_PREVIOUS: Find(-1); break;
	case ID_OFFICE_COPY: OnEditCopy(); break;
	case ID_OFFICE_SELECT_ALL: OnEditSelectAll(); break;
	case ID_OFFICE_ZOOM_IN: Zoom(1); break;
	case ID_OFFICE_ZOOM_OUT: Zoom(-1); break;
	case ID_OFFICE_ZOOM_RESET: Zoom(0); break;
	case ID_OFFICE_ZOOM_FIT: ZoomFit(); break;
	case ID_OFFICE_RELOAD: ReloadDocument(true); break;
	case ID_OFFICE_INFO: ShowInformation(); break;
	case ID_OFFICE_GOTO:
		if (!m_bFormulaBar) { m_bFormulaBar = true; RecalcLayout(); }
		m_editAddress.SetFocus();
		m_editAddress.SetSel(0, -1);
		break;
	case ID_OFFICE_FORMULA_BAR: m_bFormulaBar = !m_bFormulaBar; RecalcLayout(); break;
	case ID_OFFICE_GRIDLINES: m_bGridLines = !m_bGridLines; m_grid.Invalidate(FALSE); break;
	case ID_OFFICE_OPEN_LINK: OpenCellLink(m_selRow, m_selCol); break;
	case ID_OFFICE_SLIDE_FIRST: ShowSlide(0); break;   // (ShowSlide: no current match of a search)
	case ID_OFFICE_SLIDE_PREVIOUS: ShowSlide(m_nSlide - 1); break;
	case ID_OFFICE_SLIDE_NEXT: ShowSlide(m_nSlide + 1); break;
	case ID_OFFICE_SLIDE_LAST: if (m_pres) ShowSlide(static_cast<int>(m_pres->slides.size()) - 1); break;
	case ID_OFFICE_THUMBNAILS: m_bThumbnails = !m_bThumbnails; RecalcLayout(); if (m_bThumbnails) { m_thumbs.Layout(); m_thumbs.EnsureVisible(m_nSlide); } break;
	case ID_OFFICE_NOTES: m_bNotes = !m_bNotes; RecalcLayout(); break;
	case ID_OFFICE_COPY_PICTURE: CopySlidePicture(); break;
	}
	m_toolbar.Invalidate(FALSE);
}

void COfficeView::OnDisableUpdate(CCmdUI* pCmdUI) { pCmdUI->Enable(FALSE); }
void COfficeView::OnUpdateEnabled(CCmdUI* pCmdUI) { pCmdUI->Enable(m_state == State::Ready); }
void COfficeView::OnUpdateEditCopy(CCmdUI* pCmdUI) { pCmdUI->Enable(m_state == State::Ready); }
void COfficeView::OnQuickSearch() { if (m_state == State::Ready) ShowFindBar(true); }

BOOL COfficeView::OnViewZoom(UINT nID)
{
	if (m_state != State::Ready) return TRUE;
	Zoom(nID == ID_VIEW_ZOOM_IN ? 1 : (nID == ID_VIEW_ZOOM_OUT ? -1 : 0));
	return TRUE;
}

void COfficeView::OnEditCopy()
{
	if (m_state != State::Ready) return;
	// the find box and the formula bar copy their own selection
	const HWND hFocus = ::GetFocus();
	if (hFocus == m_findBar.m_edit.GetSafeHwnd() || hFocus == m_editAddress.GetSafeHwnd() || hFocus == m_editFormula.GetSafeHwnd() || hFocus == m_editNotes.GetSafeHwnd())
	{
		::SendMessage(hFocus, WM_COPY, 0, 0);
		return;
	}
	switch (m_kind)
	{
	case Office::Kind::Word:
	{
		std::weak_ptr<bool> alive = m_alive;
		RunScript(SCRIPT_SELECTION, [this, alive](const std::wstring& json)
		{
			if (alive.expired()) return;
			const std::wstring text = JsonValueToText(json);
			if (!text.empty()) CopyText(W(text));
		});
		break;
	}
	case Office::Kind::Excel: CopyCells(); break;
	case Office::Kind::PowerPoint: if (m_slide) CopyText(W(m_slide->Text())); break;
	default: break;
	}
}

void COfficeView::OnEditSelectAll()
{
	if (m_state != State::Ready) return;
	const HWND hFocus = ::GetFocus();
	if (hFocus == m_findBar.m_edit.GetSafeHwnd() || hFocus == m_editAddress.GetSafeHwnd() || hFocus == m_editNotes.GetSafeHwnd()) { ::SendMessage(hFocus, EM_SETSEL, 0, -1); return; }
	if (m_kind == Office::Kind::Word) RunScript(SCRIPT_SELECT_ALL);
	else if (m_kind == Office::Kind::Excel && m_sheet)
	{
		SelectRange(0, 0, 1048575, 16383, false);
	}
}

void COfficeView::CopyText(const CString& strText)
{
	if (!CopyToClipboard(m_hWnd, strText)) Log::Write(Log::Level::Warning, Log::Component::Office, L"The clipboard could not be opened.");
}

int COfficeView::ZoomPercent() const
{
	switch (m_kind)
	{
	case Office::Kind::Word: return static_cast<int>(m_wordZoom * 100 + 0.5);
	case Office::Kind::Excel: return static_cast<int>(m_excelZoom * 100 + 0.5);
	case Office::Kind::PowerPoint:
	{
		if (m_slideZoom > 0 || !m_pres) return static_cast<int>((m_slideZoom > 0 ? m_slideZoom : 1.0) * 100 + 0.5);
		// fit: the size of the slide on screen compared to its size at 96 dpi
		const CRect r = SlideRect();
		const double natural = m_pres->widthEmu / 914400.0 * 96 * m_dpi;
		return natural > 0 ? static_cast<int>(r.Width() / natural * 100 + 0.5) : 100;
	}
	default: return 100;
	}
}

void COfficeView::Zoom(int nDirection)
{
	static const double steps[] = { 0.25, 0.33, 0.5, 0.67, 0.75, 0.8, 0.9, 1.0, 1.1, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0, 4.0 };
	auto next = [&](double cur, double lo, double hi) -> double
	{
		if (nDirection == 0) return 1.0;
		double v = cur;
		if (nDirection > 0) { for (double s : steps) if (s > cur + 0.001) { v = s; break; } }
		else { for (int i = _countof(steps) - 1; i >= 0; --i) if (steps[i] < cur - 0.001) { v = steps[i]; break; } }
		return (std::max)(lo, (std::min)(hi, v));
	};
	switch (m_kind)
	{
	case Office::Kind::Word: SetWordZoom(next(m_wordZoom, 0.25, 4.0)); break;
	case Office::Kind::Excel: SetExcelZoom(next(m_excelZoom, 0.25, 4.0)); break;
	case Office::Kind::PowerPoint: SetSlideZoom(next(ZoomPercent() / 100.0, 0.25, 4.0)); break;
	default: break;
	}
	m_toolbar.Invalidate(FALSE);
}

void COfficeView::ZoomFit()
{
	switch (m_kind)
	{
	case Office::Kind::Word:
		if (m_word)
		{
			const double page = m_word->pageWidthPt * 96.0 / 72.0 + 48;
			SetWordZoom((std::max)(0.25, (std::min)(4.0, m_rcContent.Width() / m_dpi / page)));
		}
		break;
	case Office::Kind::Excel:
		if (m_sheet)
		{
			// the used columns fill the width
			const CRect vp = GridViewport();
			const int used = ColX((std::min)(m_nExtentCols, (std::max)(1u, m_sheet->usedCols)));
			if (used > 0) SetExcelZoom((std::max)(0.25, (std::min)(4.0, m_excelZoom * vp.Width() / used)));
		}
		break;
	case Office::Kind::PowerPoint: SetSlideZoom(0); break;
	default: break;
	}
	m_toolbar.Invalidate(FALSE);
}

// ------------------------------------------------------------------------------------------------ links

void COfficeView::OpenExternalLink(const std::wstring& address)
{
	// links of the document are opened only when the user clicked them, and after asking
	if (!IsWebAddress(address))
	{
		Msg::Show("Office.Link.Unsupported", { { L"link", W(address) } });
		return;
	}
	if (Msg::Show("Office.Link.Confirm", { { L"link", W(address) } }) != IDYES) return;
	::ShellExecute(nullptr, _T("open"), W(address), nullptr, nullptr, SW_SHOWNORMAL);
}

// ------------------------------------------------------------------------------------------------ information

CString COfficeView::InformationText() const
{
	CString s, line;
	COfficeDoc* pDoc = GetOfficeDocument();
	auto add = [&](LPCTSTR name, const CString& value) { if (!value.IsEmpty()) { line.Format(_T("%-22s %s\r\n"), name, value.GetString()); s += line; } };
	auto addW = [&](LPCTSTR name, const std::wstring& value) { add(name, W(value)); };
	if (pDoc)
	{
		add(Loc::T("common.file", L"File"), CString(::PathFindFileName(pDoc->GetPathName())));
		if (const auto& entry = pDoc->GetVirtualFile())
		{
			add(Loc::T("office.archive", L"Archive"), entry->archiveDisplay.c_str());
			add(Loc::T("office.path_in_archive", L"Path in archive"), entry->innerPath.c_str());
		}
		else add(Loc::T("common.folder", L"Folder"), [&] { CString f = pDoc->GetPathName(); ::PathRemoveFileSpec(f.GetBuffer()); f.ReleaseBuffer(); return f; }());
		add(Loc::T("office.kind", L"Kind"), CString(Office::KindName(m_kind)));
		add(Loc::T("common.size", L"Size"), SizeText(pDoc->FileSize()));
		FILETIME ft = pDoc->FileWriteTime(), local;
		SYSTEMTIME st;
		if (::FileTimeToLocalFileTime(&ft, &local) && ::FileTimeToSystemTime(&local, &st))
		{
			CString t;
			t.Format(_T("%04d-%02d-%02d %02d:%02d"), st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
			add(Loc::T("common.modified", L"Modified"), t);
		}
	}
	add(Loc::T("office.opened_as", L"Opened as"), Loc::T("office.read_only_vinatext_never_changes_this_file", L"Read-only (VinaText never changes this file)"));
	if (m_props)
	{
		addW(Loc::T("office.title", L"Title"), m_props->title);
		addW(Loc::T("office.subject", L"Subject"), m_props->subject);
		addW(Loc::T("office.author", L"Author"), m_props->creator);
		addW(Loc::T("office.last_modified_by", L"Last modified by"), m_props->lastModifiedBy);
		addW(Loc::T("common.created", L"Created"), m_props->created);
		addW(Loc::T("office.saved", L"Saved"), m_props->modified);
		addW(Loc::T("office.application", L"Application"), m_props->application);
		addW(Loc::T("office.company", L"Company"), m_props->company);
	}
	s += _T("\r\n");
	switch (m_kind)
	{
	case Office::Kind::Word:
		if (m_word)
		{
			add(Loc::T("office.words", L"Words"), Thousands(static_cast<unsigned long long>(m_word->words)));
			add(Loc::T("office.paragraphs", L"Paragraphs"), Thousands(static_cast<unsigned long long>(m_word->paragraphs)));
			add(Loc::T("office.headings", L"Headings"), Thousands(static_cast<unsigned long long>(m_word->headings)));
			add(Loc::T("office.tables", L"Tables"), Thousands(static_cast<unsigned long long>(m_word->tables)));
			add(Loc::T("office.pictures", L"Pictures"), Thousands(static_cast<unsigned long long>(m_word->pictures)));
			add(Loc::T("office.links", L"Links"), Thousands(static_cast<unsigned long long>(m_word->hyperlinks)));
			add(Loc::T("office.footnotes_and_endnotes", L"Footnotes and endnotes"), Thousands(static_cast<unsigned long long>(m_word->footnotes)));
			add(Loc::T("office.page_breaks", L"Page breaks"), Thousands(static_cast<unsigned long long>(m_word->pageBreaks)));
			add(Loc::T("office.section_breaks", L"Section breaks"), Thousands(static_cast<unsigned long long>(m_word->sectionBreaks)));
			if (m_props && m_props->pages > 0) add(Loc::T("office.pages_as_saved", L"Pages (as saved)"), Thousands(static_cast<unsigned long long>(m_props->pages)));
			CString page;
			page = Loc::F("office.x_mm_first_section", L"{1} x {2} mm (first section)", Loc::Decimal(m_word->pageWidthPt * 25.4 / 72, 0), Loc::Decimal(m_word->pageHeightPt * 25.4 / 72, 0));
			add(Loc::T("office.page_size", L"Page size"), page);
		}
		break;
	case Office::Kind::Excel:
		if (m_book)
		{
			add(Loc::T("office.sheets", L"Sheets"), Thousands(m_book->sheets.size()));
			for (size_t i = 0; i < m_book->sheets.size(); ++i)
			{
				const auto& info = m_book->sheets[i];
				CString t = W(info.name);
				if (info.state == 1) t = Loc::F("office.sheet_hidden", L"{1} (hidden)", t);
				else if (info.state == 2) t = Loc::F("office.sheet_very_hidden", L"{1} (very hidden)", t);
				if (info.chartsheet) t = Loc::F("office.sheet_chart", L"{1} (chart sheet)", t);
				add(i == 0 ? Loc::T("office.sheet_names", L"Sheet names") : _T(""), t);
			}
			add(Loc::T("office.dates", L"Dates"), m_book->date1904 ? CString(Loc::T("office.1904_date_system", L"1904 date system")) : CString(Loc::T("office.1900_date_system", L"1900 date system")));
			if (m_sheet)
			{
				add(Loc::T("office.cells_this_sheet", L"Cells (this sheet)"), Thousands(m_sheet->cellCount));
				add(Loc::T("office.formulas_this_sheet", L"Formulas (this sheet)"), Thousands(m_sheet->formulaCount));
				add(Loc::T("office.merged_ranges", L"Merged ranges"), Thousands(m_sheet->merges.size()));
				CString used;
				used.Format(_T("A1:%s"), W(Office::Excel::Address(m_sheet->usedRows ? m_sheet->usedRows - 1 : 0, m_sheet->usedCols ? m_sheet->usedCols - 1 : 0)).GetString());
				add(Loc::T("office.used_range", L"Used range"), used);
			}
			add(Loc::T("office.formulas", L"Formulas"), Loc::T("office.values_are_the_results_stored_in_the_file", L"Values are the results stored in the file; nothing is recalculated."));
		}
		break;
	case Office::Kind::PowerPoint:
		if (m_pres)
		{
			add(Loc::T("office.slides", L"Slides"), Thousands(m_pres->slides.size()));
			CString size;
			size = (Loc::Decimal(m_pres->widthEmu / 360000.0, 1) + L" x " + Loc::Decimal(m_pres->heightEmu / 360000.0, 1) + L" cm").c_str();
			add(Loc::T("office.slide_size", L"Slide size"), size);
		}
		break;
	default: break;
	}
	if (m_package)
	{
		add(Loc::T("office.parts_in_the_package", L"Parts in the package"), Thousands(m_package->PartNames().size()));
		add(Loc::T("office.macros", L"Macros"), m_package->HasMacros() ? CString(Loc::T("office.present_never_run", L"Present (never run)")) : CString(Loc::T("office.none", L"None")));
		add(Loc::T("office.digital_signature", L"Digital signature"), m_package->HasSignature() ? CString(Loc::T("office.present_not_verified", L"Present (not verified)")) : CString(Loc::T("office.none", L"None")));
	}
	if (m_dLoadMs > 0) { CString t; t.Format(_T("%.0f ms"), m_dLoadMs); add(Loc::T("office.conversion_time", L"Conversion time"), t); }
	const std::vector<std::wstring> notices = Notices();
	if (!notices.empty())
	{
		s += Loc::T("office.not_shown_or_shown_differently", L"\r\nNot shown or shown differently:\r\n");
		for (const auto& w : notices) s += _T("  - ") + W(w) + _T("\r\n");
	}
	s += Loc::T("office.the_viewer_shows_the_content_of_the_document", L"\r\nThe viewer shows the content of the document; it is not a full replacement for Microsoft Office. Macros, scripts, embedded objects and external content are never run or loaded.\r\n");
	return s;
}

std::vector<std::wstring> COfficeView::Notices() const
{
	std::vector<std::wstring> notices = m_warnings;
	auto add = [&](const std::wstring& w) { if (std::find(notices.begin(), notices.end(), w) == notices.end()) notices.push_back(w); };
	if (m_kind == Office::Kind::PowerPoint) for (const auto& w : m_slideWarnings) add(w);
	if (m_kind == Office::Kind::Excel && m_sheet) for (const auto& w : Office::Excel::SheetWarnings(*m_sheet)) add(w);
	return notices;
}

void COfficeView::ShowInformation()
{
	COfficeInfoDlg dlg(InformationText());
	dlg.DoModal();
}

// ------------------------------------------------------------------------------------------------ tests

LRESULT COfficeView::OnTestQuery(WPARAM wParam, LPARAM lParam)
{
	switch (wParam)
	{
	case 0: return 0x0FF1CE;   // this is an Office tab
	case 1: return static_cast<LRESULT>(m_state) | (static_cast<int>(m_kind) << 4) | (m_bPageLoaded ? 0x100 : 0) | (m_bBrowserFailed ? 0x200 : 0)
		| (m_bFindBar ? 0x400 : 0) | (m_bMessageBar ? 0x800 : 0);
	case 2:
		if (m_book) return static_cast<LRESULT>(m_book->sheets.size());
		if (m_pres) return static_cast<LRESULT>(m_pres->slides.size());
		if (m_word) return m_word->words;
		return -1;
	case 3: return m_kind == Office::Kind::Excel ? m_nSheet : m_nSlide;
	case 4: return ZoomPercent();
	case 5: return m_nMatchCount;
	case 6: return m_nMatchCurrent;
	case 7: return static_cast<LRESULT>(Notices().size());
	case 8: return m_nBlockedRequests;
	case 9: return static_cast<LRESULT>(m_anchorRow) | (static_cast<LRESULT>(m_anchorCol) << 32);
	case 10: return static_cast<LRESULT>(m_selRow) | (static_cast<LRESULT>(m_selCol) << 32);
	case 11: return static_cast<LRESULT>(m_nThumbBytes);
	case 12: return static_cast<LRESULT>(m_thumbCache.size());
	case 13: { COfficeDoc* pDoc = GetOfficeDocument(); return pDoc ? (pDoc->IsModified() ? 1 : 0) | (pDoc->CBaseDoc::IsModified() ? 2 : 0) : -1; }
	case 14: return (m_slideBitmap && m_nSlideBitmapIndex == m_nSlide ? 1 : 0) | (static_cast<LRESULT>(m_nSlideBitmapWidth) << 1);
	case 15: { COfficeDoc* pDoc = GetOfficeDocument(); return pDoc ? static_cast<LRESULT>(pDoc->LoadCount()) : -1; }
	case 16: return static_cast<LRESULT>(m_dLoadMs * 1000);   // microseconds
	case 17: return m_sheet ? static_cast<LRESULT>(m_sheet->cellCount) : -1;
	case 18: return static_cast<LRESULT>(m_media.size());
	case 19: return m_slide ? (m_slide->hidden ? 1 : 0) | (static_cast<LRESULT>(m_slide->shapes.size()) << 1) : -1;
	case 20:   // run a command of the viewer (as its toolbar does)
		if (lParam >= ID_OFFICE_FIRST_COMMAND && lParam <= ID_OFFICE_LAST_COMMAND && IsCommandEnabled(static_cast<UINT>(lParam))) { Execute(static_cast<UINT>(lParam)); return 1; }
		return 0;
	case 21:   // the enabled state of an application command in this tab (1 enabled)
	{
		COfficeProbeCmdUI probe;
		probe.m_nID = static_cast<UINT>(lParam);
		probe.m_pOther = nullptr;
		probe.DoUpdate(AfxGetMainWnd(), TRUE);
		return probe.m_bEnabled ? 1 : 0;
	}
	case 22: { CString s; m_editAddress.GetWindowText(s); GoToAddress(s); return 1; }   // Go To the address typed in the box
	case 23: case 24:
	{
		// the text Copy would put on the clipboard: its length (23) or its FNV-1a hash of the UTF-16 code units (24)
		bool bTruncated = false;
		unsigned long long nCells = 0;
		std::wstring text;
		if (m_kind == Office::Kind::Excel) text = SelectionTsv(bTruncated, nCells);
		else if (m_kind == Office::Kind::PowerPoint && m_slide) text = m_slide->Text();
		if (wParam == 23) return static_cast<LRESULT>(text.size()) | (bTruncated ? (1LL << 40) : 0);
		uint32_t h = 2166136261u;
		for (wchar_t c : text) { h ^= static_cast<uint16_t>(c); h *= 16777619u; }
		return h;
	}
	case 25: if (m_kind == Office::Kind::Excel) ShowSheet(static_cast<int>(lParam)); else ShowSlide(static_cast<int>(lParam)); return 1;
	case 26: SelectRange(static_cast<uint32_t>(lParam & 0xFFFFF), static_cast<uint32_t>((lParam >> 20) & 0x3FFF), static_cast<uint32_t>((lParam >> 34) & 0xFFFFF), static_cast<uint32_t>((lParam >> 54) & 0x3FF), true); return 1;
	case 27: return m_sheet ? static_cast<LRESULT>(m_sheet->frozenRows) | (static_cast<LRESULT>(m_sheet->frozenCols) << 32) : -1;
	case 28: return static_cast<LRESULT>(m_nScrollX) | (static_cast<LRESULT>(m_nScrollY) << 32);
	case 29: if (m_kind == Office::Kind::Excel) SetExcelZoom(lParam / 100.0); else if (m_kind == Office::Kind::Word) SetWordZoom(lParam / 100.0); else SetSlideZoom(lParam / 100.0); return ZoomPercent();
	case 30: return static_cast<LRESULT>(m_sheets.size());
	case 31: return m_kind == Office::Kind::PowerPoint ? SlideRenderWidth() : -1;   // the width the current zoom asks for
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------ file monitoring

void COfficeView::UpdateFileLastWriteTime(const CString& strFilePath)
{
	WIN32_FILE_ATTRIBUTE_DATA attributes;
	if (!strFilePath.IsEmpty() && ::GetFileAttributesEx(strFilePath, GetFileExInfoStandard, &attributes)) m_FileSystemTime = attributes.ftLastWriteTime;
}

int COfficeView::WatchFileSystemState()
{
	// the file is only read: a change by another program reloads it (the place in the document is kept)
	m_bIsWatchFileProcessing = TRUE;
	int nFileState = FILE_SYSTEM_STATE::FILE_UNCHANGED;
	COfficeDoc* pDoc = GetOfficeDocument();
	const CString strFile = pDoc ? pDoc->GetPathName() : CString();
	if (!pDoc || strFile.IsEmpty() || pDoc->IsVirtual() || (pDoc->IsPreviewMode() && PathFileExists(strFile)))
	{
		m_bIsWatchFileProcessing = FALSE;
		return nFileState;
	}
	if (!PathFileExists(strFile))
	{
		Msg::Show("File.External.Deleted", { { L"file", CString(::PathFindFileName(strFile)) } });
		AppUtils::CloseDeletedDocument(this, strFile);
		return FILE_SYSTEM_STATE::FILE_DELETED;
	}
	WIN32_FILE_ATTRIBUTE_DATA attributes;
	if (m_state != State::Loading && ::GetFileAttributesEx(strFile, GetFileExInfoStandard, &attributes) && ::CompareFileTime(&m_FileSystemTime, &attributes.ftLastWriteTime) != 0)
	{
		nFileState |= FILE_SYSTEM_STATE::FILE_CONTENT_MODIFIED;
		Log::Write(Log::Level::Info, Log::Component::Office, L"An open Office document was changed by another program and is read again.");
		ReloadDocument(false);
	}
	m_bIsWatchFileProcessing = FALSE;
	return nFileState;
}

// ------------------------------------------------------------------------------------------------ status bar

void COfficeView::OnUpdateIndicatorEncoding(CCmdUI* pCmdUI)
{
	CString s;
	s = Loc::F("office.read_only", L"{1} (read-only)", CString(Office::KindName(m_kind)).GetString());
	pCmdUI->SetText(s);
	pCmdUI->Enable(TRUE);
}

void COfficeView::OnUpdateIndicatorLanguage(CCmdUI* pCmdUI)
{
	CString s;
	if (m_state == State::Ready)
	{
		if (m_kind == Office::Kind::Excel && m_book) s = Loc::F("office.sheet", L"Sheet {1} / {2}", m_nSheet + 1, static_cast<int>(m_book->sheets.size()));
		else if (m_kind == Office::Kind::PowerPoint && m_pres) s = Loc::F("office.slide", L"Slide {1} / {2}", m_nSlide + 1, static_cast<int>(m_pres->slides.size()));
		else if (m_kind == Office::Kind::Word && m_word) s = Loc::F("office.words_2", L"{1} words", Thousands(static_cast<unsigned long long>(m_word->words)).GetString());
	}
	pCmdUI->SetText(s);
	pCmdUI->Enable(TRUE);
}

void COfficeView::OnUpdateIndicatorCaret(CCmdUI* pCmdUI)
{
	CString s;
	if (m_state == State::Ready)
	{
		if (m_kind == Office::Kind::Excel && m_sheet)
		{
			const std::wstring a = Office::Excel::Address(m_anchorRow, m_anchorCol), b = Office::Excel::Address(m_selRow, m_selCol);
			s = Loc::F("office.zoom", L"{1}   Zoom {2}%", (a == b ? W(b) : W(a) + _T(":") + W(b)).GetString(), ZoomPercent());
		}
		else s = Loc::F("office.zoom_2", L"Zoom {1}%", ZoomPercent());
	}
	else if (m_state == State::Loading) s = Loc::T("common.loading", L"Loading...");
	pCmdUI->SetText(s);
	pCmdUI->Enable(TRUE);
}

void COfficeView::OnUpdateIndicatorEmpty(CCmdUI* pCmdUI) { pCmdUI->SetText(_T("")); pCmdUI->Enable(TRUE); }

// ------------------------------------------------------------------------------------------------ keys

BOOL COfficeView::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message == WM_KEYDOWN)
	{
		const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
		const bool bShift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
		const bool bAlt = (::GetKeyState(VK_MENU) & 0x8000) != 0;
		const bool bInFind = pMsg->hwnd == m_findBar.m_edit.GetSafeHwnd();
		const bool bInAddress = pMsg->hwnd == m_editAddress.GetSafeHwnd();
		if (bInFind && pMsg->wParam == VK_RETURN) { KillTimer(TIMER_FIND); CString s; m_findBar.m_edit.GetWindowText(s); if (s != m_strFind) { m_strFind = s; Find(0); } else Find(bShift ? -1 : 1); return TRUE; }
		if (bInAddress && pMsg->wParam == VK_RETURN) { CString s; m_editAddress.GetWindowText(s); GoToAddress(s); return TRUE; }
		if (bInAddress && pMsg->wParam == VK_ESCAPE) { UpdateFormulaBar(); m_grid.SetFocus(); return TRUE; }
		const UINT vk = static_cast<UINT>(pMsg->wParam);
		if ((bInFind || bInAddress) && bCtrl && !bAlt && (vk == 'V' || vk == 'X' || vk == 'Z' || vk == 'Y' || vk == 'A' || vk == 'C' || vk == VK_INSERT))
		{
			// the find box and the address box are not the document: their editing keys work
			::TranslateMessage(pMsg);
			::DispatchMessage(pMsg);
			return TRUE;
		}
		const UINT nCommand = KeyCommand(vk, bCtrl, bShift, bAlt, m_bFindBar, m_kind);
		if (nCommand)
		{
			RunKeyCommand(nCommand);
			return TRUE;
		}
	}
	return CViewBase::PreTranslateMessage(pMsg);
}

namespace OfficeViewCommon
{
	UINT KeyCommand(UINT vk, bool bCtrl, bool bShift, bool bAlt, bool bFindBar, Office::Kind kind)
	{
		if (bAlt) return 0;
		switch (vk)
		{
		case 'F': if (bCtrl && !bShift) return ID_OFFICE_FIND; break;
		case VK_F3: if (!bCtrl) return bShift ? ID_OFFICE_FIND_PREVIOUS : ID_OFFICE_FIND_NEXT; break;
		case 'G': if (bCtrl && kind == Office::Kind::Excel) return ID_OFFICE_GOTO; break;
		case VK_ESCAPE: if (bFindBar && !bCtrl && !bShift) return KEY_CLOSE_FIND; break;
		case VK_F5: if (!bShift && !bCtrl) return ID_OFFICE_RELOAD; break;
		case VK_OEM_PLUS: case VK_ADD: if (bCtrl) return ID_OFFICE_ZOOM_IN; break;
		case VK_OEM_MINUS: case VK_SUBTRACT: if (bCtrl) return ID_OFFICE_ZOOM_OUT; break;
		case '0': case VK_NUMPAD0: if (bCtrl && !bShift) return ID_OFFICE_ZOOM_RESET; break;
		case 'C': case VK_INSERT: if (bCtrl && !bShift && kind != Office::Kind::Word) return ID_OFFICE_COPY; break;
		case 'X': if (bCtrl && !bShift) return KEY_NOTHING; break;            // nothing is cut from a read-only document
		case 'V': if (bCtrl && !bShift) return KEY_NOTHING; break;            // nor pasted into it
		case 'Z': case 'Y': if (bCtrl) return KEY_NOTHING; break;
		case 'S': if (bCtrl) return KEY_NOTHING; break;                       // Save, Save As: nothing to save
		case 'H': if (bCtrl && !bShift) return KEY_NOTHING; break;            // Replace
		}
		return 0;
	}
}

