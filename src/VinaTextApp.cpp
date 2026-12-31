/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "afxwinappex.h"
#include "afxdialogex.h"

#include "VinaTextApp.h"
#include "MainFrm.h"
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
#include "PromptStudio/UI/PromptStudioView.h"
#include "MarkdownDoc.h"
#include "MarkdownView.h"
#include "MarkdownPreview.h"
#include "TextCompareDoc.h"
#include "TextCompareView.h"
#include "MediaDoc.h"
#include "MediaView.h"
#include "HostDoc.h"
#include "HostView.h"

#include "HostManager.h"
#include "CommandLine.h"
#include "AppSettings.h"
#include "TemporarySettings.h"
#include "SingleInstanceApp.h"
#include "SyntaxEngine.h"
#include "AppTheme.h"
#include "LanguageUI.h"
#include "CodePageMFCDlg.h"
#include "RecentCloseFileManager.h"
#include "AppAboutDlg.h"

#include "PdfEngine.h"
#include "ImageEngine.h"
#include "Messages.h"
#include "Log.h"

#include "UserCustomizeData.h"
#include "IconManager.h"
#include "SessionSnapshot.h"
#include "CrashReporting.h"
#include "ReleaseChecker.h"

// ATL module: CComObject (the media player event sink) locks it
static ATL::CAtlMfcModule _AtlModule;
static CSingleInstanceApp g_SingleInstanceVinaText;
static ULONG_PTR g_GdiplusToken;

// CVinaTextApp message handlers

BEGIN_MESSAGE_MAP(CVinaTextApp, CWinAppEx)
	ON_COMMAND(ID_FILE_NEW, &CVinaTextApp::OnFileNewEditor)
	ON_COMMAND_RANGE(ID_PROMPT_APP_FIRST, ID_PROMPT_APP_LAST, &CVinaTextApp::OnPromptCommand)
	ON_UPDATE_COMMAND_UI_RANGE(ID_PROMPT_APP_FIRST, ID_PROMPT_APP_LAST, &CVinaTextApp::OnUpdatePromptCommand)
	ON_COMMAND(ID_FILE_OPEN, &CVinaTextApp::OnFileOpen)
	ON_COMMAND(ID_FILE_OPEN_FOLDER_TO_WORKSPACE, &CVinaTextApp::OnAddFolderToWorkSpace)
	ON_COMMAND(ID_FILE_OPEN_CLOSED_RECENT, &CVinaTextApp::OnOpenRecentClosedFile)
	ON_COMMAND(ID_FILE_OPEN_ALL_CLOSED_RECENT, &CVinaTextApp::OnOpenAllRecentClosedFile)
	ON_COMMAND(ID_FILE_CLEAR_CLOSED_RECENT, &CVinaTextApp::OnClearRecentClosedFile)
	ON_UPDATE_COMMAND_UI(ID_FILE_OPEN_CLOSED_RECENT, &CVinaTextApp::OnUpdateOpenRecentClosedFile)

	// help menu
	ON_COMMAND(ID_VINATEXT_REPORT_ISSUE, &CVinaTextApp::OnHelpReportIssue)
	ON_COMMAND(ID_VINATEXT_RELEASE_NOTE, &CVinaTextApp::OnHelpReleaseNotes)
	ON_COMMAND(ID_HELP_REPORT_CRASH, &CVinaTextApp::OnHelpReportCrash)
	ON_COMMAND(ID_HELP_CHECK_FOR_UPDATES, &CVinaTextApp::OnHelpCheckForUpdates)
	ON_UPDATE_COMMAND_UI(ID_HELP_CHECK_FOR_UPDATES, &CVinaTextApp::OnUpdateHelpCheckForUpdates)
	ON_COMMAND(ID_APP_ABOUT, &CVinaTextApp::OnHelpAppAbout)

END_MESSAGE_MAP()

// CVinaTextApp construction

CVinaTextApp::CVinaTextApp() : m_userCustomizeData{ std::make_unique<CUserCustomizeData>() }
{
	// Restart Manager: VinaText is restarted after a Windows update or a crash. Unsaved changes are kept by
	// SessionSnapshot, not by MFC autosave: MFC's final autosave marks every document as saved before the
	// windows close, and it would reopen the same documents a second time.
	m_dwRestartManagerSupportFlags = AFX_RESTART_MANAGER_SUPPORT_RESTART;

#ifdef _MANAGED
	// If the application is built using Common Language Runtime support (/clr):
	//     1) This additional setting is needed for Restart Manager support to work properly.
	//     2) In your project, you must add a reference to System.Windows.Forms in order to build.
	System::Windows::Forms::Application::SetUnhandledExceptionMode(System::Windows::Forms::UnhandledExceptionMode::ThrowException);
#endif

	// the taskbar and jump list identity (kept unchanged across versions so pinned items keep working)
	SetAppID(_T("Vinadevs.VinaText.1.0"));

	// all significant initialization is in InitInstance
}

// The one and only CVinaTextApp object

CVinaTextApp theApp;

// CVinaTextApp initialization

BOOL CVinaTextApp::InitInstance()
{
	TemporarySettings.m_bIsStartAppInstance = TRUE;
	// DLLs are not searched in the current folder, which can be the folder of an opened (downloaded) document
	::SetDllDirectoryW(L"");

	// Parse command line for standard shell commands, DDE, file open
	CCommandLineInfoEx cmdInfo;
	ParseCommandLine(cmdInfo);

	if (g_SingleInstanceVinaText.IsAppAlreadyRunning() 
		&& cmdInfo.m_cmdOption != VINATEXT_CMD_OPTION::VINATEXT_CMD_MOVE_TO_NEW_WINDOW
		&& cmdInfo.m_cmdOption != VINATEXT_CMD_OPTION::VINATEXT_CMD_REOPEN_WITH_ADMIN_RIGHT
		&& cmdInfo.m_cmdOption != VINATEXT_CMD_OPTION::VINATEXT_CMD_RESTART_APP
		&& cmdInfo.m_cmdOption != VINATEXT_CMD_OPTION::VINATEXT_CMD_SAFE_MODE)   // asked for after a crash: its own window
	{
		// forward file(s) to the running instance (also used when Explorer opens
		// a multiple file selection: it starts one process per selected file)
		if (g_SingleInstanceVinaText.SendFilesToExistedInstance(cmdInfo.m_vecFileNames))
		{
			return FALSE;
		}
		// running instance is unreachable (closing or hung), continue as a new instance
	}

	// InitCommonControlsEx() is required on Windows XP if an application
	// manifest specifies use of ComCtl32.dll version 6 or later to enable
	// visual styles.  Otherwise, any window creation will fail.
	INITCOMMONCONTROLSEX InitCtrls;
	InitCtrls.dwSize = sizeof(InitCtrls);
	// Set this to include all the common control classes you want to use
	// in your application.
	InitCtrls.dwICC = ICC_WIN95_CLASSES;
	InitCommonControlsEx(&InitCtrls);

	// VinaText Application Settings
	AppSettingMgr.LoadSettingData();
	LanguageUI::Start(); // before the first text is shown
	// the application theme, before any window is created
	ThemeMgr.Initialize(PathUtils::GetVinaTextPackagePath(), PathUtils::GetVinaTextAppDataPath(), AppTheme::ChoiceFromSettings());
	for (const std::wstring& problem : ThemeMgr.LoadProblems())
		Log::Writef(Log::Level::Warning, Log::Component::Settings, _T("A theme file was skipped: %s"), problem.c_str());
	Msg::ApplyLogSettings(true);   // diagnostic log (Output panel, log file) from the start
	// crash capture as early as practical (it needs the settings): Crashpad's handler and the crash monitor run
	// outside VinaText, a failure only turns crash capture off (doc/crash_reporting.md)
	CrashReporting::Start();
	CrashReporting::RunCrashTest("startup");
	// safe mode (offered by the crash reporter): the previous documents are not reopened and are kept for later
	TemporarySettings.m_bSafeMode = cmdInfo.m_cmdOption == VINATEXT_CMD_OPTION::VINATEXT_CMD_SAFE_MODE;
	// VinaText Application Settings

	CWinAppEx::InitInstance();

	// Initialize OLE libraries
	if (!AfxOleInit())
	{
		Msg::Show("Application.Startup.OleFailed");
		return FALSE;
	}

	// begin: initialize GDI+  
	Gdiplus::GdiplusStartupInput gdiplusStartupInput;
	VERIFY(Gdiplus::GdiplusStartup(&g_GdiplusToken, &gdiplusStartupInput, NULL) == Gdiplus::Ok);

	AfxEnableControlContainer();
	EnableTaskbarInteraction();

	// Standard initialization
	// If you are not using these features and wish to reduce the size
	// of your final executable, you should remove from the following
	// the specific initialization routines you do not need
	// the registry key of the window layout (kept unchanged across versions)
	SetRegistryKey(_T("VinaText-Vinadevs\\Settings"));

	// Set customize dialog
	InitContextMenuManager();
	InitKeyboardManager();
	InitTooltipManager();

	CMFCToolTipInfo ttParams;
	ttParams.m_bVislManagerTheme = TRUE;
	theApp.GetTooltipManager()->SetTooltipParams(AFX_TOOLTIP_TYPE_ALL, RUNTIME_CLASS(CMFCToolTipCtrl), &ttParams);

	//###########################################################################################################//
	// Register the application's document templates. Document templates
	// serve as the connection between documents, frame windows and views
	if (!RegisterDocTemplates())
	{
		return FALSE;
	}
	//###########################################################################################################//

	//####### DLL Loading Start ##################################################################//
	// Load RichEdit functionality
	m_hDllRichEdit = LoadLibrary(_T("RichEd20.dll"));
	if (m_hDllRichEdit == NULL)
	{
		// RichEd20.dll does not exist or an error occurred loading it, display msg and exit
		Msg::Show("Application.Startup.LibraryMissing", { { L"library", L"RichEd20.dll" } });
		return 0;
	}
	// Load custom editor library
	m_hDllEdtior = PathUtils::LoadEditorDll();
	if (m_hDllEdtior == NULL)
	{
		Msg::Show("Application.Startup.LibraryMissing", { { L"library", L"VinaTextEditor.dll" } });
		return FALSE;
	}
	// Load custom lexer library
	m_hDllLexer = PathUtils::LoadLexerDll();
	if (m_hDllLexer == NULL)
	{
		Msg::Show("Application.Startup.LibraryMissing", { { L"library", L"VinaTextLexer.dll" } });
		return FALSE;
	}
	// Load pdf library
	// configuration-driven syntax engine (falls back to the legacy tables when it cannot start)
	if (!SyntaxEngineMgr.Initialize(m_hDllLexer, PathUtils::GetVinaTextPackagePath() + _T("syntax"), PathUtils::GetVinaTextAppDataPath() + _T("syntax\\user")))
	{
		Log::Write(Log::Level::Info, Log::Component::Syntax, _T("The syntax configuration was not found; the built-in syntax tables are used."));
	}
	AppTheme::ApplySyntaxTheme();
	// application, toolbar, menu and file icons (Packages\icons, custom themes in AppData\icons)
	IconMgr.Initialize(PathUtils::GetVinaTextPackagePath() + _T("icons"), PathUtils::GetVinaTextAppDataPath() + _T("icons"));
	IconMgr.SetSettings(Icons::CIconManager::SettingsFromApp());
	//######## DLL Loading End, Must be unloaded in ExitInstance() ###############################//

	EnableLoadWindowPlacement(FALSE);

	// temporary files of archive entries that a VinaText that ended unexpectedly left behind
	ArchiveViewer::Submit([]() { VirtualFile::Temp::CleanStale(); });

	// load user customized data
	m_userCustomizeData->LoadSyntaxHighlightUserData();

	// the unsaved changes of the previous session belong to this process unless another VinaText keeps them
	if (cmdInfo.m_cmdOption != VINATEXT_CMD_OPTION::VINATEXT_CMD_MOVE_TO_NEW_WINDOW && !TemporarySettings.m_bSafeMode)
	{
		SessionSnapshot::Startup();
	}

	// create main MDI Frame window
	CMainFrame* pMainFrame = new CMainFrame;
	if (!pMainFrame || !pMainFrame->LoadFrame(IDR_MAINFRAME))
	{
		DELETE_POINTER_CPP(pMainFrame);
		return FALSE;
	}
	m_pMainWnd = pMainFrame;

	if (!AppSettingMgr.LoadRecentEditorCaretData())
	{
		Log::Write(Log::Level::Warning, Log::Component::Application, _T("Failed to load the recent editor data."));
	}

	if (cmdInfo.m_cmdOption == VINATEXT_CMD_OPTION::VINATEXT_CMD_REOPEN_WITH_ADMIN_RIGHT)
	{
		TemporarySettings.m_bIsOpenInAdminMode = TRUE;
		if (!pMainFrame->LoadMDIState(GetRegSectionPath()))
		{
			m_pEditorDocTemplate->OpenNewDocument(NULL, FALSE, TRUE);
		}
	}
	else if (TemporarySettings.m_bSafeMode)
	{
		// the files of the command line, but not the previous documents
		for (const auto& strPath : cmdInfo.m_vecFileNames)
		{
			if (PathFileExists(strPath))
			{
				OnOpenDocument(strPath);
			}
		}
		if (AppUtils::GetDocumentTypeCount(DOCUMENT_TYPE::DOC_ALL) == 0)
		{
			m_pEditorDocTemplate->OpenNewDocument(NULL, FALSE, TRUE);
		}
	}
	else if ((cmdInfo.m_nShellCommand == CCommandLineInfo::FileNew || cmdInfo.m_nShellCommand == CCommandLineInfo::RestartByRestartManager)
		&& cmdInfo.m_cmdOption != VINATEXT_CMD_OPTION::VINATEXT_CMD_MOVE_TO_NEW_WINDOW
		&& cmdInfo.m_cmdOption != VINATEXT_CMD_OPTION::VINATEXT_CMD_RESTART_APP)
	{
		if (!pMainFrame->LoadMDIState(GetRegSectionPath()))
		{
			m_pEditorDocTemplate->OpenNewDocument(NULL, FALSE, TRUE);
		}
		else
		{
			if (AppUtils::GetDocumentTypeCount(DOCUMENT_TYPE::DOC_ALL) == 0)
			{
				OnFileNewEditor();
			}
		}
	}
	else if (cmdInfo.m_cmdOption == VINATEXT_CMD_OPTION::VINATEXT_CMD_MOVE_TO_NEW_WINDOW)
	{
		if (PathFileExists(cmdInfo.m_strFileName))
		{
			OnOpenDocument(cmdInfo.m_strFileName);
		}
	}
	else
	{
		// Dispatch commands specified on the command line.  Will return FALSE if
		// app was launched with /RegServer, /Register, /Unregserver or /Unregister.
		if (cmdInfo.m_nShellCommand == CCommandLineInfo::FileOpen)
		{
			// every file of the command line; a folder goes to the Explorer pane
			for (const auto& strPath : cmdInfo.m_vecFileNames)
			{
				if (PathFileExists(strPath))
				{
					OnOpenDocument(strPath);
				}
			}
			if (AppUtils::GetDocumentTypeCount(DOCUMENT_TYPE::DOC_ALL) == 0)
			{
				OnFileNewEditor(); // only folders were given
			}
		}
		else if (!ProcessShellCommand(cmdInfo))
			return FALSE;
	}

	// documents with unsaved changes from the last session (also after a crash): reopened, still unsaved
	if (!TemporarySettings.m_bSafeMode)
	{
		SessionSnapshot::Restore();
	}

	m_pMainWnd->DragAcceptFiles();

	// The main window has been initialized, so show and update it.
	if (!ReloadWindowPlacement(pMainFrame))
	{
		pMainFrame->ShowWindow(m_nCmdShow);
		pMainFrame->UpdateWindow();
	}
	pMainFrame->SetPaneTitles();

	LoadRecentFilesData();

	TemporarySettings.m_bIsStartAppInstance = FALSE;

	// from now on, files opened from other instances will be routed to this main window
	g_SingleInstanceVinaText.NotifyInstanceReady(pMainFrame->GetSafeHwnd());

	CrashReporting::StartupFinished();
	ReleaseChecker::StartupFinished();   // the first automatic check comes 5 s later, from the main window's timer
	if (TemporarySettings.m_bSafeMode)
	{
		Msg::Notify("Application.SafeMode");
	}

	return TRUE;
}

int CVinaTextApp::ExitInstance()
{
	CrashReporting::Shutdown();          // a crash from now on is reported as a crash during shutdown
	CrashReporting::RunCrashTest("shutdown");
	Pdf::Engine::ShutdownIfStarted();   // the PDFium thread ends before the DLLs are unloaded
	OfficeViewer::Shutdown();            // conversion and drawing thread of the Office viewer
	ArchiveViewer::Shutdown();           // decompression stopped, temporary files deleted
	Img::Workers::ShutdownIfStarted();   // image decoding threads (WIC) end before COM is uninitialized
	Msg::Shutdown();                     // notifications closed
	//TODO: handle additional resources you may have added
	IconMgr.Shutdown(); // releases the Direct2D/WIC factories and every cached GDI handle while COM is still alive
	AfxOleTerm(FALSE);

	// unload dlls
	if (m_hDllEdtior != NULL)
	{
		FreeLibrary(m_hDllEdtior);
	}
	if (m_hDllLexer != NULL)
	{
		FreeLibrary(m_hDllLexer);
	}
	if (m_hDllRichEdit != NULL)
	{
		FreeLibrary(m_hDllRichEdit);
	}

	// end: shutdown GDI+
	Gdiplus::GdiplusShutdown(g_GdiplusToken);

	// save all aplication settings for next openning session. A process that stopped before reading them
	// (/RegServer during the build, a second VinaText that gave its files to the running one) keeps them as they are.
	if (AppSettingMgr.SettingsLoadStarted())
	{
		AppSettingMgr.SaveSettingData();
		AppSettingMgr.SaveRecentEditorCaretData();
	}
	MarkdownPreview::Shutdown();         // render thread and WebView2 environment
	Log::Shutdown();                     // the log file is flushed and closed last

	return CWinAppEx::ExitInstance();
}

BOOL CVinaTextApp::RegisterDocTemplates()
{
	// type editor
	m_pEditorDocTemplate = new CMultiDocTemplateEx(IDR_EDITOR_DOC,
		RUNTIME_CLASS(CEditorDoc),
		RUNTIME_CLASS(CChildFrame),
		RUNTIME_CLASS(CEditorView));
	if (!m_pEditorDocTemplate)
		return FALSE;
	AddDocTemplate(m_pEditorDocTemplate);

	// type image
	m_pImageDocTemplate = new CMultiDocTemplateEx(IDR_IMAGE_DOC,
		RUNTIME_CLASS(CImageDoc),
		RUNTIME_CLASS(CChildFrame),
		RUNTIME_CLASS(CImageView));
	if (!m_pImageDocTemplate)
		return FALSE;
	AddDocTemplate(m_pImageDocTemplate);

	// type pdf
	m_pPdfDocTemplate = new CMultiDocTemplateEx(IDR_PDF_DOC,
		RUNTIME_CLASS(CPdfDoc),
		RUNTIME_CLASS(CChildFrame),
		RUNTIME_CLASS(CPdfView));
	if (!m_pPdfDocTemplate)
		return FALSE;
	AddDocTemplate(m_pPdfDocTemplate);

	// type office (Word, Excel, PowerPoint: read-only)
	m_pOfficeDocTemplate = new CMultiDocTemplateEx(IDR_OFFICE_DOC,
		RUNTIME_CLASS(COfficeDoc),
		RUNTIME_CLASS(CChildFrame),
		RUNTIME_CLASS(COfficeView));
	if (!m_pOfficeDocTemplate)
		return FALSE;
	AddDocTemplate(m_pOfficeDocTemplate);

	// type archive (ZIP, RAR, 7z: read-only)
	m_pArchiveDocTemplate = new CMultiDocTemplateEx(IDR_ARCHIVE_DOC,
		RUNTIME_CLASS(CArchiveDoc),
		RUNTIME_CLASS(CChildFrame),
		RUNTIME_CLASS(CArchiveView));
	if (!m_pArchiveDocTemplate)
		return FALSE;
	AddDocTemplate(m_pArchiveDocTemplate);

	// type prompt (AI Prompt Studio)
	m_pPromptDocTemplate = new CMultiDocTemplateEx(IDR_PROMPT_DOC,
		RUNTIME_CLASS(CPromptStudioDoc),
		RUNTIME_CLASS(CChildFrame),
		RUNTIME_CLASS(CPromptStudioView));
	if (!m_pPromptDocTemplate)
		return FALSE;
	AddDocTemplate(m_pPromptDocTemplate);

	// type media
	m_pMediaDocTemplate = new CMultiDocTemplateEx(IDR_MEDIA_DOC,
		RUNTIME_CLASS(CMediaDoc),
		RUNTIME_CLASS(CChildFrame),
		RUNTIME_CLASS(CMediaView));
	if (!m_pMediaDocTemplate)
		return FALSE;
	AddDocTemplate(m_pMediaDocTemplate);

	// type host
	m_pHostDocTemplate = new CMultiDocTemplateEx(IDR_HOST_DOC,
		RUNTIME_CLASS(CHostDoc),
		RUNTIME_CLASS(CChildFrame),
		RUNTIME_CLASS(CHostView));
	if (!m_pHostDocTemplate)
		return FALSE;
	AddDocTemplate(m_pHostDocTemplate);

	// type Markdown preview (made from an editor document, never from a file)
	m_pMarkdownDocTemplate = new CMultiDocTemplateEx(IDR_MARKDOWN_DOC,
		RUNTIME_CLASS(CMarkdownDoc),
		RUNTIME_CLASS(CChildFrame),
		RUNTIME_CLASS(CMarkdownView));
	if (!m_pMarkdownDocTemplate)
		return FALSE;
	AddDocTemplate(m_pMarkdownDocTemplate);

	// type text comparison (made from two sources, never from a file)
	m_pTextCompareDocTemplate = new CMultiDocTemplateEx(IDR_TEXTCOMPARE_DOC,
		RUNTIME_CLASS(CTextCompareDoc),
		RUNTIME_CLASS(CChildFrame),
		RUNTIME_CLASS(CTextCompareView));
	if (!m_pTextCompareDocTemplate)
		return FALSE;
	AddDocTemplate(m_pTextCompareDocTemplate);

	return TRUE;
}

void CVinaTextApp::OnAddFolderToWorkSpace()
{
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	ASSERT(pFrame);
	if (!pFrame) return;
	pFrame->GetFileExplorerCtrl().AddMoreFolderToWorkSpace();
	pFrame->ActiveDockPane(DOCKABLE_PANE_TYPE::FILE_EXPLORER_PANE);
}

void CVinaTextApp::OnOpenRecentClosedFile()
{
	CString strPathName = RecentCloseMDITabManager.PopTab();
	CDocument* pDoc = AppUtils::GetExistedDocument(strPathName);
	if (pDoc)
	{
		AppUtils::SetActiveDocument(pDoc);
	}
	else if (PathFileExists(strPathName))
	{
		OnOpenDocument(strPathName);
	}
}

void CVinaTextApp::OnOpenAllRecentClosedFile()
{
	while (RecentCloseMDITabManager.HasRecentClosedTab()) {
		OnOpenRecentClosedFile();
	}
}

void CVinaTextApp::OnClearRecentClosedFile()
{
	RecentCloseMDITabManager.ResetData();
}

void CVinaTextApp::OnUpdateOpenRecentClosedFile(CCmdUI * pCmdUI)
{
	if (RecentCloseMDITabManager.HasRecentClosedTab())
	{
		pCmdUI->Enable(TRUE);
	}
	else
	{
		pCmdUI->Enable(FALSE);
	}
}

void CVinaTextApp::OnHelpAppAbout()
{
	CAppAboutDlg aboutDlg;
	aboutDlg.DoModal();
}

void CVinaTextApp::OnHelpReportIssue()
{
	CrashReporting::OpenBugReportPage();
}

void CVinaTextApp::OnHelpCheckForUpdates()
{
	ReleaseChecker::CheckNow();
}

void CVinaTextApp::OnUpdateHelpCheckForUpdates(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(!ReleaseChecker::IsChecking());   // one check at a time
}

void CVinaTextApp::OnHelpReportCrash()
{
	CrashReporting::OpenManager(true);
}

void CVinaTextApp::OnHelpReleaseNotes()
{
	OSUtils::CreateProcessAsynchronous(TEXT("open"), _T("https://github.com/vinadevs/VinaText/releases"), _T(""), _T(""), SW_MAXIMIZE);
}

// CVinaTextApp customization load/save methods

CDocument* CVinaTextApp::OnOpenDocument(LPCTSTR lpszPathName)
{
	if (VirtualFile::Is(lpszPathName))
	{
		// an archive entry: only an open tab can be shown, the content is gone with the last one
		CDocument* pOpen = AppUtils::GetExistedDocument(lpszPathName);
		if (pOpen) AppUtils::SetActiveDocument(pOpen);
		return pOpen;
	}
	if (lpszPathName && PathUtils::IsDevicePath(lpszPathName))
	{
		Msg::Show("File.Open.Device", { { L"file", lpszPathName } });
		return NULL;
	}
	if (lpszPathName && _tcslen(lpszPathName) >= MAX_PATH && _tcsncmp(lpszPathName, _T("\\\\?\\"), 4) != 0)
	{
		// documents are limited to MAX_PATH (the framework); say so instead of doing nothing
		Msg::Show("File.Open.PathTooLong", { { L"file", lpszPathName }, { L"length", static_cast<int>(_tcslen(lpszPathName)) } });
		return NULL;
	}
	CDocument* pDoc = AppUtils::GetExistedDocument(lpszPathName);
	if (pDoc)
	{ 
		AppUtils::SetActiveDocument(pDoc); return pDoc;
	}
	if (PathUtils::IsDirectory(lpszPathName))
	{
		// a folder is shown in the Explorer pane (no tab)
		ShowFolderInExplorerPane(lpszPathName);
		return NULL;
	}
	if (PathUtils::IsImageFile(lpszPathName))
	{
		// Open image file
		return m_pImageDocTemplate->OpenNewDocument(lpszPathName, TRUE, TRUE);
	}
	else if (PathUtils::IsPdfFile(lpszPathName))
	{
		// Open pdf file
		return m_pPdfDocTemplate->OpenNewDocument(lpszPathName, TRUE, TRUE);
	}
	else if (COfficeDoc::ShouldOpen(lpszPathName) || COfficeDoc::IsLegacyOffice(lpszPathName))
	{
		// Word, Excel, PowerPoint: read-only (older binary formats: an explanation, no tab)
		return m_pOfficeDocTemplate->OpenNewDocument(lpszPathName, TRUE, TRUE);
	}
	else if (PromptStudio::IsPromptFile(lpszPathName))
	{
		return PromptStudio::Open(lpszPathName);
	}
	else if (ArchiveViewer::ShouldOpen(lpszPathName))
	{
		// ZIP, RAR, 7z: read-only
		return m_pArchiveDocTemplate->OpenNewDocument(lpszPathName, TRUE, TRUE);
	}
	else if (PathUtils::IsMediaFile(lpszPathName))
	{
		// Open media file
		return m_pMediaDocTemplate->OpenNewDocument(lpszPathName, TRUE, TRUE);
	}
	else
	{
		// Open text file
		return m_pEditorDocTemplate->OpenDocumentFile(lpszPathName, TRUE, TRUE);
	}
}

void CVinaTextApp::OnPromptCommand(UINT nID)
{
	switch (nID)
	{
	case ID_PROMPT_NEW: PromptStudio::NewBlank(); break;
	case ID_PROMPT_LIBRARY: PromptStudio::ShowLibrary(); break;
	case ID_PROMPT_OPEN: PromptStudio::ShowOpenDialog(); break;
	case ID_PROMPT_ADD_SELECTION: PromptStudio::AddSelection(); break;
	case ID_PROMPT_DESIGN_TEMPLATE:
	{
		Prompt::Template t = PromptStudio::BlankTemplate();
		if (PromptStudio::DesignTemplate(t, true)) Msg::Notify("Prompt.Template.Saved", { { L"name", PromptUI::W(t.name) } });
		break;
	}
	}
}

void CVinaTextApp::OnUpdatePromptCommand(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(pCmdUI->m_nID != ID_PROMPT_ADD_SELECTION || PromptStudio::CanAddSelection());
}

CDocument* CVinaTextApp::OpenDocumentFile(LPCTSTR lpszFileName)
{
	return OnOpenDocument(lpszFileName);
}

CDocument* CVinaTextApp::OpenDocumentFile(LPCTSTR lpszFileName, BOOL /*bAddToMRU*/)
{
	return OnOpenDocument(lpszFileName);
}

void CVinaTextApp::ShowFolderInExplorerPane(const CString& strFolder)
{
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	if (!pFrame || !PathUtils::IsDirectory(strFolder)) return;
	pFrame->GetFileExplorerCtrl().AddMoreFolderToWorkSpace(strFolder);
	pFrame->ActiveDockPane(DOCKABLE_PANE_TYPE::FILE_EXPLORER_PANE);
}

CDocument* CVinaTextApp::CreateNewHostDocument(const CString& strAppName,
	const CString& strAppPathToHost, const CString& strAppArguments,
	BOOL bRemoveTitleBarWindow, BOOL bSilentStartup, UINT nAppIconID
	, HostManager::HOST_METHOD HostMethod, int nWaitTime, const CString& strClassAppName
	, BOOL bOpenFileMode)
{
	m_STHostAppInfo.m_strAppName = strAppName;
	m_STHostAppInfo.m_strAppPathToHost = strAppPathToHost;
	m_STHostAppInfo.m_strAppArguments = strAppArguments;
	m_STHostAppInfo.m_bRemoveTitleBarWindow = bRemoveTitleBarWindow;
	m_STHostAppInfo.m_bSilentStartup = bSilentStartup;
	m_STHostAppInfo.m_bOpenFileMode = bOpenFileMode;
	m_STHostAppInfo.m_nAppIconID = nAppIconID;
	m_STHostAppInfo.m_nWaitTime = nWaitTime;
	m_STHostAppInfo.m_HostMethod = HostMethod;
	m_STHostAppInfo.m_strClassAppName = strClassAppName;
	// the callers chose the folder of the document (or of the File Explorer item) as the current folder
	TCHAR szFolder[MAX_PATH] = {};
	const DWORD nFolder = ::GetCurrentDirectory(MAX_PATH, szFolder);
	m_STHostAppInfo.m_strWorkingDir = (nFolder > 0 && nFolder < MAX_PATH) ? CString(szFolder) : CString();
	CDocument* pHostDoc = m_pHostDocTemplate->OpenNewDocument(NULL, FALSE, TRUE);
	if (pHostDoc && PathFileExists(m_STHostAppInfo.m_strAppArguments))
	{
		pHostDoc->SetPathName(m_STHostAppInfo.m_strAppArguments, AppSettingMgr.m_bAddHostPathToRecentList);
	}
	return pHostDoc;
}

void CVinaTextApp::ActivateMainWindow()
{
	if (!::IsWindow(m_pMainWnd->GetSafeHwnd())) return;

	// Does the main window have any popups ? If has, 
	// bring the main window or its popup to the top
	// before showing:
	CWnd* pPopupWnd = m_pMainWnd->GetLastActivePopup();
	pPopupWnd->BringWindowToTop();

	// If window is not visible then show it, else if
	// it is iconic, restore it:
	if (!m_pMainWnd->IsWindowVisible())
		m_pMainWnd->ShowWindow(SW_SHOWNORMAL);
	else if (m_pMainWnd->IsIconic())
		m_pMainWnd->ShowWindow(SW_RESTORE);

	// And finally, bring to top after showing again:
	pPopupWnd->BringWindowToTop();
	pPopupWnd->SetForegroundWindow();
}

BOOL CVinaTextApp::SaveAllModified()
{
	const bool bKeepUnsaved = AppSettingMgr.m_bAutoSaveFileWhenCloseApp && SessionSnapshot::IsOwner();
	if (bKeepUnsaved)
	{
		// like Notepad++: unsaved changes of text documents are kept, without asking, and come back at the next
		// start; the files themselves are not written
		const std::vector<CString> notKept = SessionSnapshot::SaveForExit();
		if (!notKept.empty()
			&& IDYES != Msg::Show("Application.Exit.BackupFailed", { { L"count", static_cast<int>(notKept.size()) } }))
		{
			SessionSnapshot::CancelExit();
			return FALSE;
		}
		// other modified documents (images) can not be kept: the usual question for each of them
		POSITION posTemplate = GetFirstDocTemplatePosition();
		while (posTemplate)
		{
			CDocTemplate* pTemplate = GetNextDocTemplate(posTemplate);
			POSITION posDoc = pTemplate ? pTemplate->GetFirstDocPosition() : nullptr;
			while (posDoc)
			{
				CDocument* pDoc = pTemplate->GetNextDoc(posDoc);
				if (pDoc && !pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)) && pDoc->IsModified() && !pDoc->SaveModified())
				{
					SessionSnapshot::CancelExit();
					return FALSE;
				}
			}
		}
	}
	else if (AppUtils::GetModifiedDocumentCount() > 0)
	{
		if (AppUtils::GetModifiedDocumentCount() > 1)
		{
			int nAnwser = Msg::Show("Application.Exit.SaveAll", { { L"count", AppUtils::GetModifiedDocumentCount() } });
			if (IDYES == nAnwser)
			{
				if (!AppUtils::SaveAllModifiedDocuments(TRUE)
					&& IDYES != Msg::Show("Application.Exit.SomeNotSaved"))
				{
					return FALSE;
				}
			}
			else if (IDCANCEL == nAnwser)
			{
				return FALSE;
			}
		}
		else if (!CWinAppEx::SaveAllModified())
		{
			return FALSE;
		}
	}
	// the user answered the save questions: nothing is kept for the next start
	if (!bKeepUnsaved) SessionSnapshot::Clear();
	// safe mode: the documents of the normal session stay as they were for the next normal start
	if (TemporarySettings.m_bSafeMode)
	{
		return TRUE;
	}
	// backup app state
	CMDIFrameWndEx* pMainFrame = DYNAMIC_DOWNCAST(CMDIFrameWndEx, m_pMainWnd);
	if (pMainFrame != NULL)
	{
		return pMainFrame->SaveMDIState(GetRegSectionPath());
	}
	return FALSE;
}

void CVinaTextApp::OnFileOpen()
{
	// Default File Filter
	CString strDefaultFilter = PathUtils::GetDataBaseFileFilter();

	CString strInitialPath;
	if (AppSettingMgr.m_bUseInitialFilePickerPath)
	{
		strInitialPath = AppSettingMgr.m_strInitialFilePickerPath;
	}

	// Create a file open dialog
	CFileDialog fdOpen(TRUE, NULL, NULL, OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_ENABLESIZING, strDefaultFilter);

	// Set current directory for file open dialog
	fdOpen.m_ofn.lpstrInitialDir = strInitialPath;

	// Set title
	fdOpen.m_ofn.lpstrTitle = Loc::T("app.open_file_accept_multiple_files", L"Open File (Accept multiple files)");

	// Open dialog
	if (fdOpen.DoModal() == IDOK)
	{
		POSITION pos = fdOpen.GetStartPosition();
		while (pos) 
		{
			CString strFileName = fdOpen.GetNextPathName(pos);
			OnOpenDocument(strFileName);
		}
	}
}

void CVinaTextApp::OnFileNewEditor()
{
	// the new document's editor takes the keyboard by itself (CEditorView::OnInitialUpdate, RequestEditorFocus)
	CWinAppEx::OnFileNew();
}

BOOL CVinaTextApp::SaveRecentFilesData()
{
	CString strFolderPath = PathUtils::GetVinaTextAppDataPath();
	if (!PathFileExists(strFolderPath)) return FALSE;
	CString strDataPath = strFolderPath + _T("recent-closed-data.dat");
	if (PathFileExists(strDataPath))
	{
		::DeleteFile(strDataPath);
	}
	std::wofstream file(AppUtils::CStringToWStd(strDataPath), std::wios::trunc);
	if (!file) return FALSE;
	file.imbue(std::locale(file.getloc(), new std::codecvt_utf8_utf16<wchar_t>));
	for (auto const& filePath : RecentCloseMDITabManager.GetData())
	{
		file << AppUtils::CStringToWStd(filePath) << std::endl;
	}
	return TRUE;
}

BOOL CVinaTextApp::LoadRecentFilesData()
{
	CString strFolderPath = PathUtils::GetVinaTextAppDataPath();
	if (!PathFileExists(strFolderPath)) return FALSE;
	CString strOpenedFolderDataPath = strFolderPath + _T("recent-closed-data.dat");
	CStringArray arrPath;
	CString strFileContent;
	PathUtils::OpenFile(strOpenedFolderDataPath, strFileContent);
	if (strFileContent.IsEmpty()) return FALSE;
	AppUtils::SplitCString(strFileContent, EDITOR_NEW_LINE, arrPath);
	for (int i = static_cast<int>(arrPath.GetSize()) - 1; i >= 0; --i)
	{
		RecentCloseMDITabManager.PushTab(arrPath[i], FALSE);
	}
	return TRUE;
}
int CVinaTextApp::DoMessageBox(LPCTSTR lpszPrompt, UINT nType, UINT nIDPrompt)
{
	// before the main window exists (start-up failures) the standard message box is used
	CWnd* pMain = AfxGetMainWnd();
	if (!pMain || !::IsWindow(pMain->GetSafeHwnd())) return CWinAppEx::DoMessageBox(lpszPrompt, nType, nIDPrompt);
	return Msg::ShowFrameworkMessage(lpszPrompt, nType, nIDPrompt);
}
