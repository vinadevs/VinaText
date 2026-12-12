/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once
#include "DialogBase.h"

// About VinaText: the application icon and name, the version, build and Windows details (read from the running
// program), links to the website and the source code, and a button that copies the details for bug reports.
// The layout is set in code (scaled for the display); the colors follow the theme, also while the dialog is open.
class CAppAboutDlg : public CDlgBase
{
public:
	CAppAboutDlg();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_ABOUTBOX };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual BOOL OnInitDialog();
	virtual void ApplyTheme();

	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnDestroy();
	afx_msg void OnWebsite();
	afx_msg void OnSourceCode();
	afx_msg void OnReleaseNotes();
	afx_msg void OnReportIssue();
	afx_msg void OnCopyDetails();
	DECLARE_MESSAGE_MAP()

private:
	void FillDetails();
	void Layout();
	bool InCard(int id) const;

	CFont m_titleFont;
	CBrush m_cardBrush;
	CRect m_card;              // the details card (client coordinates)
	CRect m_icon;              // where the application icon is drawn
	HICON m_hIcon = nullptr;   // the application icon at its displayed size
	CString m_strDetails;      // the text "Copy Details" puts on the clipboard
};
