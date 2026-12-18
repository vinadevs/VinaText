/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The archive tab: toolbar, path and search bar, folder tree, virtual list, preview pane and status line. Everything
// that reads the archive runs on other threads (ArchiveViewer::Submit); results come back through the Sink, which the
// view closes when it goes. Nothing in this view can write, extract to a folder of the user, or run an entry.

#include "resource.h"
#include "ViewBase.h"
#include "ArchiveDoc.h"
#include "ImageEngine.h"
#include <set>

class CArchiveView;

namespace ArchiveViewer
{
	constexpr UINT WM_ARCHIVE_RESULTS = WM_APP + 0x350;
	constexpr UINT CRUMB_FLAG = 0x80000000u;        // a bar item that goes to a folder (the rest is its number)
	enum ChildId { ID_TOOLBAR = 100, ID_ADDRESS, ID_OPTIONS, ID_STATUS, ID_MESSAGE, ID_SEARCH_EDIT, ID_TREE, ID_LIST, ID_PREVIEW, ID_BUTTON1, ID_BUTTON2 };
	enum TimerId { TIMER_SEARCH = 1, TIMER_PREVIEW, TIMER_PROGRESS, TIMER_FILE };

	// shared by a view and its tasks; a task may outlive the view
	struct Sink
	{
		HWND hWnd = nullptr;
		std::mutex mutex;
		bool closed = false, posted = false;
		std::vector<std::function<void(CArchiveView&)>> results;
		void Post(std::function<void(CArchiveView&)> f);
	};

	// one running job: its cancel flag and how far it is
	struct Job
	{
		Archive::CancelFlag cancel = std::make_shared<std::atomic<bool>>(false);
		std::atomic<uint64_t> done{ 0 }, total{ 0 };
		CString what;
	};
	using JobPtr = std::shared_ptr<Job>;
}

// a bar of buttons, path parts and text
class CArchiveBar : public CWnd
{
public:
	enum Kind { Button, Separator, Text, Crumb, Arrow };
	struct Item { UINT nID; Kind kind; const char* szIcon; CString text, tip; CRect rect; };
	CArchiveView* m_pView = nullptr;
	std::vector<Item> m_items;
	CString m_strRight;                 // text at the right end
	int m_nReserveRight = 0;            // room for a child window at the right end
	bool m_bTopLine = false;
	void Set(std::vector<Item>&& items);
	void SetRight(const CString& s) { if (s != m_strRight) { m_strRight = s; if (GetSafeHwnd()) Invalidate(FALSE); } }
	void Relayout();
protected:
	CFont m_font;
	CToolTipCtrl m_tips;
	int m_nTips = 0, m_nHot = -1;
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg void OnMouseLeave();
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};

// the preview pane: what the entry is, and its text or picture
class CArchivePreview : public CWnd
{
public:
	CArchiveView* m_pView = nullptr;
	CEdit m_edit;
	void Show(const CString& strTitle, const CString& strInfo, const CString& strNote);   // without content
	void ShowText(const CString& strText);
	void ShowImage(const Img::PixelsPtr& pixels);
	bool HasText() const { return m_bText; }
	bool HasImage() const { return m_image != nullptr; }
	CString Note() const { return m_strNote; }
	void Relayout();
protected:
	CString m_strTitle, m_strInfo, m_strNote;
	bool m_bText = false;
	Img::PixelsPtr m_image;
	CFont m_font, m_fontBold, m_fontText;
	CRect m_rcContent;
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	DECLARE_MESSAGE_MAP()
};

class CArchiveView : public CViewBase
{
	friend class CArchiveBar;
	friend class CArchivePreview;
protected:
	CArchiveView();
	DECLARE_DYNCREATE(CArchiveView)

public:
	enum class State { Loading, Ready, Failed, NeedsPassword };
	CArchiveDoc* GetArchiveDocument() const { return dynamic_cast<CArchiveDoc*>(m_pDocument); }
	State GetState() const { return m_state; }
	CString StatusSummary() const;        // "1,204 files, 87 folders"
	CString ArchiveInformation() const;
	void Execute(UINT nID);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual void OnInitialUpdate();       // also "Reload"
	void RefreshIcons();                  // after the icon manager emptied its list of file icons (theme, language)
	void OnSettingsChanged();             // columns, hidden entries, theme; the archive is not read again

protected:
	virtual ~CArchiveView();
	virtual void OnDraw(CDC*) {}
	virtual int WatchFileSystemState();

	// ---- the archive
	State m_state = State::Loading;
	std::shared_ptr<ArchiveViewer::Sink> m_sink;
	std::shared_ptr<Archive::Reader> m_reader;
	Archive::IndexPtr m_index;
	Archive::SecretPtr m_password;        // of this tab only; cleared with it
	uint32_t m_generation = 0;            // of the loaded archive
	Archive::Status m_failure;
	double m_dLoadMs = 0;
	int m_nLoads = 0;
	bool m_bInitialized = false;
	bool m_bChanged = false;              // changed on the disk since it was read
	bool m_bCheckingFile = false, m_bAsking = false;
	ArchiveViewer::JobPtr m_loadJob, m_listJob, m_previewJob, m_openJob;
	std::set<uint32_t> m_verified;        // entries whose checksum was checked while decompressing
	void StartLoad(const Archive::SecretPtr& password);
	void OnOpened(uint32_t generation, const std::shared_ptr<Archive::Reader>& reader, const Archive::Status& st, const Archive::SecretPtr& password, double ms);
	void CancelJob(ArchiveViewer::JobPtr& job);
	void RememberFolder();
	Archive::SecretPtr AskPassword(bool bRetry, bool bEntry, const CString& strName);
	void CheckFile();
	void MarkChanged();

	// ---- navigation
	uint32_t m_folder = 0;
	std::vector<uint32_t> m_history;
	size_t m_nHistory = 0;
	void Navigate(uint32_t folder, bool bAddToHistory, const Archive::Row* pSelect = nullptr);
	void UpdateAddress();
	void SyncTree();
	void FillTree();
	void ExpandTree(HTREEITEM hItem);
	HTREEITEM TreeItemOf(uint32_t folder, bool bCreate);
	bool m_bSyncingTree = false;
	std::map<uint32_t, HTREEITEM> m_treeItems;

	// ---- the list
	std::vector<Archive::Row> m_rows;
	std::vector<Archive::Column> m_columns;
	Archive::SortOrder m_sort;
	Archive::Row m_selectAfter;
	bool m_bSelectAfter = false;
	bool m_bTruncated = false;
	void BuildColumns();
	void FillList();
	void SetRows(std::vector<Archive::Row>&& rows, bool bTruncated);
	CString CellText(const Archive::Row& row, Archive::Column column) const;
	int IconOf(const Archive::Row& row);
	int IconOfName(const CString& name);
	void ShowSortArrow();
	std::map<CString, int> m_iconCache;
	int FocusedRow() const;
	const Archive::Row* CurrentRow() const;
	std::vector<Archive::Row> SelectedRows() const;
	void UpdateStatus();

	// ---- search
	bool m_bSearch = false;               // the list shows results
	Archive::Query m_query;
	void ApplySearch();
	void EndSearch();

	// ---- entries
	enum class Purpose { Pane, Tab };
	void OpenRow(const Archive::Row& row);
	void RequestEntry(uint32_t position, Purpose purpose, bool bExplicit, bool bRetryPassword = false);
	void OnExtracted(uint32_t generation, uint32_t position, Purpose purpose, const ArchiveViewer::JobPtr& job, const VirtualFile::FilePtr& file, const Archive::Status& st);
	void ShowInPane(uint32_t position, const VirtualFile::FilePtr& file);
	void UpdatePreview();
	CString RowInformation(const Archive::Row& row) const;
	CString ShortInformation(const Archive::Row& row) const;

	// ---- window
	CArchiveBar m_toolbar, m_address, m_options, m_status, m_message;
	CEdit m_search;
	CTreeCtrl m_tree;
	CListCtrl m_list;
	CArchivePreview m_preview;
	CButton m_button, m_button2;          // loading: Cancel; failed: Try Again, Enter Password
	CFont m_font;
	float m_dpi = 1.0f;
	bool m_bTree = true, m_bPreview = true, m_bMessageClosed = false;
	int m_nTreeWidth = 240, m_nPreviewWidth = 340;
	int m_nDrag = 0;                      // 1 tree edge, 2 preview edge
	CRect m_rcTreeEdge, m_rcPreviewEdge, m_rcPanel;
	unsigned m_nThemeGeneration = 0;
	bool CreateParts();
	void RecalcLayout();
	void UpdateBars();
	void UpdateMessage();
	void ApplyTheme();
	bool IsCommandEnabled(UINT nID) const;
	bool IsCommandChecked(UINT nID) const;
	void ShowTypeMenu();
	void ShowMenu(CPoint ptScreen, bool bTree);
	void CopyText(const CString& strText);
	CString JoinRows(bool bPath, bool bInfo) const;

	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnDestroy();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnSetFocus(CWnd* pOldWnd);
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint pt);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint pt);
	afx_msg LRESULT OnResults(WPARAM, LPARAM);
	afx_msg LRESULT OnTestQuery(WPARAM wParam, LPARAM lParam);
	afx_msg void OnButton();
	afx_msg void OnButton2();
	afx_msg void OnGetDispInfo(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnFindItem(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnItemChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnItemActivate(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnColumnClick(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnTreeExpanding(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnTreeSelChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnCommandRange(UINT nID) { Execute(nID); }
	afx_msg void OnUpdateCommandRange(CCmdUI* pCmdUI);
	afx_msg void OnEditCopy() { Execute(ID_ARCHIVE_COPY_NAME); }
	afx_msg void OnUpdateEditCopy(CCmdUI* pCmdUI);
	afx_msg void OnEditSelectAll();
	afx_msg void OnFind() { Execute(ID_ARCHIVE_SEARCH); }
	afx_msg void OnUpdateEnabled(CCmdUI* pCmdUI) { pCmdUI->Enable(m_state == State::Ready); }
	afx_msg void OnDisableUpdate(CCmdUI* pCmdUI) { pCmdUI->Enable(FALSE); }
	afx_msg void OnUpdateIndicatorKind(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorCount(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorEmpty(CCmdUI* pCmdUI) { pCmdUI->SetText(_T("")); pCmdUI->Enable(TRUE); }
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};
