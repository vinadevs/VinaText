#pragma once
/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// The progress of a long search or replace (Search All in the Search Text and Search File windows, Replace All):
// a small window over VinaText with the progress, the file being read, the time spent and a Stop button.
//
//   CSearchProgressDlg progress(_T("Search All"), _T("Searching for \"x\" in D:\\Code"), [&] { worker.RequestCancel(); });
//   SearchFileText::WaitForThread(hThread, [&] { progress.Update(worker.GetProgress(), worker.GetCurrentPath()); });
//   // the destructor closes it
//
// While it is open the rest of VinaText does not take input (like a dialog box), so the search can't be started
// twice and documents can't change under it; Stop, Esc and the close button ask the search to stop. Searches that
// end within a moment finish before the window would appear, so it does not flash.

#include "DialogBase.h"
#include <functional>

// a progress bar in the dialog's theme colors; a percent below 0 shows a moving bar (amount of work not yet known)
class CThemedProgressBar : public CStatic
{
public:
	void SetPalette(const DialogPalette* pPalette) { m_pPalette = pPalette; }
	void SetPercent(int nPercent);
	int GetPercent() const { return m_nPercent; }

protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnDestroy();
	DECLARE_MESSAGE_MAP()

private:
	const DialogPalette* m_pPalette = nullptr;
	int m_nPercent = -1;
	int m_nMarquee = 0;      // position of the moving bar, 0..100
	bool m_bTimer = false;
};

// the heading of the progress window: <verb> "<text>" in <folder> (the text on one line, shortened when long)
enum class SearchActivity { Find, Replace, List };
CString SearchProgressHeading(SearchActivity activity, const CString& strWhat, const CString& strFolder);

class CSearchProgressDlg : public CDlgBase
{
public:
	// pOwner: the window it is shown over (NULL: the main window); onStop: called once, on the UI thread, when the
	// user asks to stop
	CSearchProgressDlg(const CString& strCaption, const CString& strHeading, std::function<void()> onStop, CWnd* pOwner = nullptr);
	~CSearchProgressDlg();

	// nPercent: 0..100, or below 0 while the amount of work is not known yet; strCurrent: the file or folder being
	// read (may be empty); strDetail: counts to show (for example "1,204 checked, 3 found"; may be empty)
	void Update(int nPercent, const CString& strCurrent, const CString& strDetail = CString());
	bool IsStopRequested() const { return m_bStopRequested; }

	static constexpr ULONGLONG kShowDelayMs = 250;   // a shorter search ends before the window appears

protected:
	virtual BOOL OnInitDialog();
	virtual void ApplyTheme();
	virtual void OnCancel();          // Stop, Esc
	virtual void OnOK() {}            // Enter does not close it
	virtual void PostNcDestroy() {}
	afx_msg void OnClose();
	DECLARE_MESSAGE_MAP()

private:
	void RequestStop();
	CString ElapsedText() const;

	std::function<void()> m_onStop;
	CString m_strCaption;
	CString m_strHeading;
	CWnd* m_pFrame = nullptr;         // the frame put in modal state (nullptr: none)
	HWND m_hFocusBefore = nullptr;
	ULONGLONG m_startTick = 0;
	bool m_bStopRequested = false;
	bool m_bShown = false;
	CString m_strShownCurrent;
	CThemedProgressBar m_Bar;
	CFont m_HeadingFont;
};
