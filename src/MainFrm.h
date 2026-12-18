/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "AppUtil.h"
#include "PathUtil.h"
#include "OSUtil.h"

#include "FileExplorerWindow.h"
#include "MessageWindow.h"
#include "MainStatusBar.h"
#include "BookmarkWindow.h"
#include "SearchResultWindow.h"
#include "SearchAndReplaceWindow.h"
#include "PathResultWindow.h"

#include "FindDlg.h"
#include "ReplaceDlg.h"

#include "UserExtension.h"

#define UMW_SET_COLOR_ACTIVE_TAB_MDI WM_APP+309
#define UMW_SET_READ_ONLY_TAB_MDI	WM_APP+310
#define UMW_OPEN_FILES_FROM_ANOTHER_INSTANCE (WM_APP + 320)

class CEditorDoc;
class CBookMarkPathDlg;
class CQuickSearchDialog;

///////////////////////////// TOOLBARS //////////////////////////////////////////////////

class CMainFrameToolBar : public CMFCToolBar
{
public:
	CMainFrameToolBar() {};
	virtual ~CMainFrameToolBar() {};
	virtual void OnUpdateCmdUI(CFrameWnd* /*pTarget*/, BOOL bDisableIfNoHndler)
	{
		CMFCToolBar::OnUpdateCmdUI((CFrameWnd*)GetOwner(), bDisableIfNoHndler);
	}
	virtual BOOL AllowShowOnList() const { return FALSE; }
	virtual BOOL OnUserToolTip(CMFCToolBarButton* pButton, CString& strTTText) const;
	static void AppendShortcutToTooltip(UINT nID, CString& strTTText);
};

//////////////////////////// MAINFRAME /////////////////////////////////////////////////

class CMainFrame : public CMDIFrameWndEx
{
	DECLARE_DYNAMIC(CMainFrame)
public:
	CMainFrame();
	// get CWnd controls
	CMFCStatusBar* GetStatusBar() { return &m_wndStatusBar; }
	// the status bar panes the active view lets the user act on, and what a click on one does
	bool IsStatusBarPaneClickable(UINT nIndicator);
	void OnStatusBarPaneClick(UINT nIndicator, const CRect& rcPaneScreen);
	CMFCTabCtrl* GetActiveMDITabGroup();
	CQuickSearchDialog* GetQuickSearchDialog() { return m_pQuickSearchDialog; }
	CFileExplorerCtrl& GetFileExplorerCtrl() { return m_wndFileExplorer.GetFileExplorerCtrl(); }
	void RefreshApplicationIcons(BOOL bInvalidate = TRUE);
	CMDIClientAreaWnd& GetMDIClientAreaWnd() { return m_wndClientArea; }

	// update from child controls to MainFrame
	void ClearDataOnDockPane(DOCKABLE_PANE_TYPE type);
	void AddSearchResultDataToPane(const TEXT_RESULT_SEARCH_REPLACE_DATA& ResultSearchData);
	void AddPathResultDataToPane(const PATH_RESULT_DATA_LIST& ResultSearchData, const CString & strSeachWhat, int nSearchTotal, double dTimeMeasured, BOOL bAppendResult, BOOL bSearchWithoutMatchName);
	void AddBookmarkLineDataToPane(const BOOKMARK_LINE_DATA& BookmarkData);
	void ActiveDockPane(DOCKABLE_PANE_TYPE type);
	void InitSearchReplaceFromEditor(const CString& strSearchWhat, SEARCH_REPLACE_GOTO_DLG_TYPE searchType);
	void InitQuickSearchFromEditor(const CString& strSearchWhat, SEARCH_REPLACE_GOTO_DLG_TYPE searchType);
	void SearchFromEditor(const CString& strSearchWhat, SEARCH_TYPE searchType, BOOL bSeacrhNext = TRUE, BOOL bHideMessageBox = TRUE, BOOL bSaveSearchWord = TRUE);
	void InitSearchReplaceFromExplorer(const CString& strFolderPath, SEARCH_REPLACE_GOTO_DLG_TYPE searchType);
	void ApplyApplicationLook();
	void SelectVisualManager();
	void ApplyTitleBarTheme();
	void RestoreThemeColors();
	bool ThemedMenuBar() const; // the menu bar is painted in the theme colors
	void OnChangeAppLook(BOOL bOneNoteTabs, BOOL bMDITabColors, BOOL bIsVSDotNetLook, BOOL bDockTabColors, BOOL bMDITabsVS2005Look, BOOL bActiveTabCloseButton);
	void MDIMoveAllTabGroupMode(BOOL bNext); // customize internal MFC...
	void ReleaseBookMarkTableDialog();
	void ReleaseQuickSearchDialog();
	void RevealInExplorerWindow(const CString& strPath);
	void ReactiveTabAfterFloatPane();
	void PushTextToClipBoard(const CString & str);
	void ResizeQuickSearchDialog();
	void QuickSearchDialogChangedActiveTab();
	void CloseQuickSearchDialog();
	CString GetQuickSearchWhat();
	unsigned int GetQuickSearchOption();

// Override
public:
	virtual BOOL PreCreateWindow(CREATESTRUCT& cs);
	virtual BOOL LoadFrame(UINT nIDResource, DWORD dwDefaultStyle = WS_OVERLAPPEDWINDOW | FWS_ADDTOTITLE, CWnd* pParentWnd = NULL, CCreateContext* pContext = NULL);
// Implementation
public:
	virtual ~CMainFrame() {};
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif
	virtual void OnUpdateFrameTitle(BOOL bAddToTitle);
	virtual BOOL OnCmdMsg(UINT nID, int nCode, void* pExtra, AFX_CMDHANDLERINFO* pHandlerInfo);
	virtual LRESULT WindowProc(UINT message, WPARAM wParam, LPARAM lParam);
	virtual BOOL PreTranslateMessage(MSG * pMsg);
	virtual CMDIChildWndEx* CreateDocumentWindow(LPCTSTR lpcszDocName, CObject* pObj);
	virtual BOOL OnShowMDITabContextMenu(CPoint point, DWORD dwAllowedItems, BOOL bDrop);
	void PrepareMDITabContextMenu(CMenu* pPopup, DWORD dwAllowedItems);
	virtual BOOL OnCloseMiniFrame(CPaneFrameWnd * pWnd);
	virtual void OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu);
	afx_msg LRESULT OnUninitMenuPopup(WPARAM wParam, LPARAM lParam);

protected:
	std::unordered_map<UINT, CString> m_FileRecentIDMap;
	CFont				m_Font;
	CMenu				m_MainMenu;
	CMainFrameToolBar   m_wndToolBar;
	CMainStatusBar      m_wndStatusBar;
	CMFCToolBarImages   m_UserImages;
	CFileExplorerWindow m_wndFileExplorer;
	CMessagePane		m_wndMessageWindow;
	CSearchAndReplaceWindow  m_wndSearchAndReplaceWindow;
	CSearchResultWindow		 m_wndSearchResultPane;
	CBookmarkWindow		  m_wndBookmarkWindow;
	CPathResultWindow     m_wndPathResultWindow;
	CBookMarkPathDlg*     m_pBookMarkPathDlg = NULL;
	CQuickSearchDialog*   m_pQuickSearchDialog = NULL;
	CUserExtension        m_UserExtension;
	std::vector<CString>  m_vecFilesFromAnotherInstance; // queued by OnCopyData

// Generated message map functions
public:
	afx_msg LRESULT OnMainFrameUpdate(WPARAM wParam, LPARAM lParam);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnMove(int x, int y);
	afx_msg void OnMoving(UINT nSide, LPRECT lpRect);
	afx_msg void OnDropFiles(HDROP hDropInfo);
	afx_msg void OnClose();
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnWindowManager();
	afx_msg void OnHighLightMDIActiveTab();
	afx_msg void OnUpdateIconReadOnlyTab();
	afx_msg void OnFullScreeenMode();
	afx_msg void OnMdiTabbedDocument();
	afx_msg void OnUpdateMdiTabbedDocument(CCmdUI* pCmdUI);
	afx_msg void OnViewFileExplorerWindow();
	afx_msg void OnQuickSearch();
	afx_msg void OnQuickReplace();
	afx_msg void OnCleanUpAllWindows();
	afx_msg void OnHideAllWindows();
	afx_msg void OnShowAllWindows();
	afx_msg void OnUpdateQuickSearch(CCmdUI* pCmdUI);
	afx_msg void OnUpdateQuickReplace(CCmdUI* pCmdUI);
	afx_msg void OnUpdateViewFileExplorerWindow(CCmdUI* pCmdUI);
	afx_msg void OnViewOutputPane();
	afx_msg void OnUpdateViewSearchAndReplaceWindow(CCmdUI * pCmdUI);
	afx_msg void OnViewSearchAndReplaceWindow();
	afx_msg void OnUpdateViewBookmarkPane(CCmdUI * pCmdUI);
	afx_msg void OnViewFileResultPane();
	afx_msg void OnUpdateViewFileResultPane(CCmdUI * pCmdUI);
	afx_msg void OnUpdateViewSearchResultPane(CCmdUI * pCmdUI);
	afx_msg void OnViewSearchResultPane();
	afx_msg void OnUpdateViewOutputPane(CCmdUI* pCmdUI);
	afx_msg void OnViewBookmarkPane();
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	afx_msg void OnToolsAutoRefresh();
	afx_msg void OnToolsPreviewMode();
	afx_msg void OnToolsSwitchFocusToActiveTab();
	afx_msg void OnUpdateToolsPreviewMode(CCmdUI* pCmdUI);
	afx_msg void OnToolsRefresh();
	afx_msg void OnToolsGoForward();
	afx_msg void OnToolsGoBack();
	afx_msg void OnToolsGoUP();
	afx_msg void OnUpdateToolsGoUp(CCmdUI* pCmdUI);
	afx_msg void OnUpdateToolsGoForward(CCmdUI* pCmdUI);
	afx_msg void OnUpdateToolsGoBack(CCmdUI* pCmdUI);
	afx_msg void OnUpdateToolsAutoRefresh(CCmdUI* pCmdUI);
	afx_msg void OnToolsSetRootFolder();
	afx_msg void OnDestroy();
	afx_msg void OnVinaTextSettings();
	afx_msg void OnViewMinimap();
	afx_msg void OnUpdateViewMinimap(CCmdUI* pCmdUI);
	afx_msg void OnViewMinimapSettings();
	afx_msg void OnViewExplorerSettings();
	afx_msg void OnMinimapOption(UINT nID);
	afx_msg void OnUpdateMinimapOption(CCmdUI* pCmdUI);
	afx_msg void OnFileInformation();
	afx_msg void OnUpdateFileInformation(CCmdUI* pCmdUI);
	void ShowSettingsCenter(LPCWSTR lpszCategory, const char* focusSettingId = nullptr);
	afx_msg void OnToolsRemoveFolder();
	afx_msg void OnToolsBackToOriginalExplorer();
	afx_msg void OnToolsBookMarkAPath();
	afx_msg void OnToolsOpenBookMarkPathTable();
	afx_msg void OnTerminalOpenNewCMDWindow();
	afx_msg void OnTerminalOpenNewPowerShellWindow();
	afx_msg void OnTerminalOpenNewWSLWindow();
	afx_msg LRESULT OnGetTabToolTip(WPARAM wp, LPARAM lp);
	afx_msg LRESULT OnAfxWmChangedActiveTab(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnCopyData(WPARAM wParam, LPARAM lParam);
	afx_msg void OnSyntaxConfiguration();
	afx_msg LRESULT OnOpenFilesFromAnotherInstance(WPARAM wParam, LPARAM lParam);
	// from MDI tab menu
	afx_msg void OnCloseDocument();
	afx_msg void OnCloseAllDocument();
	afx_msg void OnCloseAllDocumentLeft();
	afx_msg void OnCloseAllDocumentRight();
	afx_msg void OnCloseAllDocumentButThis();
	afx_msg void OnGetFullPath();
	afx_msg void OnGetFullPathDoubleSlash();
	afx_msg void OnGetFullPathForwardSlash();
	afx_msg void OnGetFolderPath();
	afx_msg void OnGetFileName();
	afx_msg void OnGetFileNameNoExtension();
	afx_msg void OnOpenContainerFolder();
	afx_msg void OnOpenFileExplorer();
	afx_msg void OnOpenToolbarTerminalWindows();
	afx_msg void OnOpenCMDHere();
	afx_msg void OnOpenWSLHere();
	afx_msg void OnOpenPowerShellHere();
	afx_msg void OnOpenGitFileProperties();
	afx_msg void OnRenameDocument();
	afx_msg void OnReLoadDocument();
	afx_msg void OnCopyDocument();
	afx_msg void OnNewVerticalTabGroup();
	afx_msg void OnNewHorizontalTabGroup();
	afx_msg void OnSwitchToNextTab();
	afx_msg void OnSwitchToPreviousTab();
	afx_msg void OnMDITabMoveToNewVinaText();
	afx_msg void OnMDITabMoveToNextGroup();
	afx_msg void OnMDITabMoveToPreviousGroup();
	afx_msg void OnMDITabCloneFile();
	afx_msg void OnMDITabMoveAllToNextGroup();
	afx_msg void OnMDITabMoveAllToPreviousGroup();
	afx_msg void OnMDINewFile();
	afx_msg void OnMDINewFileInNewGroup();
	afx_msg void OnMDITabOpenInChrome();
	afx_msg void OnMDITabOpenInEdge();
	afx_msg void OnMDITabOpenInFireFox();
	afx_msg void OnCloseAllDocumentUnmodified();
	afx_msg void OnDeleteFile();
	afx_msg void OnDocumentBookMark();
	afx_msg void OnOptionGetFullFilePathDoubleQuote();
	afx_msg void OnPrintFileNow();
	afx_msg void OnPrintFileSetupDlg();
	afx_msg void OnPrintPageSetupDlg();
	afx_msg void OnToolbarVerticalTabGroup();
	afx_msg void OnToolbarHorizontalTabGroup();
	afx_msg void OnUpdatePrintFileNow(CCmdUI * pCmdUI);
	afx_msg void OnUpdatePrintFileSetupDlg(CCmdUI * pCmdUI);
	afx_msg void OnUpdatePrintPageSetupDlg(CCmdUI * pCmdUI);
	afx_msg void OnUpdateNeedsFile(CCmdUI* pCmdUI);
	afx_msg void OnUpdateNeedsTabs(CCmdUI* pCmdUI);
	afx_msg void OnUpdateNeedsDocument(CCmdUI* pCmdUI);
	afx_msg void OnUpdateNeedsPath(CCmdUI* pCmdUI);
	afx_msg void OnUpdateCloneFile(CCmdUI* pCmdUI);
	afx_msg void OnUpdateTabGroupCommand(CCmdUI* pCmdUI);
	afx_msg void OnFileSaveAll();
	afx_msg void OnUpdateFileSaveAll(CCmdUI* pCmdUI);
	afx_msg void OnViewStatusBar();
	afx_msg void OnUpdateViewStatusBar(CCmdUI* pCmdUI);
	BOOL IsActiveTabSavedFile();
	BOOL ActiveViewUsesStatusBar();
	void UpdateStatusBarVisibility();
	BOOL m_bStatusBarWanted = TRUE; // View > Status Bar
	afx_msg void OnUpdateRecentClosedList(CCmdUI* pCmdUI);
	void UpdateDocumentMenu(CMenu* pMenu);
	afx_msg void OnUpdateReLoadDocument(CCmdUI* pCmdUI);
	afx_msg void OnUpdateOpenFileEplorer(CCmdUI* pCmdUI);
	afx_msg void OnUpdateOpenContainerFolder(CCmdUI* pCmdUI);
	afx_msg void OnUpdateBookmarkFile(CCmdUI* pCmdUI);
	afx_msg void OnUpdateCloseAllDocument(CCmdUI* pCmdUI);
	afx_msg void OnUpdateCloseDocument(CCmdUI* pCmdUI);
	afx_msg void OnUpdateToolbarVerticalTabGroup(CCmdUI* pCmdUI);
	afx_msg void OnUpdateToolbarHorizontalTabGroup(CCmdUI* pCmdUI);
	afx_msg void OnUpdateMDITabMoveToPreviousGroup(CCmdUI* pCmdUI);
	afx_msg void OnUserExtensions();
	afx_msg void OnUserExtension(UINT nIDExtension);
	afx_msg void OnOpenFileRecent(UINT nIDExtension);
	afx_msg void OnCompareCommand(UINT nID);
	afx_msg void OnUpdateCompareCommand(CCmdUI* pCmdUI);
	afx_msg LRESULT OnApplicationThemeChanged(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	virtual void GetMessageString(UINT nID, CString& rMessage) const;
	void LoadMainMenu();
	void SetPaneTitles();
	afx_msg void OnSettingChange(UINT uFlags, LPCTSTR lpszSection);
	afx_msg void OnSysColorChange();

	DECLARE_MESSAGE_MAP()
protected:
	void InitRecentFilesList(CMenu* pFileMenu);
	CString GetCurrentDocFolder();
	BOOL SetCurrentDirectoryTerminal();
	void ShowQuickSearchDialog(SEARCH_REPLACE_GOTO_DLG_TYPE type);
	BOOL IsSameMDITabGroup(CView * pActiveview, CView * pParentview);
	void UpdateUIByCheckExistFile(CCmdUI * pCmdUI);
	void UpdateUIForEditorView(CCmdUI * pCmdUI);
	void UpdateUIForPrinter(CCmdUI * pCmdUI);
	void SetDockingPaneIcons(BOOL bBigIcons);
	BOOL CreateDockingBars();
};
