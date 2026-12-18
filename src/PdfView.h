/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Read-only PDF viewer (PDFium through Pdf::Engine): toolbar, sidebar (page thumbnails, outline),
// continuous pages, search bar, text selection and copy. Nothing here can write the PDF file.

#include "ViewBase.h"
#include "PdfEngine.h"
#include <set>

class CPdfDoc;
class CPdfView;

// results of engine tasks, delivered to the view (shared with the tasks; outlives the view if needed)
struct PdfViewSink
{
	HWND hWnd = nullptr;
	std::atomic<bool> bClosed{ false };
	std::atomic<unsigned> nRenderGeneration{ 1 };
	std::atomic<unsigned> nSearchGeneration{ 1 };
	std::mutex mutex;
	bool bNotifyPosted = false;
	struct Rendered { HBITMAP hBitmap; int nPage; int nWidth; int nHeight; float scale; int nRotation; RECT clip; bool bThumbnail; unsigned nGeneration; };
	std::vector<Rendered> rendered;
	std::vector<std::pair<int, std::shared_ptr<const Pdf::PageText>>> texts;
	std::vector<Pdf::Match> matches;
	unsigned nMatchGeneration = 0;
	int nSearchedPages = 0;
	bool bSearchDone = false;
	void Notify();   // posts one wake-up message to the view (coalesced)
	~PdfViewSink();
};

class CPdfToolbar : public CWnd
{
public:
	struct Item { UINT nID; const char* szIcon; LPCTSTR szText; LPCTSTR szTip; int nKind; CRect rect; };   // kind: 0 button, 1 separator, 2 page box, 3 zoom box, 4 page count
	CPdfView* m_pView = nullptr;
	std::vector<Item> m_items;
	CEdit m_editPage;
	CFont m_font;
	CToolTipCtrl m_tips;
	int m_nHot = -1;
	int m_nHeight = 34;
	void Build();
	void Relayout();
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

class CPdfCanvas : public CWnd
{
public:
	CPdfView* m_pView = nullptr;
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnMouseHWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint pt);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnLButtonDblClk(UINT nFlags, CPoint pt);
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint pt);
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	DECLARE_MESSAGE_MAP()
};

class CPdfSidebar : public CWnd
{
public:
	CPdfView* m_pView = nullptr;
	CTreeCtrl m_tree;
	int m_nTab = 0;             // 0 thumbnails, 1 outline
	int m_nScroll = 0;          // thumbnails scroll position (pixels)
	int m_nHeaderHeight = 28;
	std::vector<CRect> m_thumbRects;   // in list coordinates
	void LayoutThumbnails();
	void EnsureVisible(int nPage);
	int ListHeight() const { return m_thumbRects.empty() ? 0 : m_thumbRects.back().bottom + 8; }
	void UpdateScrollBar();
	void SetTab(int nTab);
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnTreeSelChanged(NMHDR* pNMHDR, LRESULT* pResult);
	DECLARE_MESSAGE_MAP()
};

class CPdfSearchBar : public CWnd
{
public:
	CPdfView* m_pView = nullptr;
	CEdit m_edit;
	CButton m_prev, m_next, m_case, m_word, m_close;
	CStatic m_status;
	CFont m_font;
	void Relayout();
protected:
	afx_msg void OnPaint();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};

class CPdfView : public CViewBase
{
	friend class CPdfToolbar;
	friend class CPdfCanvas;
	friend class CPdfSidebar;
	friend class CPdfSearchBar;
protected:
	CPdfView() {}
	DECLARE_DYNCREATE(CPdfView)

public:
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual void OnInitialUpdate();
	virtual void UpdatePreviewFileContent();
	void OnDocumentLoaded();   // CPdfDoc loaded (or reloaded) its Pdf::Document
	// for tests and the status bar
	int CurrentPage() const { return m_nCurrentPage; }
	int PageCount() const { return m_pdf ? m_pdf->PageCount() : 0; }

protected:
	virtual void UpdateFileLastWriteTime(const CString& strFilePath);
	virtual int WatchFileSystemState();
	virtual void OnDraw(CDC*) {}
	virtual ~CPdfView();
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif

	// ---- state
	std::shared_ptr<Pdf::Document> m_pdf;
	std::shared_ptr<PdfViewSink> m_sink;
	CPdfToolbar m_toolbar;
	CPdfCanvas m_canvas;
	CPdfSidebar m_sidebar;
	CPdfSearchBar m_searchBar;
	bool m_bSidebar = true;
	int m_nSidebarWidth = 0;
	bool m_bSearchBar = false;
	bool m_bSplitterDrag = false;
	enum ZoomMode { ZOOM_CUSTOM, ZOOM_FIT_WIDTH, ZOOM_FIT_PAGE };
	ZoomMode m_zoomMode = ZOOM_FIT_WIDTH;
	float m_zoom = 1.0f;         // 1 = 100 %
	int m_nRotation = 0;         // view rotation, 0..3 clockwise
	float m_dpiScale = 1.0f;     // device pixels per point at 100 % (dpi / 72)
	int m_nSpacing = 12;
	std::vector<CRect> m_pageRects;   // device pixels, document space
	int m_nContentWidth = 0;
	int m_nContentHeight = 0;
	int m_nScrollX = 0;
	int m_nScrollY = 0;
	int m_nCurrentPage = 0;
	bool m_bHandTool = false;
	FILETIME m_FileSystemTime = {};
	BOOL m_bIsWatchFileProcessing = FALSE;
	BOOL m_bDocumentReadOnly = FALSE;

	// rendering cache (bounded)
	struct CacheEntry { HBITMAP hBitmap; int nPage; float scale; int nRotation; CRect clip; int nWidth; int nHeight; size_t nBytes; unsigned long long nLastUse; };
	std::vector<CacheEntry> m_cache;
	std::vector<CacheEntry> m_thumbs;
	size_t m_nCacheBytes = 0;
	size_t m_nThumbBytes = 0;
	unsigned long long m_nUseCounter = 0;
	std::set<std::wstring> m_pending;           // render requests in flight (key)
	std::map<int, std::shared_ptr<const Pdf::PageText>> m_texts;
	std::set<int> m_textPending;

	// selection (character positions: [start, end) over the page range)
	struct TextPos { int nPage = -1; int nIndex = 0; };
	TextPos m_selAnchor, m_selFocus;
	bool m_bSelecting = false;
	bool m_bPanning = false;
	CPoint m_ptPanStart;
	int m_nPanScrollX = 0, m_nPanScrollY = 0;

	// search
	CString m_strQuery;
	bool m_bMatchCase = false;
	bool m_bWholeWord = false;
	std::vector<Pdf::Match> m_matches;
	int m_nCurrentMatch = -1;
	int m_nSearchedPages = 0;
	bool m_bSearchDone = true;
	unsigned m_nSearchGeneration = 0;
	bool m_bWantFirstMatch = false;
	bool m_bHasTextLayer = true;

	// ---- layout and geometry (one place for every coordinate conversion)
	void RecalcLayout();
	void LayoutPages(bool bKeepPosition);
	float RenderScale() const { return m_zoom * m_dpiScale; }
	CRect ViewportRect() const;   // canvas client size
	int PageAtDocPoint(CPoint pt, bool bNearest) const;
	bool DocToPage(int nPage, CPoint ptDoc, float& x, float& y) const;      // document pixels -> page display points
	CRect PageRectToDoc(int nPage, const Pdf::RectF& rect) const;            // page display points -> document pixels
	CPoint ClientToDoc(CPoint pt) const { return CPoint(pt.x + m_nScrollX, pt.y + m_nScrollY); }
	void SetScroll(int x, int y);
	void UpdateScrollBars();
	void UpdateCurrentPage();
	void ScrollToPage(int nPage, float yPoints = 0);
	void ScrollRectIntoView(const CRect& rcDoc);
	void SetZoom(float zoom, ZoomMode mode, CPoint* pAnchorClient = nullptr);
	float FitZoom(ZoomMode mode) const;
	void Rotate(int nDelta);

	// ---- rendering
	void PaintCanvas(CDC& dc, const CRect& rcClient);
	void RequestRender(int nPage, const CRect& clip, int nPriority);
	void RequestThumbnail(int nPage, int nWidth);
	const CacheEntry* FindBitmap(int nPage, const CRect& visible, bool& bExact);
	void TrimCache(std::vector<CacheEntry>& cache, size_t& nBytes, size_t nBudget, int nProtectFirst, int nProtectLast);
	void ClearCaches();
	LRESULT OnEngineResults(WPARAM, LPARAM);
	std::shared_ptr<const Pdf::PageText> PageTextNow(int nPage);   // waits for the engine (copy, select all)
	void RequestText(int nPage);

	// ---- selection and links
	bool HitTestText(CPoint ptDoc, TextPos& pos, bool bNearest);
	std::vector<CRect> RangeRects(int nPage, int nStart, int nEnd) const;
	void SelectionRange(TextPos& a, TextPos& b) const;
	bool HasSelection() const;
	void CopySelection();
	void SelectAll();
	const Pdf::Link* LinkAt(CPoint ptDoc, int& nPage) const;
	void FollowLink(const Pdf::Link& link);

	// ---- search
	void ShowSearchBar(bool bShow);
	void StartSearch();
	void FindNext(bool bForward);
	void UpdateSearchStatus();

	// ---- navigation commands
	void GoToPageFromBox();
	void ShowZoomMenu(CPoint ptScreen);
	void Execute(UINT nID);
	bool IsCommandChecked(UINT nID) const;

	CString GetPdfPath() const;
	void ReloadDocument();

	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnDestroy();
	afx_msg void OnSetFocus(CWnd* pOldWnd);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnPaint();
	afx_msg void OnLButtonDown(UINT nFlags, CPoint pt);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnDisableUpdate(CCmdUI* pCmdUI);
	afx_msg void OnCommandRange(UINT nID);
	// toolbar and View > Zoom: the zoom of this viewer
	afx_msg BOOL OnViewZoom(UINT nID);
	afx_msg void OnUpdateViewZoom(CCmdUI* pCmdUI);
	static UINT ViewZoomCommand(UINT nID);
	afx_msg void OnQuickSearch();
	afx_msg void OnUpdateQuickSearch(CCmdUI* pCmdUI);
	afx_msg void OnUpdateCommandRange(CCmdUI* pCmdUI);
	afx_msg void OnEditCopy();
	afx_msg void OnUpdateEditCopy(CCmdUI* pCmdUI);
	afx_msg void OnEditSelectAll();
	afx_msg void OnUpdateIndicatorEncoding(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorLanguage(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorCaret(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorEmpty(CCmdUI* pCmdUI);
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};
