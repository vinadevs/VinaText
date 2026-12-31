/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "AppSettings.h"
#include "AppUtil.h"
#include "Messages.h"
#include "Log.h"
#include "PathUtil.h"
#include "FileUtil.h"
#include "EditorDoc.h"
#include "EditorView.h"

namespace
{
	// connects the settings of the schema (SettingsSchema.cpp) to the variables of CAppSettings
	struct Binding
	{
		enum Kind { KIND_INT, KIND_COLOR, KIND_DOUBLE, KIND_TEXT } kind;
		void* p;
	};

	template <typename T> Binding INT(T& v)
	{
		static_assert(sizeof(T) == sizeof(int), "an int, BOOL, COLORREF or enumeration is expected");
		return { Binding::KIND_INT, &v };
	}
	template <typename T> Binding COLOR(T& v)
	{
		static_assert(sizeof(T) == sizeof(int), "a COLORREF or enumeration is expected");
		return { Binding::KIND_COLOR, &v };
	}
	Binding DOUBLE(double& v) { return { Binding::KIND_DOUBLE, &v }; }
	Binding TEXT_(CString& v) { return { Binding::KIND_TEXT, &v }; }

	const std::map<std::string, Binding>& Bindings()
	{
		CAppSettings& s = AppSettingMgr;
		static const std::map<std::string, Binding> bindings = {
			{ "WarningForFileNotExist", INT(s.m_bWarningForFileNotExist) },
			{ "NotifyInformation", INT(s.m_bNotifyInformation) },
			{ "CheckForUpdates", INT(s.m_bCheckForUpdates) },
			{ "UpdateLastAttempt", TEXT_(s.m_strUpdateLastAttempt) },
			{ "UpdateLastSuccess", TEXT_(s.m_strUpdateLastSuccess) },
			{ "UpdateNotBefore", TEXT_(s.m_strUpdateNotBefore) },
			{ "UpdateSkippedVersion", TEXT_(s.m_strUpdateSkippedVersion) },
			{ "NotifySuccess", INT(s.m_bNotifySuccess) },
			{ "NotificationSeconds", INT(s.m_nNotificationSeconds) },
			{ "NotificationMax", INT(s.m_nNotificationMax) },
			{ "NotificationGroup", INT(s.m_bNotificationGroup) },
			{ "RecentFileLimit", INT(s.m_nRecentFileLimit) },
			{ "AddHostPathToRecentList", INT(s.m_bAddHostPathToRecentList) },
			{ "UseInitialFilePickerPath", INT(s.m_bUseInitialFilePickerPath) },
			{ "InitialFilePickerPath", TEXT_(s.m_strInitialFilePickerPath) },
			{ "EditorFontName", TEXT_(s.m_EditorFontSetting._lfFaceName) },
			{ "EditorFontPointSize", INT(s.m_EditorFontSetting._iPointSize) },
			{ "EditorFontIsBold", INT(s.m_EditorFontSetting._isBold) },
			{ "EditorFontIsStalic", INT(s.m_EditorFontSetting._isItalic) },
			{ "EditorFontIsUnderline", INT(s.m_EditorFontSetting._isUnderline) },
			{ "EditorFontColor", COLOR(s.m_EditorFontSetting._color) },
			{ "LineSpaceAbove", INT(s.m_nLineSpaceAbove) },
			{ "LineSpaceBelow", INT(s.m_nLineSpaceBelow) },
			{ "DrawCaretLineFrame", INT(s.m_bDrawCaretLineFrame) },
			{ "EnableUrlHighlight", INT(s.m_bEnableUrlHighlight) },
			{ "LongLineColumnLimitation", INT(s.m_nLongLineMaximum) },
			{ "MinimapEnabled", INT(s.m_bMinimapEnabled) },
			{ "MinimapSide", INT(s.m_nMinimapSide) },
			{ "MinimapRenderMode", INT(s.m_nMinimapRenderMode) },
			{ "MinimapSizeMode", INT(s.m_nMinimapSizeMode) },
			{ "MinimapScale", INT(s.m_nMinimapScale) },
			{ "MinimapMaxColumns", INT(s.m_nMinimapMaxColumns) },
			{ "MinimapViewportVisibility", INT(s.m_nMinimapViewportVisibility) },
			{ "MinimapViewportOpacity", INT(s.m_nMinimapViewportOpacity) },
			{ "MinimapViewportBorder", INT(s.m_bMinimapViewportBorder) },
			{ "MinimapClickAction", INT(s.m_nMinimapClickAction) },
			{ "MinimapShowHoverLine", INT(s.m_bMinimapShowHoverLine) },
			{ "MinimapShowSearch", INT(s.m_bMinimapShowSearch) },
			{ "MinimapShowBookmarks", INT(s.m_bMinimapShowBookmarks) },
			{ "MinimapShowModified", INT(s.m_bMinimapShowModified) },
			{ "MinimapShowDiagnostics", INT(s.m_bMinimapShowDiagnostics) },
			{ "MinimapShowSeparator", INT(s.m_bMinimapShowSeparator) },
			{ "MinimapCustomColors", INT(s.m_bMinimapCustomColors) },
			{ "MinimapBackgroundColor", COLOR(s.m_clrMinimapBackground) },
			{ "MinimapViewportColor", COLOR(s.m_clrMinimapViewport) },
			{ "MinimapViewportBorderColor", COLOR(s.m_clrMinimapViewportBorder) },
			{ "MinimapSeparatorColor", COLOR(s.m_clrMinimapSeparator) },
			{ "MinimapAutoSimplify", INT(s.m_bMinimapAutoSimplify) },
			{ "MinimapBlockModeLines", INT(s.m_nMinimapBlockModeLines) },
			{ "MinimapDisableAboveMB", INT(s.m_nMinimapDisableAboveMB) },
			{ "IndicatorStyle", INT(s.m_IndicatorStyle) },
			{ "RenderIndicatorAction", INT(s.m_RenderIndicatorAction) },
			{ "EnableCaretBlink", INT(s.m_bEnableCaretBlink) },
			{ "EnableMultipleCursor", INT(s.m_bEnableMultipleCursor) },
			{ "MultiCursorCtrlClick", INT(s.m_bMultiCursorCtrlClick) },
			{ "ColumnSelectionMode", INT(s.m_bColumnSelectionMode) },
			{ "OccurrenceSelectionMatchCase", INT(s.m_bOccurrenceSelectionMatchCase) },
			{ "MultiCursorPasteSpread", INT(s.m_bMultiCursorPasteSpread) },
			{ "EnableAutoComplete", INT(s.m_bEnableAutoComplete) },
			{ "AutoCompleteIgnoreCase", INT(s.m_bAutoCompleteIgnoreCase) },
			{ "AutoCompleteIgnoreNumbers", INT(s.m_bAutoCompleteIgnoreNumbers) },
			{ "EnableProcessIndentationTab", INT(s.m_bEnableProcessIndentationTab) },
			{ "UseCustomEditorTabSettings", INT(s.m_bUseUserIndentationSettings) },
			{ "EditorTabSpace", INT(s.m_editorIndentationType) },
			{ "EditorTabWidth", INT(s.m_nEditorIndentationWidth) },
			{ "PageAlignmentWidth", INT(s.m_nPageAlignmentWidth) },
			{ "EnableSynchronizeScrolling", INT(s.m_bEnableSynchronizeScrolling) },
			{ "CaretBlinkColor", COLOR(s.m_CaretBlinkColor) },
			{ "IndicatorColor", COLOR(s.m_IndicatorColor) },
			{ "EnableShowHideFoldingMargin", INT(s.m_bEnableShowHideFoldingMargin) },
			{ "LanguageSpellCheck", TEXT_(s.m_strLanguageSpellCheck) },
			{ "EditorZoomFactor", INT(s.m_nEditorZoomFactor) },
			{ "ApplicationThemeColor", COLOR(s.m_AppThemeColor) },
			{ "DisplayLanguage", TEXT_(s.m_strApplicationLanguage) },
			{ "ThemeMode", INT(s.m_nThemeMode) },
			{ "LightTheme", TEXT_(s.m_strLightTheme) },
			{ "DarkTheme", TEXT_(s.m_strDarkTheme) },
			{ "SyncSyntaxTheme", INT(s.m_bSyncSyntaxTheme) },
			{ "CustomAccentColor", INT(s.m_bCustomAccentColor) },
			{ "AccentColor", COLOR(s.m_clrAccentColor) },
			{ "ThemeSettingsVersion", INT(s.m_nThemeSettingsVersion) },
			{ "SyntaxThemeId", TEXT_(s.m_strSyntaxThemeId) },
			{ "ActiveTabColor", COLOR(s.m_ActiveTabColor) },
			{ "IconTheme", TEXT_(s.m_strIconTheme) },
			{ "FileIconMode", INT(s.m_nFileIconMode) },
			{ "ToolbarIconSize", INT(s.m_nToolbarIconSize) },
			{ "ShowToolbarTooltips", INT(s.m_bShowToolbarTooltips) },
			{ "CustomIconColor", INT(s.m_bCustomIconColor) },
			{ "IconColor", INT(s.m_clrIconColor) },
			{ "FolderMarginStyle", INT(s.m_FolderMarginStyle) },
			{ "EnableHightLightFolder", INT(s.m_bEnableHightLightFolder) },
			{ "DrawFoldingLineUnderLineStyle", INT(s.m_bDrawFoldingLineUnderLineStyle) },
			{ "UseFolderMarginClassic", INT(s.m_bUseFolderMarginClassic) },
			{ "IconSettingsVersion", INT(s.m_nIconSettingsVersion) },
			{ "UseLegacySyntaxEngine", INT(s.m_bUseLegacySyntaxEngine) },
			{ "RecentLanguages", TEXT_(s.m_strRecentLanguages) },
			{ "DefaultFileEOL", INT(s.m_DefaultFileEOL) },
			{ "EnableAutoDetectCodePage", INT(s.m_bEnableAutoDetectCodePage) },
			{ "BinaryFileExtensionList", TEXT_(s.m_strBinaryFileExtensionList) },
			{ "AutoAddNewLineAtTheEOF", INT(s.m_bAutoAddNewLineAtTheEOF) },
			{ "DetectFileChangeFromOutSide", INT(s.m_bDetectFileChangeFromOutSide) },
			{ "DisplayMessageBoxForFileChange", INT(s.m_bDisplayMessageBoxForFileChange) },
			{ "EnableAutoSearchWhenTyping", INT(s.m_bEnableAutoSearchWhenTyping) },
			{ "AskBeforeReplaceInFiles", INT(s.m_bAskBeforeReplaceInFiles) },
			{ "DialogComboboxLimitSave", INT(s.m_nDialogComboboxLimitSave) },
			{ "EnablePathNavigation", INT(s.m_bEnablePathNavigation) },
			{ "SaveDataBookmarkWindow", INT(s.m_bSaveDataBookmarkWindow) },
			{ "KeepPreviousEditorState", INT(s.m_bKeepPreviousEditorState) },
			{ "RevealExplorerWhenSwitchFile", INT(s.m_bRevealExplorerWhenSwitchFile) },
			{ "RevealExplorerWhenDlbClkFile", INT(s.m_bRevealExplorerWhenDlbClkFile) },
			{ "EnablePreviewFile", INT(s.m_bEnablePreviewFile) },
			{ "FilePreviewSizeLimit", INT(s.m_nFilePreviewSizeLimit) },
			{ "ExplorerAllowOpen", INT(s.m_bExplorerAllowOpen) },
			{ "ExplorerAllowRename", INT(s.m_bExplorerAllowRename) },
			{ "ExplorerAllowCreate", INT(s.m_bExplorerAllowCreate) },
			{ "ExplorerAllowDelete", INT(s.m_bExplorerAllowDelete) },
			{ "ExplorerAllowDragDrop", INT(s.m_bExplorerAllowDragDrop) },
			{ "ExplorerAllowProperties", INT(s.m_bExplorerAllowProperties) },
			{ "ExplorerShowFiles", INT(s.m_bExplorerShowFiles) },
			{ "ExplorerShowRootFolder", INT(s.m_bExplorerShowRootFolder) },
			{ "ExplorerMarkSharedFolders", INT(s.m_bExplorerMarkSharedFolders) },
			{ "ExplorerShowDriveLabels", INT(s.m_bExplorerShowDriveLabels) },
			{ "ExplorerNetworkItems", INT(s.m_nExplorerNetworkItems) },
			{ "ExplorerShowDesktop", INT(s.m_bExplorerShowDesktop) },
			{ "ExplorerShowMyComputer", INT(s.m_bExplorerShowMyComputer) },
			{ "ExplorerShowMyDocuments", INT(s.m_bExplorerShowMyDocuments) },
			{ "ExplorerShowUserFolder", INT(s.m_bExplorerShowUserFolder) },
			{ "ExplorerShowNetwork", INT(s.m_bExplorerShowNetwork) },
			{ "ExplorerHideRemovableDrives", INT(s.m_bExplorerHideRemovableDrives) },
			{ "ExplorerHideFixedDrives", INT(s.m_bExplorerHideFixedDrives) },
			{ "ExplorerHideNetworkDrives", INT(s.m_bExplorerHideNetworkDrives) },
			{ "ExplorerHideCDDrives", INT(s.m_bExplorerHideCDDrives) },
			{ "ExplorerHideRAMDisks", INT(s.m_bExplorerHideRAMDisks) },
			{ "ExplorerHideFileHidden", INT(s.m_bExplorerHideFileHidden) },
			{ "ExplorerHideFileSystem", INT(s.m_bExplorerHideFileSystem) },
			{ "ExplorerHideFileTemporary", INT(s.m_bExplorerHideFileTemporary) },
			{ "ExplorerHideFileOffline", INT(s.m_bExplorerHideFileOffline) },
			{ "ExplorerHideFileReadOnly", INT(s.m_bExplorerHideFileReadOnly) },
			{ "ExplorerHideFileArchive", INT(s.m_bExplorerHideFileArchive) },
			{ "ExplorerHideFileCompressed", INT(s.m_bExplorerHideFileCompressed) },
			{ "ExplorerHideFileEncrypted", INT(s.m_bExplorerHideFileEncrypted) },
			{ "ExplorerHideFileReparsePoint", INT(s.m_bExplorerHideFileReparsePoint) },
			{ "ExplorerHideFileSparse", INT(s.m_bExplorerHideFileSparse) },
			{ "ExplorerHideFolderHidden", INT(s.m_bExplorerHideFolderHidden) },
			{ "ExplorerHideFolderSystem", INT(s.m_bExplorerHideFolderSystem) },
			{ "ExplorerHideFolderTemporary", INT(s.m_bExplorerHideFolderTemporary) },
			{ "ExplorerHideFolderOffline", INT(s.m_bExplorerHideFolderOffline) },
			{ "ExplorerHideFolderReadOnly", INT(s.m_bExplorerHideFolderReadOnly) },
			{ "ExplorerHideFolderArchive", INT(s.m_bExplorerHideFolderArchive) },
			{ "ExplorerHideFolderCompressed", INT(s.m_bExplorerHideFolderCompressed) },
			{ "ExplorerHideFolderEncrypted", INT(s.m_bExplorerHideFolderEncrypted) },
			{ "ExplorerHideFolderReparsePoint", INT(s.m_bExplorerHideFolderReparsePoint) },
			{ "ExplorerHideFolderSparse", INT(s.m_bExplorerHideFolderSparse) },
			{ "UseWin10ExplorerStyle", INT(s.m_bUseWin10ExplorerStyle) },
			{ "ExplorerExpandLimitLevel", INT(s.m_nExplorerExpandLimitLevel) },
			{ "ExplorerExpandLimitFileOpen", INT(s.m_nExplorerExpandLimitFileOpen) },
			{ "ExplorerHoverDetails", INT(s.m_bExplorerHoverDetails) },
			{ "DefaultToolbarTerminal", INT(s.m_DefaultToolbarTerminal) },
			{ "TerminalScrollbackLines", INT(s.m_nTerminalScrollbackLines) },
			{ "PdfDefaultZoom", INT(s.m_nPdfDefaultZoom) },
			{ "PdfShowSidebar", INT(s.m_bPdfShowSidebar) },
			{ "PdfPageSpacing", INT(s.m_nPdfPageSpacing) },
			{ "PdfViewerWheelScrollFactor", DOUBLE(s.m_dPdfViewerWheelScrollFactor) },
			{ "PdfSearchMatchCase", INT(s.m_bPdfSearchMatchCase) },
			{ "OfficeOpenInViewer", INT(s.m_bOfficeOpenInViewer) },
			{ "OfficeMaxFileSizeMB", INT(s.m_nOfficeMaxFileSizeMB) },
			{ "OfficeLargeFileMB", INT(s.m_nOfficeLargeFileMB) },
			{ "OfficeCacheMB", INT(s.m_nOfficeCacheMB) },
			{ "OfficeWordZoom", INT(s.m_nOfficeWordZoom) },
			{ "OfficeExcelZoom", INT(s.m_nOfficeExcelZoom) },
			{ "OfficeShowFormulaBar", INT(s.m_bOfficeShowFormulaBar) },
			{ "OfficeShowGridLines", INT(s.m_bOfficeShowGridLines) },
			{ "OfficeShowThumbnails", INT(s.m_bOfficeShowThumbnails) },
			{ "OfficeShowNotes", INT(s.m_bOfficeShowNotes) },
			{ "ArchiveOpenInViewer", INT(s.m_bArchiveOpenInViewer) },
			{ "ArchiveShowTree", INT(s.m_bArchiveShowTree) },
			{ "ArchiveShowPreview", INT(s.m_bArchiveShowPreview) },
			{ "ArchiveSortColumn", INT(s.m_nArchiveSortColumn) },
			{ "ArchiveSortDescending", INT(s.m_bArchiveSortDescending) },
			{ "ArchiveShowHidden", INT(s.m_bArchiveShowHidden) },
			{ "ArchiveShowCompressed", INT(s.m_bArchiveShowCompressed) },
			{ "ArchiveShowRatio", INT(s.m_bArchiveShowRatio) },
			{ "ArchiveRestoreFolder", INT(s.m_bArchiveRestoreFolder) },
			{ "ArchiveMaxPreviewMB", INT(s.m_nArchiveMaxPreviewMB) },
			{ "ArchiveMaxMediaMB", INT(s.m_nArchiveMaxMediaMB) },
			{ "ArchiveNestedDepth", INT(s.m_nArchiveNestedDepth) },
			{ "ArchiveLargeEntries", INT(s.m_nArchiveLargeEntries) },
			{ "ArchiveMemoryCacheMB", INT(s.m_nArchiveMemoryCacheMB) },
			{ "ArchiveDiskCacheMB", INT(s.m_nArchiveDiskCacheMB) },
			{ "PromptFormat", INT(s.m_nPromptFormat) },
			{ "PromptShowPreview", INT(s.m_bPromptShowPreview) },
			{ "PromptSectionsWidth", INT(s.m_nPromptSectionsWidth) },
			{ "PromptPreviewWidth", INT(s.m_nPromptPreviewWidth) },
			{ "PromptMaxTokens", INT(s.m_nPromptMaxTokens) },
			{ "PromptMaxKB", INT(s.m_nPromptMaxKB) },
			{ "PromptFileMB", INT(s.m_nPromptFileMB) },
			{ "PromptRedact", INT(s.m_bPromptRedact) },
			{ "PromptConfirmProblems", INT(s.m_bPromptConfirmProblems) },
			{ "MarkdownLivePreview", INT(s.m_bMarkdownLivePreview) },
			{ "MarkdownPreviewDelay", INT(s.m_nMarkdownPreviewDelay) },
			{ "MarkdownSyncScroll", INT(s.m_bMarkdownSyncScroll) },
			{ "MarkdownFontFamily", TEXT_(s.m_strMarkdownFontFamily) },
			{ "MarkdownFontSize", INT(s.m_nMarkdownFontSize) },
			{ "MarkdownCodeFontFamily", TEXT_(s.m_strMarkdownCodeFontFamily) },
			{ "MarkdownCodeFontSize", INT(s.m_nMarkdownCodeFontSize) },
			{ "MarkdownLineHeight", INT(s.m_nMarkdownLineHeight) },
			{ "MarkdownMaxWidth", INT(s.m_nMarkdownMaxWidth) },
			{ "MarkdownTables", INT(s.m_bMarkdownTables) },
			{ "MarkdownStrikethrough", INT(s.m_bMarkdownStrikethrough) },
			{ "MarkdownTaskLists", INT(s.m_bMarkdownTaskLists) },
			{ "MarkdownAutolinks", INT(s.m_bMarkdownAutolinks) },
			{ "MarkdownAlerts", INT(s.m_bMarkdownAlerts) },
			{ "MarkdownHighlightCode", INT(s.m_bMarkdownHighlightCode) },
			{ "MarkdownAllowRawHtml", INT(s.m_bMarkdownAllowRawHtml) },
			{ "MarkdownAllowRemoteImages", INT(s.m_bMarkdownAllowRemoteImages) },
			{ "MarkdownLocalResources", INT(s.m_nMarkdownLocalResources) },
			{ "CompareLayout", INT(s.m_nCompareLayout) },
			{ "CompareUnchanged", INT(s.m_nCompareUnchanged) },
			{ "CompareContextLines", INT(s.m_nCompareContextLines) },
			{ "CompareInline", INT(s.m_nCompareInline) },
			{ "CompareAlgorithm", INT(s.m_nCompareAlgorithm) },
			{ "CompareOverview", INT(s.m_bCompareOverview) },
			{ "CompareSyntax", INT(s.m_bCompareSyntax) },
			{ "CompareAutoRefresh", INT(s.m_bCompareAutoRefresh) },
			{ "CompareIgnoreLeading", INT(s.m_bCompareIgnoreLeading) },
			{ "CompareIgnoreTrailing", INT(s.m_bCompareIgnoreTrailing) },
			{ "CompareIgnoreWsChanges", INT(s.m_bCompareIgnoreWsChanges) },
			{ "CompareIgnoreAllWs", INT(s.m_bCompareIgnoreAllWs) },
			{ "CompareIgnoreBlank", INT(s.m_bCompareIgnoreBlank) },
			{ "CompareIgnoreCase", INT(s.m_bCompareIgnoreCase) },
			{ "CompareIgnoreEol", INT(s.m_bCompareIgnoreEol) },
			{ "CompareMaxFileMB", INT(s.m_nCompareMaxFileMB) },
			{ "ImageDefaultZoom", INT(s.m_nImageDefaultZoom) },
			{ "ImageRememberZoom", INT(s.m_bImageRememberZoom) },
			{ "ImageSortOrder", INT(s.m_nImageSortOrder) },
			{ "ImageSortDescending", INT(s.m_bImageSortDescending) },
			{ "ImageMouseWheel", INT(s.m_nImageMouseWheel) },
			{ "ImageBackground", INT(s.m_nImageBackground) },
			{ "ImageBackgroundColor", INT(s.m_crImageBackground) },
			{ "ImageCheckerboard", INT(s.m_bImageCheckerboard) },
			{ "ImageShowFilmstrip", INT(s.m_bImageShowFilmstrip) },
			{ "ImageThumbnailSize", INT(s.m_nImageThumbnailSize) },
			{ "ImageShowInfoPanel", INT(s.m_bImageShowInfoPanel) },
			{ "ImageShowZoomText", INT(s.m_bImageShowZoomText) },
			{ "ImageScalingQuality", INT(s.m_nImageScalingQuality) },
			{ "ImageShowPixels", INT(s.m_bImageShowPixels) },
			{ "ImageSlideshowInterval", INT(s.m_nImageSlideshowInterval) },
			{ "ImageSlideshowRandom", INT(s.m_bImageSlideshowRandom) },
			{ "ImageSlideshowLoop", INT(s.m_bImageSlideshowLoop) },
			{ "ImageSlideshowFullscreen", INT(s.m_bImageSlideshowFullscreen) },
			{ "ImageDefaultSaveFormat", INT(s.m_nImageDefaultSaveFormat) },
			{ "ImageJpegQuality", INT(s.m_nImageJpegQuality) },
			{ "ImagePreserveMetadata", INT(s.m_bImagePreserveMetadata) },
			{ "ImageConfirmDelete", INT(s.m_bImageConfirmDelete) },
			{ "ImagePreferRecycleBin", INT(s.m_bImagePreferRecycleBin) },
			{ "ImageAutoReload", INT(s.m_bImageAutoReload) },
			{ "OutputLevelFilter", INT(s.m_nOutputLevelFilter) },
			{ "OutputShowTime", INT(s.m_bOutputShowTime) },
			{ "OutputShowComponent", INT(s.m_bOutputShowComponent) },
			{ "OutputShowThread", INT(s.m_bOutputShowThread) },
			{ "OutputAutoScroll", INT(s.m_bOutputAutoScroll) },
			{ "AutoSaveFileWhenCloseApp", INT(s.m_bAutoSaveFileWhenCloseApp) },
			{ "ImageBackupBeforeOverwrite", INT(s.m_bImageBackupBeforeOverwrite) },
			{ "SnapshotIntervalSeconds", INT(s.m_nSnapshotIntervalSeconds) },
			{ "CheckFileSizeBeforeOpen", INT(s.m_bCheckFileSizeBeforeOpen) },
			{ "LargeFileThresholdMB", INT(s.m_nLargeFileThresholdMB) },
			{ "MaxMultipleSelections", INT(s.m_nMaxMultipleSelections) },
			{ "PdfPrefetch", INT(s.m_bPdfPrefetch) },
			{ "PdfPageCacheMB", INT(s.m_nPdfPageCacheMB) },
			{ "PdfThumbnailCacheMB", INT(s.m_nPdfThumbnailCacheMB) },
			{ "ImagePrefetch", INT(s.m_bImagePrefetch) },
			{ "ImageMaxDecodeMB", INT(s.m_nImageMaxDecodeMB) },
			{ "ImageCacheMB", INT(s.m_nImageCacheMB) },
			{ "ImageThumbnailCacheMB", INT(s.m_nImageThumbnailCacheMB) },
			{ "ImageUndoMemoryMB", INT(s.m_nImageUndoMemoryMB) },
			{ "UseInstallPathAsAppDataPath", INT(s.m_bUseInstallPathAsAppDataPath) },
			{ "LogToFile", INT(s.m_bLogToFile) },
			{ "LogFileLevel", INT(s.m_nLogFileLevel) },
			{ "LogDirectory", TEXT_(s.m_strLogDirectory) },
			{ "LogFileMB", INT(s.m_nLogFileMB) },
			{ "LogFileCount", INT(s.m_nLogFileCount) },
			{ "LogRetentionDays", INT(s.m_nLogRetentionDays) },
			{ "LogHistoryRecords", INT(s.m_nLogHistoryRecords) },
			{ "LogDebug", INT(s.m_bLogDebug) },
			{ "LogTrace", INT(s.m_bLogTrace) },
			{ "LogRedactPaths", INT(s.m_bLogRedactPaths) },
			{ "CrashCaptureEnabled", INT(s.m_bCrashCaptureEnabled) },
			{ "CrashShowWarning", INT(s.m_bCrashShowWarning) },
			{ "CrashNotifyUnreviewed", INT(s.m_bCrashNotifyUnreviewed) },
			{ "CrashIncludeAnnotations", INT(s.m_bCrashIncludeAnnotations) },
			{ "CrashMaxReports", INT(s.m_nCrashMaxReports) },
			{ "CrashRetentionDays", INT(s.m_nCrashRetentionDays) },
			{ "CrashMaxStorageMB", INT(s.m_nCrashMaxStorageMB) },
		};
		ASSERT(bindings.size() == Settings::Schema().size()); // every setting of the schema has a variable
		return bindings;
	}

	CString SettingsFilePath()
	{
		return PathUtils::GetVinaTextAppDataPath() + _T("vinatext-app-settings.json");
	}
}

Settings::Values CAppSettings::GetValues() const
{
	Settings::Values values;
	for (const auto& b : Bindings())
	{
		std::wstring text;
		switch (b.second.kind)
		{
		case Binding::KIND_INT: text = std::to_wstring(*static_cast<int*>(b.second.p)); break;
		case Binding::KIND_COLOR: text = Settings::FormatColor(Settings::Type::Color, static_cast<unsigned long>(*static_cast<int*>(b.second.p))); break;
		case Binding::KIND_DOUBLE: { CString s; s.Format(_T("%.10g"), *static_cast<double*>(b.second.p)); text = s; break; }
		case Binding::KIND_TEXT: text = *static_cast<CString*>(b.second.p); break;
		}
		const Settings::Def* pDef = Settings::Find(b.first);
		std::wstring canonical, error;
		values[b.first] = pDef && Settings::Validate(*pDef, text, canonical, error) ? canonical : text;
	}
	return values;
}

void CAppSettings::SetValues(const Settings::Values& values)
{
	for (const auto& v : values)
	{
		const Settings::Def* pDef = Settings::Find(v.first);
		const auto b = Bindings().find(v.first);
		std::wstring text, error;
		if (!pDef || b == Bindings().end() || !Settings::Validate(*pDef, v.second, text, error)) continue; // only valid values reach the application
		switch (b->second.kind)
		{
		case Binding::KIND_INT: *static_cast<int*>(b->second.p) = _wtoi(text.c_str()); break;
		case Binding::KIND_COLOR: { unsigned long c = 0; if (Settings::ParseColor(text, c)) *static_cast<int*>(b->second.p) = static_cast<int>(c); break; }
		case Binding::KIND_DOUBLE: *static_cast<double*>(b->second.p) = _wtof(text.c_str()); break;
		case Binding::KIND_TEXT: *static_cast<CString*>(b->second.p) = text.c_str(); break;
		}
	}
	m_BinaryFileExtensionList.RemoveAll();
	AppUtils::SplitCString(m_strBinaryFileExtensionList, CSTRING_SPACE, m_BinaryFileExtensionList);
}

void CAppSettings::ResetAllSettings()
{
	SetValues(Settings::Defaults());
	m_DocIDBuffer.clear();
}

BOOL CAppSettings::SaveValues(const Settings::Values& values, DWORD& dwError)
{
	dwError = 0;
	const CString strPath = SettingsFilePath();
	const std::string text = Settings::Serialize(values, m_UnknownSettings);
	std::string old;
	DWORD dwRead = 0;
	if (Settings::ReadTextFile(std::wstring(strPath), old, dwRead) && old == text) return TRUE; // nothing to write
	if (m_bSettingsNeedMigrationBackup)
	{
		// first save of a file of an older version: keep the original
		CString strBackup;
		strBackup.Format(_T("%s.v%d.bak"), strPath.GetString(), (std::max)(1, m_nLoadedSettingsVersion));
		if (!::CopyFile(strPath, strBackup, FALSE) && PathFileExists(strPath)) { dwError = ::GetLastError(); return FALSE; }
		m_bSettingsNeedMigrationBackup = FALSE;
	}
	if (!Settings::WriteTextFile(std::wstring(strPath), text, true, dwError))
	{
		Log::Writef(Log::Level::Error, Log::Component::Settings, _T("Unable to save the settings to %s (error %u)."), strPath.GetString(), dwError);
		return FALSE;
	}
	return TRUE;
}

BOOL CAppSettings::SaveSettingData()
{
	DWORD dwError = 0;
	return SaveValues(GetValues(), dwError);
}

BOOL CAppSettings::LoadSettingData()
{
	const CString strPath = SettingsFilePath();
	m_bSettingsLoadStarted = TRUE;
	ResetAllSettings(); // settings missing in the file get their defaults
	if (!PathFileExists(strPath)) return FALSE;

	std::string text;
	DWORD dwError = 0;
	std::wstring error;
	Settings::Document doc;
	const bool bRead = Settings::ReadTextFile(std::wstring(strPath), text, dwError);
	if (!bRead || Settings::Parse(text, doc, error) != Settings::ParseResult::Ok)
	{
		if (!bRead) error = Msg::SystemErrorText(dwError);
		// keep the damaged file for the user, then use the previous version
		if (bRead) ::CopyFile(strPath, strPath + _T(".damaged"), FALSE);
		DWORD dwBackup = 0;
		std::wstring backupError;
		const bool bBackup = Settings::ReadTextFile(std::wstring(strPath) + L".bak", text, dwBackup)
			&& Settings::Parse(text, doc, backupError) == Settings::ParseResult::Ok;
		Msg::Show(bBackup ? "Settings.File.Recovered" : "Settings.File.Invalid", { { L"file", strPath }, { L"error", error } });
		if (!bBackup) return FALSE;
	}
	m_UnknownSettings = doc.unknown;
	m_bSettingsNeedMigrationBackup = doc.version < Settings::FILE_VERSION;
	for (const Settings::Issue& issue : doc.issues)
	{
		Log::Writef(Log::Level::Warning, Log::Component::Settings, _T("A setting has an invalid value and its default is used: %s"), issue.text.c_str());
	}
	if (!doc.values.count("IconSettingsVersion")) m_nIconSettingsVersion = 0;
	if (!doc.values.count("ThemeSettingsVersion")) m_nThemeSettingsVersion = 0;
	m_nLoadedSettingsVersion = doc.version;
	SetValues(doc.values);

	// one time migration (1.17): "Hide hidden and temporary files" became a choice per file and folder attribute
	// (the File Explorer options of the Settings menu moved to the Settings Center)
	const auto hideAll = m_UnknownSettings.find("HideAllTargetFileSystem");
	if (hideAll != m_UnknownSettings.end())
	{
		if (hideAll->second == "1" && !doc.values.count("ExplorerHideFileHidden"))
		{
			m_bExplorerHideFileHidden = m_bExplorerHideFileTemporary = TRUE;
			m_bExplorerHideFolderHidden = m_bExplorerHideFolderTemporary = TRUE;
		}
		m_UnknownSettings.erase(hideAll);
		m_bSettingsNeedMigrationBackup = TRUE; // the first save keeps the file as it was
		Log::Write(Log::Level::Info, Log::Component::Settings, _T("\"Hide hidden and temporary files\" was replaced by the File Explorer: Hide files and Hide folders settings."));
	}

	// one time migration (1.17): the tracking bar (match marks at the right edge of the editor) was replaced by the
	// minimap; its setting is dropped
	if (m_UnknownSettings.erase("ShowTrackingBar"))
	{
		m_bSettingsNeedMigrationBackup = TRUE; // the first save keeps the file as it was
		Log::Write(Log::Level::Info, Log::Component::Settings, _T("The tracking bar setting was removed: the minimap replaces the tracking bar."));
	}

	// one time migration (1.17): the old background color becomes a theme choice; the editor keeps its colors
	if (m_nThemeSettingsVersion < 1)
	{
		const COLORREF old = static_cast<COLORREF>(m_AppThemeColor);
		if (old == RGB(39, 40, 34)) { m_nThemeMode = 1; m_strDarkTheme = _T("vinatext-dark"); }
		else if (old == RGB(39, 50, 50)) { m_nThemeMode = 1; m_strDarkTheme = _T("vinatext-sierra-blue"); }
		else m_nThemeMode = 0;
		m_nThemeSettingsVersion = 1;
		m_bSettingsNeedMigrationBackup = TRUE; // the first save keeps the file as it was
		Log::Writef(Log::Level::Info, Log::Component::Settings, _T("The theme setting was migrated: %s mode."), m_nThemeMode ? _T("dark") : _T("light"));
	}

	if (m_nIconSettingsVersion < 1) m_nIconSettingsVersion = 1;

	// one time migration (1.17): the Application theme setting was removed; the look is always Modern Flat (Fluent)
	const auto look = m_UnknownSettings.find("ApplicationThemeLook");
	if (look != m_UnknownSettings.end())
	{
		if (look->second != "8")
			Log::Write(Log::Level::Info, Log::Component::Settings, _T("The Application theme setting was removed: the look is now always Modern Flat (Fluent)."));
		m_UnknownSettings.erase(look);
		m_bSettingsNeedMigrationBackup = TRUE; // the first save keeps the file as it was
	}
	return TRUE;
}

BOOL CAppSettings::SaveRecentEditorCaretData()
{
	CString strJsonFilePath = PathUtils::GetVinaTextAppDataPath() + _T("recent-file-data.json");
	JSonWriter jsonWriter(strJsonFilePath, "VinaText Editor File State Data");
	jsonWriter.AddRecentEditorInfo("EditorFileStateData", m_RecentEditorCaretInfo);
	jsonWriter.SaveFile();
	return TRUE;
}

BOOL CAppSettings::LoadRecentEditorCaretData()
{
	CString strJsonFilePath = PathUtils::GetVinaTextAppDataPath() + _T("recent-file-data.json");
	if (!PathFileExists(strJsonFilePath))
	{
		return FALSE;
	}
	JSonReader jsonReader(strJsonFilePath, "VinaText Editor File State Data");
	if (!jsonReader.LoadFile()) return FALSE;
	jsonReader.ReadRecentEditorInfo("EditorFileStateData", m_RecentEditorCaretInfo);
	return TRUE;
}

// Untitled documents are numbered with the smallest free number (untitled 1, 2, 3...). Each document keeps its
// number (CEditorDoc) and gives it back when it is closed or saved to a file.
int CAppSettings::AcquireUntitledNumber(int nPreferred/* = 0*/)
{
	if (nPreferred > 0 && m_DocIDBuffer.insert(nPreferred).second) return nPreferred;
	int nNumber = 1;
	while (m_DocIDBuffer.find(nNumber) != m_DocIDBuffer.end()) ++nNumber;
	m_DocIDBuffer.insert(nNumber);
	return nNumber;
}

void CAppSettings::ReleaseUntitledNumber(int nNumber)
{
	m_DocIDBuffer.erase(nNumber);
}

CString CAppSettings::UntitledTitle(int nNumber)
{
	return AfxCStringFormat(_T(" untitled %d"), nNumber);
}

void CAppSettings::ResetEditorCaretInfo()
{
	m_RecentEditorCaretInfo.clear();
}

void CAppSettings::ResetWindowPlacements()
{
	m_bResetWindowPlacements = TRUE;
}

BOOL CAppSettings::ShouldResetWindowPlacements() const
{
	return m_bResetWindowPlacements;
}

void CAppSettings::SaveRecentEditorCaretInfo(const CString& strPathName)
{
	CEditorDoc* pDoc = dynamic_cast<CEditorDoc*>(AppUtils::GetExistedDocument(strPathName));
	if (!pDoc) return;
	CEditorView* pView = pDoc->GetEditorView();
	if (!pView) return;
	CEditorCtrl* pEditor = pView->GetEditorCtrl();
	if (!pEditor) return;
	RecentEditorInfo data;
	data._nCurrentPosition = pEditor->GetCurrentPosition();
	data._nFirstVisibleLine = pEditor->GetFirstVisibleLine();
	data._nWrapMode = static_cast<int>(pEditor->IsEditorInWrapMode());
	if (data._nCurrentPosition != 0 || data._nFirstVisibleLine != 0 || data._nWrapMode != 0)
	{
		m_RecentEditorCaretInfo[AppUtils::CStringToStd(strPathName)] = data;
	}
}

RecentEditorInfo CAppSettings::GetRecentEditorCaretInfo(const CString& strPathName)
{
	const auto found = m_RecentEditorCaretInfo.find(AppUtils::CStringToStd(strPathName));
	if (found != m_RecentEditorCaretInfo.end())
	{
		return found->second;
	}
	return RecentEditorInfo();
}