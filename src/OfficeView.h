/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The Office document tab (see doc/dev/office_viewer.md): a toolbar, a find bar, a message bar and one of
//   Word       : the document converted to sanitized HTML, shown by WebView2 (scripts off, CSP, no network)
//   Excel      : a virtualized cell grid (GDI) with a formula bar and sheet tabs
//   PowerPoint : the current slide drawn by Direct2D (worker thread), lazy thumbnails, speaker notes
// The document is converted on the Office worker thread; nothing in this view writes the file.

#include "resource.h"
#include "ViewBase.h"
#include "OfficeCore.h"
#include "OfficeWord.h"
#include "OfficeExcel.h"
#include "OfficeSlides.h"
#include "OfficeRender.h"
#include <wrl/client.h>
#include "webview2/WebView2.h"
#include <deque>
#include <functional>
#include <list>
#include <set>

class COfficeDoc;
class COfficeView;

namespace OfficeViewer
{
	constexpr UINT WM_OFFICE_RESULTS = WM_APP + 0x340;   // to the view: worker results are waiting (no payload)

	// one background thread for all Office tabs: conversion, sheets, slides, thumbnails, search
	void Submit(std::function<void()> task, bool bUrgent);
	void Shutdown();
	bool IsWorkerThread();
	Office::Slides::Renderer& ThreadRenderer();   // on the worker thread

	enum class ResultKind { Loaded, Sheet, SlideImage, Thumbnail, SearchSheet, SearchSlides, Media };

	struct Result
	{
		ResultKind kind = ResultKind::Loaded;
		unsigned generation = 0;
		int index = 0;                    // sheet, slide
		int width = 0;                    // rendered width
		int matches = 0;
		std::wstring query;
		Office::Status status;
		double milliseconds = 0;
		std::shared_ptr<Office::Word::Document> word;
		std::shared_ptr<Office::Excel::Workbook> book;
		std::shared_ptr<Office::Excel::Sheet> sheet;
		std::shared_ptr<Office::Slides::Presentation> pres;
		std::shared_ptr<Office::Slides::Slide> slide;
		std::shared_ptr<Office::Bitmap> bitmap;
		std::shared_ptr<Office::Properties> props;
		std::vector<std::pair<uint32_t, uint32_t>> cells;   // sheet search: (row, column)
		std::vector<int> counts;                             // slide search: matches per slide
		std::vector<std::wstring> warnings;
		std::string bytes;                                   // media: the picture served to the Word page
		std::wstring contentType;
		int httpStatus = 0;
	};

	// shared by a view and the worker; outlives the view while tasks run
	struct Sink
	{
		HWND hWnd = nullptr;
		std::atomic<bool> closed{ false };
		std::atomic<unsigned> generation{ 1 };   // document generation: results of an older one are dropped
		std::mutex mutex;
		std::vector<Result> results;
		bool posted = false;
		void Deliver(Result&& r);
	};
}

class COfficeToolbar : public CWnd
{
public:
	struct Item { UINT nID; const char* szIcon; LPCTSTR szText; LPCTSTR szTip; int nKind; CRect rect; };   // kind: 0 button, 1 separator, 2 zoom label, 3 text button
	COfficeView* m_pView = nullptr;
	std::vector<Item> m_items;
	CFont m_font;
	CToolTipCtrl m_tips;
	std::vector<UINT_PTR> m_tipIds;   // the tools added by Relayout (ids are item indexes + 1: separators have none)
	CString m_strStatus;
	int m_nHot = -1;
	int m_nHeight = 34;
	void Build(Office::Kind kind);
	void Relayout();
	void SetStatus(const CString& s) { if (s != m_strStatus) { m_strStatus = s; if (GetSafeHwnd()) Invalidate(FALSE); } }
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

class COfficeFindBar : public CWnd
{
public:
	COfficeView* m_pView = nullptr;
	CEdit m_edit;
	CButton m_prev, m_next, m_close;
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

// the message bar: content the viewer does not show, large file notice (click: Document Information)
class COfficeMessageBar : public CWnd
{
public:
	COfficeView* m_pView = nullptr;
	CString m_strText;
	CFont m_font;
	CRect m_rcClose;
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
	DECLARE_MESSAGE_MAP()
};

// ---- Excel

class COfficeGrid : public CWnd
{
public:
	COfficeView* m_pView = nullptr;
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
	afx_msg void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg UINT OnGetDlgCode() { return DLGC_WANTARROWS | DLGC_WANTCHARS; }
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint pt);
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnSetFocus(CWnd* pOldWnd);
	afx_msg void OnKillFocus(CWnd* pNewWnd);
	DECLARE_MESSAGE_MAP()
};

class COfficeSheetTabs : public CWnd
{
public:
	COfficeView* m_pView = nullptr;
	CFont m_font, m_fontItalic;
	int m_nFirst = 0;                    // first tab shown
	std::vector<std::pair<int, CRect>> m_tabs;   // sheet index, rectangle
	CRect m_rcLeft, m_rcRight;
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	DECLARE_MESSAGE_MAP()
};

// ---- PowerPoint

class COfficeSlideCanvas : public CWnd
{
public:
	COfficeView* m_pView = nullptr;
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint pt);
	afx_msg void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg UINT OnGetDlgCode() { return DLGC_WANTARROWS; }
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint pt);
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	DECLARE_MESSAGE_MAP()
};

class COfficeThumbnails : public CWnd
{
public:
	COfficeView* m_pView = nullptr;
	int m_nScroll = 0;
	std::vector<CRect> m_rects;          // list coordinates
	void Layout();
	void EnsureVisible(int nSlide);
	void UpdateScrollBar();
	int ListHeight() const { return m_rects.empty() ? 0 : m_rects.back().bottom + 8; }
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	DECLARE_MESSAGE_MAP()
};

class COfficeView : public CViewBase
{
	friend class COfficeToolbar;
	friend class COfficeFindBar;
	friend class COfficeMessageBar;
	friend class COfficeGrid;
	friend class COfficeSheetTabs;
	friend class COfficeSlideCanvas;
	friend class COfficeThumbnails;
protected:
	COfficeView();
	DECLARE_DYNCREATE(COfficeView)

public:
	COfficeDoc* GetOfficeDocument() const;
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual void OnInitialUpdate();
	virtual void UpdatePreviewFileContent();

	// state (status bar, File Information, tests)
	enum class State { Loading, Ready, Failed, Cancelled };
	State GetState() const { return m_state; }
	Office::Kind GetKind() const { return m_kind; }
	CString StatusSummary() const;        // "3 sheets", "12 slides", "2,345 words"
	CString InformationText() const;      // Document Information (also File > File Information)
	void Execute(UINT nID);

protected:
	virtual ~COfficeView();
	virtual void OnDraw(CDC*) {}
	virtual void UpdateFileLastWriteTime(const CString& strFilePath);
	virtual int WatchFileSystemState();
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif

	// ---- common
	State m_state = State::Loading;
	Office::Kind m_kind = Office::Kind::Unknown;
	std::shared_ptr<OfficeViewer::Sink> m_sink;
	Office::CancelFlag m_cancel;
	std::shared_ptr<bool> m_alive;
	Office::Status m_failure;
	std::shared_ptr<Office::Package> m_package;
	std::shared_ptr<Office::Properties> m_props;
	std::vector<std::wstring> m_warnings;   // the document's
	double m_dLoadMs = 0;
	ULONGLONG m_nLoadStart = 0;
	bool m_bMessageBar = false;
	bool m_bMessageBarClosed = false;
	bool m_bFindBar = false;
	CString m_strFind;
	int m_nMatchCount = 0;
	int m_nMatchCurrent = 0;              // 1-based, 0: none
	float m_dpi = 1.0f;                   // device pixels per 96-dpi pixel
	FILETIME m_FileSystemTime = {};
	BOOL m_bIsWatchFileProcessing = FALSE;
	bool m_bDark = false;
	CRect m_rcContent;

	COfficeToolbar m_toolbar;
	COfficeFindBar m_findBar;
	COfficeMessageBar m_messageBar;
	CButton m_btnCancel, m_btnRetry;
	CFont m_fontPanel;

	void StartLoad();
	void ApplyResults();
	void OnLoaded(OfficeViewer::Result& r);
	void ShowFailure(const Office::Status& st);
	void RecalcLayout();
	void ReloadDocument(bool bInteractive);
	void UpdateMessageBar();
	void ShowFindBar(bool bShow);
	void Find(int nDirection);            // 0 new search, 1 next, -1 previous
	void UpdateFindStatus();
	void ShowInformation();
	std::vector<std::wstring> Notices() const;   // the document's, the current sheet's or slide's
	void CopyText(const CString& strText);
	void OpenExternalLink(const std::wstring& address);   // asks first; web and mail addresses only
	bool IsCommandEnabled(UINT nID) const;
	bool IsCommandChecked(UINT nID) const;
	int ZoomPercent() const;
	void Zoom(int nDirection);            // +1, -1, 0 reset
	void ZoomFit();
	void PaintPanel(CDC& dc);
	COLORREF ContentBackground() const;

	// ---- Word (WebView2)
	std::shared_ptr<Office::Word::Document> m_word;
	Microsoft::WRL::ComPtr<ICoreWebView2Environment> m_environment;
	Microsoft::WRL::ComPtr<ICoreWebView2Controller> m_controller;
	Microsoft::WRL::ComPtr<ICoreWebView2> m_webview;
	std::wstring m_strPageUri;
	std::string m_strPage;
	bool m_bBrowserFailed = false;
	HRESULT m_hrBrowser = S_OK;
	bool m_bPageLoaded = false;
	bool m_bCreatingBrowser = false;
	int m_nMediaRequest = 0;
	struct MediaRequest { Microsoft::WRL::ComPtr<ICoreWebView2WebResourceRequestedEventArgs> args; Microsoft::WRL::ComPtr<ICoreWebView2Deferral> deferral; };
	std::map<int, MediaRequest> m_media;
	void OnMedia(OfficeViewer::Result& r);
	double m_wordZoom = 1.0;
	int m_nBlockedRequests = 0;
	std::deque<std::pair<std::wstring, bool>> m_links;
	void CreateBrowser();
	void OnControllerReady(HRESULT hr, ICoreWebView2Controller* pController);
	void CloseBrowser();
	void NavigateWord();
	bool IsPageUri(const std::wstring& uri) const;
	void Respond(ICoreWebView2WebResourceRequestedEventArgs* args, int nStatus, const std::string& data, const std::wstring& contentType);
	void ServeMedia(ICoreWebView2WebResourceRequestedEventArgs* args, const std::wstring& uri);
	void RunScript(const std::wstring& script, std::function<void(const std::wstring& json)> done = nullptr);
	void OnBrowserKey(ICoreWebView2AcceleratorKeyPressedEventArgs* args);
	bool RouteBrowserKey(UINT vk, bool bCtrl, bool bShift, bool bAlt, bool bSystemKey, LPARAM lParam);
	void RunKeyCommand(UINT nCommand);
	void ShowWordContextMenu(ICoreWebView2ContextMenuRequestedEventArgs* args);
	void SetWordZoom(double zoom);
	afx_msg LRESULT OnOpenLinks(WPARAM, LPARAM);
	afx_msg LRESULT OnKeyCommand(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnAppKey(WPARAM wParam, LPARAM lParam);

	// ---- Excel
	std::shared_ptr<Office::Excel::Workbook> m_book;
	struct SheetEntry { int index; std::shared_ptr<Office::Excel::Sheet> sheet; };
	std::list<SheetEntry> m_sheets;       // loaded sheets, most recent first (bounded)
	std::set<int> m_sheetPending;
	int m_nSheet = 0;
	std::shared_ptr<Office::Excel::Sheet> m_sheet;   // the current one (nullptr: loading)
	COfficeGrid m_grid;
	COfficeSheetTabs m_tabs;
	CEdit m_editAddress, m_editFormula;
	CStatic m_staticFx, m_staticNote;
	CFont m_fontFormula;
	double m_excelZoom = 1.0;
	bool m_bFormulaBar = true;
	bool m_bGridLines = true;
	// geometry of the current sheet (device pixels at the current zoom)
	int m_nDefaultRow = 20, m_nHeaderW = 46, m_nHeaderH = 20;
	uint32_t m_nExtentRows = 1000, m_nExtentCols = 52;
	std::vector<int> m_colX;                                 // m_nExtentCols + 1 positions
	std::vector<std::pair<uint32_t, int>> m_rowDelta;        // rows whose height is not the default: (row, height - default)
	std::vector<long long> m_rowDeltaSum;                    // sum of the deltas before each entry
	int m_nScrollX = 0, m_nScrollY = 0;                      // scrollable part, pixels
	uint32_t m_selRow = 0, m_selCol = 0;                     // active cell
	uint32_t m_anchorRow = 0, m_anchorCol = 0;               // other corner of the selection
	bool m_bSelecting = false;
	bool m_bKeepSelection = false;                          // reload: the selection and scroll position stay
	bool m_bInitialScroll = false;                          // a sheet just shown: its active cell is brought into view again when the grid gets its size
	bool m_bPendingSelect = false;                          // Go To another sheet: selected when it is loaded
	uint32_t m_pendingRow = 0, m_pendingCol = 0, m_pendingRow2 = 0, m_pendingCol2 = 0;
	struct VisibleMerge { Office::Excel::Range range; };
	std::vector<std::pair<uint32_t, uint32_t>> m_cellMatches;
	unsigned m_nSearchGeneration = 0;
	std::map<std::wstring, CFont*> m_fonts;
	void ShowSheet(int nSheet);
	void RequestSheet(int nSheet);
	void OnSheetLoaded(OfficeViewer::Result& r);
	void PrepareGeometry();
	long long RowY(uint32_t r) const;
	int RowHeight(uint32_t r) const;
	uint32_t RowAt(long long y) const;
	int ColX(uint32_t c) const { return c < m_colX.size() ? m_colX[c] : m_colX.back(); }
	int ColWidth(uint32_t c) const { return ColX(c + 1) - ColX(c); }
	uint32_t ColAt(int x) const;
	CRect GridViewport() const;
	CPoint GridOrigin(bool bFrozenRows, bool bFrozenCols) const;   // screen position of row 0 / column 0
	bool CellAtPoint(CPoint pt, uint32_t& row, uint32_t& col) const;
	CRect CellRect(uint32_t row, uint32_t col) const;               // screen, current scroll
	void PaintGrid(CDC& dc, const CRect& rcClient);
	void PaintCells(CDC& dc, const CRect& clip, CPoint origin, uint32_t r0, uint32_t r1, uint32_t c0, uint32_t c1);
	void PaintHeaders(CDC& dc, const CRect& rcClient);
	CFont* CellFont(const Office::Excel::Font& f);
	void ClearFonts();
	void SetGridScroll(int x, int y);
	void UpdateGridScrollBars();
	void SelectCell(uint32_t row, uint32_t col, bool bExtend);
	void EnsureCellVisible(uint32_t row, uint32_t col);
	void MoveSelection(int dRow, int dCol, bool bExtend, bool bJump);
	void UpdateFormulaBar();
	void GoToAddress(const CString& strAddress);
	void CopyCells();
	void ApplyInitialScroll();
	std::wstring SelectionTsv(bool& bTruncated, unsigned long long& nCells) const;   // the text Copy puts on the clipboard
	void OpenCellLink(uint32_t row, uint32_t col);
	void SetExcelZoom(double zoom);
	bool IsHiddenRow(uint32_t r) const;
	bool IsHiddenCol(uint32_t c) const { return ColWidth(c) <= 0; }
	void ShowGridMenu(CPoint ptScreen);
	void JumpToEdge(uint32_t& row, uint32_t& col, int dRow, int dCol) const;
	void EnsureExtent(uint32_t row, uint32_t col);
	void SelectRange(uint32_t r1, uint32_t c1, uint32_t r2, uint32_t c2, bool bScroll);
	CFont* HeaderFont();
	std::wstring CellDisplay(uint32_t row, uint32_t col) const;

	// ---- PowerPoint
	std::shared_ptr<Office::Slides::Presentation> m_pres;
	int m_nSlide = 0;
	std::shared_ptr<Office::Slides::Slide> m_slide;          // the current slide's model (from its last render)
	std::shared_ptr<Office::Bitmap> m_slideBitmap;
	int m_nSlideBitmapIndex = -1, m_nSlideBitmapWidth = 0;
	std::wstring m_strSlideHighlight;
	int m_nSlideHighlightCurrent = -1;
	bool m_bSlideRenderPending = false;
	std::shared_ptr<std::atomic<unsigned>> m_slideLatest = std::make_shared<std::atomic<unsigned>>(0);   // newest slide render asked (older ones are skipped)
	COfficeSlideCanvas m_canvas;
	COfficeThumbnails m_thumbs;
	CEdit m_editNotes;
	bool m_bThumbnails = true;
	bool m_bNotes = false;
	int m_nThumbWidth = 200;
	double m_slideZoom = 0;                                 // 0: fit
	int m_nSlideScrollX = 0, m_nSlideScrollY = 0;
	struct Thumb { std::shared_ptr<Office::Bitmap> bitmap; bool hidden = false; unsigned long long use = 0; };
	std::map<int, Thumb> m_thumbCache;
	std::set<int> m_thumbPending;
	size_t m_nThumbBytes = 0;
	unsigned long long m_nUse = 0;
	std::vector<int> m_slideMatchCounts;                    // per slide (search)
	std::shared_ptr<std::atomic<unsigned>> m_searchLatest = std::make_shared<std::atomic<unsigned>>(0);
	int m_nWheel = 0;                                       // canvas: wheel turns not used yet
	std::vector<std::wstring> m_slideWarnings;              // of the current slide
	void ShowSlide(int nSlide);
	void RequestSlideImage();
	void RequestThumbnail(int nSlide);
	void OnSlideImage(OfficeViewer::Result& r);
	void OnThumbnail(OfficeViewer::Result& r);
	CRect SlideRect() const;                                 // where the slide is drawn in the canvas (client)
	int SlideRenderWidth() const;
	void PaintSlide(CDC& dc, const CRect& rcClient);
	void PaintThumbnails(CDC& dc, const CRect& rcClient);
	void SetSlideZoom(double zoom);
	void UpdateSlideScrollBars();
	void CopySlidePicture();
	void FindInSlides(int nDirection);

	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnDestroy();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnSetFocus(CWnd* pOldWnd);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnPaint();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg LRESULT OnWorkerResults(WPARAM, LPARAM);
	afx_msg void OnCommandRange(UINT nID);
	afx_msg void OnUpdateCommandRange(CCmdUI* pCmdUI);
	afx_msg void OnDisableUpdate(CCmdUI* pCmdUI);
	afx_msg void OnEditCopy();
	afx_msg void OnUpdateEditCopy(CCmdUI* pCmdUI);
	afx_msg void OnEditSelectAll();
	afx_msg void OnQuickSearch();
	afx_msg BOOL OnViewZoom(UINT nID);
	afx_msg void OnUpdateEnabled(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorEncoding(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorLanguage(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorCaret(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorEmpty(CCmdUI* pCmdUI);
	afx_msg void OnCancelButton();
	afx_msg void OnRetryButton();
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg LRESULT OnTestQuery(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};
