/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "SearchProgressDlg.h"
#include "resource.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// =====================================================================================================================
// CThemedProgressBar

BEGIN_MESSAGE_MAP(CThemedProgressBar, CStatic)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_TIMER()
	ON_WM_DESTROY()
END_MESSAGE_MAP()

static constexpr UINT_PTR kMarqueeTimer = 1;

void CThemedProgressBar::SetPercent(int nPercent)
{
	nPercent = nPercent < 0 ? -1 : (std::min)(nPercent, 100);
	const bool marquee = nPercent < 0;
	if (marquee != m_bTimer && GetSafeHwnd())
	{
		if (marquee) SetTimer(kMarqueeTimer, 30, nullptr);
		else KillTimer(kMarqueeTimer);
		m_bTimer = marquee;
	}
	if (nPercent != m_nPercent || marquee)
	{
		m_nPercent = nPercent;
		Invalidate(FALSE);
	}
}

void CThemedProgressBar::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == kMarqueeTimer)
	{
		m_nMarquee = (m_nMarquee + 2) % 130;
		Invalidate(FALSE);
		return;
	}
	CStatic::OnTimer(nIDEvent);
}

void CThemedProgressBar::OnDestroy()
{
	if (m_bTimer) KillTimer(kMarqueeTimer);
	m_bTimer = false;
	CStatic::OnDestroy();
}

void CThemedProgressBar::OnPaint()
{
	CPaintDC paint(this);
	CRect rc;
	GetClientRect(&rc);
	if (rc.IsRectEmpty()) return;
	DialogPalette pal = m_pPalette ? *m_pPalette : DialogPalette::Current();
	// drawn off screen: the bar moves 30 times a second while the amount of work is not known
	CDC dc;
	dc.CreateCompatibleDC(&paint);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&paint, rc.Width(), rc.Height());
	CBitmap* pOld = dc.SelectObject(&bmp);
	dc.FillSolidRect(rc, pal.back);
	const int radius = rc.Height();
	const COLORREF track = pal.highContrast ? pal.field : DialogTheme::Blend(pal.field, pal.border, pal.dark ? 35 : 25);
	DialogTheme::FillRound(dc, rc, radius, track, pal.highContrast ? pal.border : track);
	CRect fill(rc);
	if (m_nPercent >= 0)
	{
		fill.right = rc.left + ::MulDiv(rc.Width(), m_nPercent, 100);
	}
	else
	{
		// a third of the bar, coming in from the left and leaving at the right
		const int width = rc.Width() * 30 / 100;
		fill.left = rc.left + ::MulDiv(rc.Width() + width, m_nMarquee, 130) - width;
		fill.right = fill.left + width;
		fill.left = (std::max)(fill.left, rc.left);
		fill.right = (std::min)(fill.right, rc.right);
	}
	if (fill.Width() > 0)
	{
		// keep the rounded ends: draw the fill in the clip of the track's shape
		CRgn clip;
		clip.CreateRoundRectRgn(rc.left, rc.top, rc.right + 1, rc.bottom + 1, radius, radius);
		dc.SelectClipRgn(&clip);
		DialogTheme::FillRound(dc, fill.Width() < radius ? CRect(fill.left, fill.top, fill.left + radius, fill.bottom) & rc : fill, radius, pal.accent, pal.accent);
		dc.SelectClipRgn(nullptr);
	}
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOld);
}

// =====================================================================================================================
// CSearchProgressDlg

CString SearchProgressHeading(SearchActivity activity, const CString& strWhat, const CString& strFolder)
{
	CString strText = strWhat;
	// one line: line breaks and tabs become spaces
	for (int i = 0; i < strText.GetLength(); ++i)
	{
		if (strText[i] == _T('\r') || strText[i] == _T('\n') || strText[i] == _T('\t')) strText.SetAt(i, _T(' '));
	}
	if (strText.GetLength() > 60) strText = strText.Left(57) + _T("...");
	if (activity == SearchActivity::List) return Loc::F("search.listing_every_path_in", L"Listing every path in {1}", strFolder);
	if (activity == SearchActivity::Replace) return Loc::F("search.replacing_in", L"Replacing \"{1}\" in {2}", strText, strFolder);
	return Loc::F("search.searching_for_in", L"Searching for \"{1}\" in {2}", strText, strFolder);
}

BEGIN_MESSAGE_MAP(CSearchProgressDlg, CDlgBase)
	ON_WM_CLOSE()
END_MESSAGE_MAP()

CSearchProgressDlg::CSearchProgressDlg(const CString& strCaption, const CString& strHeading, std::function<void()> onStop, CWnd* pOwner)
	: CDlgBase(IDD_SEARCH_PROGRESS, nullptr), m_onStop(std::move(onStop)), m_strCaption(strCaption), m_strHeading(strHeading)
{
	m_startTick = ::GetTickCount64();
	m_hFocusBefore = ::GetFocus();
	CWnd* pMain = AfxGetMainWnd();
	CWnd* pOver = pOwner ? pOwner->GetTopLevelParent() : pMain;
	// the rest of VinaText takes no input while the search runs (its floating panes included), like under a dialog box
	if (CFrameWnd* pFrame = DYNAMIC_DOWNCAST(CFrameWnd, pMain))
	{
		pFrame->BeginModalState();
		m_pFrame = pFrame;
	}
	if (Create(IDD_SEARCH_PROGRESS, pMain))
	{
		// centered over the window of the search
		CRect rcOver, rcMe;
		if (pOver && pOver->GetSafeHwnd()) pOver->GetWindowRect(&rcOver);
		else ::SystemParametersInfo(SPI_GETWORKAREA, 0, &rcOver, 0);
		GetWindowRect(&rcMe);
		int x = rcOver.CenterPoint().x - rcMe.Width() / 2, y = rcOver.CenterPoint().y - rcMe.Height() / 2;
		MONITORINFO mi = { sizeof(mi) };
		if (::GetMonitorInfo(::MonitorFromRect(&rcOver, MONITOR_DEFAULTTONEAREST), &mi))
		{
			x = (std::max)(static_cast<int>(mi.rcWork.left), (std::min)(x, static_cast<int>(mi.rcWork.right) - rcMe.Width()));
			y = (std::max)(static_cast<int>(mi.rcWork.top), (std::min)(y, static_cast<int>(mi.rcWork.bottom) - rcMe.Height()));
		}
		SetWindowPos(nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}
}

CSearchProgressDlg::~CSearchProgressDlg()
{
	// VinaText takes input again before this window goes, so the activation returns to VinaText, not to another program
	if (m_pFrame) static_cast<CFrameWnd*>(m_pFrame)->EndModalState();
	if (GetSafeHwnd()) DestroyWindow();
	if (m_hFocusBefore && ::IsWindow(m_hFocusBefore) && ::IsWindowEnabled(m_hFocusBefore) && ::IsWindowVisible(m_hFocusBefore))
	{
		::SetFocus(m_hFocusBefore);
	}
}

BOOL CSearchProgressDlg::OnInitDialog()
{
	m_strDlgCaption = m_strCaption;
	m_Bar.SubclassDlgItem(IDC_SEARCH_PROGRESS_BAR, this);
	CDlgBase::OnInitDialog();
	LOGFONT lf = {};
	if (CFont* pFont = GetFont()) pFont->GetLogFont(&lf);
	lf.lfWeight = FW_SEMIBOLD;
	m_HeadingFont.CreateFontIndirect(&lf);
	GetDlgItem(IDC_SEARCH_PROGRESS_HEADING)->SetFont(&m_HeadingFont);
	SetDlgItemText(IDC_SEARCH_PROGRESS_HEADING, m_strHeading);
	SetDlgItemText(IDC_SEARCH_PROGRESS_PATH, _T(""));
	SetDlgItemText(IDC_SEARCH_PROGRESS_STATUS, Loc::T("search.starting", L"Starting..."));
	m_Bar.SetPercent(-1);
	return FALSE;   // focus: set when the window is shown
}

void CSearchProgressDlg::ApplyTheme()
{
	CDlgBase::ApplyTheme();
	m_Bar.SetPalette(&m_Palette);
	if (m_Bar.GetSafeHwnd()) m_Bar.Invalidate(FALSE);
}

void CSearchProgressDlg::Update(int nPercent, const CString& strCurrent, const CString& strDetail)
{
	if (!GetSafeHwnd()) return;
	if (!m_bShown && ::GetTickCount64() - m_startTick >= kShowDelayMs)
	{
		m_bShown = true;
		ShowWindow(SW_SHOW);
		SetForegroundWindow();
		GetDlgItem(IDCANCEL)->SetFocus();
	}
	m_Bar.SetPercent(nPercent);
	if (strCurrent != m_strShownCurrent)
	{
		m_strShownCurrent = strCurrent;
		SetDlgItemText(IDC_SEARCH_PROGRESS_PATH, strCurrent);   // SS_PATHELLIPSIS shortens a long path in the middle
	}
	CString strStatus;
	if (m_bStopRequested) strStatus = Loc::T("search.stopping", L"Stopping...");
	else
	{
		if (nPercent < 0) strStatus = Loc::T("search.working", L"Working...");
		else strStatus = Loc::F("search.percent_done", L"{1}% done", (std::min)(nPercent, 100));
		if (!strDetail.IsEmpty()) strStatus += _T("  ") + strDetail;
		strStatus += _T("  ") + ElapsedText();
	}
	CString strOld;
	GetDlgItemText(IDC_SEARCH_PROGRESS_STATUS, strOld);
	if (strOld != strStatus) SetDlgItemText(IDC_SEARCH_PROGRESS_STATUS, strStatus);
}

CString CSearchProgressDlg::ElapsedText() const
{
	const ULONGLONG seconds = (::GetTickCount64() - m_startTick) / 1000;
	CString s;
	s = Loc::F("search.elapsed", L"{1}:{2} elapsed", seconds / 60, (seconds % 60 < 10 ? L"0" : L"") + std::to_wstring(seconds % 60));
	return s;
}

void CSearchProgressDlg::RequestStop()
{
	if (m_bStopRequested) return;
	m_bStopRequested = true;
	if (CWnd* pStop = GetDlgItem(IDCANCEL))
	{
		pStop->SetWindowText(Loc::T("search.stopping", L"Stopping..."));
		pStop->EnableWindow(FALSE);
	}
	SetDlgItemText(IDC_SEARCH_PROGRESS_STATUS, Loc::T("search.stopping", L"Stopping..."));
	if (m_onStop) m_onStop();
}

void CSearchProgressDlg::OnCancel()
{
	RequestStop();   // the window stays until the search has stopped
}

void CSearchProgressDlg::OnClose()
{
	RequestStop();
}
