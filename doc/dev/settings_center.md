# Settings Center

Open it with **Settings > Settings Center...**. Nothing in VinaText changes until you choose Apply or OK.

## How it works

| Part | File | Job |
|---|---|---|
| Table of settings | `src/SettingsSchema.h/.cpp` | The only place that defines a setting: identifier, type, default, range, texts. Checks values, reads and writes files, searches. No windows. |
| Variables | `src/AppSettings.h/.cpp` | `Bindings()` connects each identifier to the variable the rest of the program uses. |
| Window | `src/SettingsCenterDlg.h/.cpp` | Builds its pages from the table. Works on a copy of the values. |
| Opening, theme change | `src/MainFrm.cpp` | `ShowSettingsCenter`, `ApplyApplicationLook`. |
| Tests | `tests/settings/run.py` | Tests of the table and of the files. |

**Adding a setting:** add a line to the table in `SettingsSchema.cpp` and a line to `Bindings()` in `AppSettings.cpp`, then run `python tools/settings/make_doc.py`. Debug builds report a setting without a variable.

**Apply:** check all changed values, write the file, then change the running program. If the file cannot be written, nothing changes and the changes stay in the window.

## Old settings window: what was wrong

- Defaults were kept in three places that did not agree.
- The file was written only when VinaText closed, yet "Settings saved" was shown earlier. A failed write was never noticed.
- A missing text or color in the file became empty or black. Most numbers were not checked.
- A damaged file could stop VinaText.
- Cancel did not undo everything, and Reset could not be cancelled.
- Two switches did nothing: detecting outside changes and remembering bookmarks. Both work now.
- Several settings had no place in the window.

## Where the old pages went

| Old page | New place |
|---|---|
| General | General, Files and Encoding, Search and Navigation, Workspace, Backup and Recovery, Viewers and Tools, Advanced |
| Editor | Text Editor, Appearance, Search and Navigation |
| Programming | Text Editor, Appearance (folding), Languages and Syntax |
| Explorer | Workspace |
| Icons & Toolbars | Appearance > Icons and toolbars |
| Image Viewer | Viewers and Tools, Performance, Backup and Recovery |
| Notifications & Diagnostics | General > Notifications, Viewers and Tools > Output panel, Advanced |
| Theme, tab color (window itself) | Appearance |
| Reset | Restore Defaults button; Advanced > Reset everything |
| Settings file only | PDF viewer, large file size, cursors and other settings now have a place |

## Settings file

`AppData/vinatext-app-settings.json` keeps its name and format. New: `SettingsVersion`.

- Before the first save of an old file it is copied to `.v1.bak`. Later saves keep the previous version as `.bak`.
- Settings that this version does not know stay in the file.
- A missing or invalid value gets its default (invalid values are logged).
- A damaged file is copied to `.damaged` and the `.bak` file is used.
- An export leaves out paths of this computer and program state. An import shows the changes first.

## All settings

<!-- inventory -->
| Setting | Identifier | Variable | Type | Default | Range or choices | Category > Section | Takes effect |
|---|---|---|---|---|---|---|---|
| Warn when a file does not exist | `WarningForFileNotExist` | `m_bWarningForFileNotExist` | Bool | 1 |  | General > Messages | at once |
| Show information notifications | `NotifyInformation` | `m_bNotifyInformation` | Bool | 1 |  | General > Notifications | at once |
| Show success notifications | `NotifySuccess` | `m_bNotifySuccess` | Bool | 1 |  | General > Notifications | at once |
| Display time (seconds) | `NotificationSeconds` | `m_nNotificationSeconds` | Int | 6 | 2 to 60 | General > Notifications | at once |
| Maximum visible notifications | `NotificationMax` | `m_nNotificationMax` | Int | 3 | 1 to 10 | General > Notifications | at once |
| Group repeated notifications | `NotificationGroup` | `m_bNotificationGroup` | Bool | 1 |  | General > Notifications | at once |
| Recently closed files to remember | `RecentFileLimit` | `m_nRecentFileLimit` | Int | 16 | 1 to 16 | General > Recent files | at once |
| Add host applications to the recent list | `AddHostPathToRecentList` | `m_bAddHostPathToRecentList` | Bool | 1 |  | General > Recent files | at once |
| Open file dialogs in a fixed folder | `UseInitialFilePickerPath` | `m_bUseInitialFilePickerPath` | Bool | 0 |  | General > Default folder | at once |
| Default folder | `InitialFilePickerPath` | `m_strInitialFilePickerPath` | Folder | C:\ |  | General > Default folder | at once |
| Display language | `DisplayLanguage` | `m_strApplicationLanguage` | Enum | en-US | en-US, vi-VN, zh-CN, ja-JP, ko-KR, es-ES, fr-FR, de-DE, ru-RU | Language > Application language | at once |
| Font family | `EditorFontName` | `m_EditorFontSetting` | Font | Courier New |  | Text Editor > Font | at once |
| Font size | `EditorFontPointSize` | `m_EditorFontSetting` | Int | 12 | 4 to 72 | Text Editor > Font | at once |
| Bold | `EditorFontIsBold` | `m_EditorFontSetting` | Bool | 0 |  | Text Editor > Font | at once |
| Italic | `EditorFontIsStalic` | `m_EditorFontSetting` | Bool | 0 |  | Text Editor > Font | at once |
| Underline | `EditorFontIsUnderline` | `m_EditorFontSetting` | Bool | 0 |  | Text Editor > Font | at once |
| Font color | `EditorFontColor` | `m_EditorFontSetting` | Color | RGB(0,0,0) |  | (no effect in this version, not shown) |  |
| Space above lines | `LineSpaceAbove` | `m_nLineSpaceAbove` | Int | 0 | 0 to 50 | Text Editor > Font | at once |
| Space below lines | `LineSpaceBelow` | `m_nLineSpaceBelow` | Int | 0 | 0 to 50 | Text Editor > Font | at once |
| Frame the current line | `DrawCaretLineFrame` | `m_bDrawCaretLineFrame` | Bool | 1 |  | Text Editor > Display | at once |
| Highlight web links | `EnableUrlHighlight` | `m_bEnableUrlHighlight` | Bool | 1 |  | Text Editor > Display | at once |
| Long line marker column | `LongLineColumnLimitation` | `m_nLongLineMaximum` | Int | 80 | 1 to 2000 | Text Editor > Display | at once |
| Occurrence highlight style | `IndicatorStyle` | `m_IndicatorStyle` | Enum | 1 | Outlined box, Filled box | Text Editor > Display | at once |
| Highlight occurrences on | `RenderIndicatorAction` | `m_RenderIndicatorAction` | Enum | 1 | Single click, Double click | Text Editor > Display | at once |
| Show the minimap | `MinimapEnabled` | `m_bMinimapEnabled` | Bool | 1 |  | Text Editor > Minimap | at once |
| Position | `MinimapSide` | `m_nMinimapSide` | Enum | 0 | Right, Left | Text Editor > Minimap | at once |
| Draw text as | `MinimapRenderMode` | `m_nMinimapRenderMode` | Enum | 0 | Characters, Blocks | Text Editor > Minimap | at once |
| Size | `MinimapSizeMode` | `m_nMinimapSizeMode` | Enum | 0 | Proportional, Fit, Fill | Text Editor > Minimap | at once |
| Scale | `MinimapScale` | `m_nMinimapScale` | Int | 1 | 1 to 3 | Text Editor > Minimap | at once |
| Most columns shown | `MinimapMaxColumns` | `m_nMinimapMaxColumns` | Int | 120 | 20 to 400 | Text Editor > Minimap | at once |
| Show the visible area | `MinimapViewportVisibility` | `m_nMinimapViewportVisibility` | Enum | 0 | Always, Only with the mouse over the minimap | Text Editor > Minimap: Visible area | at once |
| Shade strength (%) | `MinimapViewportOpacity` | `m_nMinimapViewportOpacity` | Int | 18 | 5 to 80 | Text Editor > Minimap: Visible area | at once |
| Draw a border around it | `MinimapViewportBorder` | `m_bMinimapViewportBorder` | Bool | 0 |  | Text Editor > Minimap: Visible area | at once |
| Clicking the minimap | `MinimapClickAction` | `m_nMinimapClickAction` | Enum | 0 | Shows that line in the middle, Scrolls one page toward it | Text Editor > Minimap: Visible area | at once |
| Show the line number under the mouse | `MinimapShowHoverLine` | `m_bMinimapShowHoverLine` | Bool | 1 |  | Text Editor > Minimap: Visible area | at once |
| Search matches | `MinimapShowSearch` | `m_bMinimapShowSearch` | Bool | 1 |  | Text Editor > Minimap: Markers | at once |
| Bookmarks | `MinimapShowBookmarks` | `m_bMinimapShowBookmarks` | Bool | 1 |  | Text Editor > Minimap: Markers | at once |
| Changed lines | `MinimapShowModified` | `m_bMinimapShowModified` | Bool | 1 |  | Text Editor > Minimap: Markers | at once |
| Spelling mistakes | `MinimapShowDiagnostics` | `m_bMinimapShowDiagnostics` | Bool | 1 |  | Text Editor > Minimap: Markers | at once |
| Line between the text and the minimap | `MinimapShowSeparator` | `m_bMinimapShowSeparator` | Bool | 1 |  | Text Editor > Minimap: Colors | at once |
| Use my own colors | `MinimapCustomColors` | `m_bMinimapCustomColors` | Bool | 0 |  | Text Editor > Minimap: Colors | at once |
| Background | `MinimapBackgroundColor` | `m_clrMinimapBackground` | Color | RGB(30,30,30) |  | Text Editor > Minimap: Colors | at once |
| Visible area | `MinimapViewportColor` | `m_clrMinimapViewport` | Color | RGB(121,121,121) |  | Text Editor > Minimap: Colors | at once |
| Visible area border | `MinimapViewportBorderColor` | `m_clrMinimapViewportBorder` | Color | RGB(0,120,212) |  | Text Editor > Minimap: Colors | at once |
| Separator line | `MinimapSeparatorColor` | `m_clrMinimapSeparator` | Color | RGB(64,64,64) |  | Text Editor > Minimap: Colors | at once |
| Use blocks for long files | `MinimapAutoSimplify` | `m_bMinimapAutoSimplify` | Bool | 1 |  | Text Editor > Minimap: Large files | at once |
| Long file (lines) | `MinimapBlockModeLines` | `m_nMinimapBlockModeLines` | Int | 100000 | 1000 to 100000000 | Text Editor > Minimap: Large files | at once |
| Hide for files larger than (MB) | `MinimapDisableAboveMB` | `m_nMinimapDisableAboveMB` | Int | 0 | 0 to 100000 | Text Editor > Minimap: Large files | at once |
| Blinking cursor | `EnableCaretBlink` | `m_bEnableCaretBlink` | Bool | 0 |  | Text Editor > Cursor | at once |
| Multiple cursors | `EnableMultipleCursor` | `m_bEnableMultipleCursor` | Bool | 1 |  | Text Editor > Cursor | at once |
| Add a cursor with | `MultiCursorCtrlClick` | `m_bMultiCursorCtrlClick` | Enum | 0 | Alt+Click, Ctrl+Click | Text Editor > Cursor | at once |
| Column selection mode | `ColumnSelectionMode` | `m_bColumnSelectionMode` | Bool | 0 |  | Text Editor > Cursor | at once |
| Match case when selecting occurrences | `OccurrenceSelectionMatchCase` | `m_bOccurrenceSelectionMatchCase` | Bool | 1 |  | Text Editor > Cursor | at once |
| Paste one line at each cursor | `MultiCursorPasteSpread` | `m_bMultiCursorPasteSpread` | Bool | 1 |  | Text Editor > Cursor | at once |
| Suggest while typing | `EnableAutoComplete` | `m_bEnableAutoComplete` | Bool | 0 |  | Text Editor > Autocomplete | at once |
| Ignore case | `AutoCompleteIgnoreCase` | `m_bAutoCompleteIgnoreCase` | Bool | 1 |  | Text Editor > Autocomplete | at once |
| Ignore numbers | `AutoCompleteIgnoreNumbers` | `m_bAutoCompleteIgnoreNumbers` | Bool | 1 |  | Text Editor > Autocomplete | at once |
| Automatic indentation | `EnableProcessIndentationTab` | `m_bEnableProcessIndentationTab` | Bool | 1 |  | Text Editor > Indentation | at once |
| Use my indentation for every file | `UseCustomEditorTabSettings` | `m_bUseUserIndentationSettings` | Bool | 0 |  | Text Editor > Indentation | at once |
| Indent with | `EditorTabSpace` | `m_editorIndentationType` | Enum | 1 | Tabs, Spaces | Text Editor > Indentation | at once |
| Indentation width | `EditorTabWidth` | `m_nEditorIndentationWidth` | Int | 4 | 1 to 32 | Text Editor > Indentation | at once |
| Page width for alignment | `PageAlignmentWidth` | `m_nPageAlignmentWidth` | Int | 78 | 10 to 1000 | Text Editor > Alignment | at once |
| Synchronize scrolling | `EnableSynchronizeScrolling` | `m_bEnableSynchronizeScrolling` | Bool | 0 |  | Text Editor > Scrolling | at once |
| Cursor color | `CaretBlinkColor` | `m_CaretBlinkColor` | Color | RGB(235,245,0) |  | (no effect in this version, not shown) |  |
| Occurrence highlight color | `IndicatorColor` | `m_IndicatorColor` | Color | RGB(20,135,226) |  | (no effect in this version, not shown) |  |
| Show and hide the folding margin | `EnableShowHideFoldingMargin` | `m_bEnableShowHideFoldingMargin` | Bool | 0 |  | (no effect in this version, not shown) |  |
| Spell checking language | `LanguageSpellCheck` | `m_strLanguageSpellCheck` | Enum | en-US | found at run time | Text Editor > Spelling | at once |
| Zoom | `EditorZoomFactor` | `m_nEditorZoomFactor` | Int | 0 | -50 to 100 | (state, not shown) |  |
| Background color | `ApplicationThemeColor` | `m_AppThemeColor` | Color | RGB(255,255,255) |  | (state, not shown) |  |
| Color mode | `ThemeMode` | `m_nThemeMode` | Enum | 0 | Light, Dark, Same as Windows | Appearance > Theme | at once |
| Light theme | `LightTheme` | `m_strLightTheme` | Enum | vinatext-light | found at run time | Appearance > Theme | at once |
| Dark theme | `DarkTheme` | `m_strDarkTheme` | Enum | vinatext-dark | found at run time | Appearance > Theme | at once |
| Use my accent color | `CustomAccentColor` | `m_bCustomAccentColor` | Bool | 0 |  | Appearance > Theme | at once |
| Accent color | `AccentColor` | `m_clrAccentColor` | Color | RGB(0,120,212) |  | Appearance > Theme | at once |
| Editor colors follow the theme | `SyncSyntaxTheme` | `m_bSyncSyntaxTheme` | Bool | 1 |  | Appearance > Theme | at once |
| Editor color scheme | `SyntaxThemeId` | `m_strSyntaxThemeId` | Enum | (empty) | found at run time | Appearance > Theme | at once |
| Theme settings version | `ThemeSettingsVersion` | `m_nThemeSettingsVersion` | Int | 1 | 0 to 100 | (state, not shown) |  |
| Active tab color | `ActiveTabColor` | `m_ActiveTabColor` | Enum | RGB(230,230,230) | Gray, Green, Yellow | Appearance > Document tabs | at once |
| Icon style | `IconTheme` | `m_strIconTheme` | Enum | fluent-regular | found at run time | Appearance > Icons and toolbars | at once |
| File icons | `FileIconMode` | `m_nFileIconMode` | Enum | 0 | Material (color), Single color, Windows system icons, None | Appearance > Icons and toolbars | at once |
| Toolbar icon size | `ToolbarIconSize` | `m_nToolbarIconSize` | Enum | 16 | Small (16 px), Medium (20 px), Large (24 px) | Appearance > Icons and toolbars | at once |
| Show toolbar tooltips | `ShowToolbarTooltips` | `m_bShowToolbarTooltips` | Bool | 1 |  | Appearance > Icons and toolbars | at once |
| Use my icon color | `CustomIconColor` | `m_bCustomIconColor` | Bool | 0 |  | Appearance > Icons and toolbars | at once |
| Icon color | `IconColor` | `m_clrIconColor` | ColorInt | 2368548 |  | Appearance > Icons and toolbars | at once |
| Folding symbols | `FolderMarginStyle` | `m_FolderMarginStyle` | Enum | 3 | Arrows, Plus and minus, Circles, Boxes | Appearance > Folding margin | at once |
| Highlight the current fold | `EnableHightLightFolder` | `m_bEnableHightLightFolder` | Bool | 1 |  | Appearance > Folding margin | at once |
| Underline folded blocks | `DrawFoldingLineUnderLineStyle` | `m_bDrawFoldingLineUnderLineStyle` | Bool | 0 |  | Appearance > Folding margin | at once |
| Classic folding margin | `UseFolderMarginClassic` | `m_bUseFolderMarginClassic` | Bool | 0 |  | Appearance > Folding margin | at once |
| Icon settings version | `IconSettingsVersion` | `m_nIconSettingsVersion` | Int | 1 | 0 to 100 | (state, not shown) |  |
| Use the old syntax highlighting | `UseLegacySyntaxEngine` | `m_bUseLegacySyntaxEngine` | Bool | 0 |  | Languages and Syntax > Compatibility | at once |
| Recent languages | `RecentLanguages` | `m_strRecentLanguages` | Text | (empty) |  | (state, not shown) |  |
| Default line endings | `DefaultFileEOL` | `m_DefaultFileEOL` | Enum | 0 | Windows (CR LF), Unix (LF), Macintosh (CR) | Files and Encoding > New files | at once |
| Detect the encoding | `EnableAutoDetectCodePage` | `m_bEnableAutoDetectCodePage` | Bool | 1 |  | Files and Encoding > Opening | at once |
| Binary file extensions | `BinaryFileExtensionList` | `m_strBinaryFileExtensionList` | Text | tga dds eot swf jar zip pyc pyo exe dll obj o a lib so dylib ncb sdf suo pdb idb .DS_Store class psd db lnk doc docx ppt pptx xlsx o 7z tar ios mdb sqlite xls lib pyd pptm opendb bin |  | Files and Encoding > Opening | at once |
| End files with a new line | `AutoAddNewLineAtTheEOF` | `m_bAutoAddNewLineAtTheEOF` | Bool | 0 |  | Files and Encoding > Saving | at once |
| Detect changes by other programs | `DetectFileChangeFromOutSide` | `m_bDetectFileChangeFromOutSide` | Bool | 1 |  | Files and Encoding > Changes by other programs | at once |
| Show a message for each change | `DisplayMessageBoxForFileChange` | `m_bDisplayMessageBoxForFileChange` | Bool | 0 |  | Files and Encoding > Changes by other programs | at once |
| Search while typing | `EnableAutoSearchWhenTyping` | `m_bEnableAutoSearchWhenTyping` | Bool | 1 |  | Search and Navigation > Find | at once |
| Confirm before replacing in files | `AskBeforeReplaceInFiles` | `m_bAskBeforeReplaceInFiles` | Bool | 1 |  | Search and Navigation > Replace | at once |
| Search history size | `DialogComboboxLimitSave` | `m_nDialogComboboxLimitSave` | Enum | 30 | 10, 20, 30, 40 | Search and Navigation > History | at once |
| Navigate while typing a path | `EnablePathNavigation` | `m_bEnablePathNavigation` | Bool | 1 |  | Search and Navigation > Navigation | at once |
| Remember bookmarks | `SaveDataBookmarkWindow` | `m_bSaveDataBookmarkWindow` | Bool | 1 |  | Search and Navigation > Bookmarks | at once |
| Remember the position in each file | `KeepPreviousEditorState` | `m_bKeepPreviousEditorState` | Bool | 1 |  | Workspace > Documents | at once |
| Show the file in Explorer when switching tabs | `RevealExplorerWhenSwitchFile` | `m_bRevealExplorerWhenSwitchFile` | Bool | 0 |  | Workspace > Document tabs | at once |
| Show the file in Explorer on tab double-click | `RevealExplorerWhenDlbClkFile` | `m_bRevealExplorerWhenDlbClkFile` | Bool | 1 |  | Workspace > Document tabs | at once |
| Preview files | `EnablePreviewFile` | `m_bEnablePreviewFile` | Bool | 0 |  | Workspace > File Explorer | at once |
| Preview size limit (bytes) | `FilePreviewSizeLimit` | `m_nFilePreviewSizeLimit` | Int | 10000000 | 0 to 2000000000 | Workspace > File Explorer | at once |
| Windows Explorer tree style | `UseWin10ExplorerStyle` | `m_bUseWin10ExplorerStyle` | Bool | 0 |  | Workspace > File Explorer | after a restart |
| Folder levels to expand | `ExplorerExpandLimitLevel` | `m_nExplorerExpandLimitLevel` | Int | 50 | 1 to 1000 | Workspace > File Explorer | at once |
| Show details on hover | `ExplorerHoverDetails` | `m_bExplorerHoverDetails` | Bool | 1 |  | Workspace > File Explorer | at once |
| Files to open at once | `ExplorerExpandLimitFileOpen` | `m_nExplorerExpandLimitFileOpen` | Int | 20 | 1 to 1000 | Workspace > File Explorer | at once |
| Open files | `ExplorerAllowOpen` | `m_bExplorerAllowOpen` | Bool | 1 |  | Workspace > File Explorer: Allowed actions | at once |
| Rename | `ExplorerAllowRename` | `m_bExplorerAllowRename` | Bool | 1 |  | Workspace > File Explorer: Allowed actions | at once |
| Create files and folders | `ExplorerAllowCreate` | `m_bExplorerAllowCreate` | Bool | 1 |  | Workspace > File Explorer: Allowed actions | at once |
| Delete | `ExplorerAllowDelete` | `m_bExplorerAllowDelete` | Bool | 1 |  | Workspace > File Explorer: Allowed actions | at once |
| Drag and drop | `ExplorerAllowDragDrop` | `m_bExplorerAllowDragDrop` | Bool | 1 |  | Workspace > File Explorer: Allowed actions | at once |
| Show properties | `ExplorerAllowProperties` | `m_bExplorerAllowProperties` | Bool | 1 |  | Workspace > File Explorer: Allowed actions | at once |
| Files | `ExplorerShowFiles` | `m_bExplorerShowFiles` | Bool | 1 |  | Workspace > File Explorer: Show | at once |
| Root folder | `ExplorerShowRootFolder` | `m_bExplorerShowRootFolder` | Bool | 1 |  | Workspace > File Explorer: Show | at once |
| Mark shared folders | `ExplorerMarkSharedFolders` | `m_bExplorerMarkSharedFolders` | Bool | 1 |  | Workspace > File Explorer: Show | at once |
| Drive labels | `ExplorerShowDriveLabels` | `m_bExplorerShowDriveLabels` | Bool | 1 |  | Workspace > File Explorer: Show | at once |
| Network items | `ExplorerNetworkItems` | `m_nExplorerNetworkItems` | Enum | 0 | All network items, Network shares only, Network printers only | Workspace > File Explorer: Show | at once |
| Desktop | `ExplorerShowDesktop` | `m_bExplorerShowDesktop` | Bool | 1 |  | Workspace > File Explorer: Top-level items | at once |
| This PC (drives) | `ExplorerShowMyComputer` | `m_bExplorerShowMyComputer` | Bool | 1 |  | Workspace > File Explorer: Top-level items | at once |
| Documents | `ExplorerShowMyDocuments` | `m_bExplorerShowMyDocuments` | Bool | 1 |  | Workspace > File Explorer: Top-level items | at once |
| Your user folder | `ExplorerShowUserFolder` | `m_bExplorerShowUserFolder` | Bool | 1 |  | Workspace > File Explorer: Top-level items | at once |
| Network | `ExplorerShowNetwork` | `m_bExplorerShowNetwork` | Bool | 0 |  | Workspace > File Explorer: Top-level items | at once |
| Removable drives | `ExplorerHideRemovableDrives` | `m_bExplorerHideRemovableDrives` | Bool | 0 |  | Workspace > File Explorer: Hide drives | at once |
| Fixed drives | `ExplorerHideFixedDrives` | `m_bExplorerHideFixedDrives` | Bool | 0 |  | Workspace > File Explorer: Hide drives | at once |
| Network drives | `ExplorerHideNetworkDrives` | `m_bExplorerHideNetworkDrives` | Bool | 0 |  | Workspace > File Explorer: Hide drives | at once |
| CD and DVD drives | `ExplorerHideCDDrives` | `m_bExplorerHideCDDrives` | Bool | 1 |  | Workspace > File Explorer: Hide drives | at once |
| RAM disks | `ExplorerHideRAMDisks` | `m_bExplorerHideRAMDisks` | Bool | 0 |  | Workspace > File Explorer: Hide drives | at once |
| Hidden files | `ExplorerHideFileHidden` | `m_bExplorerHideFileHidden` | Bool | 0 |  | Workspace > File Explorer: Hide files | at once |
| System files | `ExplorerHideFileSystem` | `m_bExplorerHideFileSystem` | Bool | 1 |  | Workspace > File Explorer: Hide files | at once |
| Temporary files | `ExplorerHideFileTemporary` | `m_bExplorerHideFileTemporary` | Bool | 0 |  | Workspace > File Explorer: Hide files | at once |
| Offline files | `ExplorerHideFileOffline` | `m_bExplorerHideFileOffline` | Bool | 1 |  | Workspace > File Explorer: Hide files | at once |
| Read-only files | `ExplorerHideFileReadOnly` | `m_bExplorerHideFileReadOnly` | Bool | 0 |  | Workspace > File Explorer: Hide files | at once |
| Ready for archiving files | `ExplorerHideFileArchive` | `m_bExplorerHideFileArchive` | Bool | 0 |  | Workspace > File Explorer: Hide files | at once |
| Compressed files | `ExplorerHideFileCompressed` | `m_bExplorerHideFileCompressed` | Bool | 0 |  | Workspace > File Explorer: Hide files | at once |
| Encrypted files | `ExplorerHideFileEncrypted` | `m_bExplorerHideFileEncrypted` | Bool | 0 |  | Workspace > File Explorer: Hide files | at once |
| Links (reparse points) files | `ExplorerHideFileReparsePoint` | `m_bExplorerHideFileReparsePoint` | Bool | 0 |  | Workspace > File Explorer: Hide files | at once |
| Sparse files | `ExplorerHideFileSparse` | `m_bExplorerHideFileSparse` | Bool | 0 |  | Workspace > File Explorer: Hide files | at once |
| Hidden folders | `ExplorerHideFolderHidden` | `m_bExplorerHideFolderHidden` | Bool | 0 |  | Workspace > File Explorer: Hide folders | at once |
| System folders | `ExplorerHideFolderSystem` | `m_bExplorerHideFolderSystem` | Bool | 1 |  | Workspace > File Explorer: Hide folders | at once |
| Temporary folders | `ExplorerHideFolderTemporary` | `m_bExplorerHideFolderTemporary` | Bool | 0 |  | Workspace > File Explorer: Hide folders | at once |
| Offline folders | `ExplorerHideFolderOffline` | `m_bExplorerHideFolderOffline` | Bool | 1 |  | Workspace > File Explorer: Hide folders | at once |
| Read-only folders | `ExplorerHideFolderReadOnly` | `m_bExplorerHideFolderReadOnly` | Bool | 0 |  | Workspace > File Explorer: Hide folders | at once |
| Ready for archiving folders | `ExplorerHideFolderArchive` | `m_bExplorerHideFolderArchive` | Bool | 0 |  | Workspace > File Explorer: Hide folders | at once |
| Compressed folders | `ExplorerHideFolderCompressed` | `m_bExplorerHideFolderCompressed` | Bool | 0 |  | Workspace > File Explorer: Hide folders | at once |
| Encrypted folders | `ExplorerHideFolderEncrypted` | `m_bExplorerHideFolderEncrypted` | Bool | 0 |  | Workspace > File Explorer: Hide folders | at once |
| Links (reparse points) folders | `ExplorerHideFolderReparsePoint` | `m_bExplorerHideFolderReparsePoint` | Bool | 0 |  | Workspace > File Explorer: Hide folders | at once |
| Sparse folders | `ExplorerHideFolderSparse` | `m_bExplorerHideFolderSparse` | Bool | 0 |  | Workspace > File Explorer: Hide folders | at once |
| Default terminal | `DefaultToolbarTerminal` | `m_DefaultToolbarTerminal` | Enum | 0 | Command Prompt, PowerShell, Windows Subsystem for Linux (WSL) | Viewers and Tools > Terminal | at once |
| Scrollback lines | `TerminalScrollbackLines` | `m_nTerminalScrollbackLines` | Int | 10000 | 0 to 100000 | Viewers and Tools > Terminal | at once |
| Default PDF zoom | `PdfDefaultZoom` | `m_nPdfDefaultZoom` | Enum | 0 | Fit width, Fit page, Actual size | Viewers and Tools > PDF viewer | at once |
| Show the PDF sidebar | `PdfShowSidebar` | `m_bPdfShowSidebar` | Bool | 1 |  | Viewers and Tools > PDF viewer | at once |
| Space between PDF pages | `PdfPageSpacing` | `m_nPdfPageSpacing` | Int | 12 | 0 to 64 | Viewers and Tools > PDF viewer | at once |
| PDF scroll speed | `PdfViewerWheelScrollFactor` | `m_dPdfViewerWheelScrollFactor` | Double | 0.08 | 0.001 to 0.1 | Viewers and Tools > PDF viewer | at once |
| Match case in PDF search | `PdfSearchMatchCase` | `m_bPdfSearchMatchCase` | Bool | 0 |  | Viewers and Tools > PDF viewer | at once |
| Open Word, Excel and PowerPoint files in VinaText | `OfficeOpenInViewer` | `m_bOfficeOpenInViewer` | Bool | 1 |  | Office Viewer > General | at once |
| Largest document to open (MB) | `OfficeMaxFileSizeMB` | `m_nOfficeMaxFileSizeMB` | Int | 256 | 1 to 512 | Office Viewer > General | at once |
| Large document notice (MB) | `OfficeLargeFileMB` | `m_nOfficeLargeFileMB` | Int | 50 | 1 to 512 | Office Viewer > General | at once |
| Memory for slide thumbnails (MB) | `OfficeCacheMB` | `m_nOfficeCacheMB` | Int | 128 | 16 to 1024 | Office Viewer > General | at once |
| Zoom (percent) | `OfficeWordZoom` | `m_nOfficeWordZoom` | Int | 100 | 50 to 300 | Office Viewer > Word documents | at once |
| Zoom (percent) | `OfficeExcelZoom` | `m_nOfficeExcelZoom` | Int | 100 | 50 to 400 | Office Viewer > Excel workbooks | at once |
| Show the formula bar | `OfficeShowFormulaBar` | `m_bOfficeShowFormulaBar` | Bool | 1 |  | Office Viewer > Excel workbooks | at once |
| Show grid lines | `OfficeShowGridLines` | `m_bOfficeShowGridLines` | Bool | 1 |  | Office Viewer > Excel workbooks | at once |
| Show slide thumbnails | `OfficeShowThumbnails` | `m_bOfficeShowThumbnails` | Bool | 1 |  | Office Viewer > PowerPoint presentations | at once |
| Show speaker notes | `OfficeShowNotes` | `m_bOfficeShowNotes` | Bool | 0 |  | Office Viewer > PowerPoint presentations | at once |
| Open ZIP, RAR and 7z files in VinaText | `ArchiveOpenInViewer` | `m_bArchiveOpenInViewer` | Bool | 1 |  | Archive Viewer > General | at once |
| Show the folder tree | `ArchiveShowTree` | `m_bArchiveShowTree` | Bool | 1 |  | Archive Viewer > View | at once |
| Show the preview pane | `ArchiveShowPreview` | `m_bArchiveShowPreview` | Bool | 1 |  | Archive Viewer > View | at once |
| Sort by | `ArchiveSortColumn` | `m_nArchiveSortColumn` | Enum | 0 | Name, Type, Size, Compressed size, Saved, Modified, Attributes, Encrypted, CRC-32 | Archive Viewer > View | at once |
| Sort in descending order | `ArchiveSortDescending` | `m_bArchiveSortDescending` | Bool | 0 |  | Archive Viewer > View | at once |
| Show hidden entries | `ArchiveShowHidden` | `m_bArchiveShowHidden` | Bool | 1 |  | Archive Viewer > View | at once |
| Show the compressed size | `ArchiveShowCompressed` | `m_bArchiveShowCompressed` | Bool | 1 |  | Archive Viewer > View | at once |
| Show how much space is saved | `ArchiveShowRatio` | `m_bArchiveShowRatio` | Bool | 1 |  | Archive Viewer > View | at once |
| Return to the last folder | `ArchiveRestoreFolder` | `m_bArchiveRestoreFolder` | Bool | 1 |  | Archive Viewer > View | at once |
| Largest entry to open (MB) | `ArchiveMaxPreviewMB` | `m_nArchiveMaxPreviewMB` | Int | 64 | 1 to 1024 | Archive Viewer > Limits | at once |
| Largest audio or video entry (MB) | `ArchiveMaxMediaMB` | `m_nArchiveMaxMediaMB` | Int | 1024 | 1 to 8192 | Archive Viewer > Limits | at once |
| Archives inside archives | `ArchiveNestedDepth` | `m_nArchiveNestedDepth` | Int | 3 | 0 to 5 | Archive Viewer > Limits | at once |
| Large archive notice (entries) | `ArchiveLargeEntries` | `m_nArchiveLargeEntries` | Int | 100000 | 0 to 5000000 | Archive Viewer > Limits | at once |
| Memory for recently opened entries (MB) | `ArchiveMemoryCacheMB` | `m_nArchiveMemoryCacheMB` | Int | 128 | 0 to 1024 | Archive Viewer > Temporary data | at once |
| Disk space for recent audio and video (MB) | `ArchiveDiskCacheMB` | `m_nArchiveDiskCacheMB` | Int | 1024 | 0 to 16384 | Archive Viewer > Temporary data | at once |
| Format of blank prompts | `PromptFormat` | `m_nPromptFormat` | Enum | 0 | Markdown, JSON, Plain text | Prompt Studio > Output | at once |
| Ask before copying or exporting a prompt with errors | `PromptConfirmProblems` | `m_bPromptConfirmProblems` | Bool | 1 |  | Prompt Studio > Output | at once |
| Show the preview of the finished prompt | `PromptShowPreview` | `m_bPromptShowPreview` | Bool | 1 |  | Prompt Studio > View | at once |
| Width of the section list (pixels) | `PromptSectionsWidth` | `m_nPromptSectionsWidth` | Int | 230 | 140 to 600 | Prompt Studio > View | at once |
| Width of the preview (pixels) | `PromptPreviewWidth` | `m_nPromptPreviewWidth` | Int | 460 | 140 to 2000 | Prompt Studio > View | at once |
| New prompts: warn above this number of tokens | `PromptMaxTokens` | `m_nPromptMaxTokens` | Int | 100000 | 0 to 10000000 | Prompt Studio > Size and context | at once |
| New prompts: warn above this size (KB) | `PromptMaxKB` | `m_nPromptMaxKB` | Int | 1024 | 0 to 1048576 | Prompt Studio > Size and context | at once |
| Largest context file (MB) | `PromptFileMB` | `m_nPromptFileMB` | Int | 20 | 1 to 200 | Prompt Studio > Size and context | at once |
| New prompts: replace sensitive data in the context | `PromptRedact` | `m_bPromptRedact` | Bool | 0 |  | Prompt Studio > Size and context | at once |
| Update the preview while typing | `MarkdownLivePreview` | `m_bMarkdownLivePreview` | Bool | 1 |  | Markdown > General | at once |
| Update delay (ms) | `MarkdownPreviewDelay` | `m_nMarkdownPreviewDelay` | Int | 250 | 50 to 3000 | Markdown > General | at once |
| Synchronize scrolling | `MarkdownSyncScroll` | `m_bMarkdownSyncScroll` | Bool | 1 |  | Markdown > General | at once |
| Text font | `MarkdownFontFamily` | `m_strMarkdownFontFamily` | Font | Segoe UI |  | Markdown > Appearance | at once |
| Text size (pixels) | `MarkdownFontSize` | `m_nMarkdownFontSize` | Int | 16 | 8 to 48 | Markdown > Appearance | at once |
| Code font | `MarkdownCodeFontFamily` | `m_strMarkdownCodeFontFamily` | Font | Cascadia Mono |  | Markdown > Appearance | at once |
| Code size (pixels) | `MarkdownCodeFontSize` | `m_nMarkdownCodeFontSize` | Int | 14 | 8 to 48 | Markdown > Appearance | at once |
| Line height (percent) | `MarkdownLineHeight` | `m_nMarkdownLineHeight` | Int | 160 | 100 to 300 | Markdown > Appearance | at once |
| Maximum text width (pixels) | `MarkdownMaxWidth` | `m_nMarkdownMaxWidth` | Int | 980 | 0 to 4000 | Markdown > Appearance | at once |
| Tables | `MarkdownTables` | `m_bMarkdownTables` | Bool | 1 |  | Markdown > Rendering | at once |
| Strikethrough | `MarkdownStrikethrough` | `m_bMarkdownStrikethrough` | Bool | 1 |  | Markdown > Rendering | at once |
| Task lists | `MarkdownTaskLists` | `m_bMarkdownTaskLists` | Bool | 1 |  | Markdown > Rendering | at once |
| Link web and email addresses | `MarkdownAutolinks` | `m_bMarkdownAutolinks` | Bool | 1 |  | Markdown > Rendering | at once |
| Alerts | `MarkdownAlerts` | `m_bMarkdownAlerts` | Bool | 1 |  | Markdown > Rendering | at once |
| Highlight code blocks | `MarkdownHighlightCode` | `m_bMarkdownHighlightCode` | Bool | 1 |  | Markdown > Rendering | at once |
| Show HTML written in the document | `MarkdownAllowRawHtml` | `m_bMarkdownAllowRawHtml` | Bool | 0 |  | Markdown > Security | at once |
| Load images from the internet | `MarkdownAllowRemoteImages` | `m_bMarkdownAllowRemoteImages` | Bool | 0 |  | Markdown > Security | at once |
| Local images | `MarkdownLocalResources` | `m_nMarkdownLocalResources` | Enum | 0 | The folder of the document and its subfolders, Any folder on this computer, None | Markdown > Security | at once |
| Default view | `CompareLayout` | `m_nCompareLayout` | Enum | 0 | Side by side, Unified (one pane with - and + lines) | Text Compare > View | at once |
| Unchanged lines | `CompareUnchanged` | `m_nCompareUnchanged` | Enum | 1 | Show all lines, Show changes with context, Show changes only | Text Compare > View | at once |
| Context lines | `CompareContextLines` | `m_nCompareContextLines` | Int | 3 | 0 to 99 | Text Compare > View | at once |
| Show the difference ruler | `CompareOverview` | `m_bCompareOverview` | Bool | 1 |  | Text Compare > View | at once |
| Syntax highlighting | `CompareSyntax` | `m_bCompareSyntax` | Bool | 1 |  | Text Compare > View | at once |
| Compare again when a source changes | `CompareAutoRefresh` | `m_bCompareAutoRefresh` | Bool | 0 |  | Text Compare > View | at once |
| Changes within lines | `CompareInline` | `m_nCompareInline` | Enum | 0 | Changed words, Changed characters, Off (whole lines only) | Text Compare > Comparison | at once |
| Line alignment | `CompareAlgorithm` | `m_nCompareAlgorithm` | Enum | 0 | Patience, then Myers, Myers | Text Compare > Comparison | at once |
| Ignore leading whitespace | `CompareIgnoreLeading` | `m_bCompareIgnoreLeading` | Bool | 0 |  | Text Compare > Default options | at once |
| Ignore trailing whitespace | `CompareIgnoreTrailing` | `m_bCompareIgnoreTrailing` | Bool | 0 |  | Text Compare > Default options | at once |
| Ignore whitespace changes | `CompareIgnoreWsChanges` | `m_bCompareIgnoreWsChanges` | Bool | 0 |  | Text Compare > Default options | at once |
| Ignore all whitespace | `CompareIgnoreAllWs` | `m_bCompareIgnoreAllWs` | Bool | 0 |  | Text Compare > Default options | at once |
| Ignore blank lines | `CompareIgnoreBlank` | `m_bCompareIgnoreBlank` | Bool | 0 |  | Text Compare > Default options | at once |
| Ignore case | `CompareIgnoreCase` | `m_bCompareIgnoreCase` | Bool | 0 |  | Text Compare > Default options | at once |
| Ignore line endings | `CompareIgnoreEol` | `m_bCompareIgnoreEol` | Bool | 0 |  | Text Compare > Default options | at once |
| Largest file to compare (MB) | `CompareMaxFileMB` | `m_nCompareMaxFileMB` | Int | 64 | 1 to 1024 | Text Compare > Limits | at once |
| Default image zoom | `ImageDefaultZoom` | `m_nImageDefaultZoom` | Enum | 0 | Fit window (small images at 100%), Fit window, Actual size (100%) | Viewers and Tools > Image viewer | at once |
| Keep the zoom for the next image | `ImageRememberZoom` | `m_bImageRememberZoom` | Bool | 0 |  | Viewers and Tools > Image viewer | at once |
| Sort images by | `ImageSortOrder` | `m_nImageSortOrder` | Enum | 0 | Name, Date modified, Date created, Size, Type | Viewers and Tools > Image viewer | at once |
| Reverse image order | `ImageSortDescending` | `m_bImageSortDescending` | Bool | 0 |  | Viewers and Tools > Image viewer | at once |
| Mouse wheel in images | `ImageMouseWheel` | `m_nImageMouseWheel` | Enum | 0 | Zoom, Previous or next image | Viewers and Tools > Image viewer | at once |
| Image background | `ImageBackground` | `m_nImageBackground` | Enum | 0 | Theme, Dark, Light, Gray, Custom color | Viewers and Tools > Image viewer | at once |
| Custom image background | `ImageBackgroundColor` | `m_crImageBackground` | ColorInt | 2105376 |  | Viewers and Tools > Image viewer | at once |
| Checkerboard behind transparent images | `ImageCheckerboard` | `m_bImageCheckerboard` | Bool | 1 |  | Viewers and Tools > Image viewer | at once |
| Show the filmstrip | `ImageShowFilmstrip` | `m_bImageShowFilmstrip` | Bool | 1 |  | Viewers and Tools > Image viewer | at once |
| Filmstrip picture size | `ImageThumbnailSize` | `m_nImageThumbnailSize` | Int | 64 | 40 to 160 | Viewers and Tools > Image viewer | at once |
| Show image information | `ImageShowInfoPanel` | `m_bImageShowInfoPanel` | Bool | 0 |  | Viewers and Tools > Image viewer | at once |
| Show the zoom percentage | `ImageShowZoomText` | `m_bImageShowZoomText` | Bool | 1 |  | Viewers and Tools > Image viewer | at once |
| Scaling quality | `ImageScalingQuality` | `m_nImageScalingQuality` | Enum | 0 | High quality, Linear, Nearest neighbor (pixel art) | Viewers and Tools > Image viewer | at once |
| Show pixels from 400% | `ImageShowPixels` | `m_bImageShowPixels` | Bool | 1 |  | Viewers and Tools > Image viewer | at once |
| Slideshow interval (seconds) | `ImageSlideshowInterval` | `m_nImageSlideshowInterval` | Int | 3 | 1 to 60 | Viewers and Tools > Image slideshow | at once |
| Random slideshow order | `ImageSlideshowRandom` | `m_bImageSlideshowRandom` | Bool | 0 |  | Viewers and Tools > Image slideshow | at once |
| Repeat the slideshow | `ImageSlideshowLoop` | `m_bImageSlideshowLoop` | Bool | 1 |  | Viewers and Tools > Image slideshow | at once |
| Full screen slideshow | `ImageSlideshowFullscreen` | `m_bImageSlideshowFullscreen` | Bool | 1 |  | Viewers and Tools > Image slideshow | at once |
| Fallback image format | `ImageDefaultSaveFormat` | `m_nImageDefaultSaveFormat` | Enum | 0 | PNG, JPEG, BMP, TIFF | Viewers and Tools > Image editing | at once |
| JPEG quality | `ImageJpegQuality` | `m_nImageJpegQuality` | Int | 90 | 1 to 100 | Viewers and Tools > Image editing | at once |
| Keep camera information | `ImagePreserveMetadata` | `m_bImagePreserveMetadata` | Bool | 1 |  | Viewers and Tools > Image editing | at once |
| Confirm before deleting an image | `ImageConfirmDelete` | `m_bImageConfirmDelete` | Bool | 1 |  | Viewers and Tools > Image files | at once |
| Delete images to the Recycle Bin | `ImagePreferRecycleBin` | `m_bImagePreferRecycleBin` | Bool | 1 |  | Viewers and Tools > Image files | at once |
| Reload images changed by other programs | `ImageAutoReload` | `m_bImageAutoReload` | Bool | 1 |  | Viewers and Tools > Image files | at once |
| Messages to show | `OutputLevelFilter` | `m_nOutputLevelFilter` | Enum | 2 | All levels, Debug and above, Information and above, Warnings and errors, Errors only, Critical only | Viewers and Tools > Output panel | at once |
| Show the time column | `OutputShowTime` | `m_bOutputShowTime` | Bool | 1 |  | Viewers and Tools > Output panel | at once |
| Show the component column | `OutputShowComponent` | `m_bOutputShowComponent` | Bool | 1 |  | Viewers and Tools > Output panel | at once |
| Show the thread column | `OutputShowThread` | `m_bOutputShowThread` | Bool | 0 |  | Viewers and Tools > Output panel | at once |
| Scroll to new messages | `OutputAutoScroll` | `m_bOutputAutoScroll` | Bool | 1 |  | Viewers and Tools > Output panel | at once |
| Remember unsaved changes when VinaText closes | `AutoSaveFileWhenCloseApp` | `m_bAutoSaveFileWhenCloseApp` | Bool | 1 |  | Backup and Recovery > Closing VinaText | at once |
| Keep a .bak copy before overwriting an image | `ImageBackupBeforeOverwrite` | `m_bImageBackupBeforeOverwrite` | Bool | 0 |  | Backup and Recovery > Images | at once |
| Back up unsaved changes every (seconds) | `SnapshotIntervalSeconds` | `m_nSnapshotIntervalSeconds` | Int | 7 | 0 to 3600 | Backup and Recovery > Closing VinaText | at once |
| Open big files in large file mode | `CheckFileSizeBeforeOpen` | `m_bCheckFileSizeBeforeOpen` | Bool | 1 |  | Performance > Large files | at once |
| Large file size (MB) | `LargeFileThresholdMB` | `m_nLargeFileThresholdMB` | Int | 64 | 1 to 1900 | Performance > Large files | at once |
| Maximum number of cursors | `MaxMultipleSelections` | `m_nMaxMultipleSelections` | Int | 10000 | 100 to 1000000 | Performance > Editor | at once |
| Prepare nearby PDF pages | `PdfPrefetch` | `m_bPdfPrefetch` | Bool | 1 |  | Performance > PDF viewer | at once |
| PDF page memory (MB) | `PdfPageCacheMB` | `m_nPdfPageCacheMB` | Int | 128 | 16 to 2048 | Performance > PDF viewer | at once |
| PDF thumbnail memory (MB) | `PdfThumbnailCacheMB` | `m_nPdfThumbnailCacheMB` | Int | 32 | 4 to 512 | Performance > PDF viewer | at once |
| Prepare the next and previous images | `ImagePrefetch` | `m_bImagePrefetch` | Bool | 1 |  | Performance > Image viewer | at once |
| Maximum memory for one image (MB) | `ImageMaxDecodeMB` | `m_nImageMaxDecodeMB` | Int | 1024 | 128 to 8192 | Performance > Image viewer | at once |
| Image memory (MB) | `ImageCacheMB` | `m_nImageCacheMB` | Int | 256 | 32 to 4096 | Performance > Image viewer | at once |
| Image thumbnail memory (MB) | `ImageThumbnailCacheMB` | `m_nImageThumbnailCacheMB` | Int | 48 | 8 to 1024 | Performance > Image viewer | at once |
| Image undo memory (MB) | `ImageUndoMemoryMB` | `m_nImageUndoMemoryMB` | Int | 512 | 64 to 8192 | Performance > Image viewer | at once |
| Keep settings in the program folder | `UseInstallPathAsAppDataPath` | `m_bUseInstallPathAsAppDataPath` | Bool | 1 |  | Advanced > Settings storage | after a restart |
| Write log files | `LogToFile` | `m_bLogToFile` | Bool | 1 |  | Advanced > Diagnostic log | at once |
| Log file detail | `LogFileLevel` | `m_nLogFileLevel` | Enum | 2 | Trace and above, Debug and above, Information and above, Warnings and errors, Errors only, Critical only | Advanced > Diagnostic log | at once |
| Log folder | `LogDirectory` | `m_strLogDirectory` | Folder | (empty) |  | Advanced > Diagnostic log | at once |
| Maximum log file size (MB) | `LogFileMB` | `m_nLogFileMB` | Int | 10 | 1 to 200 | Advanced > Diagnostic log | at once |
| Log files to keep | `LogFileCount` | `m_nLogFileCount` | Int | 5 | 1 to 50 | Advanced > Diagnostic log | at once |
| Delete logs older than (days) | `LogRetentionDays` | `m_nLogRetentionDays` | Int | 30 | 0 to 3650 | Advanced > Diagnostic log | at once |
| Messages kept in memory | `LogHistoryRecords` | `m_nLogHistoryRecords` | Int | 10000 | 1000 to 200000 | Advanced > Diagnostic log | at once |
| Record debug messages | `LogDebug` | `m_bLogDebug` | Bool | 0 |  | Advanced > Troubleshooting | at once |
| Record trace messages | `LogTrace` | `m_bLogTrace` | Bool | 0 |  | Advanced > Troubleshooting | at once |
| Hide folder names in saved messages | `LogRedactPaths` | `m_bLogRedactPaths` | Bool | 0 |  | Advanced > Troubleshooting | at once |
| Capture crash reports on this computer | `CrashCaptureEnabled` | `m_bCrashCaptureEnabled` | Bool | 1 |  | Crash Reporting > Capture | after a restart |
| Record which part of VinaText was in use | `CrashIncludeAnnotations` | `m_bCrashIncludeAnnotations` | Bool | 1 |  | Crash Reporting > Capture | at once |
| Show a warning after a crash | `CrashShowWarning` | `m_bCrashShowWarning` | Bool | 1 |  | Crash Reporting > Notifications | at once |
| Tell me about crash reports I have not reviewed | `CrashNotifyUnreviewed` | `m_bCrashNotifyUnreviewed` | Bool | 1 |  | Crash Reporting > Notifications | at once |
| Maximum number of reports | `CrashMaxReports` | `m_nCrashMaxReports` | Int | 20 | 1 to 200 | Crash Reporting > Storage | at once |
| Keep reports for (days) | `CrashRetentionDays` | `m_nCrashRetentionDays` | Int | 30 | 1 to 365 | Crash Reporting > Storage | at once |
| Maximum storage (MB) | `CrashMaxStorageMB` | `m_nCrashMaxStorageMB` | Int | 200 | 10 to 4096 | Crash Reporting > Storage | at once |
<!-- /inventory -->

The old setting `ShowTrackingBar` (red marks at the right edge of the editor) is gone; the minimap replaces it. If a settings file still has it, it is removed at start.
