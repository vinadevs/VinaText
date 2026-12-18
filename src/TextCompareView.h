/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The comparison tab: toolbar, find bar, message banner, side headers, the panes and the overview ruler.
//
//   side by side : two read-only Scintilla panes with the same rows (placeholder rows keep them aligned), scrolled
//                  together; unified: one pane with "-" / "+" rows and both line numbers
//   syntax       : a hidden Scintilla control per side holds the whole snapshot with its real lexer; the panes use
//                  container lexing and copy the styles of the source lines they show (placeholder, collapsed and
//                  hunk rows have their own styles)
//   model        : TextDiff::Result is the only model; rows, display lines, markers and the ruler are derived from it
//   worker       : reading files and comparing run on a thread; a generation number drops stale results; closing the
//                  tab cancels and joins it
// Nothing here writes a file, a document or the clipboard (except Copy, on request).

#include "ViewBase.h"
#include "TextCompare.h"
#include "Editor.h"
#include <atomic>
#include <memory>
#include <set>
#include <thread>

class CTextCompareDoc;
class CTextCompareView;

class CCompareToolbar : public CWnd
{
public:
	struct Item { UINT nID; const char* szIcon; LPCTSTR szText; LPCTSTR szTip; int nKind; CRect rect; };   // kind: 0 button, 1 separator, 3 status, 4 drop-down text button
	CTextCompareView* m_pView = nullptr;
	std::vector<Item> m_items;
	CFont m_font;
	CToolTipCtrl m_tips;
	CString m_strStatus;
	int m_nHot = -1;
	int m_nHeight = 34;
	void Build();
	void Relayout();
	void SetStatus(const CString& s) { if (s != m_strStatus) { m_strStatus = s; if (GetSafeHwnd()) Invalidate(FALSE); } }
	CString ItemText(const Item& item) const;
	CRect ItemRect(UINT nID) const;
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg void OnMouseLeave();
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};

class CCompareFindBar : public CWnd
{
public:
	CTextCompareView* m_pView = nullptr;
	bool m_bGoTo = false;          // Go to Line instead of Find
	CEdit m_edit;
	CButton m_prev, m_next, m_case, m_word, m_regex, m_close;
	CComboBox m_scope;             // Both sides / Original / Modified
	CStatic m_label, m_status;
	CFont m_font;
	void Relayout();
	void SetMode(bool bGoTo);
	int Scope() const;             // 0 both, 1 original, 2 modified
protected:
	afx_msg void OnPaint();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	DECLARE_MESSAGE_MAP()
};

// the difference ruler at the right: where the changes are and what is on screen; a click scrolls there
class CCompareOverview : public CWnd
{
public:
	CTextCompareView* m_pView = nullptr;
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnLButtonDown(UINT nFlags, CPoint pt);
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	void ScrollToPoint(CPoint pt);
	DECLARE_MESSAGE_MAP()
};

class CTextCompareView : public CViewBase
{
	friend class CCompareToolbar;
	friend class CCompareFindBar;
	friend class CCompareOverview;
protected:
	CTextCompareView();
	DECLARE_DYNCREATE(CTextCompareView)

public:
	enum class Layout { SideBySide, Unified };
	enum class Collapse { All, Context, Changes };

	struct Job;                                  // a comparison run by the worker thread
	CTextCompareDoc* GetCompareDocument() const;
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual void OnInitialUpdate();

	// from TextCompare (source documents, settings)
	void Refresh(bool bReloadSources);           // compares again (reloading the sources when asked)
	void OnSourceModified(CEditorDoc* pDoc);
	void OnSourceClosing(CEditorDoc* pDoc);
	void OnSourcePathChanged(CEditorDoc* pDoc);
	void OnSettingsChanged();

	// commands (toolbar, menus, keys, tests)
	void Execute(UINT nID);
	bool IsCommandEnabled(UINT nID) const;
	bool IsCommandChecked(UINT nID) const;

	// state (tests, status bar)
	bool IsBusy() const { return m_job != nullptr; }
	bool HasResult() const { return m_result != nullptr; }
	const TextDiff::Result* GetResult() const { return m_result.get(); }
	Layout GetLayout() const { return m_layout; }
	int CurrentChange() const { return m_nCurrent; }
	bool IsOutdated() const { return m_bOutdated; }
	CString DescribeState();                     // "key=value" lines for the tests
	CString SelectedTextForCopy(int nPane = -1); // what Copy puts on the clipboard
	CEditorCtrl* Pane(int i) { return i == 0 ? &m_left : (i == 1 ? &m_right : &m_unified); }
	int FocusedPane() const;                     // 0 left, 1 right, 2 unified
	bool Find(const CString& strText, bool bCase, bool bWord, bool bRegex, int nScope, int nDirection);   // 0 new search, 1 next, -1 previous
	bool GoToLine(int nLine, int nSide);         // 1-based source line; side 1 original, 2 modified
	void ExpandAtLine(int nPane, int nLine);
	int TestHashCheck();                         // panes vs snapshots: 1 when every shown row is the source text

protected:
	virtual ~CTextCompareView();
	virtual void OnDraw(CDC*) {}
	virtual void OnActivateView(BOOL bActivate, CView* pActivateView, CView* pDeactiveView);
	virtual BOOL OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult);
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif

	// ---- comparison
	void StartJob(bool bReload);
	void CancelJob();
	void JoinFinishedThreads(bool bAll);
	void ApplyResult(Job& job);

	// ---- display
	enum RowKind : uint8_t { ROW_SOURCE, ROW_GAP, ROW_HUNK };
	struct DisplayRow { uint8_t kind; uint32_t index; };   // source row (index in m_rows), gap (m_gaps) or hunk (m_hunks)
	struct Gap { uint32_t first, last; };                  // rows [first, last) not shown
	struct Hunk { uint32_t first, last; };                 // rows of a hunk (unified header)
	void BuildRows();
	void BuildDisplay(int nKeepRow = -1);
	void FillPane(CEditorCtrl& pane, int nSide);           // 0 left (original), 1 right (modified), 2 unified
	void SetupPaneStyles(CEditorCtrl& pane, int nSide);
	void SetupSourceControl(CEditorCtrl& ctrl, const TextCompare::Snapshot& snap, const TextCompare::Source& source);
	void StyleLines(CEditorCtrl& pane, int nSide, Sci_Position endPos);
	void StyleLine(CEditorCtrl& pane, int nSide, int nLine, std::vector<char>& styled, std::vector<char>& styles);
	void StyleVisible(CEditorCtrl& pane, int nSide);
	void UpdateMarginText(CEditorCtrl& pane, int nSide);
	bool SourceLineOf(int nSide, int nLine, int& srcSide, uint32_t& srcLine) const;   // display line -> source side (0 A, 1 B) and line
	int DisplayLineOfRow(uint32_t row) const;
	int DisplayLineOfSource(int srcSide, uint32_t line) const;
	void ExpandGap(uint32_t gap, int nKeepRow);
	void SetCollapse(Collapse mode);
	void SetLayout(Layout layout);
	void ApplyMarkers(CEditorCtrl& pane, int nSide);
	void ApplyInlineIndicators(CEditorCtrl& pane, int nSide);
	void ApplyFindIndicators();
	void UpdateCurrentMarker();
	void SyncScroll(int nFrom);
	void RecalcLayout();
	void ApplyThemeColors();
	COLORREF EditorBack() const;
	COLORREF EditorFore() const;

	// ---- navigation, find, copy
	int CaretRow() const;                                   // base row at the caret of the focused pane, -1 none
	void GoToChange(int nChange);
	void ShowFindBar(bool bShow, bool bGoTo = false);
	void CopyText(const CString& strText);
	CString CopyDifference(bool bAll);
	void ShowContextMenu(CPoint pt);
	void ShowOptionsMenu();
	void ShowLinesMenu();
	void ShowSummary();
	void OpenSource(int nSide);
	void SetOption(UINT nID);
	void RefreshStatus();
	CString StatusText() const;
	void CheckSourcesChanged();
	void SetBanner(int nKind, const CString& strText);     // 0 none, 1 information, 2 warning, 3 error
	CString HeaderText(int nSide) const;
	void PaintChrome(CDC& dc);

	// ---- state
	std::shared_ptr<Job> m_job;                             // running comparison, nullptr when none
	std::vector<std::thread> m_threads;
	std::vector<std::shared_ptr<Job>> m_finished;           // jobs whose threads may still be running
	unsigned m_nGeneration = 0;
	TextCompare::Snapshot m_snapA, m_snapB;
	std::unique_ptr<TextDiff::Result> m_result;
	TextDiff::Options m_resultOptions;
	CString m_strError;
	bool m_bOutdated = false;
	bool m_bCancelled = false;
	CString m_strSourceNote;                                // a source was closed, renamed or deleted
	double m_dLoadMs = 0, m_dCompareMs = 0, m_dDisplayMs = 0;

	Layout m_layout = Layout::SideBySide;
	Collapse m_collapse = Collapse::Context;
	int m_nContext = 3;
	bool m_bExpandAll = false;
	std::set<uint32_t> m_expanded;                          // first rows of the expanded gaps
	bool m_bOverview = true;
	TextDiff::InlineMode m_inlineMode = TextDiff::InlineMode::Words;

	std::vector<TextDiff::Row> m_rows;
	std::vector<DisplayRow> m_display;
	std::vector<Gap> m_gaps;
	std::vector<Hunk> m_hunks;
	std::vector<int> m_rowToDisplay;                        // base row -> display line (-1 hidden)
	std::vector<uint32_t> m_changeFirstRow;                 // change -> first base row
	std::vector<uint32_t> m_rowOfA, m_rowOfB;               // source line -> base row
	std::vector<uint8_t> m_marginDone[3];
	std::vector<uint8_t> m_styled[3];       // display lines styled from their source (the others are plain until shown)
	double m_dBuildMs = 0;
	bool m_bSameLanguage = true;
	int m_nCurrent = -1;
	bool m_bSyncing = false;
	bool m_bFilling = false;
	bool m_bReadOnlyPrompt = false;   // the read-only message is pending or shown (one at a time)
	void ReportEditAttempt(HWND hPane);

	// find
	struct Match { int side; uint32_t line; uint32_t start, end; };   // source side (0 A, 1 B), line, byte columns
	std::vector<Match> m_matches;
	int m_nMatch = -1;
	CString m_strFind;
	bool m_bFindCase = false, m_bFindWord = false, m_bFindRegex = false;
	int m_nFindScope = 0;
	bool m_bFindBar = false;

	// banner
	int m_nBannerKind = 0;
	CString m_strBanner;
	CRect m_rcBanner, m_rcHeader;

	CCompareToolbar m_toolbar;
	CCompareFindBar m_findBar;
	CCompareOverview m_overview;
	CEditorCtrl m_left, m_right, m_unified;                 // the panes
	CEditorCtrl m_srcA, m_srcB;                             // hidden: the snapshots with their lexers
	CFont m_fontHeader;
	int m_nLastFocusPane = 0;

	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnDestroy();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnSetFocus(CWnd* pOldWnd);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnPaint();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint pt);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg LRESULT OnCompareDone(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnReadOnlyAttempt(WPARAM wParam, LPARAM lParam);
	afx_msg void OnCommandRange(UINT nID);
	afx_msg void OnUpdateCommandRange(CCmdUI* pCmdUI);
	afx_msg void OnDisableUpdate(CCmdUI* pCmdUI);
	afx_msg void OnEditCopy();
	afx_msg void OnEditSelectAll();
	afx_msg void OnQuickSearch();
	afx_msg void OnUpdateEnabled(CCmdUI* pCmdUI);
	afx_msg BOOL OnViewZoom(UINT nID);
	afx_msg void OnUpdateIndicatorEncoding(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorLanguage(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorCaret(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorEol(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorMode(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorEmpty(CCmdUI* pCmdUI);
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};
