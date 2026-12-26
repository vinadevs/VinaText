/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "MenuUtils.h"
#include "IconManager.h"
#include "LanguageUI.h"
#include "ResourceText.h"
#include "VisualManagerModern.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "UserExtensionsDlg.h"
#include "Messages.h"
#include "Log.h"
#include "EncodingCatalog.h"
#include "ChildFrm.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "ImageDoc.h"
#include "ImageView.h"
#include "PdfDoc.h"
#include "PdfView.h"
#include "OfficeDoc.h"
#include "OfficeView.h"
#include "ArchiveDoc.h"
#include "ArchiveView.h"
#include "PromptStudio/UI/PromptStudioDoc.h"
#include "MediaDoc.h"
#include "MediaView.h"
#include "HostDoc.h"
#include "HostView.h"
#include "AppSettings.h"
#include "SetBookmarkPathDlg.h"
#include "QuickSearchDialog.h"
#include "BookMarkPathDlg.h"
#include "SettingsCenterDlg.h"
#include "FileInfoDlg.h"
#include "GuiUtils.h"
#include "HostManager.h"
#include "WindowsPrinter.h"
#include "SingleInstanceApp.h"
#include "SyntaxConfigDlg.h"
#include "RecentCloseFileManager.h"
#include "OpenTabWindows.h"
#include "TemporarySettings.h"
#include "AppTheme.h"
#include "NativeMenuTheme.h"
#include "MinimapWnd.h"
#include "TerminalCtrl.h"
#include "SyntaxEngine.h"
#include "MarkdownDoc.h"
#include "MarkdownPreview.h"
#include "TextCompare.h"
#include "TextCompareView.h"
#include "TextCompareDoc.h"
#include "Log.h"
#include "SessionSnapshot.h"
#include "CrashReporting.h"
#include <dwmapi.h>

namespace { const UINT_PTR TIMER_SESSION_SNAPSHOT = 0x5E55; } // once a second; SessionSnapshot::Tick applies the interval

namespace
{
	const UINT WM_APPLICATION_THEME_CHANGED = AppTheme::Manager::ThemeChangedMessage();
}

// CMainFrame

#pragma warning(disable: 4996 4127)

IMPLEMENT_DYNAMIC(CMainFrame, CMDIFrameWndEx)

namespace
{
	// the submenu of pMenu that contains the command (positions change when menus are edited)
	CMenu* FindSubMenuWithCommand(CMenu* pMenu, UINT nCommand, bool bRecursive = false)
	{
		if (!pMenu) return nullptr;
		for (int i = 0; i < pMenu->GetMenuItemCount(); ++i)
		{
			CMenu* pSub = pMenu->GetSubMenu(i);
			if (!pSub) continue;
			for (int j = 0; j < pSub->GetMenuItemCount(); ++j)
			{
				if (pSub->GetMenuItemID(j) == nCommand) return pSub;
			}
			if (bRecursive)
			{
				if (CMenu* pFound = FindSubMenuWithCommand(pSub, nCommand, true)) return pFound;
			}
		}
		return nullptr;
	}
	bool MenuHasCommand(CMenu* pMenu, UINT nCommand)
	{
		for (int i = 0; pMenu && i < pMenu->GetMenuItemCount(); ++i)
		{
			if (pMenu->GetMenuItemID(i) == nCommand) return true;
		}
		return false;
	}
}

BEGIN_MESSAGE_MAP(CMainFrame, CMDIFrameWndEx)
	ON_WM_TIMER()
	ON_WM_CREATE()
	ON_WM_DESTROY()
	ON_WM_CLOSE()
	ON_WM_DROPFILES()
	ON_WM_SIZE()
	ON_WM_MOVE()
	ON_WM_MOVING()
	ON_WM_INITMENUPOPUP()
	ON_MESSAGE(WM_UNINITMENUPOPUP, &CMainFrame::OnUninitMenuPopup)

	ON_MESSAGE(UMW_MAIN_FRAME_UPDATE, &CMainFrame::OnMainFrameUpdate)
	ON_MESSAGE(WM_COPYDATA, &CMainFrame::OnCopyData)
	ON_MESSAGE(UMW_OPEN_FILES_FROM_ANOTHER_INSTANCE, &CMainFrame::OnOpenFilesFromAnotherInstance)
	ON_COMMAND(UMW_SET_COLOR_ACTIVE_TAB_MDI, &CMainFrame::OnHighLightMDIActiveTab)
	ON_COMMAND(UMW_SET_READ_ONLY_TAB_MDI, &CMainFrame::OnUpdateIconReadOnlyTab)
	ON_COMMAND(ID_EDITOR_FULL_SCREEN_MODE, &CMainFrame::OnFullScreeenMode)
	ON_COMMAND(ID_CLEAN_UP_ALL_WINDOW, &CMainFrame::OnCleanUpAllWindows)
	ON_COMMAND(ID_HIDE_ALL_DOCKWINDOW, &CMainFrame::OnHideAllWindows)
	ON_COMMAND(ID_SHOW_ALL_DOCKWINDOW, &CMainFrame::OnShowAllWindows)
	ON_COMMAND(ID_PANE_FILE_EXPLORER, &CMainFrame::OnViewFileExplorerWindow)
	ON_COMMAND(ID_QUICK_SEARCH, &CMainFrame::OnQuickSearch)
	ON_COMMAND(ID_QUICK_REPLACE, &CMainFrame::OnQuickReplace)
	ON_UPDATE_COMMAND_UI(ID_QUICK_SEARCH, &CMainFrame::OnUpdateQuickSearch)
	ON_UPDATE_COMMAND_UI(ID_QUICK_REPLACE, &CMainFrame::OnUpdateQuickReplace)
	ON_UPDATE_COMMAND_UI(ID_PANE_FILE_EXPLORER, &CMainFrame::OnUpdateViewFileExplorerWindow)
	ON_COMMAND(ID_PANE_OUTPUT_WINDOW, &CMainFrame::OnViewOutputPane)
	ON_UPDATE_COMMAND_UI(ID_PANE_OUTPUT_WINDOW, &CMainFrame::OnUpdateViewOutputPane)
	ON_COMMAND(ID_PANE_SEARCH_AND_REPLACE_WINDOW, &CMainFrame::OnViewSearchAndReplaceWindow)
	ON_UPDATE_COMMAND_UI(ID_PANE_SEARCH_AND_REPLACE_WINDOW, &CMainFrame::OnUpdateViewSearchAndReplaceWindow)
	ON_COMMAND(ID_PANE_TEXT_RESULT_WINDOW, &CMainFrame::OnViewSearchResultPane)
	ON_UPDATE_COMMAND_UI(ID_PANE_TEXT_RESULT_WINDOW, &CMainFrame::OnUpdateViewSearchResultPane)
	ON_COMMAND(ID_PANE_BOOKMARK_WINDOW, &CMainFrame::OnViewBookmarkPane)
	ON_UPDATE_COMMAND_UI(ID_PANE_BOOKMARK_WINDOW, &CMainFrame::OnUpdateViewBookmarkPane)
	ON_COMMAND(ID_PANE_FILE_RESULT_WINDOW, &CMainFrame::OnViewFileResultPane)
	ON_UPDATE_COMMAND_UI(ID_PANE_FILE_RESULT_WINDOW, &CMainFrame::OnUpdateViewFileResultPane)
	ON_COMMAND(ID_CURRENT_WINDOWS, &CMainFrame::OnWindowManager)
	ON_COMMAND(ID_TOOLS_REFRESH, &CMainFrame::OnToolsRefresh)
	ON_COMMAND(ID_TOOLS_FORWARD, &CMainFrame::OnToolsGoForward)
	ON_COMMAND(ID_TOOLS_BACK, &CMainFrame::OnToolsGoBack)
	ON_COMMAND(ID_TOOLS_UPONELEVEL, &CMainFrame::OnToolsGoUP)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_FORWARD, &CMainFrame::OnUpdateToolsGoForward)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_BACK, &CMainFrame::OnUpdateToolsGoBack)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_UPONELEVEL, &CMainFrame::OnUpdateToolsGoUp)
	ON_COMMAND(ID_TOOLS_AUTOREFRESH, &CMainFrame::OnToolsAutoRefresh)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_AUTOREFRESH, &CMainFrame::OnUpdateToolsAutoRefresh)
	ON_COMMAND(ID_TOOLS_PREVIEW_MODE, &CMainFrame::OnToolsPreviewMode)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_PREVIEW_MODE, &CMainFrame::OnUpdateToolsPreviewMode)
	ON_COMMAND(ID_SWITCH_EPLORER_TO_ACTIVE_TAB, &CMainFrame::OnToolsSwitchFocusToActiveTab)
	ON_COMMAND(ID_TOOLS_SETROOTFOLDER, &CMainFrame::OnToolsSetRootFolder)
	ON_COMMAND(ID_MDI_TABBED_DOCUMENT, &CMainFrame::OnMdiTabbedDocument)
	ON_UPDATE_COMMAND_UI(ID_MDI_TABBED_DOCUMENT, &CMainFrame::OnUpdateMdiTabbedDocument)	
	ON_COMMAND(ID_VIEW_APP_SETTINGS, &CMainFrame::OnVinaTextSettings)
	ON_COMMAND(ID_VIEW_MINIMAP, &CMainFrame::OnViewMinimap)
	ON_UPDATE_COMMAND_UI(ID_VIEW_MINIMAP, &CMainFrame::OnUpdateViewMinimap)
	ON_COMMAND(ID_VIEW_MINIMAP_SETTINGS, &CMainFrame::OnViewMinimapSettings)
	ON_COMMAND(ID_VIEW_EXPLORER_SETTINGS, &CMainFrame::OnViewExplorerSettings)
	ON_COMMAND_RANGE(ID_MINIMAP_CHARACTERS, ID_MINIMAP_MOVE_RIGHT, &CMainFrame::OnMinimapOption)
	ON_UPDATE_COMMAND_UI_RANGE(ID_MINIMAP_CHARACTERS, ID_MINIMAP_MOVE_RIGHT, &CMainFrame::OnUpdateMinimapOption)
	ON_COMMAND(ID_DOCUMENT_FILE_SUMMARY, &CMainFrame::OnFileInformation)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_FILE_SUMMARY, &CMainFrame::OnUpdateFileInformation)
	ON_COMMAND(ID_SYNTAX_CONFIGURATION, &CMainFrame::OnSyntaxConfiguration)
	ON_COMMAND(ID_TOOLS_SETROOTFOLDER, &CMainFrame::OnToolsSetRootFolder)
	ON_COMMAND(ID_TOOLS_REMOVE_FOLDER, &CMainFrame::OnToolsRemoveFolder)
	ON_COMMAND(ID_TOOLS_BACK_TO_ORIGINAL, &CMainFrame::OnToolsBackToOriginalExplorer)
	ON_COMMAND(ID_PATH_VINATEXT_BOOKMARK, &CMainFrame::OnToolsBookMarkAPath)
	ON_COMMAND(ID_PATH_VINATEXT_BOOKMARK_TABLE, &CMainFrame::OnToolsOpenBookMarkPathTable)
	ON_COMMAND(ID_OPEN_NEW_CMD_TAB, &CMainFrame::OnTerminalOpenNewCMDWindow)
	ON_COMMAND(ID_OPEN_NEW_POWERSHELL_TAB, &CMainFrame::OnTerminalOpenNewPowerShellWindow)
	ON_COMMAND(ID_OPEN_NEW_WSL_TAB, &CMainFrame::OnTerminalOpenNewWSLWindow)

	// register messages
	ON_REGISTERED_MESSAGE(AFX_WM_ON_GET_TAB_TOOLTIP, &CMainFrame::OnGetTabToolTip)
	ON_REGISTERED_MESSAGE(AFX_WM_CHANGE_ACTIVE_TAB, &CMainFrame::OnAfxWmChangedActiveTab)
	ON_REGISTERED_MESSAGE(WM_APPLICATION_THEME_CHANGED, &CMainFrame::OnApplicationThemeChanged)
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CMainFrame::OnLanguageChanged)
	ON_WM_SETTINGCHANGE()
	ON_WM_SYSCOLORCHANGE()

	// from MDI tab menu
	ON_COMMAND(ID_MDI_TAB_GET_FULL_FILE_PATH_DOUBLE_QUOTE, &CMainFrame::OnOptionGetFullFilePathDoubleQuote)
	ON_COMMAND(ID_MDI_TAB_BOOKMARK_FILE, &CMainFrame::OnDocumentBookMark)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_BOOKMARK_FILE, &CMainFrame::OnUpdateBookmarkFile)
	ON_COMMAND(ID_MDI_TAB_CLOSE_ALL_DOC_BUT_THIS, &CMainFrame::OnCloseAllDocumentButThis)
	ON_COMMAND(ID_MDI_TAB_CLOSE_ALL_DOC, &CMainFrame::OnCloseAllDocument)
	ON_COMMAND(ID_MDI_TAB_CLOSE_ALL_DOC_LEFT, &CMainFrame::OnCloseAllDocumentLeft)
	ON_COMMAND(ID_MDI_TAB_CLOSE_ALL_DOC_RIGHT, &CMainFrame::OnCloseAllDocumentRight)
	ON_COMMAND(ID_MDI_TAB_CLOSE, &CMainFrame::OnCloseDocument)
	ON_COMMAND(ID_MDI_TAB_CLOSE_ALL_UNCHANGE_FILE, &CMainFrame::OnCloseAllDocumentUnmodified)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_CLOSE_ALL_DOC, &CMainFrame::OnUpdateCloseAllDocument)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_CLOSE, &CMainFrame::OnUpdateCloseDocument)
	ON_COMMAND(ID_MDI_TAB_DELETE_FILE, &CMainFrame::OnDeleteFile)
	ON_COMMAND(ID_MDI_TAB_GET_FULL_FILE_PATH, &CMainFrame::OnGetFullPath)
	ON_COMMAND(ID_MDI_TAB_GET_FULL_FILE_PATH_DOUBLE_SLASH, &CMainFrame::OnGetFullPathDoubleSlash)
	ON_COMMAND(ID_MDI_TAB_GET_FULL_FILE_PATH_FORWARD_SLASH, &CMainFrame::OnGetFullPathForwardSlash)
	ON_COMMAND(ID_MDI_TAB_GET_FOLDER_PATH, &CMainFrame::OnGetFolderPath)
	ON_COMMAND(ID_MDI_TAB_GET_FILE_NAME, &CMainFrame::OnGetFileName)
	ON_COMMAND(ID_MDI_TAB_GET_FILE_NAME_NO_EXTENSION, &CMainFrame::OnGetFileNameNoExtension)
	ON_COMMAND(ID_MDI_TAB_OPEN_CONTAINER_FOLDER, &CMainFrame::OnOpenContainerFolder)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_OPEN_CONTAINER_FOLDER, &CMainFrame::OnUpdateOpenContainerFolder)
	ON_COMMAND(ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER, &CMainFrame::OnOpenFileExplorer)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER, &CMainFrame::OnUpdateOpenFileEplorer)
	ON_COMMAND(ID_TB_OPEN_NEW_TERMINAL_WINDOWS, &CMainFrame::OnOpenToolbarTerminalWindows)
	ON_COMMAND(ID_MDI_TAB_OPEN_CMD, &CMainFrame::OnOpenCMDHere)
	ON_COMMAND(ID_MDI_TAB_OPEN_WSL, &CMainFrame::OnOpenWSLHere)
	ON_COMMAND(ID_MDI_TAB_OPEN_POWERSHELL, &CMainFrame::OnOpenPowerShellHere)
	ON_COMMAND(ID_MDI_TAB_SHOW_PROPERTIES, &CMainFrame::OnOpenGitFileProperties)
	ON_COMMAND(ID_MDI_TAB_RENAME, &CMainFrame::OnRenameDocument)
	ON_COMMAND(ID_MDI_TAB_RELOAD, &CMainFrame::OnReLoadDocument)
	ON_COMMAND(ID_MDI_TAB_FILE_COPY, &CMainFrame::OnCopyDocument)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_RELOAD, &CMainFrame::OnUpdateReLoadDocument)
	ON_COMMAND(ID_MDI_TAB_NEW_VERTICAL_TAB, &CMainFrame::OnNewVerticalTabGroup)
	ON_COMMAND(ID_MDI_TAB_NEW_HORIZONTAL_TAB, &CMainFrame::OnNewHorizontalTabGroup)
	ON_COMMAND(ID_MDI_SWITCH_TO_NEXT_TAB, &CMainFrame::OnSwitchToNextTab)
	ON_COMMAND(ID_MDI_SWITCH_TO_PREVIOUS_TAB, &CMainFrame::OnSwitchToPreviousTab)
	ON_COMMAND(ID_MDI_TAB_MOVE_NEW_WINDOW, &CMainFrame::OnMDITabMoveToNewVinaText)
	ON_COMMAND(ID_MDI_TAB_MOVE_NEXT_TAB, &CMainFrame::OnMDITabMoveToNextGroup)
	ON_COMMAND(ID_MDI_TAB_MOVE_PREVIOUS_TAB, &CMainFrame::OnMDITabMoveToPreviousGroup)
	ON_COMMAND(ID_MDI_TAB_CLONE_FILE, &CMainFrame::OnMDITabCloneFile)
	ON_COMMAND(ID_MDI_TAB_MOVE_ALL_NEXT_TAB, &CMainFrame::OnMDITabMoveAllToNextGroup)
	ON_COMMAND(ID_MDI_TAB_MOVE_ALL_PREVIOUS_TAB, &CMainFrame::OnMDITabMoveAllToPreviousGroup)
	ON_COMMAND(ID_MDI_TAB_NEW_FILE, &CMainFrame::OnMDINewFile)
	ON_COMMAND(ID_MDI_TAB_NEW_FILE_VERTICAL_GROUP, &CMainFrame::OnMDINewFileInNewGroup)
	ON_COMMAND(ID_MDI_TAB_FILE_CHROME, &CMainFrame::OnMDITabOpenInChrome)
	ON_COMMAND(ID_MDI_TAB_FILE_EDGE, &CMainFrame::OnMDITabOpenInEdge)
	ON_COMMAND(ID_MDI_TAB_FILE_FIREFOX, &CMainFrame::OnMDITabOpenInFireFox)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_MOVE_PREVIOUS_TAB, &CMainFrame::OnUpdateMDITabMoveToPreviousGroup)
	ON_COMMAND(ID_TB_NEW_TAB_VERTICAL_GROUP, &CMainFrame::OnToolbarVerticalTabGroup)
	ON_COMMAND(ID_TB_NEW_TAB_HORIZONTAL_GROUP, &CMainFrame::OnToolbarHorizontalTabGroup)
	ON_UPDATE_COMMAND_UI(ID_TB_NEW_TAB_VERTICAL_GROUP, &CMainFrame::OnUpdateToolbarVerticalTabGroup)
	ON_UPDATE_COMMAND_UI(ID_TB_NEW_TAB_HORIZONTAL_GROUP, &CMainFrame::OnUpdateToolbarHorizontalTabGroup)

	// availability
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_RENAME, &CMainFrame::OnUpdateNeedsFile)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_DELETE_FILE, &CMainFrame::OnUpdateNeedsFile)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_FILE_COPY, &CMainFrame::OnUpdateNeedsFile)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_CLONE_FILE, &CMainFrame::OnUpdateCloneFile)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_MOVE_NEW_WINDOW, &CMainFrame::OnUpdateNeedsPath)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_FILE_CHROME, &CMainFrame::OnUpdateNeedsFile)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_FILE_EDGE, &CMainFrame::OnUpdateNeedsFile)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_FILE_FIREFOX, &CMainFrame::OnUpdateNeedsFile)
	ON_UPDATE_COMMAND_UI(ID_MDI_SWITCH_TO_NEXT_TAB, &CMainFrame::OnUpdateNeedsTabs)
	ON_UPDATE_COMMAND_UI(ID_MDI_SWITCH_TO_PREVIOUS_TAB, &CMainFrame::OnUpdateNeedsTabs)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_NEW_VERTICAL_TAB, &CMainFrame::OnUpdateTabGroupCommand)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_NEW_HORIZONTAL_TAB, &CMainFrame::OnUpdateTabGroupCommand)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_MOVE_NEXT_TAB, &CMainFrame::OnUpdateTabGroupCommand)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_MOVE_ALL_NEXT_TAB, &CMainFrame::OnUpdateTabGroupCommand)
	ON_UPDATE_COMMAND_UI(ID_MDI_TAB_MOVE_ALL_PREVIOUS_TAB, &CMainFrame::OnUpdateTabGroupCommand)
	ON_COMMAND(ID_FILE_SAVE_ALL, &CMainFrame::OnFileSaveAll)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_ALL, &CMainFrame::OnUpdateFileSaveAll)
	ON_COMMAND(ID_VIEW_STATUS_BAR, &CMainFrame::OnViewStatusBar)
	ON_UPDATE_COMMAND_UI(ID_VIEW_STATUS_BAR, &CMainFrame::OnUpdateViewStatusBar)
	ON_UPDATE_COMMAND_UI(ID_CURRENT_WINDOWS, &CMainFrame::OnUpdateNeedsDocument)
	ON_UPDATE_COMMAND_UI(ID_SWITCH_EPLORER_TO_ACTIVE_TAB, &CMainFrame::OnUpdateNeedsPath)
	ON_UPDATE_COMMAND_UI(ID_FILE_OPEN_ALL_CLOSED_RECENT, &CMainFrame::OnUpdateRecentClosedList)
	ON_UPDATE_COMMAND_UI(ID_FILE_CLEAR_CLOSED_RECENT, &CMainFrame::OnUpdateRecentClosedList)

	// windows printer
	ON_COMMAND(ID_EXPLORER_PRINT_FILE_NOW, &CMainFrame::OnPrintFileNow)
	ON_COMMAND(ID_EXPLORER_PRINT_SETUP_DLG, &CMainFrame::OnPrintFileSetupDlg)
	ON_COMMAND(ID_EXPLORER_PRINT_PAGE_DLG, &CMainFrame::OnPrintPageSetupDlg)
	ON_UPDATE_COMMAND_UI(ID_EXPLORER_PRINT_FILE_NOW, &CMainFrame::OnUpdatePrintFileNow)
	ON_UPDATE_COMMAND_UI(ID_EXPLORER_PRINT_SETUP_DLG, &CMainFrame::OnUpdatePrintFileSetupDlg)
	ON_UPDATE_COMMAND_UI(ID_EXPLORER_PRINT_PAGE_DLG, &CMainFrame::OnUpdatePrintPageSetupDlg)

	// User Extensions
	ON_COMMAND(ID_EXTENSION_CONFIGURATION, &CMainFrame::OnUserExtensions)
	ON_COMMAND_RANGE(USER_EXTENSION_ID_1, USER_EXTENSION_ID_30, &CMainFrame::OnUserExtension)

	// Plugins

	// Recent Files
	ON_COMMAND_RANGE(ID_FILE_RECENT_FIRST, ID_FILE_RECENT_LAST, &CMainFrame::OnOpenFileRecent)
	// Text Compare: commands that start a comparison (the commands of a comparison are handled by its view)
	ON_COMMAND_RANGE(ID_COMPARE_FILES, ID_COMPARE_WITH_SELECTED, &CMainFrame::OnCompareCommand)
	ON_UPDATE_COMMAND_UI_RANGE(ID_COMPARE_FILES, ID_COMPARE_WITH_SELECTED, &CMainFrame::OnUpdateCompareCommand)

END_MESSAGE_MAP()

// CMainFrame construction/destruction

CMainFrame::CMainFrame()
{
	CMFCPopupMenu::SetForceShadow(TRUE);
	m_bCanConvertControlBarToMDIChild = TRUE; // for converting docking pane to document tab
	// Font initiating
	LOGFONT lf;
	memset(&lf, 0, sizeof(LOGFONT));
	_tcscpy_s(lf.lfFaceName, 32 * sizeof(CHAR), AppSettingMgr.m_AppGuiFontSetting._font);
	lf.lfHeight = AppSettingMgr.m_AppGuiFontSetting._lfHeight;
	lf.lfWeight = AppSettingMgr.m_AppGuiFontSetting._lfWeight;
	m_Font.CreateFontIndirect(&lf);
}

LRESULT CMainFrame::OnMainFrameUpdate(WPARAM wParam, LPARAM lParam)
{
	WORD wMsgTarget = LOWORD(wParam);
	WORD wMsgHint = HIWORD(wParam);
	CDocument* pDoc = (CDocument*)lParam;

	switch (wMsgTarget)
	{
	case MAIN_FRAME_UPDATE_MSG::MAIN_FRAME_UPDATE_ALL_DOCKPANE:
		if (m_wndFileExplorer.GetSafeHwnd())
		{
			m_wndFileExplorer.SendMessage(UMW_DOCK_PANE_UPDATE, wParam, lParam);
		}
		if (m_wndMessageWindow.GetSafeHwnd())
		{
			m_wndMessageWindow.SendMessage(UMW_DOCK_PANE_UPDATE, wParam, lParam);
		}
		if (m_wndSearchAndReplaceWindow.GetSafeHwnd())
		{
			m_wndSearchAndReplaceWindow.SendMessage(UMW_DOCK_PANE_UPDATE, wParam, lParam);
		}
		if (m_wndSearchResultPane.GetSafeHwnd())
		{
			m_wndSearchResultPane.SendMessage(UMW_DOCK_PANE_UPDATE, wParam, lParam);
		}
		if (m_wndBookmarkWindow.GetSafeHwnd())
		{
			m_wndBookmarkWindow.SendMessage(UMW_DOCK_PANE_UPDATE, wParam, lParam);
		}
		if (m_wndPathResultWindow.GetSafeHwnd())
		{
			m_wndPathResultWindow.SendMessage(UMW_DOCK_PANE_UPDATE, wParam, lParam);
		}
		break;
	}
	return 0;
}

void CMainFrame::OnMove(int x, int y)
{
	CMDIFrameWndEx::OnMove(x, y);
	Msg::OnMainWindowChanged();
}

void CMainFrame::OnSize(UINT nType, int cx, int cy)
{
	Msg::OnMainWindowChanged();   // notifications follow the window
	CMDIFrameWndEx::OnSize(nType, cx, cy);
	switch (nType)
	{
	case SIZE_MINIMIZED:
		if (m_pQuickSearchDialog) m_pQuickSearchDialog->ShowWindow(SW_HIDE);
		break;
	}
}

void CMainFrame::OnMoving(UINT nSide, LPRECT lpRect)
{
	CMDIFrameWndEx::OnMoving(nSide, lpRect);
	ResizeQuickSearchDialog();
}

void CMainFrame::OnDropFiles(HDROP hDropInfo)
{
	if (hDropInfo)
	{
		int nNumberIntances = ::DragQueryFileW(hDropInfo, 0xffffffff, NULL, 0);
		std::vector<CString> vecFolder;
		std::vector<CString> vecFile;
		for (int i = 0; i < nNumberIntances; ++i)
		{
			TCHAR szFileName[MAX_PATH];
			::DragQueryFileW(hDropInfo, i, szFileName, MAX_PATH);
			if (::PathIsDirectory(szFileName))
			{
				size_t len = lstrlen(szFileName);
				if (len > 0 && szFileName[len - 1] != TCHAR('\\'))
				{
					szFileName[len] = TCHAR('\\');
					szFileName[len + 1] = TCHAR('\0');
				}
				vecFolder.push_back(szFileName);
			}
			else
			{
				vecFile.push_back(szFileName);
			}
		}
		for (auto const& file : vecFile)
		{
			if (PathFileExists(file))
			{
				AppUtils::CreateDocumentFromFile(file);
			}
		}
		if (vecFolder.size() > 0)
		{
			for (auto const& folder : vecFolder)
			{
				if (PathFileExists(folder))
				{
					GetFileExplorerCtrl().AddMoreFolderToWorkSpace(folder);
				}
			}
		}
		if (::IsIconic(m_hWnd))
		{
			::ShowWindow(m_hWnd, SW_RESTORE);
		}
		::SetForegroundWindow(m_hWnd);
	}
	DragFinish(hDropInfo);
}

void CMainFrame::OnClose()
{
	// a modal window (a question, a dialog) is open, possibly in the middle of opening or saving a document: closing
	// now would destroy documents under it. The modal window comes to the front; closing can be asked again after.
	if (!IsWindowEnabled())
	{
		HWND hPopup = ::GetLastActivePopup(GetSafeHwnd());
		if (hPopup && hPopup != GetSafeHwnd()) ::SetForegroundWindow(hPopup);
		return;
	}
	if (m_pQuickSearchDialog) m_pQuickSearchDialog->OnCancel();
	AppSettingMgr.ResetEditorCaretInfo();
	TemporarySettings.m_bIsClosingMainFrame = TRUE;
	CrashReporting::SetPhase("shutdown");
	theApp.SaveRecentFilesData();
	const HWND hWnd = GetSafeHwnd();
	CMDIFrameWndEx::OnClose();
	// the close was cancelled (a save question): documents closed from now on are not closing with the app
	if (::IsWindow(hWnd))
	{
		TemporarySettings.m_bIsClosingMainFrame = FALSE;
		CrashReporting::SetPhase("running");
	}
}

int CMainFrame::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CMDIFrameWndEx::OnCreate(lpCreateStruct) == -1)
		return -1;

	BOOL bNameValid = FALSE;

	CMDITabInfo mdiTabParams;
	mdiTabParams.m_style = CMFCTabCtrl::STYLE_3D_VS2005; // other styles available...
	mdiTabParams.m_bActiveTabCloseButton = TRUE;      // set to FALSE to place close button at right of tab area
	mdiTabParams.m_bTabIcons = TRUE;    // set to TRUE to enable document icons on MDI taba
	mdiTabParams.m_bAutoColor = FALSE;    // set to FALSE to disable auto-coloring of MDI tabs
	mdiTabParams.m_bDocumentMenu = TRUE; // enable the document menu at the right edge of the tab area
	mdiTabParams.m_bTabCustomTooltips = TRUE;
	mdiTabParams.m_bEnableTabSwap = TRUE;
	EnableMDITabbedGroups(TRUE, mdiTabParams);

	// top main menu
	m_UserExtension.Load(); // the user's extensions (Tools > Extensions)
	LoadMainMenu();
	// menu icons are applied when each popup opens (OnInitMenuPopup)

	// prevent the menu bar from taking the focus on activation
	CMFCPopupMenu::SetForceMenuFocus(FALSE);

	// Create main toolbar (images are replaced by the icon manager, rendered at the physical pixel size):
	CMFCToolBar::m_bDontScaleImages = TRUE;
	if (!m_wndToolBar.CreateEx(this, TBSTYLE_FLAT, WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_GRIPPER | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_DYNAMIC) || !m_wndToolBar.LoadToolBar(IDR_MAINFRAME_24))
	{
		TRACE0("Failed to create toolbar\n");
		return -1;      // fail to create
	}

	// Create status bar:
	if (!m_wndStatusBar.CreateBar(this, &m_Font))
	{
		TRACE0("Failed to create status bar\n");
		return -1;      // fail to create
	}

	EnableAutoHidePanes(CBRS_ALIGN_ANY);

	// set the visual manager used to draw all user interface elements
	SelectVisualManager();
	ApplyTitleBarTheme();
	CDockingManager::SetDockingMode(DT_SMART);

	// toolbar icons are colored for the toolbar background of the visual manager
	IconMgr.ApplyToToolBar(m_wndToolBar, FALSE);

	theApp.GetTooltipManager()->SetTooltipParams(AFX_TOOLTIP_TYPE_ALL, NULL, NULL);

	// Enable quick (Alt+drag) toolbar customization
	CMFCToolBar::EnableQuickCustomization();

	// Create docking control windows:
	if (!CreateDockingBars())
	{
		return -1;
	}

	// the toolbar can be docked on any side
	m_wndToolBar.EnableDocking(CBRS_ALIGN_ANY);
	DockPane(&m_wndToolBar);
	ShowPane(&m_wndToolBar, TRUE, FALSE, TRUE);

	// Switch the order of document name and application name on the window title bar. This
	// improves the usability of the taskbar because the document name is visible with the thumbnail.
	ModifyStyle(0, FWS_PREFIXTITLE);

	EnableFullScreenMode(ID_EDITOR_FULL_SCREEN_MODE);
	EnableFullScreenMainMenu(FALSE);
	EnableDocking(CBRS_ALIGN_ANY);
	EnableAutoHidePanes(CBRS_ALIGN_ANY);

	RecalcLayout();

	SetTimer(TIMER_SESSION_SNAPSHOT, 1000, nullptr);

	return 0;
}

void CMainFrame::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == TIMER_SESSION_SNAPSHOT)
	{
		SessionSnapshot::Tick();
		CrashReporting::Tick();
		return;
	}
	CMDIFrameWndEx::OnTimer(nIDEvent);
}

void CMainFrame::OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu)
{
	// character sets are listed from the encoding catalog when their submenu opens the first time
	if (!bSysMenu && pPopupMenu && pPopupMenu->GetMenuItemCount() == 1)
	{
		const UINT nFirst = pPopupMenu->GetMenuItemID(0);
		if (nFirst == ID_ENCODING_RELOAD_CHARSET) EncodingCatalog::FillCharacterSetMenu(pPopupMenu, EncodingCatalog::ID_RELOAD_FIRST);
		else if (nFirst == ID_ENCODING_CONVERT_CHARSET) EncodingCatalog::FillCharacterSetMenu(pPopupMenu, EncodingCatalog::ID_CONVERT_FIRST);
	}
	CMDIFrameWnd::OnInitMenuPopup(pPopupMenu, nIndex, bSysMenu);
	if (!bSysMenu && MenuHasCommand(pPopupMenu, ID_FILE_NEW)) InitRecentFilesList(pPopupMenu);
	if (!bSysMenu && MenuHasCommand(pPopupMenu, ID_LANGUAGE_MODE_SELECT)) UpdateDocumentMenu(pPopupMenu);
	if (!bSysMenu && pPopupMenu) IconMgr.ApplyToMenu(pPopupMenu->GetSafeHmenu(), FALSE); // icons rendered on first use
}

// A command that was disabled when its menu was open must not stay disabled in the closed menu: Windows ignores the
// shortcut of a disabled item, and before a shortcut it only lets us update the top-level menu, not a submenu
// (Document > Edit > Undo). The state is set again when the menu opens, and checked again when a command runs.
LRESULT CMainFrame::OnUninitMenuPopup(WPARAM wParam, LPARAM)
{
	const HMENU hMenu = reinterpret_cast<HMENU>(wParam);
	if (::IsMenu(hMenu) && ::GetMenuState(hMenu, SC_CLOSE, MF_BYCOMMAND) == static_cast<UINT>(-1))   // not the window menu
	{
		for (int i = ::GetMenuItemCount(hMenu) - 1; i >= 0; --i)
		{
			const UINT nID = ::GetMenuItemID(hMenu, i);
			if (nID != 0 && nID != static_cast<UINT>(-1)) ::EnableMenuItem(hMenu, i, MF_BYPOSITION | MF_ENABLED);
		}
	}
	return Default();
}

// the language, encoding and line ending of the active document are shown in the Document menu
void CMainFrame::UpdateDocumentMenu(CMenu* pMenu)
{
	CString strLanguage, strEncoding, strEol;
	if (CEditorView* pView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView()))
	{
		strLanguage = pView->DetectCurrentDocLanguage();
		strEncoding = pView->GetEditorCtrl()->GetEncodingName();
		const auto nEol = pView->GetEditorCtrl()->DoCommand(SCI_GETEOLMODE);
		strEol = nEol == SC_EOL_CRLF ? _T("CR LF") : (nEol == SC_EOL_LF ? _T("LF") : _T("CR"));
	}
	for (int i = 0; i < pMenu->GetMenuItemCount(); ++i)
	{
		CMenu* pSub = pMenu->GetSubMenu(i);
		if (!pSub && pMenu->GetMenuItemID(i) == ID_LANGUAGE_MODE_SELECT) MenuUtils::SetState(pMenu, i, strLanguage);
		else if (pSub && MenuHasCommand(pSub, ID_ENCODING_RELOAD_UTF8)) MenuUtils::SetState(pMenu, i, strEncoding);
		else if (pSub && MenuHasCommand(pSub, ID_EOL_WINDOW_CRLF)) MenuUtils::SetState(pMenu, i, strEol);
	}
}

// the path of a document to show or copy: "D:\\a.zip!/src/main.cpp" for an archive entry, empty when there is no such file
static CString PathToCopy(CDocument* pDoc)
{
	if (!pDoc) return CString();
	const CString strPath = pDoc->GetPathName();
	if (VirtualFile::Is(strPath)) return CString(VirtualFile::DisplayPath(strPath).c_str());
	return PathFileExists(strPath) ? strPath : CString();
}

static CString NameToCopy(CDocument* pDoc)
{
	CBaseDoc* pBaseDoc = dynamic_cast<CBaseDoc*>(pDoc);
	if (pBaseDoc && pBaseDoc->GetVirtualFile()) return CString(pBaseDoc->GetVirtualFile()->name.c_str());
	return PathUtils::GetFilenameFromPath(PathToCopy(pDoc));
}

void CMainFrame::OnUpdateFrameTitle(BOOL bAddToTitle)
{
	CDocument* pDoc = AppUtils::GetMDIActiveDocument();
	CString strTitle;
	if (pDoc)
	{
		CString strFilePath = VirtualFile::Is(pDoc->GetPathName()) ? PathToCopy(pDoc) : pDoc->GetPathName();
		CString strDocTitle = pDoc->GetTitle();
		if (pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)) || pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc)) || pDoc->IsKindOf(RUNTIME_CLASS(CPromptStudioDoc)))
		{
			CString strUnSaved;
			if (strDocTitle.Replace(_T("*"), _T("*")))
			{
				strUnSaved = _T("*");
			}
			else
			{
				strUnSaved = _T("");
			}
			if (!strFilePath.IsEmpty())
			{
				strTitle = _T("VinaText || ") + strFilePath + strUnSaved;
			}
			else
			{
				strFilePath = pDoc->GetTitle();
				strFilePath.Replace(_T("*"), _T(""));
				strTitle = _T("VinaText || ") + strFilePath + strUnSaved;
			}
		}
		else
		{
			if (!strFilePath.IsEmpty())
			{
				strTitle = _T("VinaText || ") + strFilePath;
			}
			else
			{
				strFilePath = pDoc->GetTitle();
				strFilePath.Replace(_T("*"), _T(""));
				strTitle = _T("VinaText || ") + strFilePath;
			}
		}
	}
	else
	{
		strTitle = _T("VinaText");
	}
	SetWindowText(strTitle);
}

BOOL CMainFrame::PreCreateWindow(CREATESTRUCT& cs)
{
	if (!CMDIFrameWndEx::PreCreateWindow(cs))
		return FALSE;
	// the frame does not paint over its panes, toolbars and editors (less flicker while resizing)
	cs.style |= WS_CLIPCHILDREN;

	return TRUE;
}

// CMainFrame diagnostics

#ifdef _DEBUG
void CMainFrame::AssertValid() const
{
	CMDIFrameWndEx::AssertValid();
}

void CMainFrame::Dump(CDumpContext& dc) const
{
	CMDIFrameWndEx::Dump(dc);
}
#endif //_DEBUG


// CMainFrame message handlers

void CMainFrame::OnWindowManager()
{
	COpenTabWindows dlg;
	dlg.DoModal();
}

void CMainFrame::OnSyntaxConfiguration()
{
	CString strLanguage;
	if (CEditorView* pView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView()))
	{
		strLanguage = pView->GetEditorCtrl()->GetLanguageId();
	}
	CSyntaxConfigDlg dlg(strLanguage, this);
	dlg.DoModal();
}

void CMainFrame::OnFullScreeenMode()
{
	CMDIFrameWndEx::ShowFullScreen();
}

LRESULT CMainFrame::OnCopyData(WPARAM wParam, LPARAM lParam)
{
	// sent by another VinaText instance, e.g. when many files are opened at once from Windows Explorer
	PCOPYDATASTRUCT pCDS = (PCOPYDATASTRUCT)lParam;
	if (pCDS == NULL) return FALSE;
	if (pCDS->dwData == VINATEXT_COPYDATA_OPEN_FILE)
	{
		if (pCDS->lpData == NULL || pCDS->cbData < sizeof(TCHAR)) return FALSE;
		LPCTSTR szPath = (LPCTSTR)pCDS->lpData;
		CString strPath(szPath, (int)_tcsnlen(szPath, pCDS->cbData / sizeof(TCHAR)));
		if (strPath.IsEmpty()) return FALSE;
		// don't open the document inside this SendMessage call (the sender is blocked
		// and opening may show dialogs), queue it and process it asynchronously
		m_vecFilesFromAnotherInstance.push_back(strPath);
		PostMessage(UMW_OPEN_FILES_FROM_ANOTHER_INSTANCE);
		return TRUE;
	}
	else if (pCDS->dwData == VINATEXT_COPYDATA_ACTIVATE)
	{
		PostMessage(UMW_OPEN_FILES_FROM_ANOTHER_INSTANCE);
		return TRUE;
	}
	return FALSE;
}

LRESULT CMainFrame::OnOpenFilesFromAnotherInstance(WPARAM wParam, LPARAM lParam)
{
	std::vector<CString> vecFiles;
	vecFiles.swap(m_vecFilesFromAnotherInstance);
	if (!vecFiles.empty())
	{
		CWaitCursor wait;
		for (const auto& strFile : vecFiles)
		{
			// long paths are passed on too: OnOpenDocument explains that they cannot be opened
			if (PathFileExists(strFile) || strFile.GetLength() >= MAX_PATH)
			{
				theApp.OnOpenDocument(strFile);
			}
		}
	}
	theApp.ActivateMainWindow();
	return 0;
}

void CMainFrame::OnMdiTabbedDocument()
{
	CMDIChildWndEx* pMDIChild = DYNAMIC_DOWNCAST(CMDIChildWndEx, MDIGetActive());
	if (pMDIChild == NULL) return;
	TabbedDocumentToControlBar(pMDIChild);
}

void CMainFrame::OnUpdateMdiTabbedDocument(CCmdUI* pCmdUI)
{
	pCmdUI->SetCheck();
}

void CMainFrame::OnViewFileExplorerWindow()
{
	ShowPane(&m_wndFileExplorer, !m_wndFileExplorer.IsVisible(), FALSE, TRUE);
	m_wndFileExplorer.SetActiveWindow();
	RecalcLayout();
}

void CMainFrame::OnQuickSearch()
{
	CEditorView* pView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
	if (pView)
	{
		ShowQuickSearchDialog(SEARCH_REPLACE_GOTO_DLG_TYPE::SEARCH);
	}
}

void CMainFrame::OnQuickReplace()
{
	CEditorView* pView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
	if (pView)
	{
		ShowQuickSearchDialog(SEARCH_REPLACE_GOTO_DLG_TYPE::REPLACE);
	}
}

void CMainFrame::OnCleanUpAllWindows()
{
	ClearDataOnDockPane(DOCKABLE_PANE_TYPE::LOG_MESSAGE_PANE);
	ClearDataOnDockPane(DOCKABLE_PANE_TYPE::SEARCH_RESULT_PANE);
	ClearDataOnDockPane(DOCKABLE_PANE_TYPE::SEARCH_AND_REPLACE_PANE);
	ClearDataOnDockPane(DOCKABLE_PANE_TYPE::BOOKMARK_PANE);
	ClearDataOnDockPane(DOCKABLE_PANE_TYPE::PATH_RESULT_PANE);
}

void CMainFrame::OnHideAllWindows()
{
	ShowPane(&m_wndMessageWindow, FALSE, FALSE, FALSE);
	ShowPane(&m_wndFileExplorer, FALSE, FALSE, FALSE);
	ShowPane(&m_wndSearchAndReplaceWindow, FALSE, FALSE, FALSE);
	ShowPane(&m_wndSearchResultPane, FALSE, FALSE, FALSE);
	ShowPane(&m_wndBookmarkWindow, FALSE, FALSE, FALSE);
	ShowPane(&m_wndPathResultWindow, FALSE, FALSE, FALSE);
	m_wndFileExplorer.SetActiveWindow();
	RecalcLayout();
}

void CMainFrame::OnShowAllWindows()
{
	ShowPane(&m_wndMessageWindow, TRUE, FALSE, TRUE);
	ShowPane(&m_wndFileExplorer, TRUE, FALSE, TRUE);
	ShowPane(&m_wndSearchAndReplaceWindow, TRUE, FALSE, TRUE);
	ShowPane(&m_wndSearchResultPane, TRUE, FALSE, TRUE);
	ShowPane(&m_wndBookmarkWindow, TRUE, FALSE, TRUE);
	ShowPane(&m_wndPathResultWindow, TRUE, FALSE, TRUE);
	m_wndFileExplorer.SetActiveWindow();
	RecalcLayout();
}

void CMainFrame::UpdateUIForEditorView(CCmdUI * pCmdUI)
{
	CEditorView* pEditorView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
	if (pEditorView)
	{
		pCmdUI->Enable(TRUE);
	}
	else
	{
		pCmdUI->Enable(FALSE);
	}
}

void CMainFrame::OnUpdateQuickSearch(CCmdUI * pCmdUI)
{
	UpdateUIForEditorView(pCmdUI);
}

void CMainFrame::OnUpdateQuickReplace(CCmdUI * pCmdUI)
{
	UpdateUIForEditorView(pCmdUI);
}

void CMainFrame::OnUpdateViewFileExplorerWindow(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_wndFileExplorer.IsVisible());
}

void CMainFrame::OnViewOutputPane()
{
	ShowPane(&m_wndMessageWindow, !m_wndMessageWindow.IsVisible(), FALSE, TRUE);
	m_wndMessageWindow.SetActiveWindow();
	RecalcLayout();
}

void CMainFrame::OnUpdateViewOutputPane(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_wndMessageWindow.IsVisible());
}

void CMainFrame::OnViewBookmarkPane()
{
	ShowPane(&m_wndBookmarkWindow, !m_wndBookmarkWindow.IsVisible(), FALSE, TRUE);
	m_wndBookmarkWindow.SetActiveWindow();
	RecalcLayout();
}

void CMainFrame::OnUpdateViewBookmarkPane(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_wndBookmarkWindow.IsVisible());
}

void CMainFrame::OnViewFileResultPane()
{
	ShowPane(&m_wndPathResultWindow, !m_wndPathResultWindow.IsVisible(), FALSE, TRUE);
	m_wndPathResultWindow.SetActiveWindow();
	RecalcLayout();
}

void CMainFrame::OnUpdateViewFileResultPane(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_wndPathResultWindow.IsVisible());
}

void CMainFrame::OnUpdateViewSearchResultPane(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_wndSearchResultPane.IsVisible());
}

void CMainFrame::OnViewSearchResultPane()
{
	ShowPane(&m_wndSearchResultPane, !m_wndSearchResultPane.IsVisible(), FALSE, TRUE);
	m_wndSearchResultPane.SetActiveWindow();
	RecalcLayout();
}

void CMainFrame::OnViewSearchAndReplaceWindow()
{
	ShowPane(&m_wndSearchAndReplaceWindow, !m_wndSearchAndReplaceWindow.IsVisible(), FALSE, TRUE);
	m_wndSearchAndReplaceWindow.SetActiveWindow();
	RecalcLayout();
}

void CMainFrame::OnUpdateViewSearchAndReplaceWindow(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_wndSearchAndReplaceWindow.IsVisible());
}

BOOL CMainFrame::LoadFrame(UINT nIDResource, DWORD dwDefaultStyle, CWnd* pParentWnd, CCreateContext* pContext)
{
	if (!CMDIFrameWndEx::LoadFrame(nIDResource, dwDefaultStyle, pParentWnd, pContext))
	{
		return FALSE;
	}
	m_wndToolBar.RestoreOriginalState();
	// RestoreOriginalState reloads the resource bitmap and the 16 px sizes: put the themed icons back
	IconMgr.ApplyToToolBar(m_wndToolBar, FALSE);
	RecalcLayout();
	return TRUE;
}

#ifdef _DEBUG
namespace
{
	// state of a command as the toolbar and the menus see it
	class CProbeCmdUI : public CCmdUI
	{
	public:
		BOOL m_bEnabled = FALSE, m_bChanged = FALSE;
		int m_nCheck = 0;
		virtual void Enable(BOOL bOn = TRUE) override { m_bEnabled = bOn; m_bChanged = TRUE; m_bEnableChanged = TRUE; }
		virtual void SetCheck(int nCheck = 1) override { m_nCheck = nCheck; }
		virtual void SetRadio(BOOL bOn = TRUE) override { m_nCheck = bOn ? 1 : 0; }
		virtual void SetText(LPCTSTR) override {}
	};
}

#endif

bool CMainFrame::ThemedMenuBar() const
{
	return AppSettingMgr.m_ApplicationThemeLook == APPLICATION_THEME_LOOK::THEME_MODERN && !AppTheme::Manager::WindowsHighContrast();
}

LRESULT CMainFrame::WindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
#ifdef _DEBUG
	// Debug builds only, for tests (tools/menus): "VinaText.Test.CommandState", wParam = command.
	// Result: 1 = enabled, 2 = checked, 4 = an update handler decided.
	static const UINT WM_TEST_COMMAND_STATE = ::RegisterWindowMessage(_T("VinaText.Test.CommandState"));
	if (message == WM_TEST_COMMAND_STATE)
	{
		CProbeCmdUI ui;
		ui.m_nID = static_cast<UINT>(wParam);
		ui.m_pOther = nullptr;
		ui.DoUpdate(this, TRUE);
		return (ui.m_bEnabled ? 1 : 0) | (ui.m_nCheck ? 2 : 0) | (ui.m_bChanged ? 4 : 0);
	}
	// Debug builds only, for the theme leak test: "VinaText.Test.ThemeStep", wParam = one step of a theme change
	static const UINT WM_TEST_THEME_STEP = ::RegisterWindowMessage(_T("VinaText.Test.ThemeStep"));
	if (message == WM_TEST_THEME_STEP)
	{
		switch (wParam)
		{
		case 1: ApplyApplicationLook(); break;
		case 2: RefreshApplicationIcons(FALSE); break;
		case 3: AppUtils::UpdateSettingsForVinatext(TRUE); break;
		case 4: ApplyTitleBarTheme(); break;
		case 5: SelectVisualManager(); break;
		case 6: AppUtils::UpdatePanesForSettings(); break;
		case 7: DialogTheme::NotifyThemeChanged(); break;
		case 8: RestoreThemeColors(); break;
		// a whole theme change, as the Settings Center makes it: lParam 0 = light mode, 1 = dark mode
		case 9:
		{
			AppSettingMgr.m_nThemeMode = static_cast<int>(lParam);
			std::wstring error;
			ThemeMgr.Apply(AppTheme::ChoiceFromSettings(), &error);
			break;
		}
		// moves the right edge of the File Explorer panel by lParam pixels, as dragging it with the mouse does
		case 10:
		{
			CPaneDivider* pDivider = m_wndFileExplorer.GetDefaultPaneDivider();
			if (!pDivider) return 0;
			CPoint offset(static_cast<int>(lParam), 0);
			pDivider->Move(offset);
			break;
		}
		// opens the File menu below its menu bar item (post it: the menu runs until step 12 closes it)
		case 11:
		{
			CMenu* pMenu = GetMenu();
			CMenu* pFile = pMenu ? pMenu->GetSubMenu(0) : nullptr;
			if (!pFile) return 0;
			CRect item;
			::GetMenuItemRect(m_hWnd, pMenu->GetSafeHmenu(), 0, &item);
			OnInitMenuPopup(pFile, 0, FALSE);
			pFile->TrackPopupMenu(TPM_LEFTALIGN | TPM_TOPALIGN, item.left, item.bottom, this);
			break;
		}
		case 12: ::EndMenu(); break;
		// the File Explorer hover card: 0 this program, 1 its folder, 2 drive C:, 3 a missing file, 4 hide
		case 13:
		{
			TCHAR exe[MAX_PATH] = {};
			::GetModuleFileName(nullptr, exe, MAX_PATH);
			CString path = exe;
			if (lParam == 1) path = path.Left(path.ReverseFind(_T('\\')));
			else if (lParam == 2) path = _T("C:\\");
			else if (lParam == 3) path += _T(".missing");
			GetFileExplorerCtrl().TestHoverCard(lParam == 4 ? CString() : path);
			break;
		}
		case 14: // the active terminal tab: types %TEMP%\VinaText.Test.TerminalInput.txt (UTF-8)
		case 15: // the active terminal tab: its state to %TEMP%\VinaText.Test.TerminalState.txt (UTF-8)
		{
			CMDIChildWnd* pChild = MDIGetActive();
			CHostView* pHost = pChild ? DYNAMIC_DOWNCAST(CHostView, pChild->GetActiveView()) : nullptr;
			CTerminalCtrl* pTerminal = pHost ? pHost->GetTerminal() : nullptr;
			if (!pTerminal) return 0;
			TCHAR temp[MAX_PATH] = {};
			::GetTempPath(MAX_PATH, temp);
			CString path = CString(temp) + (wParam == 14 ? _T("VinaText.Test.TerminalInput.txt") : _T("VinaText.Test.TerminalState.txt"));
			if (wParam == 14)
			{
				CFile file;
				if (!file.Open(path, CFile::modeRead | CFile::shareDenyNone)) return 0;
				std::string bytes(static_cast<size_t>(file.GetLength()), '\0');
				if (!bytes.empty()) file.Read(&bytes[0], static_cast<UINT>(bytes.size()));
				const int n = ::MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
				std::wstring text(static_cast<size_t>(n), L' ');
				if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), &text[0], n);
				pTerminal->TypeText(CString(text.c_str(), n));
			}
			else
			{
				const std::string text = Terminal::ToUtf8(std::wstring(pTerminal->DescribeState().GetString()));
				CFile file;
				if (!file.Open(path, CFile::modeCreate | CFile::modeWrite)) return 0;
				file.Write(text.data(), static_cast<UINT>(text.size()));
			}
			break;
		}
		case 16: // terminal tests: lParam 1 = %TEMP%\VinaText.Test.Clipboard.txt stands in for the clipboard, 0 = the clipboard
		{
			TCHAR temp[MAX_PATH] = {};
			::GetTempPath(MAX_PATH, temp);
			CTerminalCtrl::SetTestClipboardFile(lParam ? CString(temp) + _T("VinaText.Test.Clipboard.txt") : CString());
			break;
		}
		case 17: // terminal tests: a key down (LOWORD lParam = virtual key, HIWORD = Ctrl 4 | Alt 2 | Shift 1) through
		         // the application's message routing, as the message loop does with a real key (nothing is posted)
		{
			CMDIChildWnd* pChild = MDIGetActive();
			CHostView* pHost = pChild ? DYNAMIC_DOWNCAST(CHostView, pChild->GetActiveView()) : nullptr;
			CTerminalCtrl* pTerminal = pHost ? pHost->GetTerminal() : nullptr;
			if (!pTerminal || ::GetFocus() != pTerminal->GetSafeHwnd()) return 0;
			MSG msg = {};
			msg.hwnd = pTerminal->GetSafeHwnd();
			msg.message = WM_KEYDOWN;
			msg.wParam = LOWORD(lParam);
			msg.lParam = 1;
			CTerminalCtrl::SetTestModifiers(HIWORD(lParam));
			const BOOL handled = AfxGetApp()->PreTranslateMessage(&msg);
			CTerminalCtrl::SetTestModifiers(-1);
			return handled ? 1 : 2;
		}
		case 18: // terminal tests: a mouse gesture (lParam bits 0-3 action, 4-13 col1, 14-23 row1, 24-33 col2, 34-43 row2)
		case 19: // terminal tests: the context menu (lParam = item to choose, 0 none); returns 0x100 | the enabled items
		{
			CMDIChildWnd* pChild = MDIGetActive();
			CHostView* pHost = pChild ? DYNAMIC_DOWNCAST(CHostView, pChild->GetActiveView()) : nullptr;
			CTerminalCtrl* pTerminal = pHost ? pHost->GetTerminal() : nullptr;
			if (!pTerminal) return 0;
			const unsigned long long v = static_cast<unsigned long long>(lParam);
			if (wParam == 19) return 0x100 | pTerminal->TestContextMenu(static_cast<int>(v));
			return pTerminal->TestMouse(static_cast<int>(v & 0xF), static_cast<int>((v >> 4) & 0x3FF), static_cast<int>((v >> 14) & 0x3FF),
				static_cast<int>((v >> 24) & 0x3FF), static_cast<int>((v >> 34) & 0x3FF));
		}
		case 20: // editor tests: a key down (LOWORD lParam = virtual key, HIWORD = Ctrl 4 | Alt 2 | Shift 1) to the focused window,
		         // through the message routing as the message loop does; the modifiers are set in this thread's key state only
		         // and restored. Edit > Paste is counted, not run. Returns handled (1) | 2 if the focus was an editor | count << 8
		{
			HWND hFocus = ::GetFocus();
			if (!hFocus) return 0;
			BYTE saved[256], keys[256];
			if (!::GetKeyboardState(saved)) return 0;
			memcpy(keys, saved, sizeof(keys));
			const int mods = HIWORD(lParam);
			keys[VK_CONTROL] = keys[VK_LCONTROL] = (mods & 4) ? 0x80 : 0;
			keys[VK_MENU] = keys[VK_LMENU] = (mods & 2) ? 0x80 : 0;
			keys[VK_SHIFT] = keys[VK_LSHIFT] = (mods & 1) ? 0x80 : 0;
			::SetKeyboardState(keys);
			CEditorView::s_nTestPasteProbe = 0;
			MSG msg = {};
			msg.hwnd = hFocus;
			msg.message = WM_KEYDOWN;
			msg.wParam = LOWORD(lParam);
			msg.lParam = 1;
			BOOL handled = AfxGetApp()->PreTranslateMessage(&msg);
			const int count = CEditorView::s_nTestPasteProbe;
			CEditorView::s_nTestPasteProbe = -1;
			::SetKeyboardState(saved);
			TCHAR szClass[32] = {};
			::GetClassName(hFocus, szClass, 32);
			return (handled ? 1 : 0) | (_tcscmp(szClass, _T("Scintilla")) == 0 ? 2 : 0) | (count << 8);
		}
		case 24: // Text Compare tests: runs each line of %TEMP%\VinaText.Test.Compare.In.txt (UTF-8, see TextCompare::TestCommand),
		         // the answers to %TEMP%\VinaText.Test.Compare.Out.txt, separated by lines "---"
		{
			TCHAR temp[MAX_PATH] = {};
			::GetTempPath(MAX_PATH, temp);
			CFile in;
			if (!in.Open(CString(temp) + _T("VinaText.Test.Compare.In.txt"), CFile::modeRead | CFile::shareDenyNone)) return 0;
			std::string bytes(static_cast<size_t>(in.GetLength()), '\0');
			if (!bytes.empty()) in.Read(&bytes[0], static_cast<UINT>(bytes.size()));
			in.Close();
			const CString text = AppUtils::UTF8_TO_UTF16(CStringA(bytes.c_str(), static_cast<int>(bytes.size())));
			CString out;
			int pos = 0;
			while (pos < text.GetLength())
			{
				int end = text.Find(_T('\n'), pos);
				if (end < 0) end = text.GetLength();
				CString line = text.Mid(pos, end - pos);
				line.TrimRight(_T("\r"));
				pos = end + 1;
				if (line.IsEmpty()) continue;
				out += TextCompare::TestCommand(line) + _T("\n---\n");
			}
			const CStringA utf8 = AppUtils::UTF16_TO_UTF8(out);
			CFile file;
			if (!file.Open(CString(temp) + _T("VinaText.Test.Compare.Out.txt"), CFile::modeCreate | CFile::modeWrite)) return 0;
			file.Write(utf8.GetString(), static_cast<UINT>(utf8.GetLength()));
			return 1;
		}
		case 23: // status bar pane lParam: MAKELONG(left, right) in client coordinates, its text in %TEMP%\VinaText.Test.StatusPane.txt
		{
			if (lParam < 0 || lParam >= m_wndStatusBar.GetCount()) return 0;
			CRect rc;
			m_wndStatusBar.GetItemRect(static_cast<int>(lParam), &rc);
			TCHAR szTemp[MAX_PATH] = {};
			::GetTempPath(MAX_PATH, szTemp);
			CStdioFile file;
			if (file.Open(CString(szTemp) + _T("VinaText.Test.StatusPane.txt"), CFile::modeCreate | CFile::modeWrite | CFile::typeText))
			{
				file.WriteString(m_wndStatusBar.GetPaneText(static_cast<int>(lParam)));
				file.Close();
			}
			return MAKELONG(rc.left, rc.right);
		}
		case 22: // the active tab group: MAKELONG(right edge of its last tab, number of tabs), client coordinates
		{
			CMFCTabCtrl* pTabs = GetActiveMDITabGroup();
			if (!pTabs || pTabs->GetTabsNum() == 0) return 0;
			CRect rcTab;
			pTabs->GetTabRect(pTabs->GetTabsNum() - 1, rcTab);
			return MAKELONG(rcTab.right, pTabs->GetTabsNum());
		}
		case 21: // the items of the tab context menu for the active tab (without showing it), one "id<TAB>text" per line,
		         // to %TEMP%\VinaText.Test.TabMenu.txt (UTF-8)
		{
			CMenu menu;
			if (!LanguageUI::LoadMenu(menu, IDR_MDI_TAB_POPUP)) return 0;
			CMenu* pPopup = menu.GetSubMenu(0);
			if (!pPopup) return 0;
			PrepareMDITabContextMenu(pPopup, 0xFFFFFFFF);
			// submenu items as "Parent > Item"
			CString text;
			std::function<void(CMenu*, const CString&)> list = [&](CMenu* pMenu, const CString& prefix)
			{
				for (int i = 0; i < pMenu->GetMenuItemCount(); ++i)
				{
					CString item, line;
					pMenu->GetMenuString(i, item, MF_BYPOSITION);
					line.Format(_T("%u\t%s%s\n"), pMenu->GetMenuItemID(i), (LPCTSTR)prefix, (LPCTSTR)item);
					text += line;
					if (CMenu* pSub = pMenu->GetSubMenu(i)) list(pSub, prefix + item + _T(" > "));
				}
			};
			list(pPopup, CString());
			TCHAR temp[MAX_PATH] = {};
			::GetTempPath(MAX_PATH, temp);
			CFile file;
			if (!file.Open(CString(temp) + _T("VinaText.Test.TabMenu.txt"), CFile::modeCreate | CFile::modeWrite)) return 0;
			CT2CA utf8(text, CP_UTF8);
			file.Write(static_cast<const char*>(utf8), static_cast<UINT>(strlen(utf8)));
			break;
		}
		default: return 0;
		}
		return 1;
	}
#endif
	// the menu bar in the theme colors
	LRESULT result = 0;
	if (NativeMenuTheme::HandleMessage(m_hWnd, message, wParam, lParam, result, ThemedMenuBar())) return result;
	result = CMDIFrameWndEx::WindowProc(message, wParam, lParam);
	if ((message == WM_NCPAINT || message == WM_NCACTIVATE) && ThemedMenuBar()) NativeMenuTheme::PaintLineBelowMenuBar(m_hWnd);
	return result;
}

BOOL CMainFrame::OnCmdMsg(UINT nID, int nCode, void* pExtra, AFX_CMDHANDLERINFO* pHandlerInfo)
{
	// archives and their entries are read-only, also for the commands the main window handles itself
	if (!pHandlerInfo && ArchiveViewer::FilterCommand(AppUtils::GetMDIActiveDocument(), nID, nCode, pExtra)) return TRUE;
	return CMDIFrameWndEx::OnCmdMsg(nID, nCode, pExtra, pHandlerInfo);
}

void CMainFrame::OnToolsAutoRefresh()
{
	GetFileExplorerCtrl().SetAutoRefresh(!GetFileExplorerCtrl().GetAutoRefresh());
}

void CMainFrame::OnToolsPreviewMode()
{
	TOGGLE_FLAG(AppSettingMgr.m_bEnablePreviewFile);
}

void CMainFrame::OnToolsSwitchFocusToActiveTab()
{
	// Workspace > Reveal Active File in Explorer (Ctrl+Shift+Q): the explorer selects the active file, as the tab menu's
	// Reveal in File Explorer Panel does; in the tree, Ctrl+Shift+Q goes back to the editor (CFileExplorerCtrl::PreTranslateMessage)
	OnOpenFileExplorer();
}

void CMainFrame::OnUpdateToolsPreviewMode(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(AppSettingMgr.m_bEnablePreviewFile);
}

void CMainFrame::OnToolsRefresh()
{
	GetFileExplorerCtrl().Refresh();
}

void CMainFrame::OnToolsGoForward()
{
	GetFileExplorerCtrl().OnForward();
}

void CMainFrame::OnToolsGoBack()
{
	GetFileExplorerCtrl().OnBack();
}

void CMainFrame::OnToolsGoUP()
{
	GetFileExplorerCtrl().OnUpOneLevel();
}

void CMainFrame::OnUpdateToolsGoUp(CCmdUI * pCmdUI)
{
	GetFileExplorerCtrl().OnUpdateUpOneLevel(pCmdUI);
}

void CMainFrame::OnUpdateToolsGoForward(CCmdUI * pCmdUI)
{
	GetFileExplorerCtrl().OnUpdateForward(pCmdUI);
}

void CMainFrame::OnUpdateToolsGoBack(CCmdUI * pCmdUI)
{
	GetFileExplorerCtrl().OnUpdateBack(pCmdUI);
}

#pragma warning(suppress: 26429)
void CMainFrame::OnUpdateToolsAutoRefresh(CCmdUI* pCmdUI)
{
#pragma warning(suppress: 26486)
	pCmdUI->SetCheck(GetFileExplorerCtrl().GetAutoRefresh());
}

void CMainFrame::OnToolsSetRootFolder()
{
	GetFileExplorerCtrl().SetAsWorkspaceFolder();
}

#pragma warning(suppress: 26434)
void CMainFrame::OnDestroy()
{
	// stop receiving files from other instances
	CSingleInstanceApp::UnregisterInstanceWindow(GetSafeHwnd());
	// stop theming the scroll bars of new windows
	NativeMenuTheme::EndScrollBarTheme();

	// kill all worker thread...

	// save some GUI settings to registry...
	CWinApp* pApp = AfxGetApp();
#pragma warning(suppress: 26496)
	AFXASSUME(pApp != NULL);
	if (!pApp) return;

	// save explorer pane status
	if (GetFileExplorerCtrl().GetSafeHwnd())
	{
		CString sSelPath(GetFileExplorerCtrl().GetSelectedPath());
		CString sRootFolder(GetFileExplorerCtrl().GetRootFolder());
		pApp->WriteProfileString(_T("Settings"), _T("Last Path"), sSelPath);
		pApp->WriteProfileString(_T("Settings"), _T("Root Folder"), sRootFolder);
		auto pathData = GetFileExplorerCtrl().GetNewAddedFolderData();
		for (int i = 0; i < pathData.size(); ++i)
		{
			CString sProfileString = _T("Added Folder %d");
			sProfileString.Format(sProfileString, i);
			pApp->WriteProfileString(_T("Settings"), sProfileString, pathData[i]);
		}
		const int nAddedFolderSize = static_cast<int>(pathData.size());
		pApp->WriteProfileInt(_T("Settings"), _T("Added Folder Size"), nAddedFolderSize);
		const BOOL bExpanded = GetFileExplorerCtrl().IsExpanded(GetFileExplorerCtrl().PathToItem(sSelPath));
		pApp->WriteProfileInt(_T("Settings"), _T("Expanded"), bExpanded);
	}

	// save search and replace pane status
	if (m_wndSearchAndReplaceWindow.GetSafeHwnd())
	{
		m_wndSearchAndReplaceWindow.SaveDialogState();
	}

	if (AppSettingMgr.ShouldResetWindowPlacements())
	{
		OSUtils::DeleteRegistryKey(_T("VinaText-Vinadevs"));
	}

	CMDIFrameWndEx::OnDestroy();
}

BOOL CMainFrame::PreTranslateMessage(MSG* pMsg)
{
	switch (pMsg->message)
	{
	case WM_MOUSEMOVE:
	{
		CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
		if (pDoc)
		{
			CWnd* pWnd = FromHandle(pMsg->hwnd);
			CMFCTabCtrl* tabGroup = dynamic_cast<CMFCTabCtrl*>(pWnd);
			if (tabGroup)
			{
				CPoint mousePosition = pMsg->pt;
				tabGroup->ScreenToClient(&mousePosition);
				int tabIndex = tabGroup->GetTabFromPoint(mousePosition);
				if (tabIndex != -1) // tab area
				{
					for (int i = 0; i < tabGroup->GetTabsNum(); i++)
					{
						CString strTabLabel;
						tabGroup->GetTabLabel(i, strTabLabel);
						if (i != tabIndex && pDoc->GetTitle() != strTabLabel)
						{
							tabGroup->SetTabBkColor(i, MDITAB_NON_ACTIVE_COLOR);
						}
						else
						{
							tabGroup->SetTabBkColor(tabIndex, AppSettingMgr.m_ActiveTabColor);
						}
					}
				}
				else
				{
					for (int i = 0; i < tabGroup->GetTabsNum(); i++)
					{
						CString strTabLabel;
						tabGroup->GetTabLabel(i, strTabLabel);
						if (pDoc->GetTitle() != strTabLabel)
						{
							tabGroup->SetTabBkColor(i, MDITAB_NON_ACTIVE_COLOR);
						}
						else
						{
							tabGroup->SetTabBkColor(tabIndex, AppSettingMgr.m_ActiveTabColor);
						}
					}
				}
				tabGroup->RedrawWindow();
			}
		}
		break;
	}
	case WM_LBUTTONDBLCLK:
	{
		CWnd* pWnd = FromHandle(pMsg->hwnd);
		CMFCTabCtrl* tabGroup = dynamic_cast<CMFCTabCtrl*>(pWnd);
		if (tabGroup)
		{
			CPoint clickLocation = pMsg->pt;
			tabGroup->ScreenToClient(&clickLocation);
			int tabIndex = tabGroup->GetTabFromPoint(clickLocation);
			if (tabIndex == -1) // not tab area
			{
				AppUtils::GetVinaTextApp()->OnFileNewEditor();
				// the double click ends here: passed on, the tab bar would find the new tab under the pointer and take
				// it for the start of a tab drag (mouse capture, Ctrl+V and other shortcuts lost until the next click)
				if (::GetCapture() == tabGroup->GetSafeHwnd()) ::ReleaseCapture();
				return TRUE;
			}
			else if (AppSettingMgr.m_bRevealExplorerWhenDlbClkFile) // tab area
			{
				CBaseDoc* pActiveDoc = dynamic_cast<CBaseDoc*>(AppUtils::GetMDIActiveDocument());
				if (pActiveDoc && PathFileExists(pActiveDoc->GetPathName()))
				{
					pActiveDoc->SetPreviewMode(FALSE);
					RevealInExplorerWindow(pActiveDoc->GetPathName());
				}
			}
		}
		break;
	}
	case WM_MBUTTONDBLCLK:
	case WM_MBUTTONDOWN:
	{
		CWnd* pWnd = FromHandle(pMsg->hwnd);
		CMFCTabCtrl* tabGroup = dynamic_cast<CMFCTabCtrl*>(pWnd);
		if (tabGroup)
		{
			CPoint clickLocation = pMsg->pt;
			tabGroup->ScreenToClient(&clickLocation);
			int tabIndex = tabGroup->GetTabFromPoint(clickLocation);
			if (tabIndex != -1)
			{
				CWnd* pTab = tabGroup->GetTabWnd(tabIndex);
				if (pTab)
				{
					pTab->SendMessage(WM_CLOSE, 0, 0);
				}
			}
		}
		break;
	}
	case WM_XBUTTONDOWN:
	{
		WORD fwButtonX = GET_XBUTTON_WPARAM(pMsg->wParam);
		switch (fwButtonX)
		{
			case XBUTTON1:
			{
				MDIPrev();
				return TRUE;
			}
			case XBUTTON2:
			{
				MDINext();
				return TRUE;
			}
			break;
		}
	}
	case WM_KEYDOWN:
	{
		// while the pointer rests on a document tab, the tab bar holds the mouse capture to track the hover highlight;
		// with it, shortcuts such as Ctrl+V were lost. A key releases that capture (no button is down: not a drag);
		// the highlight returns with the next mouse move
		if (HWND hCapture = ::GetCapture())
		{
			const bool bButtonDown = (::GetKeyState(VK_LBUTTON) & 0x8000) || (::GetKeyState(VK_RBUTTON) & 0x8000) || (::GetKeyState(VK_MBUTTON) & 0x8000);
			if (!bButtonDown && dynamic_cast<CMFCTabCtrl*>(CWnd::FromHandlePermanent(hCapture)) && ::IsChild(m_hWndMDIClient, hCapture))
			{
				::ReleaseCapture();
			}
		}
		switch (pMsg->wParam)
		{
			case 'C':
			{
				if (GetKeyState(VK_CONTROL) & 0x8000 && GetKeyState(VK_SHIFT) & 0x8000)
				{
					CMFCTabCtrl* tabGroup = GetActiveMDITabGroup();
					if (tabGroup)
					{
						CPoint clickLocation = pMsg->pt;
						tabGroup->ScreenToClient(&clickLocation);
						int tabIndex = tabGroup->GetTabFromPoint(clickLocation);
						if (tabIndex != -1)
						{
							CWnd* pTab = tabGroup->GetTabWnd(tabIndex);
							if (pTab)
							{
								CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
								if (pDoc)
								{
									CString strPathName = VirtualFile::Is(pDoc->GetPathName()) ? PathToCopy(pDoc) : pDoc->GetPathName();
									if (!strPathName.IsEmpty())
									{
										PushTextToClipBoard(strPathName);
										Log::Writef(Log::Level::Info, Log::Component::Application, _T("Copied the full path %s."), strPathName);
										return TRUE;
									}
								}
							}
						}
					}
				}
				else if (GetKeyState(VK_CONTROL) & 0x8000)
				{
					CImageDoc* pImageDocActiveDoc = dynamic_cast<CImageDoc*>(AppUtils::GetMDIActiveDocument());
					{
						if (pImageDocActiveDoc)
						{
							CImageView* pImageView = pImageDocActiveDoc->GetImageView();
							if (pImageView)
							{
								pImageView->OnEditCopy();
								return TRUE;
							}
						}
					}
				}
				break;
			}
			case 'F':
			{
				if (GetKeyState(VK_CONTROL) & 0x8000 && GetKeyState(VK_SHIFT) & 0x8000)
				{
					CEditorDoc* pEditorActiveView = dynamic_cast<CEditorDoc*>(AppUtils::GetMDIActiveDocument());
					{
						if (pEditorActiveView)
						{
							CEditorCtrl* pEditor = pEditorActiveView->GetEditorCtrl();
							if (pEditor)
							{
								InitSearchReplaceFromEditor(pEditor->GetSelectedText(), SEARCH_REPLACE_GOTO_DLG_TYPE::SEARCH);
							}
						}
					}
					return TRUE;
				}
				else if (GetKeyState(VK_CONTROL) & 0x8000)
				{
					OnQuickSearch();
					return TRUE;
				}
				break;
			}
			case 'H':
				if (GetKeyState(VK_CONTROL) & 0x8000 && GetKeyState(VK_SHIFT) & 0x8000)
				{
					CEditorDoc* pEditorActiveView = dynamic_cast<CEditorDoc*>(AppUtils::GetMDIActiveDocument());
					{
						if (pEditorActiveView)
						{
							CEditorCtrl* pEditor = pEditorActiveView->GetEditorCtrl();
							if (pEditor)
							{
								InitSearchReplaceFromEditor(pEditor->GetSelectedText(), SEARCH_REPLACE_GOTO_DLG_TYPE::REPLACE);
							}
						}
					}
					return TRUE;
				}
				else if (GetKeyState(VK_CONTROL) & 0x8000)
				{
					OnQuickReplace();
					return TRUE;
				}
				break;
			case 'E':
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_SHIFT) & 0x8000))
				{
					OnOpenContainerFolder();
					return TRUE;
				}
				break;
			}
			case 'B':
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
				{
					OnToolsOpenBookMarkPathTable();
					return TRUE;
				}
				else if ((GetKeyState(VK_CONTROL) & 0x8000))
				{
					OnDocumentBookMark();
					return TRUE;
				}
				break;
			}
			case 'N':
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
				{
					OnMDITabMoveToNewVinaText();
					return TRUE;
				}
				break;
			}
			case 'Q':
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
				{
					OnOpenFileExplorer();
					return TRUE;
				}
				break;
			}
			case 'T':
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
				{
					AppUtils::GetVinaTextApp()->OnOpenRecentClosedFile();
					return TRUE;
				}
				if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_MENU) & 0x8000))
				{
					OnTerminalOpenNewPowerShellWindow();
					return TRUE;
				}
				break;
			}
			case 'O':
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
				{
					AppUtils::GetVinaTextApp()->OnAddFolderToWorkSpace();
					return TRUE;
				}
				break;
			}
			case 'W':
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
				{
					OnWindowManager();
					return TRUE;
				}
				else if ((GetKeyState(VK_CONTROL) & 0x8000))
				{
					OnCloseDocument();
					return TRUE;
				}
				break;
			}
			case 'Z':
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
				{
					CEditorView* pEditorView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
					if (pEditorView)
					{
						pEditorView->OnOptionsEditUndoAll();
						return TRUE;
					}
				}
				else if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_MENU) & 0x8000))
				{
					CEditorView* pEditorView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
					if (pEditorView)
					{
						pEditorView->OnOptionsWrapLine();
						return TRUE;
					}
				}
				else if ((GetKeyState(VK_CONTROL) & 0x8000))
				{
					CEditorView* pEditorView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
					if (pEditorView)
					{
						pEditorView->OnOptionsEditUndo();
						return TRUE;
					}
				}
			}
			break;
			case 'Y':
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
				{
					CEditorView* pEditorView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
					if (pEditorView)
					{
						pEditorView->OnOptionsEditRedoAll();
						return TRUE;
					}

				}
				else if ((GetKeyState(VK_CONTROL) & 0x8000))
				{
					CEditorView* pEditorView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
					if (pEditorView)
					{
						pEditorView->OnOptionsEditRedo();
						return TRUE;
					}
				}
			}
			break;
			case VK_ESCAPE:
			{
				if (m_pQuickSearchDialog)
				{
					m_pQuickSearchDialog->OnCancel();
				}
				else
				{
					const auto pEditorView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
					const auto pEditor = pEditorView->GetEditorCtrl();
					if (pEditorView && pEditor->GetSelectionNumber() > SINGLE_SELECTION)
					{
						// remove multi-selection mode, kept main selection only
						pEditor->DropSelections();
					}
				}
				return TRUE;
			}
			case VK_DELETE:
			{
				CMFCTabCtrl* tabGroup = GetActiveMDITabGroup();
				if (tabGroup)
				{
					CPoint clickLocation = pMsg->pt;
					tabGroup->ScreenToClient(&clickLocation);
					int tabIndex = tabGroup->GetTabFromPoint(clickLocation);
					if (tabIndex != -1)
					{
						CWnd* pTab = tabGroup->GetTabWnd(tabIndex);
						if (pTab)
						{
							OnDeleteFile();
							return TRUE;
						}
					}
				}
				break;
			}
			case VK_F1:
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000))
				{
					OnWindowNew();
					return TRUE;
				}
				break;
			}
			case VK_F2:
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000))
				{
					OnNewHorizontalTabGroup();
					return TRUE;
				}
				else
				{
					OnRenameDocument();
					return TRUE;
				}
				break;
			}
			case VK_F3:
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000))
				{
					OnMDITabCloneFile();
					return TRUE;
				}
				break;
			}
			case VK_NUMPAD1:
				if ((GetKeyState(VK_CONTROL) & 0x8000))
				{
					OnNewVerticalTabGroup();
					return TRUE;
				}
				break;
			case VK_NUMPAD2:
				if ((GetKeyState(VK_CONTROL) & 0x8000))
				{
					OnNewHorizontalTabGroup();
					return TRUE;
				}
				break;
			case VK_F4:
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_MENU) & 0x8000))
				{
					OnCloseAllDocument();
					return TRUE;
				}
				else
				{
					OnReLoadDocument();
					return TRUE;
				}
				break;
			}
			case VK_F8:
			{	
				CEditorView* pEditorView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
				if (pEditorView)
				{
					pEditorView->ToggleAddBookmark();
					return TRUE;
				}
				break;
			}
			case VK_F11:
			{
				if ((GetKeyState(VK_MENU) & 0x8000))
				{
					OnFullScreeenMode();
					return TRUE;
				}
				break;
			}
		}
		break;
	}
	default:
		break;
	}

	return CMDIFrameWndEx::PreTranslateMessage(pMsg);
}

CMDIChildWndEx * CMainFrame::CreateDocumentWindow(LPCTSTR lpcszDocName, CObject * pObj)
{
	if (PathFileExists(lpcszDocName) && !PathUtils::IsDirectory(lpcszDocName))
	{
		CDocument* pDoc = NULL;
		if (PathUtils::IsImageFile(lpcszDocName))
		{
			// Open image file
			pDoc = theApp.m_pImageDocTemplate->OpenNewDocument(lpcszDocName, TRUE, TRUE);
		}
		else if (PathUtils::IsPdfFile(lpcszDocName))
		{
			// Open pdf file
			pDoc = theApp.m_pPdfDocTemplate->OpenNewDocument(lpcszDocName, TRUE, TRUE);
		}
		else if (COfficeDoc::ShouldOpen(lpcszDocName) || COfficeDoc::IsLegacyOffice(lpcszDocName))
		{
			// Word, Excel, PowerPoint: read-only
			pDoc = theApp.m_pOfficeDocTemplate->OpenNewDocument(lpcszDocName, TRUE, TRUE);
		}
		else if (PromptStudio::IsPromptFile(lpcszDocName))
		{
			pDoc = PromptStudio::Open(lpcszDocName);
		}
		else if (ArchiveViewer::ShouldOpen(lpcszDocName))
		{
			// ZIP, RAR, 7z: read-only
			pDoc = theApp.m_pArchiveDocTemplate->OpenNewDocument(lpcszDocName, TRUE, TRUE);
		}
		else if (PathUtils::IsMediaFile(lpcszDocName))
		{
			// Open media file
			pDoc = theApp.m_pMediaDocTemplate->OpenNewDocument(lpcszDocName, TRUE, TRUE);
		}
		else
		{
			// Open text file
			pDoc = theApp.m_pEditorDocTemplate->OpenNewDocument(lpcszDocName, TRUE, TRUE);
		}
		if (pDoc != NULL)
		{
			POSITION pos = pDoc->GetFirstViewPosition();
			if (pos != NULL)
			{
				CView* pView = pDoc->GetNextView(pos);
				return DYNAMIC_DOWNCAST(CMDIChildWndEx, pView->GetParent());
			}
		}
	}
	return NULL;
}

BOOL CMainFrame::OnShowMDITabContextMenu(CPoint point, DWORD dwAllowedItems, BOOL bDrop)
{
	CMenu menu;
	VERIFY(LanguageUI::LoadMenu(menu, IDR_MDI_TAB_POPUP));

	CMenu* pPopup = menu.GetSubMenu(0);
	ASSERT(pPopup != NULL);

	if (pPopup)
	{
		PrepareMDITabContextMenu(pPopup, dwAllowedItems);
		// system menu style
		IconMgr.ApplyToMenu(pPopup->GetSafeHmenu()); // icons of the active icon theme
		pPopup->TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, point.x, point.y, this);
	}
	return TRUE;
}

// the items of the tab context menu for the active document
void CMainFrame::PrepareMDITabContextMenu(CMenu* pPopup, DWORD dwAllowedItems)
{
	auto pActiveDoc = dynamic_cast<CBaseDoc*>(AppUtils::GetMDIActiveDocument());
	{
		if (pActiveDoc == NULL)
		{
			pPopup->DestroyMenu();
			pPopup->CreatePopupMenu();
			if (pPopup && (dwAllowedItems & AFX_MDI_CAN_BE_DOCKED) != 0)
			{
				pPopup->AppendMenu(MF_STRING, ID_MDI_TABBED_DOCUMENT, Loc::T("main.untabbed_document", L"UnTabbed Document"));
			}
		}
		else
		{
			const bool bPreview = pActiveDoc->IsKindOf(RUNTIME_CLASS(CMarkdownDoc));
			const bool bCompare = pActiveDoc->IsKindOf(RUNTIME_CLASS(CTextCompareDoc));
			if (pActiveDoc->IsKindOf(RUNTIME_CLASS(CPdfDoc)) || pActiveDoc->IsKindOf(RUNTIME_CLASS(CMediaDoc)) || pActiveDoc->IsKindOf(RUNTIME_CLASS(COfficeDoc))
				|| pActiveDoc->IsKindOf(RUNTIME_CLASS(CHostDoc)) || bPreview || bCompare)
			{
				MenuUtils::Remove(pPopup, { ID_FILE_SAVE, ID_FILE_SAVE_AS, ID_FILE_SAVE_ALL, ID_MDI_TAB_CLONE_FILE });
			}
			// Markdown: the preview from the document's tab, the source from the preview's tab
			if (!MarkdownPreview::IsMarkdownDocument(pActiveDoc))
			{
				pPopup->DeleteMenu(ID_MARKDOWN_OPEN_PREVIEW, MF_BYCOMMAND);
			}
			if (!bPreview)
			{
				pPopup->DeleteMenu(ID_MARKDOWN_OPEN_SOURCE, MF_BYCOMMAND);
			}
			// Text Compare: from the tab of a text document
			CEditorDoc* pEditorDoc = dynamic_cast<CEditorDoc*>(pActiveDoc);
			if (!pEditorDoc)
			{
				MenuUtils::Remove(pPopup, { ID_COMPARE_WITH_SAVED, ID_COMPARE_WITH_FILE, ID_COMPARE_SELECT_FOR_COMPARE, ID_COMPARE_WITH_SELECTED });
			}
			else
			{
				if (!TextCompare::CanCompareWithSaved(pEditorDoc)) pPopup->DeleteMenu(ID_COMPARE_WITH_SAVED, MF_BYCOMMAND);
				if (!TextCompare::HasSelection() || TextCompare::IsSelected(TextCompare::FromDocument(pEditorDoc))) pPopup->DeleteMenu(ID_COMPARE_WITH_SELECTED, MF_BYCOMMAND);
				else
				{
					CString name = TextCompare::SelectionName();
					name.Replace(_T("&"), _T("&&"));
					const CString label = Loc::F("main.with_selected", L"With Selecte&d ({1})", name);
					pPopup->ModifyMenu(ID_COMPARE_WITH_SELECTED, MF_BYCOMMAND | MF_STRING, ID_COMPARE_WITH_SELECTED, label);
				}
			}
			const BOOL bNoPath = pActiveDoc->GetPathName().IsEmpty();
			if (bNoPath)
			{
				MenuUtils::Remove(pPopup, { ID_MDI_TAB_GET_FULL_FILE_PATH_DOUBLE_QUOTE, ID_MDI_TAB_GET_FULL_FILE_PATH,
					ID_MDI_TAB_GET_FULL_FILE_PATH_FORWARD_SLASH, ID_MDI_TAB_GET_FULL_FILE_PATH_DOUBLE_SLASH, ID_MDI_TAB_GET_FOLDER_PATH,
					ID_MDI_TAB_GET_FILE_NAME, ID_MDI_TAB_GET_FILE_NAME_NO_EXTENSION, ID_MDI_TAB_OPEN_CONTAINER_FOLDER,
					ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER, ID_MDI_TAB_MOVE_NEW_WINDOW });
			}
			if (ArchiveViewer::IsReadOnlyDocument(pActiveDoc))
			{
				MenuUtils::Remove(pPopup, { ID_FILE_SAVE, ID_FILE_SAVE_AS, ID_MDI_TAB_RENAME, ID_MDI_TAB_CLONE_FILE, ID_MDI_TAB_DELETE_FILE, ID_MDI_TAB_FILE_COPY,
					ID_MDI_TAB_BOOKMARK_FILE, ID_MDI_TAB_FILE_CHROME, ID_MDI_TAB_FILE_EDGE, ID_MDI_TAB_FILE_FIREFOX });
			}
			if (pActiveDoc->IsVirtual())
			{
				// an archive entry: its path can be copied, but there is no file or folder to go to
				MenuUtils::Remove(pPopup, { ID_MDI_TAB_GET_FULL_FILE_PATH_FORWARD_SLASH, ID_MDI_TAB_GET_FULL_FILE_PATH_DOUBLE_SLASH, ID_MDI_TAB_GET_FOLDER_PATH,
					ID_MDI_TAB_OPEN_CONTAINER_FOLDER, ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER, ID_MDI_TAB_MOVE_NEW_WINDOW, ID_MDI_TAB_SHOW_PROPERTIES,
					ID_MDI_TAB_OPEN_CMD, ID_MDI_TAB_OPEN_WSL, ID_MDI_TAB_OPEN_POWERSHELL });
			}
			if (bNoPath)
			{
				MenuUtils::Remove(pPopup, { ID_MDI_TAB_RELOAD, ID_MDI_TAB_RENAME, ID_MDI_TAB_CLONE_FILE, ID_MDI_TAB_DELETE_FILE, ID_MDI_TAB_FILE_COPY,
					ID_MDI_TAB_BOOKMARK_FILE, ID_MDI_TAB_FILE_CHROME, ID_MDI_TAB_FILE_EDGE, ID_MDI_TAB_FILE_FIREFOX });
			}

			if ((dwAllowedItems & AFX_MDI_CREATE_HORZ_GROUP) == 0)
			{
				pPopup->DeleteMenu(ID_MDI_TAB_NEW_HORIZONTAL_TAB, MF_BYCOMMAND);
			}
			if ((dwAllowedItems & AFX_MDI_CREATE_VERT_GROUP) == 0)
			{
				pPopup->DeleteMenu(ID_MDI_TAB_NEW_VERTICAL_TAB, MF_BYCOMMAND);
			}
			if ((dwAllowedItems & AFX_MDI_CAN_MOVE_NEXT) == 0)
			{
				pPopup->DeleteMenu(ID_MDI_TAB_MOVE_NEXT_TAB, MF_BYCOMMAND);
				pPopup->DeleteMenu(ID_MDI_TAB_MOVE_ALL_NEXT_TAB, MF_BYCOMMAND);
			}
			if ((dwAllowedItems & AFX_MDI_CAN_MOVE_PREV) == 0)
			{
				pPopup->DeleteMenu(ID_MDI_TAB_MOVE_PREVIOUS_TAB, MF_BYCOMMAND);
				pPopup->DeleteMenu(ID_MDI_TAB_MOVE_ALL_PREVIOUS_TAB, MF_BYCOMMAND);
			}
			if ((dwAllowedItems & AFX_MDI_CAN_BE_DOCKED) == 0)
			{
				pPopup->DeleteMenu(ID_MDI_TABBED_DOCUMENT, MF_BYCOMMAND);
			}
			if (AppUtils::GetDocumentTypeCount(DOCUMENT_TYPE::DOC_ALL) == 1)
			{
				pPopup->DeleteMenu(ID_MDI_TAB_CLOSE_ALL_DOC_BUT_THIS, MF_BYCOMMAND);
				pPopup->DeleteMenu(ID_MDI_TAB_CLOSE_ALL_UNCHANGE_FILE, MF_BYCOMMAND);
				pPopup->DeleteMenu(ID_MDI_TAB_CLOSE_ALL_DOC, MF_BYCOMMAND);
				pPopup->DeleteMenu(ID_FILE_SAVE_ALL, MF_BYCOMMAND);
			}
			if (AppUtils::GetModifiedDocumentCount() == 0)
			{
				pPopup->DeleteMenu(ID_MDI_TAB_CLOSE_ALL_UNCHANGE_FILE, MF_BYCOMMAND);
			}
			if (!AppUtils::CanCloseAllDocumentLeft(AppUtils::GetMDIActiveView()))
			{
				pPopup->DeleteMenu(ID_MDI_TAB_CLOSE_ALL_DOC_LEFT, MF_BYCOMMAND);
			}
			if (!AppUtils::CanCloseAllDocumentRight(AppUtils::GetMDIActiveView()))
			{
				pPopup->DeleteMenu(ID_MDI_TAB_CLOSE_ALL_DOC_RIGHT, MF_BYCOMMAND);
			}
			MenuUtils::Tidy(pPopup);
		}
	}
}

void CMainFrame::OnMouseMove(UINT nFlags, CPoint point)
{
	CMDIFrameWndEx::OnMouseMove(nFlags, point);
}

void CMainFrame::SetDockingPaneIcons(BOOL bBigIcons)
{
	// themed icons (owned by the icon manager); the legacy icons with the classic theme
	auto PaneIcon = [](const char* id, UINT nLegacy) { HICON h = IconMgr.GetPaneIcon(id); return h ? h : AfxGetApp()->LoadIcon(nLegacy); };
	m_wndFileExplorer.SetIcon(PaneIcon("pane.explorer", IDR_FILE_EXPLORER_WINDOW), bBigIcons);
	m_wndMessageWindow.SetIcon(PaneIcon("pane.output", IDR_LOG_WINDOW), bBigIcons);
	m_wndSearchAndReplaceWindow.SetIcon(PaneIcon("pane.search", IDR_SEARCH_WINDOW), bBigIcons);
	m_wndSearchResultPane.SetIcon(PaneIcon("pane.searchResults", IDR_SEARCH_RESULT_WINDOW), bBigIcons);
	m_wndBookmarkWindow.SetIcon(PaneIcon("pane.bookmarks", IDR_BOOKMARK_WINDOW), bBigIcons);
	m_wndPathResultWindow.SetIcon(PaneIcon("pane.pathResults", IDR_FILE_RESULT_WINDOW), bBigIcons);
	UpdateMDITabbedBarsIcons();
}

BOOL CMainFrame::CreateDockingBars()
{
	DWORD dwLeftStyle = WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_LEFT | CBRS_FLOAT_MULTI;
	if (!m_wndFileExplorer.Create(Loc::T("main.explorer_window", L"Explorer Window"), this, CRect(0, 0, 300, 200), TRUE, ID_PANE_FILE_EXPLORER, dwLeftStyle))
	{
		TRACE0("Failed to create Explorer Window\n");
		return FALSE; // failed to create
	}

	DWORD dwBottomStyle = WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_BOTTOM | CBRS_FLOAT_MULTI;
	if (!m_wndMessageWindow.Create(Loc::T("main.output", L"Output"), this, CRect(0, 0, 300, 200), TRUE, ID_PANE_OUTPUT_WINDOW, dwBottomStyle))
	{
		TRACE0("Failed to create Message Window\n");
		return FALSE; // failed to create
	}

	DWORD dwRightStyle = WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_RIGHT | CBRS_FLOAT_MULTI;
	if (!m_wndSearchAndReplaceWindow.Create(Loc::T("main.search_text_window", L"Search Text Window"), this, CRect(0, 0, 300, 200), TRUE, ID_PANE_SEARCH_AND_REPLACE_WINDOW, dwRightStyle))
	{
		TRACE0("Failed to create Search Text Window\n");
		return FALSE; // failed to create
	}

	if (!m_wndSearchResultPane.Create(Loc::T("main.search_result_window", L"Search Result Window"), this, CRect(0, 0, 300, 200), TRUE, ID_PANE_TEXT_RESULT_WINDOW, dwBottomStyle))
	{
		TRACE0("Failed to create Search Result Window\n");
		return FALSE; // failed to create
	}


	if (!m_wndBookmarkWindow.Create(Loc::T("main.bookmark_window", L"Bookmark Window"), this, CRect(0, 0, 300, 200), TRUE, ID_PANE_BOOKMARK_WINDOW, dwBottomStyle))
	{
		TRACE0("Failed to create Bookmark Window\n");
		return FALSE; // failed to create
	}


	if (!m_wndPathResultWindow.Create(Loc::T("main.path_result_window", L"Path Result Window"), this, CRect(0, 0, 300, 200), TRUE, ID_PANE_FILE_RESULT_WINDOW, dwBottomStyle))
	{
		TRACE0("Failed to create Path Result Window\n");
		return FALSE; // failed to create
	}

	SetDockingPaneIcons(FALSE);

	m_wndFileExplorer.EnableDocking(CBRS_ALIGN_ANY);
	DockPane(&m_wndFileExplorer);
	ShowPane(&m_wndFileExplorer, FALSE, FALSE, FALSE);

	m_wndMessageWindow.EnableDocking(CBRS_ALIGN_ANY);
	DockPane(&m_wndMessageWindow);
	ShowPane(&m_wndMessageWindow, FALSE, FALSE, FALSE);

	m_wndSearchAndReplaceWindow.EnableDocking(CBRS_ALIGN_ANY);
	DockPane(&m_wndSearchAndReplaceWindow);
	ShowPane(&m_wndSearchAndReplaceWindow, FALSE, FALSE, FALSE);

	m_wndSearchResultPane.EnableDocking(CBRS_ALIGN_ANY);
	DockPane(&m_wndSearchResultPane);
	ShowPane(&m_wndSearchResultPane, FALSE, FALSE, FALSE);


	m_wndBookmarkWindow.EnableDocking(CBRS_ALIGN_ANY);
	DockPane(&m_wndBookmarkWindow);
	ShowPane(&m_wndBookmarkWindow, FALSE, FALSE, FALSE);


	m_wndPathResultWindow.EnableDocking(CBRS_ALIGN_ANY);
	DockPane(&m_wndPathResultWindow);
	ShowPane(&m_wndPathResultWindow, FALSE, FALSE, FALSE);

	CDockablePane* pTabbedBar = NULL;
	m_wndSearchResultPane.AttachToTabWnd(&m_wndMessageWindow, DM_SHOW, TRUE, &pTabbedBar);
	m_wndBookmarkWindow.AttachToTabWnd(&m_wndMessageWindow, DM_SHOW, TRUE, &pTabbedBar);
	m_wndPathResultWindow.AttachToTabWnd(&m_wndMessageWindow, DM_SHOW, TRUE, &pTabbedBar);

	// has to add code for ReactiveTabAfterFloatPane also !!

	return TRUE;
}

CMFCTabCtrl* CMainFrame::GetActiveMDITabGroup()
{
	CMFCTabCtrl* pActiveMDITabWnd = m_wndClientArea.FindActiveTabWndByActiveChild();
	ASSERT_VALID(pActiveMDITabWnd);
	if (pActiveMDITabWnd == NULL)
	{
		return NULL;
	}
	return pActiveMDITabWnd;
}

void CMainFrame::ClearDataOnDockPane(DOCKABLE_PANE_TYPE type)
{
	switch (type)
	{
		case DOCKABLE_PANE_TYPE::LOG_MESSAGE_PANE:
		{
			if (m_wndMessageWindow.GetSafeHwnd())
			{
				m_wndMessageWindow.ClearAll();
			}
			break;
		}
		case DOCKABLE_PANE_TYPE::SEARCH_RESULT_PANE:
		{
			if (m_wndSearchResultPane.GetSafeHwnd())
			{
				m_wndSearchResultPane.ClearAll();
			}
			break;
		}
		case DOCKABLE_PANE_TYPE::SEARCH_AND_REPLACE_PANE:
		{
			if (m_wndSearchAndReplaceWindow.GetSafeHwnd())
			{
				m_wndSearchAndReplaceWindow.ClearAll();
			}
			break;
		}
		case DOCKABLE_PANE_TYPE::BOOKMARK_PANE:
		{
			if (m_wndBookmarkWindow.GetSafeHwnd())
			{
				m_wndBookmarkWindow.ClearAll();
			}
			break;
		}
		case DOCKABLE_PANE_TYPE::PATH_RESULT_PANE:
		{
			if (m_wndPathResultWindow.GetSafeHwnd())
			{
				m_wndPathResultWindow.ClearAll();
			}
			break;
		}
	}
}

void CMainFrame::AddSearchResultDataToPane(const TEXT_RESULT_SEARCH_REPLACE_DATA& ResultSearchData)
{
	if (m_wndSearchResultPane.GetSafeHwnd())
	{
		ShowPane(&m_wndSearchResultPane, TRUE, FALSE, TRUE);
		m_wndSearchResultPane.SetActiveWindow();
		m_wndSearchResultPane.AddResultData(ResultSearchData);
		m_wndSearchResultPane.SetFocus();
	}
}

void CMainFrame::AddPathResultDataToPane(const PATH_RESULT_DATA_LIST & ResultSearchData, const CString & strSeachWhat, int nSearchTotal, double dTimeMeasured, BOOL bAppendResult, BOOL bSearchWithoutMatchName)
{
	if (m_wndPathResultWindow.GetSafeHwnd())
	{
		ShowPane(&m_wndPathResultWindow, TRUE, FALSE, TRUE);
		m_wndPathResultWindow.SetActiveWindow();
		m_wndPathResultWindow.AddResultData(ResultSearchData, strSeachWhat, nSearchTotal, dTimeMeasured, bAppendResult, bSearchWithoutMatchName);
		m_wndPathResultWindow.SetFocus();
	}
}

void CMainFrame::AddBookmarkLineDataToPane(const BOOKMARK_LINE_DATA & BookmarkData)
{
	if (m_wndBookmarkWindow.GetSafeHwnd())
	{
		m_wndBookmarkWindow.AddBookmarkData(BookmarkData);
	}
}

void CMainFrame::InitSearchReplaceFromEditor(const CString& strSearchWhat, SEARCH_REPLACE_GOTO_DLG_TYPE searchType)
{
	if (m_pQuickSearchDialog)
	{
		m_pQuickSearchDialog->OnCancel();
	}
	if (m_wndSearchAndReplaceWindow.GetSafeHwnd())
	{
		ShowPane(&m_wndSearchAndReplaceWindow, TRUE, FALSE, TRUE);
		m_wndSearchAndReplaceWindow.InitSearchReplaceFromEditor(strSearchWhat, searchType);
	}
}

void CMainFrame::InitQuickSearchFromEditor(const CString& strSearchWhat, SEARCH_REPLACE_GOTO_DLG_TYPE searchType)
{
	if (m_wndSearchAndReplaceWindow.GetSafeHwnd())
	{
		m_wndSearchAndReplaceWindow.InitSearchReplaceFromEditor(strSearchWhat, searchType);
	}
	if (m_pQuickSearchDialog)
	{
		m_pQuickSearchDialog->InitSearchReplaceFromEditor(strSearchWhat, searchType);
	}
}

void CMainFrame::SearchFromEditor(const CString& strSearchWhat, SEARCH_TYPE searchType,
	BOOL bSeacrhNext, BOOL bHideMessageBox, BOOL bSaveSearchWord)
{
	if (m_wndSearchAndReplaceWindow.GetSafeHwnd())
	{
		m_wndSearchAndReplaceWindow.SearchFromEditor(strSearchWhat, searchType, bSeacrhNext, bHideMessageBox, bSaveSearchWord);
	}
}

void CMainFrame::InitSearchReplaceFromExplorer(const CString& strFolderPath, SEARCH_REPLACE_GOTO_DLG_TYPE searchType)
{
	if (m_wndSearchAndReplaceWindow.GetSafeHwnd())
	{
		ShowPane(&m_wndSearchAndReplaceWindow, TRUE, FALSE, TRUE);
		m_wndSearchAndReplaceWindow.InitSearchReplaceFromExplorer(strFolderPath, searchType);
	}
}

void CMainFrame::OnChangeAppLook(BOOL bOneNoteTabs, BOOL bMDITabColors, BOOL bIsVSDotNetLook, BOOL bDockTabColors, BOOL bMDITabsVS2005Look, BOOL bActiveTabCloseButton)
{
	CMDITabInfo mdiTabParams;
	mdiTabParams.m_style = CMFCTabCtrl::STYLE_3D_SCROLLED; // other styles available...
	mdiTabParams.m_bActiveTabCloseButton = TRUE;      // set to FALSE to place close button at right of tab area
	mdiTabParams.m_bTabIcons = TRUE;    // set to TRUE to enable document icons on MDI taba
	mdiTabParams.m_bAutoColor = FALSE;    // set to FALSE to disable auto-coloring of MDI tabs
	mdiTabParams.m_bDocumentMenu = TRUE; // enable the document menu at the right edge of the tab area
	mdiTabParams.m_bTabCustomTooltips = TRUE;
	mdiTabParams.m_bEnableTabSwap = TRUE;

	if (bMDITabsVS2005Look)
	{
		mdiTabParams.m_style = CMFCTabCtrl::STYLE_3D_VS2005;
		mdiTabParams.m_bDocumentMenu = TRUE;
	}
	else if (bOneNoteTabs)
	{
		mdiTabParams.m_style = CMFCTabCtrl::STYLE_3D_ONENOTE;
		mdiTabParams.m_bAutoColor = FALSE;
	}

	if (bActiveTabCloseButton)
	{
		mdiTabParams.m_bTabCloseButton = FALSE;
		mdiTabParams.m_bActiveTabCloseButton = TRUE;
	}

	EnableMDITabbedGroups(TRUE, mdiTabParams);

	CTabbedPane::EnableTabAutoColor(bDockTabColors);

	// Reload toolbar images (themed icons):
	RefreshApplicationIcons(FALSE);

	CDockingManager* pDockManager = GetDockingManager();
	ASSERT_VALID(pDockManager);

	SetDockingPaneIcons(TRUE);

	pDockManager->AdjustPaneFrames();

	RecalcLayout();
	RedrawWindow(NULL, NULL, RDW_ALLCHILDREN | RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
}

void CMainFrame::MDIMoveAllTabGroupMode(BOOL bNext)
{
	CMFCTabCtrl* pActiveWnd = m_wndClientArea.FindActiveTabWndByActiveChild();
	if (pActiveWnd == NULL)
	{
		return;
	}
	ASSERT_VALID(pActiveWnd);
	POSITION pos = GetMDITabGroups().Find(pActiveWnd);
	bNext ? GetMDITabGroups().GetNext(pos) : GetMDITabGroups().GetPrev(pos);

	if (pos == NULL)
	{
		return;
	}

	CMFCTabCtrl* pNextTabWnd = DYNAMIC_DOWNCAST(CMFCTabCtrl, GetMDITabGroups().GetAt(pos));
	ASSERT_VALID(pNextTabWnd);

	int count = pActiveWnd->GetTabsNum();
	for (int i = count - 1; i >= 0; i--)
	{
		m_wndClientArea.MoveWindowToTabGroup(pActiveWnd, pNextTabWnd, i);
	}
}

void CMainFrame::OnHighLightMDIActiveTab()
{
	CDocument* pDoc = AppUtils::GetMDIActiveDocument();
	if (!pDoc) return;
	CMFCTabCtrl* pMDITabs = m_wndClientArea.FindActiveTabWndByActiveChild();
	if (pMDITabs == NULL)
	{
		return;
	}
	ASSERT_VALID(pMDITabs);
	for (int i = 0; i < pMDITabs->GetTabsNum(); i++)
	{
		CString strTabLabel;
		pMDITabs->GetTabLabel(i, strTabLabel);
		if (pDoc->GetTitle() == strTabLabel)
		{
			pMDITabs->SetTabBkColor(i, AppSettingMgr.m_ActiveTabColor);
		}
		else
		{
			pMDITabs->SetTabBkColor(i, MDITAB_NON_ACTIVE_COLOR);
		}
	}
	pMDITabs->RedrawWindow();
}

void CMainFrame::OnUpdateIconReadOnlyTab()
{
	CEditorView* pView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
	if (pView)
	{
		auto pParentFrame = pView->GetParentFrame();
		auto pChildFrame = dynamic_cast<CChildFrame*>(pParentFrame);
		if (pChildFrame && !IconMgr.IsClassic() && IconMgr.FileIcons() != Icons::FileIconMode::None)
		{
			pChildFrame->UpdateTabIcon(TRUE);
		}
		else if (pChildFrame)
		{
			if (pView->GetEditorCtrl()->IsReadOnlyEditor())
			{
				pChildFrame->SetIcon(AfxGetApp()->LoadIcon(IDR_EDITOR_DOC_READ_ONLY), FALSE);
			}
			else
			{
				pChildFrame->SetIcon(AfxGetApp()->LoadIcon(IDR_EDITOR_DOC), FALSE);
			}
		}
	}
}

void CMainFrame::ActiveDockPane(DOCKABLE_PANE_TYPE type)
{
	switch (type)
	{
	case DOCKABLE_PANE_TYPE::LOG_MESSAGE_PANE:
		if (m_wndMessageWindow.GetSafeHwnd())
		{
			ShowPane(&m_wndMessageWindow, TRUE, FALSE, TRUE);
			m_wndMessageWindow.SetActiveWindow();
		}
		break;
	case DOCKABLE_PANE_TYPE::FILE_EXPLORER_PANE:
		if (m_wndFileExplorer.GetSafeHwnd())
		{
			ShowPane(&m_wndFileExplorer, TRUE, FALSE, TRUE);
			m_wndFileExplorer.SetActiveWindow();
		}
		break;
	case DOCKABLE_PANE_TYPE::SEARCH_AND_REPLACE_PANE:
		if (m_wndSearchAndReplaceWindow.GetSafeHwnd())
		{
			ShowPane(&m_wndSearchAndReplaceWindow, TRUE, FALSE, TRUE);
			m_wndSearchAndReplaceWindow.SetActiveWindow();
		}
		break;
	case DOCKABLE_PANE_TYPE::SEARCH_RESULT_PANE:
		if (m_wndSearchResultPane.GetSafeHwnd())
		{
			ShowPane(&m_wndSearchResultPane, TRUE, FALSE, TRUE);
			m_wndSearchResultPane.SetActiveWindow();
		}
		break;
	case DOCKABLE_PANE_TYPE::BOOKMARK_PANE:
		if (m_wndBookmarkWindow.GetSafeHwnd())
		{
			ShowPane(&m_wndBookmarkWindow, TRUE, FALSE, TRUE);
			m_wndBookmarkWindow.SetActiveWindow();
		}
		break;
	case DOCKABLE_PANE_TYPE::PATH_RESULT_PANE:
		if (m_wndPathResultWindow.GetSafeHwnd())
		{
			ShowPane(&m_wndPathResultWindow, TRUE, FALSE, TRUE);
			m_wndPathResultWindow.SetActiveWindow();
		}
		break;
	default:
		break;
	}
	RecalcLayout();
}

LRESULT CMainFrame::OnGetTabToolTip(WPARAM /*wp*/, LPARAM lp)
{
	CMFCTabToolTipInfo* pInfo = (CMFCTabToolTipInfo*)lp;
	ASSERT(pInfo != NULL);
	if (!pInfo)
	{
		return 0;
	}
	ASSERT_VALID(pInfo->m_pTabWnd);
	if (!pInfo->m_pTabWnd->IsMDITab())
	{
		return 0;
	}
	CFrameWnd* pFrame = DYNAMIC_DOWNCAST(CFrameWnd, pInfo->m_pTabWnd->GetTabWnd(pInfo->m_nTabIndex));
	if (pFrame == NULL)
	{
		return 0;
	}

	CDocument* pDoc = pFrame->GetActiveDocument();
	if (pDoc == NULL)
	{
		return 0;
	}

	if (pDoc->GetPathName().IsEmpty())
	{
		pInfo->m_strText = pDoc->GetTitle();
	}
	else
	{
		pInfo->m_strText = VirtualFile::Is(pDoc->GetPathName()) ? PathToCopy(pDoc) : pDoc->GetPathName();
	}
	return 0;
}

LRESULT CMainFrame::OnAfxWmChangedActiveTab(WPARAM wParam, LPARAM lParam)
{
	CEditorView* pView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
	if (pView)
	{
		if (!TemporarySettings.m_bIsStartAppInstance) // ignore when start up
			pView->RelayoutEditor();
		if (!m_wndStatusBar.IsPaneVisible() && m_bStatusBarWanted) {
			ShowPane(&m_wndStatusBar, TRUE, FALSE, TRUE);
			if (!TemporarySettings.m_bIsStartAppInstance && AppUtils::GetDocumentTypeCount(DOCUMENT_TYPE::DOC_ALL) == 1) {
				CDocument* pDoc = pView->GetDocument();
				CString strTitle = pView->GetDocument()->GetTitle();
				pDoc->SetTitle(_T("1"));
				pDoc->SetTitle(strTitle);
			}
		}
	}
	else
	{
		UpdateStatusBarVisibility();
	}
	return 0;
}

void CMainFrame::OnVinaTextSettings()
{
	ShowSettingsCenter(L"");
}

// View > Minimap, and the shortcut menu of the minimap: the choices are settings of every editor (saved at once)
void CMainFrame::OnViewMinimap()
{
	AppSettingMgr.m_bMinimapEnabled = !AppSettingMgr.m_bMinimapEnabled;
	AppSettingMgr.SaveSettingData();
	CMinimapWnd::ApplySettingsToAll();
}

void CMainFrame::OnUpdateViewMinimap(CCmdUI* pCmdUI)
{
	pCmdUI->SetCheck(AppSettingMgr.m_bMinimapEnabled ? 1 : 0);
}

void CMainFrame::OnViewMinimapSettings()
{
	ShowSettingsCenter(L"Text Editor", "MinimapEnabled");
}

// Settings > File Explorer Settings...: the options that were in the Settings > File Explorer menu
void CMainFrame::OnViewExplorerSettings()
{
	ShowSettingsCenter(L"Workspace", "ExplorerAllowOpen");
}

void CMainFrame::OnMinimapOption(UINT nID)
{
	switch (nID)
	{
	case ID_MINIMAP_CHARACTERS: AppSettingMgr.m_nMinimapRenderMode = 0; break;
	case ID_MINIMAP_BLOCKS: AppSettingMgr.m_nMinimapRenderMode = 1; break;
	case ID_MINIMAP_MOVE_LEFT: AppSettingMgr.m_nMinimapSide = 1; break;
	case ID_MINIMAP_MOVE_RIGHT: AppSettingMgr.m_nMinimapSide = 0; break;
	default: return;
	}
	AppSettingMgr.SaveSettingData();
	CMinimapWnd::ApplySettingsToAll();
}

void CMainFrame::OnUpdateMinimapOption(CCmdUI* pCmdUI)
{
	switch (pCmdUI->m_nID)
	{
	case ID_MINIMAP_CHARACTERS: pCmdUI->SetRadio(AppSettingMgr.m_nMinimapRenderMode == 0); break;
	case ID_MINIMAP_BLOCKS: pCmdUI->SetRadio(AppSettingMgr.m_nMinimapRenderMode == 1); break;
	default: pCmdUI->Enable(AppSettingMgr.m_bMinimapEnabled); break;
	}
}

void CMainFrame::ShowSettingsCenter(LPCWSTR lpszCategory, const char* focusSettingId)
{
	CSettingsCenterDlg dlg(lpszCategory, this, focusSettingId ? focusSettingId : "");
	if (dlg.DoModal() != CSettingsCenterDlg::RESULT_RESET_LAYOUT) return;
	AppUtils::CloseAllDocument();
	if (AppUtils::GetModifiedDocumentCount() > 0) return; // the user kept unsaved work: nothing is reset
	AppSettingMgr.ResetAllSettings();
	AppSettingMgr.ResetWindowPlacements();
	AppSettingMgr.SaveSettingData();
	OSUtils::RestartApplication();
}

// the visual manager: always "Modern Flat (Fluent)", which draws in the theme colors. The other MFC looks
// (Office, Visual Studio, Windows native) cannot be chosen: the Application theme setting was removed (1.17).
void CMainFrame::SelectVisualManager()
{
	CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CVisualManagerModern));
}

// the title bar and window border (dark mode on Windows 10 2004+; caption, text and border colors on Windows 11)
void CMainFrame::ApplyTitleBarTheme()
{
	if (!GetSafeHwnd()) return;
	const bool modern = AppSettingMgr.m_ApplicationThemeLook == APPLICATION_THEME_LOOK::THEME_MODERN;
	const BOOL dark = modern && ThemeMgr.IsDark();
	::DwmSetWindowAttribute(m_hWnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
	const COLORREF none = 0xFFFFFFFF; // DWMWA_COLOR_DEFAULT
	const bool colors = modern && !ThemeMgr.IsHighContrast();
	const COLORREF caption = colors ? THEME_COLOR(TitleBackground) : none;
	const COLORREF text = colors ? THEME_COLOR(TitleForeground) : none;
	const COLORREF border = colors ? THEME_COLOR(BorderActive) : none;
	::DwmSetWindowAttribute(m_hWnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));
	::DwmSetWindowAttribute(m_hWnd, 36 /* DWMWA_TEXT_COLOR */, &text, sizeof(text));
	::DwmSetWindowAttribute(m_hWnd, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof(border));
	// drop-down and shortcut menus: the Windows dark style in dark themes
	NativeMenuTheme::SetMenusDark(modern && ThemeMgr.IsDark() && !ThemeMgr.IsHighContrast());
	::DrawMenuBar(m_hWnd);
	// scroll bars of the editor, panels and viewers: the same
	NativeMenuTheme::SetScrollBarsDark(modern && ThemeMgr.IsDark() && !ThemeMgr.IsHighContrast());
}

// the main menu in the language of the application
void CMainFrame::LoadMainMenu()
{
	CMenu menu;
	VERIFY(LanguageUI::LoadMenu(menu, IDR_MAINFRAME));
	SetMenu(&menu);
	if (m_MainMenu.GetSafeHmenu())
	{
		IconMgr.ApplyToMenu(m_MainMenu.GetSafeHmenu(), TRUE, TRUE); // its bitmaps belong to the icon cache
		m_MainMenu.DestroyMenu();
	}
	m_MainMenu.Attach(menu.Detach());
	m_UserExtension.BuildMenu(FindSubMenuWithCommand(&m_MainMenu, ID_EXTENSION_CONFIGURATION, true));
}

// the names of the panes. Also after the window layout is loaded: it contains the names of the tabs in the language of the last run
void CMainFrame::SetPaneTitles()
{
	const std::pair<CDockablePane*, const wchar_t*> panes[] = {
		{ &m_wndFileExplorer, Loc::T("main.explorer_window", L"Explorer Window") }, { &m_wndMessageWindow, Loc::T("main.output", L"Output") },
		{ &m_wndSearchAndReplaceWindow, Loc::T("main.search_text_window", L"Search Text Window") }, { &m_wndSearchResultPane, Loc::T("main.search_result_window", L"Search Result Window") },
		{ &m_wndBookmarkWindow, Loc::T("main.bookmark_window", L"Bookmark Window") }, { &m_wndPathResultWindow, Loc::T("main.path_result_window", L"Path Result Window") } };
	for (const auto& p : panes)
	{
		if (!p.first->GetSafeHwnd()) continue;
		p.first->SetWindowText(p.second);
		CBaseTabbedPane* pTabs = p.first->GetParentTabbedPane();
		CMFCBaseTabCtrl* pTab = pTabs ? pTabs->GetUnderlyingWindow() : nullptr;
		if (!pTab) continue;
		const int i = pTab->GetTabFromHwnd(*p.first);
		if (i >= 0) pTab->SetTabLabel(i, p.second);
		pTabs->RecalcLayout();
		if (i == pTab->GetActiveTab()) pTabs->SetWindowText(p.second);
	}
}

// the application language changed (LanguageUI::Apply): the windows below have their new texts already
LRESULT CMainFrame::OnLanguageChanged(WPARAM, LPARAM)
{
	LoadMainMenu();
	RefreshApplicationIcons(FALSE); // the pictures of the new menu
	SetPaneTitles();
	OnUpdateFrameTitle(TRUE);
	m_wndStatusBar.ResetWidths();
	SetMessageText(AFX_IDS_IDLEMESSAGE);
	SendMessageToDescendants(WM_IDLEUPDATECMDUI, TRUE, 0, TRUE, TRUE);
	DrawMenuBar();
	CrashReporting::ThemeChanged(); // the crash reporter (another process) reads the language and the colors
	return 0;
}

// status bar texts of commands
void CMainFrame::GetMessageString(UINT nID, CString& rMessage) const
{
	if (const wchar_t* text = ResourceText::String(nID))
	{
		AfxExtractSubString(rMessage, text, 0);
		return;
	}
	CMDIFrameWndEx::GetMessageString(nID, rMessage);
}

// the active application theme changed (AppTheme::Manager): every part of the window takes the new colors.
// Only colors change: the documents, their text, selection and scroll position stay as they are.
LRESULT CMainFrame::OnApplicationThemeChanged(WPARAM, LPARAM)
{
	CWaitCursor wait;
	const ULONGLONG start = ::GetTickCount64();
	ApplyApplicationLook();                  // visual manager, title bar, tabs, menus, toolbars, status bar
	RefreshApplicationIcons(FALSE);          // icons are drawn for the toolbar background
	AppUtils::UpdateSettingsForVinatext(TRUE); // editors, panels, open dialogs
	CrashReporting::ThemeChanged();          // the crash reporter (another process)
	m_wndClientArea.RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
	RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
	Log::Writef(Log::Level::Info, Log::Component::Settings, _T("Theme \"%s\" applied in %llu ms."),
		Syntax::FromUtf8(ThemeMgr.ActiveId()).GetString(), ::GetTickCount64() - start);
	return 0;
}

// MFC resets its shared colors to the Windows colors on some system messages: the Modern look sets the theme colors again
void CMainFrame::RestoreThemeColors()
{
	if (CVisualManagerModern* vm = DYNAMIC_DOWNCAST(CVisualManagerModern, CMFCVisualManager::GetInstance())) vm->OnUpdateSystemColors();
}

void CMainFrame::OnSysColorChange()
{
	CMDIFrameWndEx::OnSysColorChange();
	RestoreThemeColors();
	RefreshApplicationIcons(TRUE);
}

// Windows changed light/dark mode or high contrast: the theme follows when the settings ask for it
void CMainFrame::OnSettingChange(UINT uFlags, LPCTSTR lpszSection)
{
	CMDIFrameWndEx::OnSettingChange(uFlags, lpszSection);
	RestoreThemeColors(); // MFC put the Windows colors back into its shared colors
	const bool colorSet = lpszSection && _tcscmp(lpszSection, _T("ImmersiveColorSet")) == 0;
	if (colorSet || uFlags == SPI_SETHIGHCONTRAST)
	{
		if (uFlags == SPI_SETHIGHCONTRAST) ThemeMgr.Reload(); // the "Windows System" theme reads the new system colors
		ThemeMgr.Apply(AppTheme::ChoiceFromSettings());
	}
}

void CMainFrame::ApplyApplicationLook()
{
	CMainFrame* pMainFrame = this;
	const BOOL bOneNoteTabs = TRUE, bDockTabColors = FALSE, bRoundedTabs = FALSE, bCustomTooltips = TRUE, bActiveTabCloseButton = FALSE;
	if (pMainFrame != NULL)
	{
		pMainFrame->LockWindowUpdate();
	}

	CTabbedPane::m_StyleTabWnd = CMFCTabCtrl::STYLE_3D;
	SelectVisualManager();
	ApplyTitleBarTheme();

	CWindowDC dc(NULL);
	CDockingManager::SetDockingMode(DT_SMART);

	CTabbedPane::ResetTabs();

	if (bCustomTooltips)
	{
		CMFCToolTipInfo params;
		params.m_bVislManagerTheme = TRUE;

		theApp.GetTooltipManager()->SetTooltipParams(AFX_TOOLTIP_TYPE_ALL, RUNTIME_CLASS(CMFCToolTipCtrl), &params);
	}
	else
	{
		theApp.GetTooltipManager()->SetTooltipParams(AFX_TOOLTIP_TYPE_ALL, NULL, NULL);
	}

	if (pMainFrame != NULL)
	{
		pMainFrame->OnChangeAppLook(bOneNoteTabs/* OneNote tabs */, bOneNoteTabs /* MDI tab colors*/, AppSettingMgr.m_ApplicationThemeLook != 0 /* VS.NET look */, bDockTabColors /* Dock tab colors*/, AppSettingMgr.m_ApplicationThemeLook == 1 || AppSettingMgr.m_ApplicationThemeLook == 7 || AppSettingMgr.m_ApplicationThemeLook == APPLICATION_THEME_LOOK::THEME_MODERN /* VS 2005/2008 MDI tabs */, bActiveTabCloseButton);

		pMainFrame->UnlockWindowUpdate();
		pMainFrame->RedrawWindow();
	}
}

void CMainFrame::OnToolsRemoveFolder()
{
	GetFileExplorerCtrl().RemoveFolderFromWorkSpace();
}

void CMainFrame::OnToolsBackToOriginalExplorer()
{
	GetFileExplorerCtrl().BackToOriginalExplorer();
}

void CMainFrame::OnToolsBookMarkAPath()
{
	GetFileExplorerCtrl().BookMarkPath();
}

void CMainFrame::OnToolsOpenBookMarkPathTable()
{
	CString strPathBookmarkSave = PathUtils::GetVinaTextBookmarkPath();

	if (m_pBookMarkPathDlg)
	{
		m_pBookMarkPathDlg->InitListBookmarkPath(TRUE);
	}

	if (!m_pBookMarkPathDlg)
		m_pBookMarkPathDlg = new CBookMarkPathDlg(strPathBookmarkSave);

	if (!m_pBookMarkPathDlg->GetSafeHwnd())
	{
		m_pBookMarkPathDlg->Create(CBookMarkPathDlg::IDD, this);
		m_pBookMarkPathDlg->ShowWindow(SW_SHOW);
		m_pBookMarkPathDlg->CenterWindow();
	}
}

void CMainFrame::ReleaseBookMarkTableDialog()
{
	m_pBookMarkPathDlg = NULL;
}

void CMainFrame::RevealInExplorerWindow(const CString& strPath)
{
	if (PathFileExists(strPath) && strPath.Find(_T("\\wsl.localhost\\")) == -1)
	{
		HTREEITEM hItemFound = GetFileExplorerCtrl().PathToItem(strPath);
		if (hItemFound)
		{
			GetFileExplorerCtrl().SetSelectedPath(strPath, TRUE);
		}
		else
		{
			GetFileExplorerCtrl().Refresh();
			hItemFound = GetFileExplorerCtrl().SetSelectedPath(strPath, TRUE);
			if (hItemFound == NULL)
			{
				return;
			}
		}
		ActiveDockPane(DOCKABLE_PANE_TYPE::FILE_EXPLORER_PANE);
		GetFileExplorerCtrl().SetFocus();
		return;
	}
	Log::Writef(Log::Level::Info, Log::Component::Explorer, _T("The path to reveal is not in the current workspace."));
}

void CMainFrame::ReactiveTabAfterFloatPane()
{
	if (m_wndMessageWindow.GetSafeHwnd() && m_wndMessageWindow.IsVisible() && m_wndMessageWindow.IsTabbed())
	{
		ShowPane(&m_wndMessageWindow, TRUE, FALSE, TRUE);
		m_wndMessageWindow.SetActiveWindow();
	}
	if (m_wndFileExplorer.GetSafeHwnd() && m_wndFileExplorer.IsVisible() && m_wndFileExplorer.IsTabbed())
	{
		ShowPane(&m_wndFileExplorer, TRUE, FALSE, TRUE);
		m_wndFileExplorer.SetActiveWindow();
	}
	if (m_wndSearchAndReplaceWindow.GetSafeHwnd() && m_wndSearchAndReplaceWindow.IsVisible() && m_wndSearchAndReplaceWindow.IsTabbed())
	{
		ShowPane(&m_wndSearchAndReplaceWindow, TRUE, FALSE, TRUE);
		m_wndSearchAndReplaceWindow.SetActiveWindow();
	}
	if (m_wndSearchResultPane.GetSafeHwnd() && m_wndSearchResultPane.IsVisible() && m_wndSearchResultPane.IsTabbed())
	{
		ShowPane(&m_wndSearchResultPane, TRUE, FALSE, TRUE);
		m_wndSearchResultPane.SetActiveWindow();
	}
	if (m_wndBookmarkWindow.GetSafeHwnd() && m_wndBookmarkWindow.IsVisible() && m_wndBookmarkWindow.IsTabbed())
	{
		ShowPane(&m_wndBookmarkWindow, TRUE, FALSE, TRUE);
		m_wndBookmarkWindow.SetActiveWindow();
	}
	if (m_wndPathResultWindow.GetSafeHwnd() && m_wndPathResultWindow.IsVisible() && m_wndPathResultWindow.IsTabbed())
	{
		ShowPane(&m_wndPathResultWindow, TRUE, FALSE, TRUE);
		m_wndPathResultWindow.SetActiveWindow();
	}
	RecalcLayout();
}

BOOL CMainFrame::IsSameMDITabGroup(CView* pActiveView, CView* pParentView)
{
	const CObList& tabGroups = GetMDIClientAreaWnd().GetMDITabGroups();
	if (tabGroups.GetCount() > 0)
	{
		POSITION pos = tabGroups.GetHeadPosition();
		CMFCTabCtrl* pCrtTabCtrl;
		while (pos != NULL)
		{
			pCrtTabCtrl = DYNAMIC_DOWNCAST(CMFCTabCtrl, tabGroups.GetNext(pos));
			BOOL bCheckRightTabs = FALSE;
			int count = pCrtTabCtrl->GetTabsNum();
			int nCounter = 0;
			for (int i = 0; i < count; i++)
			{
				CWnd* pWnd = pCrtTabCtrl->GetTabWndNoWrapper(i);
				CMDIChildWnd *pChild = ((CMDIChildWnd*)(pWnd));
				if (pChild)
				{
					CView *pView = pChild->GetActiveView();
					if (pView && pView->IsKindOf(RUNTIME_CLASS(CEditorView)))
					{
						if (pActiveView == pView)
						{
							nCounter++;
						}
						else if (pParentView == pView)
						{
							nCounter++;
						}
					}
				}
				if (nCounter == 2)
				{
					return TRUE;
				}
			}
		}
	}
	return FALSE;
}

void CMainFrame::QuickSearchDialogChangedActiveTab()
{
	if (m_pQuickSearchDialog)
	{
		CEditorView* pParentView = m_pQuickSearchDialog->GetParentView();
		if (pParentView)
		{
			CEditorView* pEditorActiveView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
			if (pParentView == pEditorActiveView && !this->m_bIsMinimized && !m_pQuickSearchDialog->IsWindowVisible())
			{
				m_pQuickSearchDialog->ShowWindow(SW_SHOW);
			}
			else if (IsSameMDITabGroup(pParentView, pEditorActiveView))
			{
				m_pQuickSearchDialog->ShowWindow(SW_HIDE);
			}
		}
	}
}

void CMainFrame::CloseQuickSearchDialog()
{
	if (m_pQuickSearchDialog)
	{
		CEditorView* pParentView = m_pQuickSearchDialog->GetParentView();
		if (pParentView)
		{
			if (pParentView == dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView()))
			{
				m_pQuickSearchDialog->OnCancel();
			}
		}
	}
}

void CMainFrame::ResizeQuickSearchDialog()
{
	if (m_pQuickSearchDialog)
	{
		CEditorView* pParentView = m_pQuickSearchDialog->GetParentView();
		CEditorView* pEditorActiveView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
		if (pParentView && pEditorActiveView)
		{
			if (IsSameMDITabGroup(pParentView, pEditorActiveView))
			{
				m_pQuickSearchDialog->ShowWindow(SW_HIDE);
			}
			else
			{
				CEditorCtrl* pEditor = pParentView->GetEditorCtrl();
				if (pEditor)
				{
					CRect rect;
					m_pQuickSearchDialog->GetWindowRect(rect);
					int dx = rect.Width();
					int dy = rect.Height();

					pEditor->GetWindowRect(rect);
					int wEditor = rect.Width();
					int hEditor = rect.Height();
					if (pEditor->IsVerticalScrollBarVisible())
					{
						rect.right = rect.right - MARGIN_EDITOR_SCROLLBAR;
					}
					rect.left = rect.right - dx;
					rect.bottom = rect.top + dy;
					m_pQuickSearchDialog->MoveWindow(rect);

					m_pQuickSearchDialog->GetWindowRect(rect);
					int wDlg = rect.Width();
					int hDlg = rect.Height();
					if (wEditor < wDlg || hEditor < hDlg)
					{
						m_pQuickSearchDialog->ShowWindow(SW_HIDE);
					}
					else
					{
						m_pQuickSearchDialog->ShowWindow(SW_SHOW);
					}
				}
			}
		}
		else
		{
			m_pQuickSearchDialog->ShowWindow(SW_HIDE);
		}
	}
}

void CMainFrame::ShowQuickSearchDialog(SEARCH_REPLACE_GOTO_DLG_TYPE type)
{
	if (!m_pQuickSearchDialog)
		m_pQuickSearchDialog = new CQuickSearchDialog();

	if (!m_pQuickSearchDialog->GetSafeHwnd())
	{
		m_pQuickSearchDialog->Create(CQuickSearchDialog::IDD, this);
	}

	if (m_pQuickSearchDialog)
	{
		auto pEditorActiveView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
		{
			if (pEditorActiveView)
			{
				m_pQuickSearchDialog->SetParentView(pEditorActiveView);
			}
		}
	}

	ResizeQuickSearchDialog();

	CEditorView* pEditorActiveView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
	{
		if (pEditorActiveView)
		{
			CEditorCtrl* pEditor = pEditorActiveView->GetEditorCtrl();
			if (pEditor)
			{
				if (pEditor->GetSelectedText().IsEmpty() && m_wndSearchAndReplaceWindow.GetSafeHwnd() && m_wndSearchAndReplaceWindow.IsVisible())
				{
					InitQuickSearchFromEditor(m_wndSearchAndReplaceWindow.GetSearchWhat(), type);
				}
				else InitQuickSearchFromEditor(pEditor->GetSelectedText(), type);
			}
		}
	}
}

void CMainFrame::ReleaseQuickSearchDialog()
{
	m_pQuickSearchDialog = NULL;
}

CString CMainFrame::GetQuickSearchWhat()
{
	CEditorView* pEditorActiveView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
	if (pEditorActiveView && m_pQuickSearchDialog)
	{
		CEditorView* pParentView = m_pQuickSearchDialog->GetParentView();
		if (pParentView)
		{
			if (pParentView == pEditorActiveView)
			{
				return m_pQuickSearchDialog->GetSearchWhat();
			}
		}
	}
	return CString();
}

unsigned int CMainFrame::GetQuickSearchOption()
{
	if (m_pQuickSearchDialog)
	{
		return m_pQuickSearchDialog->GetSearchOption();
	}
	else if (m_wndSearchAndReplaceWindow.GetSafeHwnd() && m_wndSearchAndReplaceWindow.IsVisible())
	{
		return m_wndSearchAndReplaceWindow.GetSearchOption();
	}
	return 0;
}

//////////////////// mdi tab commands ///////////////////////////

void CMainFrame::PushTextToClipBoard(const CString& str)
{
	if (OpenClipboard())
	{
		GLOBALHANDLE hGlobal;
		TCHAR* pGlobal;
		EmptyClipboard();
		hGlobal = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT | GMEM_SHARE, (str.GetLength() + 1) * sizeof(TCHAR));
		pGlobal = (TCHAR*)GlobalLock(hGlobal);
		_tcscpy(pGlobal, (LPTSTR)(LPCTSTR)str);
		GlobalUnlock(hGlobal);
		SetClipboardData(CF_UNICODETEXT, hGlobal);
		CloseClipboard();
	}
}

CString CMainFrame::GetCurrentDocFolder()
{
	CString strFolderPath;
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (!pDoc) return strFolderPath;
	CString strPathName = pDoc->GetPathName();
	if (!PathFileExists(strPathName)) return _T("");
	if (PathUtils::IsDirectory(strPathName)) return strPathName;
	strFolderPath = PathUtils::GetContainerPath(strPathName);
	return strFolderPath;
}

void CMainFrame::OnCloseDocument()
{
	AppUtils::CloseMDIDocument(GetActiveFrame()->GetActiveDocument());
}

void CMainFrame::OnCloseAllDocument()
{
	AppUtils::CloseAllDocument();
}

void CMainFrame::OnCloseAllDocumentLeft()
{
	CView* pView = AppUtils::GetMDIActiveView();
	AppUtils::CloseAllDocumentLeft(pView);
}

void CMainFrame::OnCloseAllDocumentRight()
{
	CView* pView = AppUtils::GetMDIActiveView();
	AppUtils::CloseAllDocumentRight(pView);
}

void CMainFrame::OnCloseAllDocumentButThis()
{
	CView* pView = AppUtils::GetMDIActiveView();
	AppUtils::CloseAllDocumentButThis(pView);
}

void CMainFrame::OnGetFullPath()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (!pDoc) return;
	CString strPathName = PathToCopy(pDoc);
	if (strPathName.IsEmpty()) return;
	PushTextToClipBoard(strPathName);
}

void CMainFrame::OnGetFullPathDoubleSlash()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (!pDoc) return;
	CString strPathName = pDoc->GetPathName();
	if (!PathFileExists(strPathName)) return;
	strPathName.Replace(_T("\\"), _T("\\\\"));
	PushTextToClipBoard(strPathName);
}

void CMainFrame::OnGetFullPathForwardSlash()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (!pDoc) return;
	CString strPathName = pDoc->GetPathName();
	if (!PathFileExists(strPathName)) return;
	strPathName.Replace(_T("\\"), _T("/"));
	PushTextToClipBoard(strPathName);
}

void CMainFrame::OnGetFolderPath()
{
	CString strFolderPath = GetCurrentDocFolder();
	PushTextToClipBoard(strFolderPath);
}

void CMainFrame::OnGetFileName()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (!pDoc) return;
	CString strFileName = NameToCopy(pDoc);
	if (strFileName.IsEmpty()) return;
	PushTextToClipBoard(strFileName);
}

void CMainFrame::OnGetFileNameNoExtension()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (!pDoc) return;
	CString strFileName = NameToCopy(pDoc);
	if (strFileName.IsEmpty()) return;
	CString strFileNameNoExt = PathUtils::GetFileNameWithoutExtension(strFileName);
	PushTextToClipBoard(strFileNameNoExt);
}

void CMainFrame::OnOpenContainerFolder()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (!pDoc) return;
	CString strPathName = pDoc->GetPathName();
	if (!PathFileExists(strPathName)) return;
	if (!PathUtils::IsDirectory(strPathName))
	{
		CString strFolderPath = PathUtils::GetContainerPath(strPathName);
		PIDLIST_ABSOLUTE pidl;
		if (SUCCEEDED(SHParseDisplayName(strFolderPath, 0, &pidl, 0, 0)))
		{
			ITEMIDLIST *pidl = static_cast<ITEMIDLIST*>(ILCreateFromPath(strPathName));
			SHOpenFolderAndSelectItems(pidl, 0, 0, 0);
			ILFree(pidl);
		}
	}
	else
	{
		PathUtils::OpenFileSystem(strPathName);
	}
	
}

void CMainFrame::OnOpenFileExplorer()
{
	CBaseDoc* pDoc = dynamic_cast<CBaseDoc*>(GetActiveFrame()->GetActiveDocument());
	if (!pDoc) return;
	CString strPathName = pDoc->GetPathName();
	if (PathFileExists(strPathName))
	{
		pDoc->SetPreviewMode(FALSE);
		RevealInExplorerWindow(strPathName);
	}
	else
	{
		ActiveDockPane(DOCKABLE_PANE_TYPE::FILE_EXPLORER_PANE);
		GetFileExplorerCtrl().SetFocus();
	}
}

void CMainFrame::OnOpenToolbarTerminalWindows()
{
	switch (AppSettingMgr.m_DefaultToolbarTerminal)
	{
	case DEFAULT_TOOLBAR_TERMINAL::MS_CMD:
		OnOpenCMDHere();
		break;
	case DEFAULT_TOOLBAR_TERMINAL::MS_POWERSHELL:
		OnOpenPowerShellHere();
		break;
	case DEFAULT_TOOLBAR_TERMINAL::LINUX_WSL:
		OnOpenWSLHere();
		break;
	default:
		OnOpenCMDHere();
		break;
	}
}

BOOL CMainFrame::SetCurrentDirectoryTerminal()
{
	CString strFolderPath = GetCurrentDocFolder();
	if (PathFileExists(strFolderPath))
	{
		return SetCurrentDirectoryW(strFolderPath);
	}
	return FALSE;
}

void CMainFrame::OnOpenCMDHere()
{
	SetCurrentDirectoryTerminal();
	OSUtils::CreateWin32Process(OSUtils::SystemProgramCommand(_T("cmd.exe")));
}


void CMainFrame::OnOpenWSLHere()
{
	SetCurrentDirectoryTerminal();
	OSUtils::CreateWin32Process(OSUtils::SystemProgramCommand(_T("wsl.exe")));
}

void CMainFrame::OnOpenPowerShellHere()
{
	SetCurrentDirectoryTerminal();
	OSUtils::CreateWin32Process(OSUtils::SystemProgramCommand(_T("powershell.exe")));
}

void CMainFrame::OnOpenGitFileProperties()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	ASSERT(pDoc);
	if (!pDoc) return;
	CString sFile = pDoc->GetPathName();
#pragma warning(suppress: 26476)
	SHELLEXECUTEINFO sei{};
	sei.cbSize = sizeof(sei);
	sei.hwnd = GetParent()->GetSafeHwnd();
	sei.nShow = SW_SHOW;
	sei.lpFile = sFile.GetBuffer(sFile.GetLength());
	sei.lpVerb = _T("properties");
	sei.fMask = SEE_MASK_INVOKEIDLIST;
#pragma warning(suppress: 26486)
	ShellExecuteEx(&sei);
	sFile.ReleaseBuffer();
}

void CMainFrame::OnRenameDocument()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	ASSERT(pDoc);
	if (!pDoc) return;
	CString strOldFilePath = pDoc->GetPathName();
	if (!PathFileExists(strOldFilePath)) return;

	CString strTitleName = pDoc->GetTitle();
	CString strFileExt = PathUtils::GetFileExtention(strOldFilePath);
	CString strFilter;
	strFilter = Loc::F("main.new_file", L"New File ({1})|{2}||", strFileExt, strFileExt);
	CFileDialog fileDlg(FALSE, NULL, strTitleName, OFN_OVERWRITEPROMPT, strFilter);
	fileDlg.m_ofn.lpstrTitle = Loc::T("main.rename_as", L"Rename as...");
	CString strFolderParent = PathUtils::GetContainerPath(strOldFilePath);
	if (PathFileExists(strFolderParent))
	{
		fileDlg.m_ofn.lpstrInitialDir = strFolderParent;
	}
	if (fileDlg.DoModal() != IDOK)
	{
		return;
	}
	CString strNewFilePath = fileDlg.GetPathName();
	CString strFileNewName = PathUtils::GetFilenameFromPath(strNewFilePath);
	if (strFileNewName == strTitleName)
	{
		return;
	}

	AppUtils::CloseDocumentByFilePath(strOldFilePath);

	if (PathUtils::RenameFile(strOldFilePath, strNewFilePath))
	{
		if (PathFileExists(strNewFilePath))
		{
			// Open new doc
			AppUtils::CreateDocumentFromFile(strNewFilePath);
			// Refresh explorer window
			GetFileExplorerCtrl().Refresh();
			RevealInExplorerWindow(strNewFilePath);
			Log::Writef(Log::Level::Info, Log::Component::Application, _T("Renamed %s to %s"), strOldFilePath, strNewFilePath);
		}
	}
}

void CMainFrame::OnReLoadDocument()
{
	if (CEditorView* pEditorView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView()))
	{
		pEditorView->ReloadFromDisk();
		return;
	}
	CViewBase* pView = dynamic_cast<CViewBase*>(AppUtils::GetMDIActiveView());
	if (pView)
	{
		TemporarySettings.m_bIsReloadDocument = TRUE;
		pView->OnInitialUpdate();
		TemporarySettings.m_bIsReloadDocument = FALSE;
		CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
		ASSERT(pDoc); if (!pDoc) return;
		if (PathFileExists(pDoc->GetPathName()))
		{
			Log::Write(Log::Level::Info, Log::Component::Application, AfxCStringFormat(_T("Reloading %s."), pDoc->GetPathName()));
		}
	}
}

void CMainFrame::OnCopyDocument()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	ASSERT(pDoc); if (!pDoc) return;
	CString strPathName = pDoc->GetPathName();
	if (PathFileExists(strPathName))
	{
		GuiUtils::PushFileObjectToClipboard(strPathName);
	}
}

void CMainFrame::OnNewVerticalTabGroup()
{
	if (AppUtils::GetDocumentTypeCount(DOCUMENT_TYPE::DOC_ALL) > 1)
	{
		BOOL bVertical = TRUE; // true for vertical split
		MDITabNewGroup(bVertical);
		RecalcLayout();
		RedrawWindow(NULL, NULL, RDW_ALLCHILDREN | RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
	}
}

void CMainFrame::OnNewHorizontalTabGroup()
{
	if (AppUtils::GetDocumentTypeCount(DOCUMENT_TYPE::DOC_ALL) > 1)
	{
		BOOL bVertical = FALSE; // false for horizontal split
		MDITabNewGroup(bVertical);
		RecalcLayout();
		RedrawWindow(NULL, NULL, RDW_ALLCHILDREN | RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
	}
}

void CMainFrame::OnSwitchToNextTab()
{
	CMDIFrameWnd::MDINext();
}

void CMainFrame::OnSwitchToPreviousTab()
{
	CMDIFrameWnd::MDIPrev();
}

void CMainFrame::OnMDITabMoveToNewVinaText()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	ASSERT(pDoc); if (!pDoc) return;
	if (VirtualFile::Is(pDoc->GetPathName())) return;   // another VinaText has no content for an archive entry
	CString strPathName = pDoc->GetPathName();
	CString strPathVinaTextExe = PathUtils::GetVinaTextExePath();
	if (PathFileExists(strPathVinaTextExe))
	{
		// Open new app instance...
		BOOL bRet = OSUtils::CreateWin32Process(strPathVinaTextExe + _T(" -moveFileToNewInstance ") + _T(" \"") + strPathName + _T("\""));
		if (bRet)
		{
			// Create new instance fine so close current doc
			OnCloseDocument();
		}
	}
	else
	{
		CString strMsg;
		strMsg = AfxCStringFormat(_T("[Path Error] \"%s\" does not exist...\n"), strPathVinaTextExe.GetString());
		Log::Write(Log::Level::Info, Log::Component::Application, strMsg);
	}
}

void CMainFrame::OnMDITabMoveToNextGroup()
{
	BOOL bNext = TRUE;
	MDITabMoveToNextGroup(bNext);
}

void CMainFrame::OnMDITabMoveToPreviousGroup()
{
	BOOL bNext = FALSE;
	MDITabMoveToNextGroup(bNext);
}

void CMainFrame::OnMDITabCloneFile()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	ASSERT(pDoc); if (!pDoc) return;
	CString strPathName = pDoc->GetPathName();
	if (!PathFileExists(strPathName)) return;

	CString strFileName = PathUtils::GetFilenameFromPath(strPathName);
	CString strFileNameNoExt = PathUtils::GetFileNameWithoutExtension(strFileName);
	CString strFileNameCopied = strFileNameNoExt + _T("_") + OSUtils::GetGUIDGlobal();
	CString strClonePathName = strPathName;
	strClonePathName.Replace(strFileNameNoExt, strFileNameCopied);

	CString stScript;
	if (pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)))
	{
		if (CopyFile(strPathName, strClonePathName, FALSE))
		{
			Log::Writef(Log::Level::Info, Log::Component::FileIO, _T("Created file \"%s\""), strClonePathName);
			// Open new doc
			CDocument* pClonedDoc = AppUtils::CreateDocumentFromFile(strClonePathName);
			if (pClonedDoc)
			{
				// Refresh explorer window
				GetFileExplorerCtrl().Refresh();
			}
		}
	}
}

void CMainFrame::OnMDITabMoveAllToNextGroup()
{
	BOOL bNext = TRUE;
	MDIMoveAllTabGroupMode(bNext);
}

void CMainFrame::OnMDITabMoveAllToPreviousGroup()
{
	BOOL bNext = FALSE;
	MDIMoveAllTabGroupMode(bNext);
}

void CMainFrame::OnMDINewFile()
{
	AppUtils::GetVinaTextApp()->OnFileNewEditor();
}

void CMainFrame::OnMDINewFileInNewGroup()
{
	AppUtils::GetVinaTextApp()->OnFileNewEditor();
	OnNewVerticalTabGroup();
}

void CMainFrame::OnMDITabOpenInChrome()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	ASSERT(pDoc); if (!pDoc) return;
	CString strFilePath = pDoc->GetPathName();
	if (!PathFileExists(strFilePath)) return;
	OSUtils::OpenFileInWebBrowser(_T("chrome.exe"), strFilePath);
}

void CMainFrame::OnMDITabOpenInFireFox()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	ASSERT(pDoc); if (!pDoc) return;
	CString strFilePath = pDoc->GetPathName();
	if (!PathFileExists(strFilePath)) return;
	OSUtils::OpenFileInWebBrowser(_T("firefox.exe"), strFilePath);
}

void CMainFrame::OnMDITabOpenInEdge()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	ASSERT(pDoc);
	if (!pDoc) return;
	CString strFilePath = pDoc->GetPathName();
	if (!PathFileExists(strFilePath)) return;
	OSUtils::OpenFileInWebBrowser(_T("shell:Appsfolder\\Microsoft.MicrosoftEdge_8wekyb3d8bbwe!MicrosoftEdge"), strFilePath);
}

// the active tab shows a file or folder that exists (not a new file that was never saved)
void CMainFrame::UpdateUIByCheckExistFile(CCmdUI * pCmdUI)
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	pCmdUI->Enable(pDoc && PathFileExists(pDoc->GetPathName())); // no document is open: not available
}

// the active tab shows a saved file: commands that work on the file itself (a folder tab is not a file)
BOOL CMainFrame::IsActiveTabSavedFile()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (!pDoc) return FALSE;
	const CString strPath = pDoc->GetPathName();
	return PathFileExists(strPath) && !PathIsDirectory(strPath);
}

// File Information: every saved file (text, image, PDF, media)
void CMainFrame::OnFileInformation()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	CBaseDoc* pBaseDoc = dynamic_cast<CBaseDoc*>(pDoc);
	if (pBaseDoc && pBaseDoc->GetVirtualFile())
	{
		ArchiveViewer::ShowInformation(this, Loc::T("main.file_information", L"File Information"), ArchiveViewer::EntryInformation(*pBaseDoc->GetVirtualFile()));
		return;
	}
	if (!pDoc || !IsActiveTabSavedFile()) return;
	CFileInfoDlg dlg(pDoc, this);
	dlg.DoModal();
}

void CMainFrame::OnUpdateFileInformation(CCmdUI* pCmdUI)
{
	CBaseDoc* pBaseDoc = dynamic_cast<CBaseDoc*>(GetActiveFrame()->GetActiveDocument());
	pCmdUI->Enable(IsActiveTabSavedFile() || (pBaseDoc && pBaseDoc->IsVirtual()));
}

void CMainFrame::OnUpdateNeedsPath(CCmdUI* pCmdUI)
{
	UpdateUIByCheckExistFile(pCmdUI);
}

// only text files can be cloned (CMainFrame::OnMDITabCloneFile)
void CMainFrame::OnUpdateCloneFile(CCmdUI* pCmdUI)
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	pCmdUI->Enable(IsActiveTabSavedFile() && pDoc && pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)));
}

// Save All works on every open file, whatever the active tab is
void CMainFrame::OnFileSaveAll()
{
	AppUtils::SaveAllModifiedDocuments();
}

void CMainFrame::OnUpdateFileSaveAll(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(AppUtils::GetModifiedDocumentCount() > 0);
}

// tab groups: what MFC allows for the active tab (the same rules as the tab context menu)
void CMainFrame::OnUpdateTabGroupCommand(CCmdUI* pCmdUI)
{
	if (!MDIGetActive())
	{
		pCmdUI->Enable(FALSE);
		return;
	}
	const DWORD dwAllowed = GetMDITabsContextMenuAllowedItems();
	switch (pCmdUI->m_nID)
	{
	case ID_MDI_TAB_NEW_VERTICAL_TAB: pCmdUI->Enable((dwAllowed & AFX_MDI_CREATE_VERT_GROUP) != 0); break;
	case ID_MDI_TAB_NEW_HORIZONTAL_TAB: pCmdUI->Enable((dwAllowed & AFX_MDI_CREATE_HORZ_GROUP) != 0); break;
	case ID_MDI_TAB_MOVE_NEXT_TAB:
	case ID_MDI_TAB_MOVE_ALL_NEXT_TAB: pCmdUI->Enable((dwAllowed & AFX_MDI_CAN_MOVE_NEXT) != 0); break;
	case ID_MDI_TAB_MOVE_PREVIOUS_TAB:
	case ID_MDI_TAB_MOVE_ALL_PREVIOUS_TAB: pCmdUI->Enable((dwAllowed & AFX_MDI_CAN_MOVE_PREV) != 0); break;
	case ID_TB_NEW_TAB_VERTICAL_GROUP:
	case ID_TB_NEW_TAB_HORIZONTAL_GROUP:
	{
		// with two groups the button moves the tab to the other group, otherwise it makes a new group
		const DWORD dwCreate = pCmdUI->m_nID == ID_TB_NEW_TAB_VERTICAL_GROUP ? AFX_MDI_CREATE_VERT_GROUP : AFX_MDI_CREATE_HORZ_GROUP;
		pCmdUI->Enable(GetMDITabGroups().GetCount() > 1 ? (dwAllowed & (AFX_MDI_CAN_MOVE_NEXT | AFX_MDI_CAN_MOVE_PREV)) != 0 : (dwAllowed & dwCreate) != 0);
		break;
	}
	default: pCmdUI->Enable(FALSE); break;
	}
}

bool CMainFrame::IsStatusBarPaneClickable(UINT nIndicator)
{
	if (!dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView())) return false;
	switch (nIndicator)
	{
	case ID_INDICATOR_CARET_INFO:
	case ID_INDICATOR_INDENTATION:
	case ID_INDICATOR_ENCODING:
	case ID_INDICATOR_EDITOR_EOL:
	case ID_INDICATOR_CURRENT_LANGUAGE:
		return true;
	default:
		return false;
	}
}

void CMainFrame::OnStatusBarPaneClick(UINT nIndicator, const CRect& rcPane)
{
	CEditorView* pView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
	if (!pView) return;
	switch (nIndicator)
	{
	case ID_INDICATOR_CARET_INFO: PostMessage(WM_COMMAND, ID_OPTIONS_GOTOLINE); break;
	case ID_INDICATOR_CURRENT_LANGUAGE: PostMessage(WM_COMMAND, ID_LANGUAGE_MODE_SELECT); break;
	case ID_INDICATOR_ENCODING:
	case ID_INDICATOR_EDITOR_EOL:
	{
		// the Encoding and Line Endings submenus of the main menu, above the pane
		CMenu* pPopup = FindSubMenuWithCommand(&m_MainMenu, nIndicator == ID_INDICATOR_ENCODING ? ID_ENCODING_RELOAD_UTF8 : ID_EOL_WINDOW_CRLF, true);
		if (pPopup) pPopup->TrackPopupMenu(TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_LEFTBUTTON, rcPane.left, rcPane.top, this);
		break;
	}
	case ID_INDICATOR_INDENTATION:
	{
		// spaces or tabs and the tab size of this document
		CEditorCtrl* pEditor = pView->GetEditorCtrl();
		const bool bTabs = pEditor->DoCommand(SCI_GETUSETABS) != 0;
		int nSize = static_cast<int>(pEditor->DoCommand(SCI_GETINDENT));
		if (nSize <= 0 || bTabs) nSize = static_cast<int>(pEditor->DoCommand(SCI_GETTABWIDTH));
		enum { CMD_SPACES = 1, CMD_TABS, CMD_SIZE_BASE = 100 };
		CMenu menu;
		menu.CreatePopupMenu();
		menu.AppendMenu(MF_STRING | (bTabs ? 0 : MF_CHECKED), CMD_SPACES, Loc::T("main.indent_using_spaces", L"Indent Using &Spaces"));
		menu.AppendMenu(MF_STRING | (bTabs ? MF_CHECKED : 0), CMD_TABS, Loc::T("main.indent_using_tabs", L"Indent Using &Tabs"));
		menu.AppendMenu(MF_SEPARATOR);
		for (int n : { 2, 3, 4, 8 })
		{
			CString strItem;
			strItem = Loc::F("main.tab_size", L"Tab Size: &{1}", n);
			menu.AppendMenu(MF_STRING | (n == nSize ? MF_CHECKED : 0), CMD_SIZE_BASE + n, strItem);
		}
		const UINT nCmd = menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_LEFTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, rcPane.left, rcPane.top, this);
		if (nCmd == CMD_SPACES || nCmd == CMD_TABS)
		{
			pEditor->DoCommand(SCI_SETUSETABS, nCmd == CMD_TABS ? 1 : 0);
			pEditor->DoCommand(SCI_SETINDENT, nCmd == CMD_TABS ? 0 : nSize);
		}
		else if (nCmd > CMD_SIZE_BASE)
		{
			const int n = static_cast<int>(nCmd) - CMD_SIZE_BASE;
			pEditor->DoCommand(SCI_SETTABWIDTH, n);
			pEditor->DoCommand(SCI_SETINDENT, bTabs ? 0 : n);
		}
		break;
	}
	default: break;
	}
}

// the status bar is used by text, image and PDF tabs; the choice of the user is kept for them
BOOL CMainFrame::ActiveViewUsesStatusBar()
{
	CView* pView = AppUtils::GetMDIActiveView();
	return pView && (pView->IsKindOf(RUNTIME_CLASS(CEditorView)) || pView->IsKindOf(RUNTIME_CLASS(CImageView)) || pView->IsKindOf(RUNTIME_CLASS(CPdfView)));
}

void CMainFrame::UpdateStatusBarVisibility()
{
	const BOOL bShow = m_bStatusBarWanted && ActiveViewUsesStatusBar();
	if (m_wndStatusBar.GetSafeHwnd() && (m_wndStatusBar.IsPaneVisible() != bShow)) ShowPane(&m_wndStatusBar, bShow, FALSE, bShow);
}

void CMainFrame::OnViewStatusBar()
{
	m_bStatusBarWanted = !m_bStatusBarWanted;
	UpdateStatusBarVisibility();
	RecalcLayout();
}

void CMainFrame::OnUpdateViewStatusBar(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(ActiveViewUsesStatusBar());
	pCmdUI->SetCheck(m_bStatusBarWanted && ActiveViewUsesStatusBar());
}

void CMainFrame::OnUpdateNeedsFile(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(IsActiveTabSavedFile());
}

void CMainFrame::OnUpdateNeedsTabs(CCmdUI* pCmdUI)
{
	int nTabs = 0; // the MDI client also has the tab group windows as children
	for (HWND h = ::GetWindow(m_hWndMDIClient, GW_CHILD); h && nTabs < 2; h = ::GetWindow(h, GW_HWNDNEXT))
	{
		const CWnd* pWnd = CWnd::FromHandlePermanent(h);
		if (pWnd && pWnd->IsKindOf(RUNTIME_CLASS(CMDIChildWnd))) ++nTabs;
	}
	pCmdUI->Enable(nTabs > 1);
}

void CMainFrame::OnUpdateNeedsDocument(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(MDIGetActive() != nullptr);
}

void CMainFrame::OnUpdateRecentClosedList(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(RecentCloseMDITabManager.HasRecentClosedTab());
}

void CMainFrame::OnUpdateReLoadDocument(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(IsActiveTabSavedFile());
}

void CMainFrame::OnUpdateOpenFileEplorer(CCmdUI * pCmdUI)
{
	UpdateUIByCheckExistFile(pCmdUI);
}

void CMainFrame::OnUpdateOpenContainerFolder(CCmdUI * pCmdUI)
{
	UpdateUIByCheckExistFile(pCmdUI);
}

void CMainFrame::OnUpdateBookmarkFile(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(IsActiveTabSavedFile());
}

void CMainFrame::OnUpdateCloseAllDocument(CCmdUI* pCmdUI)
{
	if (AppUtils::GetDocumentTypeCount(DOCUMENT_TYPE::DOC_ALL) > 1)
	{
		pCmdUI->Enable(TRUE);
	}
	else
	{
		pCmdUI->Enable(FALSE);
	}
}

void CMainFrame::OnUpdateCloseDocument(CCmdUI* pCmdUI)
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	ASSERT(pDoc); if (!pDoc) return;
	if (!PathFileExists(pDoc->GetPathName()) && AppUtils::GetDocumentTypeCount(DOCUMENT_TYPE::DOC_ALL) == 1)
	{
		pCmdUI->Enable(FALSE);
	}
	else
	{
		pCmdUI->Enable(TRUE);
	}
}

void CMainFrame::OnUpdateToolbarVerticalTabGroup(CCmdUI* pCmdUI)
{
	OnUpdateTabGroupCommand(pCmdUI);
}

void CMainFrame::OnUpdateToolbarHorizontalTabGroup(CCmdUI* pCmdUI)
{
	OnUpdateTabGroupCommand(pCmdUI);
}

void CMainFrame::OnUpdateMDITabMoveToPreviousGroup(CCmdUI* pCmdUI)
{
	OnUpdateTabGroupCommand(pCmdUI);
}

void CMainFrame::OnCloseAllDocumentUnmodified()
{
	AppUtils::CloseAllDocumentUnmodified();
}

void CMainFrame::OnDeleteFile()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (!pDoc) return;
	CString strFileToDelete = pDoc->GetPathName();
	if (!PathFileExists(strFileToDelete))
	{
		Msg::Show("File.Path.NotFound", { { L"path", strFileToDelete } });
		return;
	}
	if (IDYES == Msg::Show("File.Delete.Confirm", { { L"path", strFileToDelete } }))
	{
		// close document before change file in system...
		AppUtils::CloseDocumentByFilePath(strFileToDelete);
		Sleep(500); // wait for closing completed
		if (PathUtils::SendToRecycleBin(this->GetSafeHwnd(), strFileToDelete))
		{
			// remove from explorer also...
			HTREEITEM hDeleteItem = GetFileExplorerCtrl().PathToItem(strFileToDelete);
			if (hDeleteItem)
			{
				GetFileExplorerCtrl().DeleteItem(hDeleteItem);
			}
			Msg::Show("File.Delete.Done", { { L"path", strFileToDelete } });
		}
		else
		{
			Msg::Show("File.Delete.Failed", { { L"path", strFileToDelete } });
		}
	}
}

void CMainFrame::OnDocumentBookMark()
{
	CString strAppDataFolderPath = PathUtils::GetVinaTextAppDataPath();
	if (!PathFileExists(strAppDataFolderPath))
	{
		CreateDirectory(strAppDataFolderPath, NULL);
	}
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (!pDoc || VirtualFile::Is(pDoc->GetPathName())) return; CString strPathToBookmark = pDoc->GetPathName();
	CSetPathDlg dlg;
	dlg.m_strDlgCaption = Loc::T("main.bookmark_path", L"Bookmark Path");
	dlg.m_sPath = strPathToBookmark;
	if (dlg.DoModal() == IDOK)
	{
		CString strPathBookmarkSave = PathUtils::GetVinaTextBookmarkPath();
		if (PathUtils::SaveFileAppendNoDuplicateLine(strPathBookmarkSave, dlg.m_sPath + EDITOR_NEW_LINE_LF))
		{
			Log::Writef(Log::Level::Info, Log::Component::Application, _T("Added new bookmark path: %s"), dlg.m_sPath);
		}
		else
		{
			Msg::Show("Bookmark.Path.Exists");
		}
		OnToolsOpenBookMarkPathTable();
	}
}

void CMainFrame::OnOptionGetFullFilePathDoubleQuote()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (!pDoc) return;
	CString strPathName = VirtualFile::Is(pDoc->GetPathName()) ? PathToCopy(pDoc) : pDoc->GetPathName();
	PushTextToClipBoard(_T("\"") + strPathName + _T("\""));
}

BOOL CMainFrame::OnCloseMiniFrame(CPaneFrameWnd* pWnd)
{
	CEditorView* pView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
	if (pView)
	{
		pView->RenderIndicatorWordsAndCount(_T(""), 0);
	}
	return CMDIFrameWndEx::OnCloseMiniFrame(pWnd);
}

using namespace HostManager;
void CMainFrame::OnTerminalOpenNewCMDWindow()
{
	SetCurrentDirectoryTerminal();
	HostApplicaton(HOST_APP_TYPE::TERMINAL_CMD, L"cmd.exe");
}

void CMainFrame::OnTerminalOpenNewPowerShellWindow()
{
	SetCurrentDirectoryTerminal();
	HostApplicaton(HOST_APP_TYPE::TERMINAL_POWERSHELL, L"powershell.exe");
}

void CMainFrame::OnTerminalOpenNewWSLWindow()
{
	SetCurrentDirectoryTerminal();
	HostApplicaton(HOST_APP_TYPE::TERMINAL_WSL, L"wsl.exe");
}

void CMainFrame::OnPrintFileNow()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument(); if (pDoc == NULL) return;
	if (pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)))
	{
		CEditorDoc* pEditorDoc = dynamic_cast<CEditorDoc*>(pDoc);
		if (pEditorDoc == NULL) return;
		CWindowsPrinter printer(pEditorDoc->GetPathName(), this->GetSafeHwnd());
		printer.PrintText(FALSE, pEditorDoc->GetEditorCtrl());
		Log::Write(Log::Level::Info, Log::Component::Application, AfxCStringFormat(_T("Printing %s."), pEditorDoc->GetPathName()));
	}
	else if (pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc)))
	{
		CImageDoc* pImageDoc = dynamic_cast<CImageDoc*>(pDoc);
		if (pImageDoc == NULL) return;
		CWindowsPrinter printer(pImageDoc->GetPathName(), this->GetSafeHwnd());
		printer.PrintImage(FALSE, pImageDoc->GetImageView());
		Log::Write(Log::Level::Info, Log::Component::Application, AfxCStringFormat(_T("Printing %s."), pImageDoc->GetPathName()));
	}
}

void CMainFrame::OnPrintFileSetupDlg()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument(); if (pDoc == NULL) return;
	if (pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)))
	{
		CEditorDoc* pEditorDoc = dynamic_cast<CEditorDoc*>(pDoc);
		if (pEditorDoc == NULL) return;
		CWindowsPrinter printer(pDoc->GetPathName(), this->GetSafeHwnd());
		printer.PrintText(TRUE, pEditorDoc->GetEditorCtrl());
	}
	else if (pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc)))
	{
		CImageDoc* pImageDoc = dynamic_cast<CImageDoc*>(pDoc);
		if (pImageDoc == NULL) return;
		CWindowsPrinter printer(pImageDoc->GetPathName(), this->GetSafeHwnd());
		printer.PrintImage(TRUE, pImageDoc->GetImageView());
	}
	else if (pDoc->IsKindOf(RUNTIME_CLASS(CPdfDoc)))
	{
		CWindowsPrinter printer(pDoc->GetPathName());
		printer.PrintPDF();
	}
}

void CMainFrame::OnPrintPageSetupDlg()
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument(); if (pDoc == NULL) return;
	if (pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)) || pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc)))
	{
		CWindowsPrinter printer(_T(""), this->GetSafeHwnd());
		printer.ShowPageSetupDlg();
	}
}

void CMainFrame::OnToolbarVerticalTabGroup()
{
	if (GetMDITabGroups().GetCount() > 1)
	{
		MDITabMoveToNextGroup((GetMDITabsContextMenuAllowedItems() & AFX_MDI_CAN_MOVE_NEXT) != 0); // to the other group
	}
	else 
	{
		OnNewVerticalTabGroup();
	}
}

void CMainFrame::OnToolbarHorizontalTabGroup()
{
	if (GetMDITabGroups().GetCount() > 1)
	{
		MDITabMoveToNextGroup((GetMDITabsContextMenuAllowedItems() & AFX_MDI_CAN_MOVE_NEXT) != 0); // to the other group
	}
	else
	{
		OnNewHorizontalTabGroup();
	}
}

void CMainFrame::UpdateUIForPrinter(CCmdUI * pCmdUI)
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (pDoc == NULL)
	{
		pCmdUI->Enable(FALSE); return;
	}
	if (pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)) || pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc)))
		pCmdUI->Enable(TRUE);
	else
		pCmdUI->Enable(FALSE);
}

void CMainFrame::OnUpdatePrintFileNow(CCmdUI * pCmdUI)
{
	UpdateUIForPrinter(pCmdUI);
}

void CMainFrame::OnUpdatePrintFileSetupDlg(CCmdUI * pCmdUI)
{
	CDocument* pDoc = GetActiveFrame()->GetActiveDocument();
	if (pDoc == NULL)
	{
		pCmdUI->Enable(FALSE); return;
	}
	if (pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)) || pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc)) || pDoc->IsKindOf(RUNTIME_CLASS(CPdfDoc)))
		pCmdUI->Enable(TRUE);
	else
		pCmdUI->Enable(FALSE);
}

void CMainFrame::OnUpdatePrintPageSetupDlg(CCmdUI * pCmdUI)
{
	UpdateUIForPrinter(pCmdUI);
}

///////////////////////////// TOOLBARS //////////////////////////////////////////////////

BOOL CMainFrameToolBar::OnUserToolTip(CMFCToolBarButton * pButton, CString & strTTText) const
{
	if (pButton->m_nID == ID_FILE_NEW)
		strTTText = Loc::T("main.new_file_2", L"New File");
	else if (pButton->m_nID == ID_PROMPT_LIBRARY)
		strTTText = Loc::T("main.new_prompt_from_template", L"New Prompt from Template");
	else if (pButton->m_nID == ID_PROMPT_OPEN)
		strTTText = Loc::T("main.open_prompt", L"Open Prompt");
	else if (pButton->m_nID == ID_FILE_OPEN)
		strTTText = Loc::T("main.open_file", L"Open File");
	else if (pButton->m_nID == ID_FILE_SAVE)
		strTTText = Loc::T("main.save_file", L"Save File");
	else if (pButton->m_nID == ID_FILE_SAVE_ALL)
		strTTText = Loc::T("main.save_all", L"Save All");
	else if (pButton->m_nID == ID_EDIT_CUT)
		strTTText = Loc::T("main.cut", L"Cut");
	else if (pButton->m_nID == ID_EDIT_COPY)
		strTTText = Loc::T("common.copy", L"Copy");
	else if (pButton->m_nID == ID_EDIT_PASTE)
		strTTText = Loc::T("main.paste", L"Paste");
	else if (pButton->m_nID == ID_EXPLORER_PRINT_SETUP_DLG)
		strTTText = Loc::T("main.print_current_file", L"Print Current File");
	else if (pButton->m_nID == ID_PANE_FILE_EXPLORER)
		strTTText = Loc::T("main.explorer_window_ctrl_shift_q", L"Explorer Window (Ctrl+Shift+Q)");
	else if (pButton->m_nID == ID_EDIT_UNDO)
		strTTText = Loc::T("main.undo_change", L"Undo Change");
	else if (pButton->m_nID == ID_EDIT_REDO)
		strTTText = Loc::T("main.redo_change", L"Redo Change");
	else if (pButton->m_nID == ID_PANE_OUTPUT_WINDOW)
		strTTText = Loc::T("main.output", L"Output");
	else if (pButton->m_nID == ID_QUICK_SEARCH)
		strTTText = Loc::T("main.quick_search_dialog", L"Quick Search Dialog");
	else if (pButton->m_nID == ID_PANE_SEARCH_AND_REPLACE_WINDOW)
		strTTText = Loc::T("main.search_text_window_ctrl_shift_f", L"Search Text Window (Ctrl+Shift+F)");
	else if (pButton->m_nID == ID_HIDE_ALL_DOCKWINDOW)
		strTTText = Loc::T("main.hide_all_dock_windows", L"Hide All Dock Windows");
	else if (pButton->m_nID == ID_CURRENT_WINDOWS)
		strTTText = Loc::T("main.current_windows", L"Current Windows");
	else if (pButton->m_nID == ID_EDITOR_COMMENT)
		strTTText = Loc::T("main.comment_code", L"Comment Code");
	else if (pButton->m_nID == ID_EDITOR_UNCOMMENT)
		strTTText = Loc::T("main.uncomment_code", L"Uncomment Code");
	else if (pButton->m_nID == ID_OPTIONS_WRAPLINE)
		strTTText = Loc::T("main.enable_wrap_line_mode", L"Enable Wrap Line Mode");
	else if (pButton->m_nID == ID_DOCUMENT_SET_READ_ONLY)
		strTTText = Loc::T("main.enable_read_only_mode", L"Enable Read Only Mode");
	else if (pButton->m_nID == ID_MDI_TAB_CLOSE_ALL_DOC)
		strTTText = Loc::T("main.close_all_tabs", L"Close All Tabs");
	else if (pButton->m_nID == ID_EDIT_SHOW_ALL_CHARACTOR)
		strTTText = Loc::T("main.show_all_hidden_characters", L"Show All Hidden Characters");
	else if (pButton->m_nID == ID_VIEW_MINIMAP)
		strTTText = Loc::T("main.show_minimap", L"Show Minimap");
	else if (pButton->m_nID == ID_EDITOR_FULL_SCREEN_MODE)
		strTTText = Loc::T("main.enable_full_screen_mode", L"Enable Full Screen Mode");
	else if (pButton->m_nID == ID_TOGGLE_AUTO_COMPLETE)
		strTTText = Loc::T("main.auto_show_complete_word", L"Auto Show Complete Word");
	else if (pButton->m_nID == ID_PATH_VINATEXT_BOOKMARK_TABLE)
		strTTText = Loc::T("main.open_path_bookmark_table", L"Open Path Bookmark Table");
	else if (pButton->m_nID == ID_DOCUMENT_FILE_SUMMARY)
		strTTText = Loc::T("main.file_information", L"File Information");
	else if (pButton->m_nID == ID_MDI_TAB_MOVE_PREVIOUS_TAB)
		strTTText = Loc::T("main.move_to_previous_tab_group", L"Move To Previous Tab Group");
	else if (pButton->m_nID == ID_TB_NEW_TAB_VERTICAL_GROUP)
		strTTText = Loc::T("main.move_to_vertical_tab_group", L"Move To Vertical Tab Group");
	else if (pButton->m_nID == ID_TB_NEW_TAB_HORIZONTAL_GROUP)
		strTTText = Loc::T("main.move_to_horizontal_tab_group", L"Move To Horizontal Tab Group");
	else if (pButton->m_nID == ID_MDI_TAB_OPEN_CONTAINER_FOLDER)
		strTTText = Loc::T("main.reveal_file_in_container_folder", L"Reveal File In Container Folder");
	else if (pButton->m_nID == ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER)
		strTTText = Loc::T("main.reveal_file_in_explorer_window_ctrl_shift_q", L"Reveal File In Explorer Window (Ctrl+Shift+Q)");
	else if (pButton->m_nID == ID_TB_OPEN_NEW_TERMINAL_WINDOWS)
		strTTText = Loc::T("main.open_new_terminal_window", L"Open New Terminal Window");
	else if (pButton->m_nID == ID_MDI_TAB_RELOAD)
		strTTText = Loc::T("main.reload_current_file", L"Reload Current File");
	else if (pButton->m_nID == ID_VIEW_ZOOM_IN)
		strTTText = Loc::T("main.zoom_in_ctrl_scrollup", L"Zoom In (Ctrl+ScrollUp)");
	else if (pButton->m_nID == ID_VIEW_ZOOM_OUT)
		strTTText = Loc::T("main.zoom_out_ctrl_scrolldown", L"Zoom Out (Ctrl+ScrollDown)");
	else if (pButton->m_nID == ID_TOOLS_PREVIEW_MODE)
		strTTText = Loc::T("main.enable_explorer_preview_file_mode", L"Enable Explorer Preview File Mode");
	AppendShortcutToTooltip(pButton->m_nID, strTTText);
	return TRUE;
}

// "Save File" -> "Save File (Ctrl+S)": the shortcut is the accelerator text of the main menu item
void CMainFrameToolBar::AppendShortcutToTooltip(UINT nID, CString& strTTText)
{
	if (strTTText.IsEmpty() || strTTText.Find(_T('(')) >= 0) return;
	CWnd* pMain = AfxGetMainWnd();
	CMenu* pMenu = pMain ? pMain->GetMenu() : nullptr;
	if (!pMenu) return;
	CString strMenu;
	if (pMenu->GetMenuString(nID, strMenu, MF_BYCOMMAND) <= 0) return;
	const int tab = strMenu.Find(_T('\t'));
	if (tab >= 0 && tab + 1 < strMenu.GetLength()) strTTText += _T(" (") + strMenu.Mid(tab + 1) + _T(")");
}

// icon theme / size / color / file icon setting changed, or the visual manager changed
void CMainFrame::RefreshApplicationIcons(BOOL bInvalidate)
{
	// the main menu references bitmaps of the cache: detach them before the cache is cleared
	IconMgr.ApplyToMenu(m_MainMenu.GetSafeHmenu(), TRUE, TRUE);
	IconMgr.SetSettings(Icons::CIconManager::SettingsFromApp()); // also clears the caches
	UNREFERENCED_PARAMETER(bInvalidate);
	IconMgr.ApplyToToolBar(m_wndToolBar, FALSE);
	SetDockingPaneIcons(FALSE);
	m_wndFileExplorer.RefreshIcons();
	// document tabs
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate* pTemplate = AfxGetApp()->GetNextDocTemplate(posTemplate);
		POSITION posDoc = pTemplate->GetFirstDocPosition();
		while (posDoc)
		{
			CDocument* pDoc = pTemplate->GetNextDoc(posDoc);
			POSITION posView = pDoc->GetFirstViewPosition();
			while (posView)
			{
				CView* pView = pDoc->GetNextView(posView);
				CChildFrame* pFrame = pView ? dynamic_cast<CChildFrame*>(pView->GetParentFrame()) : nullptr;
				if (!pFrame) continue;
				if (CArchiveView* pArchiveView = dynamic_cast<CArchiveView*>(pView)) pArchiveView->RefreshIcons();
				if (IconMgr.IsClassic() || IconMgr.FileIcons() == Icons::FileIconMode::None)
					pFrame->RestoreTemplateIcon();
				else
					pFrame->UpdateTabIcon(TRUE);
				if (CEditorView* pEditorView = dynamic_cast<CEditorView*>(pView))
					pEditorView->GetEditorCtrl()->UpdateBookmarkMarker();
			}
		}
	}
	RecalcLayout();
	m_wndToolBar.RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
	UpdateMDITabbedBarsIcons();
}

///////////////////////////// USER EXTENSIONS //////////////////////////////////////////////////

void CMainFrame::OnUserExtensions()
{
	CUserExtensionsDlg dlg(m_UserExtension, this);
	if (dlg.DoModal() == IDOK) m_UserExtension.BuildMenu(FindSubMenuWithCommand(&m_MainMenu, ID_EXTENSION_CONFIGURATION, true));
}

void CMainFrame::OnUserExtension(UINT nIDExtension)
{
	m_UserExtension.InvokeCommand(nIDExtension);
}

///////////////////////////// PLUGINS //////////////////////////////////////////////////

///////////////////////////// RECENT FILES //////////////////////////////////////////////////

void CMainFrame::InitRecentFilesList(CMenu* pFileMenu)
{
	CMenu* pRecentMenu = FindSubMenuWithCommand(pFileMenu, ID_FILE_OPEN_CLOSED_RECENT);
	if (pRecentMenu)
	{
		if (pRecentMenu->GetMenuItemCount() == 4 && !RecentCloseMDITabManager.HasRecentClosedTab())
		{
			pRecentMenu->RemoveMenu(3, MF_BYPOSITION);
		}
		if (pRecentMenu->GetMenuItemCount() == 3 && RecentCloseMDITabManager.HasRecentClosedTab())
		{
			pRecentMenu->AppendMenuW(MF_SEPARATOR, 0, _T(""));
		}
		for (auto const& data : m_FileRecentIDMap)
		{
			pFileMenu->DeleteMenu(data.first, MF_BYCOMMAND);
		}
		m_FileRecentIDMap.clear();
		UINT iRecentFileID = ID_FILE_RECENT_FILE1;
		for (auto const& filePath : RecentCloseMDITabManager.GetData())
		{
			pRecentMenu->AppendMenuW(MF_STRING, iRecentFileID, filePath);
			m_FileRecentIDMap.emplace(iRecentFileID, filePath);
			iRecentFileID++;
		}
	}
}

void CMainFrame::OnOpenFileRecent(UINT nIDExtension)
{
	CMenu* pRecentMenu = FindSubMenuWithCommand(&m_MainMenu, ID_FILE_OPEN_CLOSED_RECENT, true);
	{
		if (pRecentMenu)
		{
			CString strPathName;
			pRecentMenu->GetMenuStringW(nIDExtension, strPathName, MF_STRING);
			AppUtils::CreateDocumentFromFile(strPathName);
			pRecentMenu->DeleteMenu(nIDExtension, MF_BYCOMMAND);
			auto found = m_FileRecentIDMap.find(nIDExtension);
			if (found != m_FileRecentIDMap.end()) m_FileRecentIDMap.erase(found);
			RecentCloseMDITabManager.EraseTab(strPathName);
		}
	}
}

// ------------------------------------------------------------------------------------------- Text Compare

void CMainFrame::OnCompareCommand(UINT nID)
{
	CEditorDoc* pDoc = dynamic_cast<CEditorDoc*>(AppUtils::GetMDIActiveDocument());
	switch (nID)
	{
	case ID_COMPARE_FILES: TextCompare::ShowCompareDialog(); break;
	case ID_COMPARE_OPEN_DOCUMENTS:
	{
		// the active document and the next open one, preselected
		CEditorDoc* pOther = nullptr;
		for (CEditorDoc* d : TextCompare::OpenTextDocuments()) if (d != pDoc) { pOther = d; break; }
		TextCompare::ShowCompareDialog(pDoc, pOther);
		break;
	}
	case ID_COMPARE_WITH_FILE: if (pDoc) TextCompare::CompareWithFile(pDoc); break;
	case ID_COMPARE_WITH_SAVED: if (pDoc) TextCompare::CompareWithSavedVersion(pDoc); break;
	case ID_COMPARE_SELECT_FOR_COMPARE: if (pDoc) TextCompare::SelectForCompare(TextCompare::FromDocument(pDoc)); break;
	case ID_COMPARE_WITH_SELECTED: if (pDoc) TextCompare::CompareWithSelected(TextCompare::FromDocument(pDoc)); break;
	}
}

void CMainFrame::OnUpdateCompareCommand(CCmdUI* pCmdUI)
{
	CEditorDoc* pDoc = dynamic_cast<CEditorDoc*>(AppUtils::GetMDIActiveDocument());
	switch (pCmdUI->m_nID)
	{
	case ID_COMPARE_FILES: pCmdUI->Enable(TRUE); break;
	case ID_COMPARE_OPEN_DOCUMENTS: pCmdUI->Enable(TextCompare::OpenTextDocuments().size() >= 2); break;
	case ID_COMPARE_WITH_FILE:
	case ID_COMPARE_SELECT_FOR_COMPARE: pCmdUI->Enable(pDoc != nullptr); break;
	case ID_COMPARE_WITH_SAVED: pCmdUI->Enable(TextCompare::CanCompareWithSaved(pDoc)); break;
	case ID_COMPARE_WITH_SELECTED:
		pCmdUI->Enable(pDoc != nullptr && TextCompare::HasSelection() && !TextCompare::IsSelected(TextCompare::FromDocument(pDoc)));
		break;
	}
}
