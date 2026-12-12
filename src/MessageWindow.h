/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Output panel: the records of the diagnostic log (Log.h) in a virtual list, with level and component filters,
// search, copy, save, pause and auto-scroll. New records are read in batches (one posted message per burst, a short
// timer): logging from any thread never touches this window.

#include "DockPaneBase.h"
#include "DialogTheme.h"
#include "Log.h"
#include <deque>

class COutputPanel : public CWnd
{
public:
	COutputPanel() = default;
	BOOL CreatePanel(CWnd* pParent);
	void ClearDisplay();             // hides the records shown so far (the log files are not touched)
	void ApplySettings();            // columns and theme from the settings
	CBrush m_statusBrush;            // the status line: the panel color of the theme
	COLORREF m_statusBack = CLR_INVALID;
	void FocusSearch();
	// for tests and diagnostics
	size_t ShownCount() const { return m_view.size(); }

protected:
	enum { IDC_OUT_LEVEL = 201, IDC_OUT_COMPONENT, IDC_OUT_SEARCH, IDC_OUT_CASE, IDC_OUT_CLEAR, IDC_OUT_COPY, IDC_OUT_SAVE, IDC_OUT_PAUSE, IDC_OUT_SCROLL, IDC_OUT_FOLDER, IDC_OUT_LIST, IDC_OUT_STATUS };
	enum Column { COL_TIME, COL_LEVEL, COL_COMPONENT, COL_MESSAGE, COL_EVENT, COL_THREAD, COL_COUNT };
	CComboBox m_level, m_component;
	CEdit m_search;
	CButton m_case, m_clear, m_copy, m_save, m_pause, m_scroll, m_folder;
	CListCtrl m_list;
	CStatic m_status;
	CFont m_font;
	CToolTipCtrl m_tips;
	CBrush m_backBrush;
	DialogPalette m_pal;                             // the toolbar controls: the colors of the themed dialogs
	DialogTheme::BrushCache m_brushes;
	void ThemeControls();
	COLORREF m_back = RGB(255, 255, 255), m_text = RGB(0, 0, 0);

	std::deque<Log::Record> m_records;              // copy of the log history (bounded like it)
	std::vector<const Log::Record*> m_view;          // records shown (filter applied), in order
	unsigned long long m_lastSeq = 0;               // last record read from the log
	unsigned long long m_clearedSeq = 0;            // Clear: records up to this one are hidden
	bool m_bPending = false;
	bool m_bPaused = false;
	bool m_bAutoScroll = true;
	int m_nLevelFilter = 2;
	CString m_strComponent;                          // empty: all
	CString m_strSearch;
	bool m_bMatchCase = false;
	std::vector<CString> m_components;
	unsigned long long m_counts[6] = {};

	void Layout();
	void ReadNewRecords();
	void Rebuild();
	bool Matches(const Log::Record& r) const;
	void UpdateStatus();
	void AddComponent(const std::wstring& c);
	CString RecordText(const Log::Record& r) const;
	CString SelectedText(bool bAllShown) const;
	CString SelectedPath() const;
	void CopyToClipboard(const CString& s);
	void SaveAs();
	void ShowContextMenu(CPoint pt);
	void SelectNextMatch(bool bForward);

	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam);
	virtual BOOL OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnDestroy();
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint pt);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg LRESULT OnLogRecords(WPARAM, LPARAM);
	DECLARE_MESSAGE_MAP()
};

class CMessagePane : public CDockPaneBase
{
public:
	DECLARE_DYNCREATE(CMessagePane)
	CMessagePane();
	virtual ~CMessagePane();
	void ClearAll() { m_panel.ClearDisplay(); }
	COutputPanel& Panel() { return m_panel; }

protected:
	virtual void UpdateUIVisual();
	COutputPanel m_panel;
	afx_msg LRESULT OnDockPaneUpdate(WPARAM wParam, LPARAM lParam);
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnSetFocus(CWnd* pOldWnd);
	DECLARE_MESSAGE_MAP()
};
