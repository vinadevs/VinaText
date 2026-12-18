/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The Markdown preview tab: toolbar, find bar and a WebView2 control that shows the rendered page.
//
// Security of the page (see doc/markdown_preview.md):
//   - JavaScript of the page is off and the Content-Security-Policy allows no script, frame, object, form or
//     connection; the view changes the page through ExecuteScript only (its own fixed scripts, with data as JSON)
//   - the page and its local images are served by this view (https://vinatext.md/...): images are read through
//     MarkdownResource (document folder policy); nothing else of the disk is reachable
//   - every navigation away from the page is cancelled; links are opened by VinaText (local files) or the browser
//     (web and mail addresses) only when the user clicked them
//   - new windows, downloads, permissions, web messages, host objects, script dialogs, autofill and DevTools are off

#include "ViewBase.h"
#include "MarkdownPreview.h"
#include <wrl/client.h>
#include "webview2/WebView2.h"
#include <deque>
#include <set>

class CMarkdownDoc;
class CMarkdownView;

class CMarkdownToolbar : public CWnd
{
public:
	struct Item { UINT nID; const char* szIcon; LPCTSTR szText; LPCTSTR szTip; int nKind; CRect rect; };   // kind: 0 button, 1 separator, 2 zoom label, 3 status text
	CMarkdownView* m_pView = nullptr;
	std::vector<Item> m_items;
	CFont m_font;
	CToolTipCtrl m_tips;
	CString m_strStatus;
	int m_nHot = -1;
	int m_nHeight = 34;
	void Build();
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

class CMarkdownFindBar : public CWnd
{
public:
	CMarkdownView* m_pView = nullptr;
	CEdit m_edit;
	CButton m_prev, m_next, m_case, m_close;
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

class CMarkdownView : public CViewBase
{
	friend class CMarkdownToolbar;
	friend class CMarkdownFindBar;
protected:
	CMarkdownView();
	DECLARE_DYNCREATE(CMarkdownView)

public:
	CMarkdownDoc* GetMarkdownDocument() const;
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual LRESULT WindowProc(UINT message, WPARAM wParam, LPARAM lParam);
	virtual void OnInitialUpdate();

	// from MarkdownPreview (the source document)
	void OnSourceModified();
	void OnSourceScrolled(int nLine);
	void OnSourceInfoChanged(bool bSaved);
	void OnSourceClosed();
	void OnSettingsChanged();
	void ScrollToAnchorWhenReady(const std::string& anchor);

	// state for tests and the status bar
	enum class State { Starting, Ready, Failed };
	State GetState() const { return m_state; }
	bool IsPageLoaded() const { return m_bLoaded; }
	unsigned AppliedGeneration() const { return m_nAppliedGeneration; }
	const std::vector<Markdown::Heading>& Outline() const { return m_outline; }
	double ZoomFactor() const { return m_zoom; }
	double LastRenderMilliseconds() const { return m_dLastRenderMs; }
	int FindMatchCount() const { return m_nMatchCount; }
	void Execute(UINT nID);
	void Find(const CString& strText, bool bMatchCase, int nDirection);   // nDirection: 0 new search, 1 next, -1 previous
	void RunScript(const std::wstring& script, std::function<void(const std::wstring& json)> done = nullptr);

protected:
	virtual ~CMarkdownView();
	virtual void OnDraw(CDC*) {}
	virtual void OnActivateView(BOOL bActivate, CView* pActivateView, CView* pDeactiveView);
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif

	// rendering
	void RequestRender();
	void ApplyRender(std::unique_ptr<MarkdownPreview::RenderOutput> out);
	std::string BuildPage();
	void UpdatePage(bool bStyle);
	std::string ReadSavedFile() const;
	void RefreshStatus();

	// browser
	void CreateBrowser();
	void OnEnvironmentReady(HRESULT hr, ICoreWebView2Environment* pEnvironment);
	void OnControllerReady(HRESULT hr, ICoreWebView2Controller* pController);
	void CloseBrowser();
	void ShowFallback(HRESULT hr);
	void Navigate();
	bool IsPageUri(const std::wstring& uri) const;
	void ServePage(ICoreWebView2WebResourceRequestedEventArgs* args);
	void ServeImage(ICoreWebView2WebResourceRequestedEventArgs* args, const std::wstring& uri);
	void Respond(ICoreWebView2WebResourceRequestedEventArgs* args, int nStatus, const std::string& data, const std::wstring& contentType, const std::wstring& extraHeaders);
	bool DryRun(const std::wstring& decision);
	void HandleLink(const std::wstring& uri, bool bUserInitiated);
	void OpenLocalLink(const std::string& address);
	void ScrollToAnchor(const std::string& anchor);
	void ScrollToLine(int nLine);
	void ShowContextMenu(ICoreWebView2ContextMenuRequestedEventArgs* args);
	enum : UINT { KEY_CLOSE_FIND = 1, KEY_APPLY_ZOOM = 2 };
	UINT KeyCommand(UINT vk, bool bCtrl, bool bShift, bool bAlt) const;
	void RunKeyCommand(UINT nCommand);
	void OnPageZoomChanged(double zoom);
	bool RouteBrowserKey(UINT vk, bool bCtrl, bool bShift, bool bAlt, bool bSystemKey, LPARAM lParam);
	bool HandleKey(UINT vk, bool bCtrl, bool bShift, bool bAlt);
	void OnBrowserKey(ICoreWebView2AcceleratorKeyPressedEventArgs* args);

	// commands
	void OpenSource(int nLine = 0);
	void ShowOutline();
	void ShowFindBar(bool bShow);
	void SetZoom(double zoom);
	void Print();
	void ExportHtml();
	void ExportPdf();
	void CopyText(const CString& strText);
	void SelectAll();
	void CopySelection();
	bool IsCommandEnabled(UINT nID) const;
	bool IsCommandChecked(UINT nID) const;
	void RecalcLayout();

	// ---- state
	State m_state = State::Starting;
	HRESULT m_hrFailure = S_OK;
	std::shared_ptr<bool> m_alive;
	std::shared_ptr<MarkdownPreview::Sink> m_sink;
	std::shared_ptr<std::atomic<bool>> m_closed;   // resource reads in flight
	unsigned m_nGeneration = 0;
	unsigned m_nAppliedGeneration = 0;
	bool m_bRenderPending = false;     // a render is waiting for the debounce timer
	bool m_bStale = false;             // the source changed while live preview is off
	bool m_bHaveContent = false;
	double m_dLastRenderMs = 0;
	size_t m_nLastSourceBytes = 0;
	std::string m_strBody;
	std::string m_strCodeCss;
	std::string m_strCss;              // theme and appearance
	std::string m_strServedPage;       // the page the browser loads
	std::vector<Markdown::Heading> m_outline;
	int m_nBlockedImages = 0;
	int m_nBlockedLinks = 0;
	int m_nBlockedRequests = 0;      // requests of the page to other places, refused
	int m_nBlockedNavigations = 0;   // navigations the user did not start, refused
	bool m_bTestDryRun = false;       // Debug tests: links are recorded, not opened
	std::wstring m_strTestDecisions;
	Markdown::Options m_options;

	Microsoft::WRL::ComPtr<ICoreWebView2Environment> m_environment;
	Microsoft::WRL::ComPtr<ICoreWebView2Controller> m_controller;
	Microsoft::WRL::ComPtr<ICoreWebView2> m_webview;
	std::wstring m_strPageUri;
	bool m_bNavigating = false;
	bool m_bLoaded = false;
	bool m_bUpdateAfterLoad = false;
	int m_nPendingLine = 0;            // scroll synchronization
	int m_nSourceLine = 0;             // last line of the source (for activation)
	std::string m_strPendingAnchor;
	double m_zoom = 1.0;
	bool m_bSync = true;
	CRect m_rcBrowser;

	struct ResourceJob;
	struct PendingResource;
	std::vector<std::shared_ptr<PendingResource>> m_resources;
	std::deque<std::pair<std::wstring, bool>> m_links;   // clicked links, opened after the event returns

	// find
	bool m_bFindBar = false;
	CString m_strFind;
	bool m_bMatchCase = false;
	int m_nMatchCount = 0;
	int m_nMatchCurrent = 0;

	CMarkdownToolbar m_toolbar;
	CMarkdownFindBar m_findBar;
	CButton m_btnRuntime, m_btnRetry;
	CFont m_fontPanel;

	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnDestroy();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnSetFocus(CWnd* pOldWnd);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnPaint();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg LRESULT OnRendered(WPARAM, LPARAM);
	afx_msg LRESULT OnResourceLoaded(WPARAM, LPARAM);
	afx_msg LRESULT OnOpenLinks(WPARAM, LPARAM);
	afx_msg void OnCommandRange(UINT nID);
	afx_msg void OnUpdateCommandRange(CCmdUI* pCmdUI);
	afx_msg void OnDisableUpdate(CCmdUI* pCmdUI);
	afx_msg void OnEditCopy();
	afx_msg void OnEditSelectAll();
	afx_msg void OnQuickSearch();
	afx_msg void OnPrintCommand();
	afx_msg BOOL OnViewZoom(UINT nID);
	afx_msg void OnUpdateEnabled(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorEncoding(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorLanguage(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorCaret(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorEmpty(CCmdUI* pCmdUI);
	afx_msg void OnRuntimeButton();
	afx_msg void OnRetryButton();
	afx_msg LRESULT OnKeyCommand(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnAppKey(WPARAM wParam, LPARAM lParam);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};
