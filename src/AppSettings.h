/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "EditorDataStructure.h"
#include "Singleton.h"
#include "SettingsSchema.h"

static const CString VINATEXT_TEXT_FONT_NAME[] =
{
	_T("Tahoma"),
	_T("Consolas"),
	_T("Courier New"),
};

struct AppGuiFontSetting
{
	CString _font = VINATEXT_TEXT_FONT_NAME[CONSOLAS];
	int _lfHeight = 14;
	int _lfWeight = FW_MEDIUM;
};

struct EditorFontSetting
{
	CString _lfFaceName = VINATEXT_TEXT_FONT_NAME[COURIER_NEW];
	int _iPointSize = 12;
	BOOL _isBold = FALSE;
	BOOL _isItalic = FALSE;
	BOOL _isUnderline = FALSE;
	COLORREF _color = RGB(0, 0, 0);
};

#define MDITAB_SETTINGS_COLOR RGB(230, 159, 102)

// VinaText general settings
////////////////////////////////////////////////////////////////////////////////
// A new setting needs a line in SettingsSchema.cpp (default, range, texts) and in Bindings() (AppSettings.cpp).
// The defaults of SettingsSchema.cpp are the ones in use.
////////////////////////////////////////////////////////////////////////////////
class CAppSettings
{
public:
	void ResetAllSettings();

	// editor document ID
	int AcquireUntitledNumber(int nPreferred = 0); // nPreferred: taken when it is free
	void ReleaseUntitledNumber(int nNumber);
	static CString UntitledTitle(int nNumber);

	// editor recent file data
	void SaveRecentEditorCaretInfo(const CString& strPathName);
	RecentEditorInfo GetRecentEditorCaretInfo(const CString& strPathName);
	void ResetEditorCaretInfo();
	void ResetWindowPlacements();
	BOOL ShouldResetWindowPlacements() const;

	// save/load from file
	BOOL SaveSettingData();
	BOOL SettingsLoadStarted() const { return m_bSettingsLoadStarted; } // FALSE: this process must not save the settings
	BOOL LoadSettingData();
	Settings::Values GetValues() const;                            // every setting as text
	void SetValues(const Settings::Values& values);                // invalid values are ignored
	BOOL SaveValues(const Settings::Values& values, DWORD& dwError); // writes the file, not the variables
	BOOL SaveRecentEditorCaretData();
	BOOL LoadRecentEditorCaretData();

	// all settings ///////////////////////////////////////////////////////////////////

	BOOL m_bEnableUrlHighlight = TRUE;
	BOOL m_bAutoSaveDocument = FALSE;
	BOOL m_bWarningForFileNotExist = TRUE;
	BOOL m_bRevealExplorerWhenSwitchFile = FALSE;
	BOOL m_bRevealExplorerWhenDlbClkFile = TRUE;
	BOOL m_bDrawFoldingLineUnderLineStyle = FALSE;
	BOOL m_bDrawCaretLineFrame = TRUE;
	BOOL m_bEnableHightLightFolder = TRUE;
	BOOL m_bDetectFileChangeFromOutSide = TRUE;
	BOOL m_bEnableAutoComplete = TRUE;
	BOOL m_bEnableProcessIndentationTab = TRUE;
	BOOL m_bAutoCompleteIgnoreNumbers = TRUE;
	BOOL m_bAutoCompleteIgnoreCase = TRUE;
	BOOL m_bCheckFileSizeBeforeOpen = TRUE; // open big files in large file mode
	int m_nLargeFileThresholdMB = 64;        // size from which a file opens in large file mode
	BOOL m_bDisplayMessageBoxForFileChange = FALSE;
	BOOL m_bAutoGenBuildConfigFile = TRUE;
	BOOL m_bUseWin10ExplorerStyle = FALSE;
	BOOL m_bEnablePreviewFile = FALSE;
	// File Explorer (Settings Center > Workspace > File Explorer: ...)
	BOOL m_bExplorerAllowOpen = TRUE;
	BOOL m_bExplorerAllowRename = TRUE;
	BOOL m_bExplorerAllowCreate = TRUE;
	BOOL m_bExplorerAllowDelete = TRUE;
	BOOL m_bExplorerAllowDragDrop = TRUE;
	BOOL m_bExplorerAllowProperties = TRUE;
	BOOL m_bExplorerShowFiles = TRUE;
	BOOL m_bExplorerShowRootFolder = TRUE;
	BOOL m_bExplorerMarkSharedFolders = TRUE;
	BOOL m_bExplorerShowDriveLabels = TRUE;
	int m_nExplorerNetworkItems = 0; // 0 all, 1 shares, 2 printers
	BOOL m_bExplorerShowDesktop = TRUE;
	BOOL m_bExplorerShowMyComputer = TRUE;
	BOOL m_bExplorerShowMyDocuments = TRUE;
	BOOL m_bExplorerShowUserFolder = TRUE;
	BOOL m_bExplorerShowNetwork = FALSE;
	BOOL m_bExplorerHideRemovableDrives = FALSE;
	BOOL m_bExplorerHideFixedDrives = FALSE;
	BOOL m_bExplorerHideNetworkDrives = FALSE;
	BOOL m_bExplorerHideCDDrives = TRUE;
	BOOL m_bExplorerHideRAMDisks = FALSE;
	BOOL m_bExplorerHideFileHidden = FALSE;
	BOOL m_bExplorerHideFileSystem = TRUE;
	BOOL m_bExplorerHideFileTemporary = FALSE;
	BOOL m_bExplorerHideFileOffline = TRUE;
	BOOL m_bExplorerHideFileReadOnly = FALSE;
	BOOL m_bExplorerHideFileArchive = FALSE;
	BOOL m_bExplorerHideFileCompressed = FALSE;
	BOOL m_bExplorerHideFileEncrypted = FALSE;
	BOOL m_bExplorerHideFileReparsePoint = FALSE;
	BOOL m_bExplorerHideFileSparse = FALSE;
	BOOL m_bExplorerHideFolderHidden = FALSE;
	BOOL m_bExplorerHideFolderSystem = TRUE;
	BOOL m_bExplorerHideFolderTemporary = FALSE;
	BOOL m_bExplorerHideFolderOffline = TRUE;
	BOOL m_bExplorerHideFolderReadOnly = FALSE;
	BOOL m_bExplorerHideFolderArchive = FALSE;
	BOOL m_bExplorerHideFolderCompressed = FALSE;
	BOOL m_bExplorerHideFolderEncrypted = FALSE;
	BOOL m_bExplorerHideFolderReparsePoint = FALSE;
	BOOL m_bExplorerHideFolderSparse = FALSE;
	BOOL m_bUseFolderMarginClassic = FALSE;
	BOOL m_bEnableCaretBlink = FALSE;
	BOOL m_bEnableMultipleCursor = TRUE;
	// VS Code style selection settings
	BOOL m_bMultiCursorCtrlClick = FALSE; // FALSE: Alt+Click adds cursors (default), TRUE: Ctrl+Click
	BOOL m_bColumnSelectionMode = FALSE; // plain mouse drag / Shift+Arrow make rectangular selections
	BOOL m_bOccurrenceSelectionMatchCase = TRUE; // Add Next/Previous/All Occurrences on a user selection
	BOOL m_bMultiCursorPasteSpread = TRUE; // distribute clipboard lines when line count == cursor count
	int m_nMaxMultipleSelections = 10000; // safety limit for generated selections/cursors
	// syntax engine
	CString m_strSyntaxThemeId; // empty = automatic (VinaText Classic theme matching the application theme)
	BOOL m_bUseLegacySyntaxEngine = FALSE; // fallback to the legacy hard-coded syntax tables
	CString m_strRecentLanguages; // "id;id;..." most recent first
	// release check (ReleaseChecker.cpp): times in seconds since 1970, as text
	BOOL m_bCheckForUpdates = TRUE;
	CString m_strUpdateLastAttempt, m_strUpdateLastSuccess, m_strUpdateNotBefore, m_strUpdateSkippedVersion;

	// icons & toolbars (Preferences > Icons & Toolbars)
	CString m_strIconTheme = _T("fluent-regular"); // fluent-regular | fluent-filled | codicons | classic | custom theme id
	int m_nFileIconMode = 0;                         // Icons::FileIconMode: 0 material, 1 monochrome, 2 system, 3 none
	int m_nToolbarIconSize = 16;                     // logical pixels: 16, 20 or 24
	BOOL m_bShowToolbarTooltips = TRUE;
	BOOL m_bCustomIconColor = FALSE;
	COLORREF m_clrIconColor = RGB(36, 36, 36);
	int m_nIconSettingsVersion = 0;                  // 1: the default application look was migrated to "Modern"
	BOOL m_bUseInitialFilePickerPath = FALSE;
	BOOL m_bKeepPreviousEditorState = TRUE;
	BOOL m_bEnablePathNavigation = TRUE;
	// editor minimap (Settings Center > Text Editor > Minimap)
	BOOL m_bMinimapEnabled = TRUE;
	int m_nMinimapSide = 0;                // 0 right, 1 left
	int m_nMinimapRenderMode = 0;          // 0 characters, 1 blocks
	int m_nMinimapSizeMode = 0;            // Minimap::SizeMode: 0 proportional, 1 fit, 2 fill
	int m_nMinimapScale = 1;               // 1 to 3
	int m_nMinimapMaxColumns = 120;
	int m_nMinimapViewportVisibility = 0;  // 0 always, 1 only with the mouse over the minimap
	int m_nMinimapViewportOpacity = 18;    // percent
	BOOL m_bMinimapViewportBorder = FALSE;
	int m_nMinimapClickAction = 0;         // Minimap::ClickAction: 0 center the line, 1 one page toward it
	BOOL m_bMinimapShowHoverLine = TRUE;
	BOOL m_bMinimapShowSearch = TRUE;
	BOOL m_bMinimapShowBookmarks = TRUE;
	BOOL m_bMinimapShowModified = TRUE;
	BOOL m_bMinimapShowDiagnostics = TRUE;
	BOOL m_bMinimapShowSeparator = TRUE;
	BOOL m_bMinimapCustomColors = FALSE;   // FALSE: the colors of the application theme
	COLORREF m_clrMinimapBackground = RGB(30, 30, 30);
	COLORREF m_clrMinimapViewport = RGB(121, 121, 121);
	COLORREF m_clrMinimapViewportBorder = RGB(0, 120, 212);
	COLORREF m_clrMinimapSeparator = RGB(64, 64, 64);
	BOOL m_bMinimapAutoSimplify = TRUE;     // block mode for long files
	int m_nMinimapBlockModeLines = 100000;  // more lines than this: block mode (with m_bMinimapAutoSimplify)
	int m_nMinimapDisableAboveMB = 0;       // 0: never hidden for size; otherwise hidden for larger files
	BOOL m_bSaveDataBookmarkWindow = TRUE;
	BOOL m_bAddHostPathToRecentList = TRUE;
	BOOL m_bEnableSynchronizeScrolling = FALSE;
	BOOL m_bEnableAutoSearchWhenTyping = TRUE;
	BOOL m_bAskBeforeReplaceInFiles = TRUE;
	BOOL m_bEnableAutoDetectCodePage = TRUE;
	BOOL m_bEnableShowHideFoldingMargin = FALSE;
	BOOL m_bAutoSaveFileWhenCloseApp = TRUE;
	BOOL m_bAutoAddNewLineAtTheEOF = FALSE;
	BOOL m_bUseInstallPathAsAppDataPath = TRUE;
	BOOL m_bUseUserIndentationSettings = FALSE;

	// editor style
	FOLDER_MARGIN_STYPE m_FolderMarginStyle = FOLDER_MARGIN_STYPE::STYLE_TREE_BOX;
	EDITOR_INDICATOR_STYLE m_IndicatorStyle = EDITOR_INDICATOR_STYLE::FULL_BOX;
	
	// editor auto save file
	int m_nSnapshotIntervalSeconds = 7;      // periodic snapshot of unsaved changes, 0 = only when closing

	// crash reporting (doc/crash_reporting.md); reports are never uploaded
	BOOL m_bCrashCaptureEnabled = TRUE;      // takes effect after a restart
	BOOL m_bCrashShowWarning = TRUE;
	BOOL m_bCrashNotifyUnreviewed = TRUE;
	BOOL m_bCrashIncludeAnnotations = TRUE;
	int m_nCrashMaxReports = 20;
	int m_nCrashRetentionDays = 30;
	int m_nCrashMaxStorageMB = 200;

	// paths
	CString m_strInitialFilePickerPath = _T("C:\\");
	CString m_strLanguageSpellCheck = _T("en-US");


	// editorfont size
	AppGuiFontSetting m_AppGuiFontSetting;
	EditorFontSetting m_EditorFontSetting;

	// ui
	EDITOR_CARET_BLINK_COLOR m_CaretBlinkColor = EDITOR_CARET_BLINK_COLOR::BLINK_COLOR_YELLOW;
	EDITOR_TAB_ACTIVE_COLOR m_ActiveTabColor = EDITOR_TAB_ACTIVE_COLOR::MDITAB_ACTIVE_COLOR_GRAY;
	RENDER_INDICATOR_ACTION m_RenderIndicatorAction = RENDER_INDICATOR_ACTION::DOUBLE_CLICK_ACTION;
	EDITOR_INDICATOR_COLOR m_IndicatorColor = EDITOR_INDICATOR_COLOR::INDICATOR_BLUE;
	EDITOR_THEME_BACKGROUND_COLOR m_AppThemeColor = EDITOR_THEME_BACKGROUND_COLOR::THEME_BACKGROUND_COLOR_LIGHT;
	// always Modern Flat (Fluent): the Application theme setting was removed (2.0), and the look cannot be changed
	static constexpr APPLICATION_THEME_LOOK m_ApplicationThemeLook = APPLICATION_THEME_LOOK::THEME_MODERN;
	// application theme (AppTheme.h). m_AppThemeColor is the background of the active theme, kept for older code.
	CString m_strApplicationLanguage = _T("en-US");   // Loc::Languages(): the language of the application
	int m_nThemeMode = 0;                             // AppTheme::Mode: 0 light, 1 dark, 2 same as Windows
	CString m_strLightTheme = _T("vinatext-light");   // theme used in light mode
	CString m_strDarkTheme = _T("vinatext-dark");     // theme used in dark mode
	BOOL m_bSyncSyntaxTheme = TRUE;                   // the editor uses the code colors that come with the theme
	BOOL m_bCustomAccentColor = FALSE;
	COLORREF m_clrAccentColor = RGB(0, 120, 212);
	int m_nThemeSettingsVersion = 1;                  // 1: the old background color was turned into a theme choice

	// toolbar
	DEFAULT_TOOLBAR_TERMINAL m_DefaultToolbarTerminal = DEFAULT_TOOLBAR_TERMINAL::MS_CMD;
	int m_nTerminalScrollbackLines = 10000;

	// eol for new file
	int m_DefaultFileEOL = SC_EOL_CRLF;

	// page width alignment text
	int m_nPageAlignmentWidth = 78;
	int m_nLongLineMaximum = 80;
	int m_nRecentFileLimit = 16;
	int m_nLineSpaceAbove = 0;
	int m_nLineSpaceBelow = 0;
	int m_nExplorerExpandLimitLevel = 50;
	int m_nExplorerExpandLimitFileOpen = 20;
	BOOL m_bExplorerHoverDetails = TRUE; // the details card when the mouse rests on an item
	int m_nFilePreviewSizeLimit = 10000000; // 10 MB
	int m_nDialogComboboxLimitSave = 30;
	int m_nEditorZoomFactor = 0;
	
	// plugins settings
	double m_dPdfViewerWheelScrollFactor = 0.08;
	// PDF viewer
	int m_nPdfDefaultZoom = 0;            // 0 fit width, 1 fit page, 2 actual size
	BOOL m_bPdfShowSidebar = TRUE;
	int m_nPdfPageSpacing = 12;           // pixels between pages
	int m_nPdfPageCacheMB = 128;          // rendered pages
	int m_nPdfThumbnailCacheMB = 32;
	BOOL m_bPdfPrefetch = TRUE;           // render the pages around the visible ones
	BOOL m_bPdfSearchMatchCase = FALSE;
	// Office viewer (.docx .xlsx .pptx, read-only)
	BOOL m_bOfficeOpenInViewer = TRUE;    // never changes Windows file associations
	int m_nOfficeMaxFileSizeMB = 256;
	int m_nOfficeLargeFileMB = 50;
	int m_nOfficeCacheMB = 128;           // slide thumbnails
	int m_nOfficeWordZoom = 100;
	int m_nOfficeExcelZoom = 100;
	BOOL m_bOfficeShowFormulaBar = TRUE;
	BOOL m_bOfficeShowGridLines = TRUE;
	BOOL m_bOfficeShowThumbnails = TRUE;
	BOOL m_bOfficeShowNotes = FALSE;

	// Archive viewer (.zip .rar .7z, read-only); the engine has upper limits of its own (Archive::Hard)
	BOOL m_bArchiveOpenInViewer = TRUE;
	BOOL m_bArchiveShowTree = TRUE;
	BOOL m_bArchiveShowPreview = TRUE;
	int m_nArchiveSortColumn = 0;
	BOOL m_bArchiveSortDescending = FALSE;
	BOOL m_bArchiveShowHidden = TRUE;
	BOOL m_bArchiveShowCompressed = TRUE;
	BOOL m_bArchiveShowRatio = TRUE;
	BOOL m_bArchiveRestoreFolder = TRUE;
	int m_nArchiveMaxPreviewMB = 64;
	int m_nArchiveMaxMediaMB = 1024;
	int m_nArchiveNestedDepth = 3;
	int m_nArchiveLargeEntries = 100000;
	int m_nArchiveMemoryCacheMB = 128;
	int m_nArchiveDiskCacheMB = 1024;
	// AI Prompt Studio
	int m_nPromptFormat = 0;                      // of blank prompts: Markdown, JSON, plain text
	BOOL m_bPromptShowPreview = TRUE;
	int m_nPromptSectionsWidth = 230;             // panels, in 96 dpi pixels
	int m_nPromptPreviewWidth = 460;
	int m_nPromptMaxTokens = 100000;              // new prompts: warn above (0: never)
	int m_nPromptMaxKB = 1024;
	int m_nPromptFileMB = 20;                     // largest context file that is read
	BOOL m_bPromptRedact = FALSE;
	BOOL m_bPromptConfirmProblems = TRUE;
	// Markdown preview
	BOOL m_bMarkdownLivePreview = TRUE;           // the preview follows the text while you type
	int m_nMarkdownPreviewDelay = 250;            // ms after the last change
	BOOL m_bMarkdownSyncScroll = TRUE;            // the preview follows the scroll position of the source
	CString m_strMarkdownFontFamily = _T("Segoe UI");
	int m_nMarkdownFontSize = 16;                 // px
	CString m_strMarkdownCodeFontFamily = _T("Cascadia Mono");
	int m_nMarkdownCodeFontSize = 14;             // px
	int m_nMarkdownLineHeight = 160;              // percent
	int m_nMarkdownMaxWidth = 980;                // px, 0 = the width of the window
	BOOL m_bMarkdownTables = TRUE;
	BOOL m_bMarkdownStrikethrough = TRUE;
	BOOL m_bMarkdownTaskLists = TRUE;
	BOOL m_bMarkdownAutolinks = TRUE;
	BOOL m_bMarkdownAlerts = TRUE;
	BOOL m_bMarkdownHighlightCode = TRUE;
	BOOL m_bMarkdownAllowRawHtml = FALSE;         // raw HTML is shown as text unless allowed (then it is sanitized)
	BOOL m_bMarkdownAllowRemoteImages = FALSE;    // images from the internet
	int m_nMarkdownLocalResources = 0;
	// Text Compare
	int m_nCompareLayout = 0;                     // 0 side by side, 1 unified
	int m_nCompareUnchanged = 1;                  // 0 all lines, 1 changes with context, 2 changes only
	int m_nCompareContextLines = 3;
	int m_nCompareInline = 0;                     // 0 changed words, 1 changed characters, 2 whole lines only
	int m_nCompareAlgorithm = 0;                  // 0 patience (then Myers), 1 Myers
	BOOL m_bCompareOverview = TRUE;               // the difference ruler
	BOOL m_bCompareSyntax = TRUE;                 // syntax highlighting in comparisons
	BOOL m_bCompareAutoRefresh = FALSE;           // compare again when a source changes (else: marked outdated)
	BOOL m_bCompareIgnoreLeading = FALSE;         // default options of new comparisons
	BOOL m_bCompareIgnoreTrailing = FALSE;
	BOOL m_bCompareIgnoreWsChanges = FALSE;
	BOOL m_bCompareIgnoreAllWs = FALSE;
	BOOL m_bCompareIgnoreBlank = FALSE;
	BOOL m_bCompareIgnoreCase = FALSE;
	BOOL m_bCompareIgnoreEol = FALSE;
	int m_nCompareMaxFileMB = 64;                 // larger files are not compared            // local images: 0 the folder of the document and its subfolders, 1 any local folder, 2 none
	// notifications, Output panel, diagnostic log
	BOOL m_bNotifyInformation = TRUE;   // informational notifications (warnings and errors always show)
	BOOL m_bNotifySuccess = TRUE;   // success notifications
	int m_nNotificationSeconds = 6;   // time before a notification closes by itself
	int m_nNotificationMax = 3;   // notifications visible at the same time
	BOOL m_bNotificationGroup = TRUE;   // repeated notifications counted on one
	int m_nOutputLevelFilter = 2;   // Output panel: lowest level shown (Log::Level)
	BOOL m_bOutputShowTime = TRUE;
	BOOL m_bOutputShowComponent = TRUE;
	BOOL m_bOutputShowThread = FALSE;
	BOOL m_bOutputAutoScroll = TRUE;
	int m_nLogHistoryRecords = 10000;   // records kept in memory for the Output panel
	BOOL m_bLogToFile = TRUE;   // persistent log file
	int m_nLogFileLevel = 2;   // lowest level written to the file (Log::Level)
	CString m_strLogDirectory = _T("");   // empty: %AppData%\VinaText\logs
	int m_nLogFileMB = 10;   // size of one log file before rotation
	int m_nLogFileCount = 5;   // log files kept
	int m_nLogRetentionDays = 30;   // 0: no age limit
	BOOL m_bLogDebug = FALSE;   // debug records (troubleshooting)
	BOOL m_bLogTrace = FALSE;   // trace records (detailed troubleshooting)
	BOOL m_bLogRedactPaths = FALSE;   // file paths replaced by file names in exported diagnostics
	// image viewer
	int m_nImageDefaultZoom = 0;   // 0 fit (small images at 100 %), 1 fit, 2 actual size
	BOOL m_bImageRememberZoom = FALSE;   // keep zoom and position when moving to another image
	int m_nImageSortOrder = 0;   // Img::SortOrder: name, modified, created, size, type
	BOOL m_bImageSortDescending = FALSE;
	int m_nImageMouseWheel = 0;   // 0 zoom, 1 previous / next image (Ctrl+wheel always zooms)
	int m_nImageBackground = 0;   // 0 theme, 1 dark, 2 light, 3 gray, 4 custom
	COLORREF m_crImageBackground = RGB(32, 32, 32);   // custom background
	BOOL m_bImageCheckerboard = TRUE;   // checkerboard behind transparent images
	BOOL m_bImageShowFilmstrip = TRUE;
	int m_nImageThumbnailSize = 64;   // filmstrip thumbnail height (96 dpi pixels)
	BOOL m_bImageShowInfoPanel = FALSE;
	BOOL m_bImageShowZoomText = TRUE;   // zoom percentage shown briefly over the image
	int m_nImageScalingQuality = 0;   // 0 high quality, 1 linear, 2 nearest neighbor
	BOOL m_bImageShowPixels = TRUE;   // nearest neighbor from 400 % (pixel inspection)
	int m_nImageMaxDecodeMB = 1024;   // larger images are decoded smaller (read only)
	int m_nImageCacheMB = 256;   // decoded images kept for quick switching
	int m_nImageThumbnailCacheMB = 48;
	BOOL m_bImagePrefetch = TRUE;   // decode the next and previous images in advance
	int m_nImageSlideshowInterval = 3;   // seconds
	BOOL m_bImageSlideshowRandom = FALSE;
	BOOL m_bImageSlideshowLoop = TRUE;
	BOOL m_bImageSlideshowFullscreen = TRUE;
	int m_nImageDefaultSaveFormat = 0;   // when the original format can not be written: PNG, JPEG, BMP, TIFF
	int m_nImageJpegQuality = 90;
	BOOL m_bImagePreserveMetadata = TRUE;   // camera metadata copied when saving
	BOOL m_bImageBackupBeforeOverwrite = FALSE;   // <file>.bak written before replacing a file
	int m_nImageUndoMemoryMB = 512;   // edit history of one image
	BOOL m_bImageConfirmDelete = TRUE;
	BOOL m_bImagePreferRecycleBin = TRUE;   // FALSE: delete permanently (always confirmed)
	BOOL m_bImageAutoReload = TRUE;   // reload images changed by another program (unmodified ones)

	CStringArray m_BinaryFileExtensionList;
	CString m_strBinaryFileExtensionList = _T("tga dds eot swf jar zip pyc pyo exe dll obj o a lib so dylib ncb sdf suo pdb idb DS_Store class psd db lnk o 7z tar ios mdb sqlite lib pyd opendb bin");
	std::vector<CString>  m_MultipleClipboardBuffer;

	// editor tab settings
	TabSpace m_editorIndentationType = TabSpace::Tabs;
	int m_nEditorIndentationWidth = SC_DEFAUFT_TAB_WIDTH;

private:
	// Settings can not edit by users...
	// editor caret info state
	typedef std::unordered_map<std::string, RecentEditorInfo> MapRecentEditorInfo;
	MapRecentEditorInfo m_RecentEditorCaretInfo;

	// Document ID
	typedef std::unordered_set<int> DocumentEmptyIDBuffer;
	DocumentEmptyIDBuffer m_DocIDBuffer;

	// reset workspace
	BOOL m_bResetWindowPlacements = FALSE;

	std::map<std::string, std::string> m_UnknownSettings; // settings of other versions: kept in the file
	BOOL m_bSettingsNeedMigrationBackup = FALSE;
	int m_nLoadedSettingsVersion = 0; // the version of the settings file that was read
	BOOL m_bSettingsLoadStarted = FALSE; // FALSE: this process never read the settings (it must not save them)

	// singleton
	SINGLETON_IMPLEMENT(CAppSettings)
};

#define AppSettingMgr CAppSettings::GetInstance()
namespace AppTheme { bool IsDarkActive(); }
#define IS_LIGHT_THEME (!AppTheme::IsDarkActive())