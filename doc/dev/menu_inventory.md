# Menu command inventory and migration map

Old and new location of every menu command. Command IDs are unchanged.

## IDR_MAINFRAME

| Command ID | Old location | New location | Shortcut | Handler | State handler |
|---|---|---|---|---|---|
| ID_FILE_NEW | File > New File | File > New File | Ctrl+N | VinaTextApp.cpp:86 CVinaTextApp::OnFileNewEditor |  |
| ID_FILE_OPEN | File > Open File | File > Open File... | Ctrl+O | VinaTextApp.cpp:87 CVinaTextApp::OnFileOpen |  |
| ID_FILE_OPEN_FOLDER_TO_WORKSPACE | Explorer > Add New Workspace... | File > Open Folder... | Ctrl+Shift+O | VinaTextApp.cpp:88 CVinaTextApp::OnAddFolderToWorkSpace |  |
| ID_FILE_OPEN_CLOSED_RECENT | File > Recent Closed Files... > Open Most Recent Closed File | File > Open Recent > Reopen Last Closed File | Ctrl+Shift+T | VinaTextApp.cpp:89 CVinaTextApp::OnOpenRecentClosedFile | yes |
| ID_FILE_OPEN_ALL_CLOSED_RECENT | File > Recent Closed Files... > Open All Recent Closed Files | File > Open Recent > Reopen All Closed Files |  | VinaTextApp.cpp:90 CVinaTextApp::OnOpenAllRecentClosedFile | yes |
| ID_FILE_CLEAR_CLOSED_RECENT | File > Recent Closed Files... > Clear List | File > Open Recent > Clear Recent List |  | VinaTextApp.cpp:91 CVinaTextApp::OnClearRecentClosedFile | yes |
| ID_FILE_SAVE | File > Save File | File > Save | Ctrl+S | EditorDoc.cpp:47 OnFileSave, ImageDoc.cpp:125 OnFileSave | yes |
| ID_FILE_SAVE_AS | File > Save File As | File > Save As... | Ctrl+Shift+S | EditorDoc.cpp:48 OnFileSaveAs, ImageDoc.cpp:126 OnFileSaveAs | yes |
| ID_FILE_SAVE_A_COPY_AS | File > Save a Copy As... | File > Save a Copy As... |  | EditorDoc.cpp:45 OnFileSaveCopyAs, ImageDoc.cpp:128 OnFileSaveCopyAs | yes |
| ID_FILE_SAVE_ALL | File > Save All | File > Save All |  | EditorDoc.cpp:49 OnFileSaveAll, ImageDoc.cpp:127 OnFileSaveAll |  |
| ID_MDI_TAB_RELOAD | File > Reload From Disk | File > Reload from Disk | F4 | MainFrm.cpp:291 CMainFrame::OnReLoadDocument | yes |
| ID_EXPLORER_PRINT_FILE_NOW | File > Print... > Print Active File | File > Print > Print Active File |  | MainFrm.cpp:334 CMainFrame::OnPrintFileNow | yes |
| ID_EXPLORER_PRINT_SETUP_DLG | File > Print... > Printer Setup | File > Print > Print... | Ctrl+P | MainFrm.cpp:335 CMainFrame::OnPrintFileSetupDlg | yes |
| ID_EXPLORER_PRINT_PAGE_DLG | File > Print... > Printer Page Setup | File > Print > Page Setup... |  | MainFrm.cpp:336 CMainFrame::OnPrintPageSetupDlg | yes |
| ID_MDI_TAB_CLOSE | File > Close File | File > Close File | Ctrl+W | MainFrm.cpp:265 CMainFrame::OnCloseDocument | yes |
| ID_MDI_TAB_CLOSE_ALL_DOC | File > Close All | File > Close All Files | Ctrl+Alt+F4 | MainFrm.cpp:262 CMainFrame::OnCloseAllDocument | yes |
| ID_APP_EXIT | File > Exit | File > Exit | Alt+F4 | MFC |  |
| ID_EDIT_UNDO | Edit > Undo | Document > Edit > Undo | Ctrl+Z | EditorView.cpp:231 OnOptionsEditUndo, ImageView.cpp:240 CImageView::OnEditUndo | yes |
| ID_EDIT_REDO | Edit > Redo | Document > Edit > Redo | Ctrl+Y | EditorView.cpp:249 OnOptionsEditRedo, ImageView.cpp:241 CImageView::OnEditRedo | yes |
| ID_EDIT_UNDO_ALL | Edit > Undo To Last Action | Document > Edit > More Undo and Redo > Undo All | Ctrl+Shift+Z | EditorView.cpp:233 OnOptionsEditUndoAll | yes |
| ID_EDIT_REDO_ALL | Edit > Redo To Last Action | Document > Edit > More Undo and Redo > Redo All | Ctrl+Shift+Y | EditorView.cpp:235 OnOptionsEditRedoAll | yes |
| ID_EDIT_UNDO_ALL_FILE | Edit > Undo For All Opened Files | Document > Edit > More Undo and Redo > Undo in All Open Files |  | EditorView.cpp:237 OnOptionsEditUndoAllFile | yes |
| ID_EDIT_REDO_ALL_FILE | Edit > Redo For All Opened Files | Document > Edit > More Undo and Redo > Redo in All Open Files |  | EditorView.cpp:239 OnOptionsEditRedoAllFile | yes |
| ID_EDIT_CUT | (not in this menu) | Document > Edit > Cut | Ctrl+X | EditorView.cpp:133 OnOptionsEditCut, ProjectManager.cpp:39 OnEditCut | yes |
| ID_EDIT_COPY | (not in this menu) | Document > Edit > Copy > Copy Selection or Line | Ctrl+C | BookmarkWindow.cpp:822 CBookmarkList::OnEditCopy, EditorView.cpp:129 OnOptionsEditCopy | yes |
| ID_OPTIONS_COPY_WITH_QUOTE | (not in this menu) | Document > Edit > Copy > Copy with Double Quotes |  | EditorView.cpp:130 OnOptionsEditCopyWithQuote |  |
| ID_EDIT_COPY_VISIBLE_LINE | (not in this menu) | Document > Edit > Copy > Copy All Visible Lines |  | EditorView.cpp:131 OnOptionsEditVisibleCopy |  |
| ID_EDIT_PASTE | (not in this menu) | Document > Edit > Paste > Paste | Ctrl+V | EditorView.cpp:214 OnOptionsEditPaste | yes |
| ID_EDIT_PASTE_HTML | (not in this menu) | Document > Edit > Paste > Paste as HTML |  | EditorView.cpp:216 OnOptionsEditPasteHTML | yes |
| ID_EDIT_PASTE_RFT | (not in this menu) | Document > Edit > Paste > Paste as Rich Text |  | EditorView.cpp:218 OnOptionsEditPasteRFT | yes |
| ID_EDIT_PATSE_DOUBLE_QUOTE | (not in this menu) | Document > Edit > Paste > Paste with Double Quotes | Ctrl+Shift+V | EditorView.cpp:220 OnPasteWithDoubleQuote | yes |
| ID_EDIT_PATSE_FORWARD_SLASH | (not in this menu) | Document > Edit > Paste > Paste with Forward Slashes (/) |  | EditorView.cpp:222 OnPasteWithForwardSlash | yes |
| ID_EDIT_PATSE_BEGIN_ALL_FILE | (not in this menu) | Document > Edit > Paste > Paste at Start of All Files |  | EditorView.cpp:224 OnPasteAtBeginAllFile | yes |
| ID_EDIT_PATSE_END_ALL_FILE | (not in this menu) | Document > Edit > Paste > Paste at End of All Files |  | EditorView.cpp:225 OnPasteAtEndAllFile | yes |
| ID_EDIT_COPY_HISTORY | (not in this menu) | Document > Edit > Paste > Clipboard History | Windows+V | EditorView.cpp:132 OnOptionsEditShowCopyHistory |  |
| ID_EDIT_EMPTY_CLIPBOARD | (not in this menu) | Document > Edit > Paste > Clear Clipboard |  | EditorView.cpp:462 OnEmptyClipboard |  |
| ID_EDIT_DUPLICATE_SELECTION | Selection > Duplicate Selection<br>Text > Insert > Duplicate Line / Selection | Document > Edit > Lines > Duplicate Line or Selection | Ctrl+Shift+D | EditorView.cpp:312 OnOptionsDuplicateSelection | yes |
| ID_SELECTION_COPY_LINE_UP | Selection > Copy Line Up | Document > Edit > Lines > Copy Line Up | Shift+Alt+Up | EditorView.cpp:481 OnSelectionCopyLineUp | yes |
| ID_SELECTION_COPY_LINE_DOWN | Selection > Copy Line Down | Document > Edit > Lines > Copy Line Down | Shift+Alt+Down | EditorView.cpp:482 OnSelectionCopyLineDown | yes |
| ID_EDIT_MOVE_SELECTED_LINE_UP | Selection > Move Line Up | Document > Edit > Lines > Move Line Up | Alt+Up | EditorView.cpp:325 OnOptionsMoveSelectedLineUp | yes |
| ID_EDIT_MOVE_SELECTED_LINE_DOWN | Selection > Move Line Down | Document > Edit > Lines > Move Line Down | Alt+Down | EditorView.cpp:326 OnOptionsMoveSelectedLineDown | yes |
| ID_LINE_TRANSPOSE | Text > Miscellaneous > Line Transpose | Document > Edit > Lines > Transpose Line | Ctrl+T | EditorView.cpp:473 OnOptionsLineTranspose | yes |
| ID_EDIT_INSERT_LINE_ABOVE | Text > Insert > Insert New Line Above | Document > Edit > Lines > Insert Line Above |  | EditorView.cpp:310 OnOptionsInsertLineAbove | yes |
| ID_EDIT_INSERT_LINE_BELOW | Text > Insert > Insert New Line Below | Document > Edit > Lines > Insert Line Below |  | EditorView.cpp:311 OnOptionsInsertLineBelow | yes |
| ID_EDIT_SPLIT_LINE_WITH_DEMILITER | Text > Miscellaneous > Split Line With Delimiter | Document > Edit > Lines > Split Line by Delimiter... |  | EditorView.cpp:319 OnOptionsSplitLineWithDelimiter | yes |
| ID_EDIT_JOIN_LINE_WITH_DEMILITER | Text > Miscellaneous > Join Line With Delimiter | Document > Edit > Lines > Join Lines with Delimiter... |  | EditorView.cpp:320 OnOptionsJoinLineWithDelimiter | yes |
| ID_EDIT_DELETE_LINE | Text > Remove > Remove Line | Document > Edit > Lines > Delete Line |  | EditorView.cpp:466 OnOptionsDeleteLine | yes |
| ID_DELETE_LEFT_WORD | Text > Remove > Remove Word Left | Document > Edit > Delete > Delete Word Left | Ctrl+Backspace | EditorView.cpp:468 OnOptionsDeleteLeftWord | yes |
| ID_DELETE_RIGHT_WORD | Text > Remove > Remove Word Right | Document > Edit > Delete > Delete Word Right | Ctrl+Delete | EditorView.cpp:469 OnOptionsDeleteRightWord | yes |
| ID_DELETE_TO_BEGIN_LINE | Text > Remove > Remove To Begin Line | Document > Edit > Delete > Delete to Start of Line |  | EditorView.cpp:470 OnOptionsDeleteToBeginLine | yes |
| ID_DELETE_TO_END_LINE | Text > Remove > Remove To End Line | Document > Edit > Delete > Delete to End of Line |  | EditorView.cpp:471 OnOptionsDeleteToEndLine | yes |
| ID_EDIT_REMOVE_FROM_X_Y_LINE | Text > Remove > Remove From Position X To Y In Line | Document > Edit > Delete > Delete Position Range in Lines... |  | EditorView.cpp:369 OnEditRemoveFromXToYLine | yes |
| ID_EDIT_REMOVE_FROM_CHAR_X_Y_LINE | Text > Remove > Remove From Character X To Y In Line | Document > Edit > Delete > Delete Character Range in Lines... |  | EditorView.cpp:472 OnOptionsRemoveFromCharXToYInLine | yes |
| ID_EDIT_REMOVE_BEFORE_LINE | Text > Remove > Remove Before Word In Line | Document > Edit > Delete > Delete Before Word in Lines... |  | EditorView.cpp:371 OnEditRemoveBeforWordLine | yes |
| ID_EDIT_REMOVE_AFTER_LINE | Text > Remove > Remove After Word In Line | Document > Edit > Delete > Delete After Word in Lines... |  | EditorView.cpp:370 OnEditRemoveAfterWordLine | yes |
| ID_EDIT_DELETE_LINE_CONTAIN | Text > Remove > Remove Lines Contain Word | Document > Edit > Delete > Delete Lines Containing Word... |  | EditorView.cpp:304 OnOptionsRemoveLineContainX | yes |
| ID_EDIT_DELETE_LINE_NOT_CONTAIN | Text > Remove > Remove Lines NOT Contain Word | Document > Edit > Delete > Delete Lines Not Containing Word... |  | EditorView.cpp:305 OnOptionsRemoveLineNotContainX | yes |
| ID_INSERT_FILE_AS_TEXT | Text > Insert > Insert Text From File | Document > Edit > Insert > Text from File... |  | EditorView.cpp:309 OnOptionsInsertFileAsText | yes |
| ID_EDIT_INSERT_X_AT_BEGIN_LINE | Text > Insert > Insert Word At Begin Line | Document > Edit > Insert > At Start of Lines... |  | EditorView.cpp:313 OnOptionsInsertXAtBeginLine | yes |
| ID_EDIT_INSERT_X_AT_END_LINE | Text > Insert > Insert Word At End Line | Document > Edit > Insert > At End of Lines... |  | EditorView.cpp:314 OnOptionsInsertXAtEndLine | yes |
| ID_EDIT_INSERT_X_AT_POSITION_LINE | Text > Insert > Insert Word At Position In Line | Document > Edit > Insert > At Position in Lines... |  | EditorView.cpp:376 OnEditInsertAtPositionLine | yes |
| ID_EDIT_INSERT_X_BEFORE_WORD_LINE | Text > Insert > Insert Word Before Word In Line | Document > Edit > Insert > Before Word in Lines... |  | EditorView.cpp:372 OnEditInsertBeforeWordLine | yes |
| ID_EDIT_INSERT_X_AFTER_WORD_LINE | Text > Insert > Insert Word After Word In Line | Document > Edit > Insert > After Word in Lines... |  | EditorView.cpp:373 OnEditInsertAfterWordLine | yes |
| ID_VIEW_INSERT_BETWEEN_LINE | Text > Insert > Insert Word Between Lines | Document > Edit > Insert > Between Lines... |  | EditorView.cpp:374 OnEditInsertBetweenLines | yes |
| ID_EDIT_INDEXING_NUMBER_LINE | Text > Insert > Insert Prefix Line Number | Document > Edit > Insert > Line Number Prefix |  | EditorView.cpp:315 OnOptionsInsertLineNumberIndex | yes |
| ID_EDIT_INDEXING_ALPHABET_LINE | Text > Insert > Insert Prefix Line Alphabet | Document > Edit > Insert > Alphabetic Prefix |  | EditorView.cpp:317 OnOptionsInsertLineAlphabetIndex | yes |
| ID_EDIT_INDEXING_ROMAN_LINE | Text > Insert > Insert Prefix Line Roman | Document > Edit > Insert > Roman Numeral Prefix |  | EditorView.cpp:318 OnOptionsInsertLineRomanIndex | yes |
| ID_EDIT_END_INDEXING_NUMBER_LINE | Text > Insert > Insert Suffix Line Number | Document > Edit > Insert > Line Number Suffix |  | EditorView.cpp:316 OnOptionsInsertEndLineNumberIndex | yes |
| ID_EDITOR_TOGGLE_COMMENT | Text > Comment > Toggle Comment | Document > Edit > Comment > Toggle Comment | Alt+K | EditorView.cpp:254 OnToggleComment | yes |
| ID_EDITOR_COMMENT | Text > Comment > Add Comment | Document > Edit > Comment > Add Comment | Ctrl+Shift+C | EditorView.cpp:260 OnEditComment | yes |
| ID_EDITOR_UNCOMMENT | Text > Comment > Remove Comment | Document > Edit > Comment > Remove Comment | Ctrl+Shift+X | EditorView.cpp:262 OnEditUnComment | yes |
| ID_EDITOR_BLOCK_COMMENT | Text > Comment > Block Comment | Document > Edit > Comment > Add Block Comment | Ctrl+K | EditorView.cpp:255 OnBlockComment | yes |
| ID_EDITOR_BLOCK_UNCOMMENT | Text > Comment > Block Uncomment | Document > Edit > Comment > Remove Block Comment | Ctrl+Shift+K | EditorView.cpp:256 OnBlockUnComment | yes |
| ID_TOGGLE_AUTO_COMPLETE | Edit > Autocomplete > Auto Show List Word | Document > Edit > Autocomplete > Suggest While Typing | Alt+A | EditorView.cpp:265 OnOptionsToggleAutoComplete | yes |
| ID_SHOW_COMPLETIONS | Edit > Autocomplete > Show List Word | Document > Edit > Autocomplete > Show Suggestions | Ctrl+Space | EditorView.cpp:135 OnShowCompletions | yes |
| ID_DOCUMENT_ADD_AC_DATASET_FROM_FILE | Edit > Autocomplete > Add Dataset From File | Document > Edit > Autocomplete > Add Word List from File... |  | EditorView.cpp:508 OnAddAutoCompleteFromFile |  |
| ID_DOCUMENT_ADD_AC_DATASET_FROM_FOLDER | Edit > Autocomplete > Add Dataset From Folder | Document > Edit > Autocomplete > Add Word List from Folder... |  | EditorView.cpp:509 OnAddAutoCompleteFromFolder |  |
| ID_DOCUMENT_ADD_AC_DATASET_ENGLISH | Edit > Autocomplete > Using English Dataset | Document > Edit > Autocomplete > Use English Word List |  | EditorView.cpp:510 OnAddAutoCompleteEnglishDataset |  |
| ID_DOCUMENT_CLEAR_AC_DATASET | Edit > Autocomplete > Clear All Datasets | Document > Edit > Autocomplete > Clear All Word Lists |  | EditorView.cpp:511 OnClearAutoCompleteDataset |  |
| ID_EDIT_SPELL_CHECK | (not in this menu) | Document > Edit > Spelling > Check Spelling |  | EditorView.cpp OnOptionsEditSpellChecker | yes |
| ID_EDIT_SPELL_CHECK_REPLACE | (not in this menu) | Document > Edit > Spelling > Replace Misspelled Word... |  | EditorView.cpp OnOptionsEditMisspelledReplaceWith | yes |
| ID_EDIT_SPELL_LANGUAGE | (new) | Document > Edit > Spelling > Spelling Language... |  | EditorView.cpp OnSpellLanguage (opens Settings Center > Text Editor) |  |
| ID_EDIT_SELECT_ALL | Selection > Select All | Document > Selection > Select All | Ctrl+A | BookmarkWindow.cpp:825 CBookmarkList::OnEditSelectAll, EditorView.cpp:251 OnOptionsEditSelectAll | yes |
| ID_SELECTION_EXPAND | Selection > Expand Selection | Document > Selection > Expand Selection | Shift+Alt+Right | EditorView.cpp:479 OnSelectionExpand | yes |
| ID_SELECTION_SHRINK | Selection > Shrink Selection | Document > Selection > Shrink Selection | Shift+Alt+Left | EditorView.cpp:480 OnSelectionShrink | yes |
| ID_INVERT_SELECTION | Selection > More Selection Tools > Invert Selection | Document > Selection > Invert Selection | Ctrl+Shift+I | EditorView.cpp:477 OnOptionsSelectionInvert |  |
| ID_SELECTION_TO_LINE | Selection > More Selection Tools > To Line | Document > Selection > Extend Selection To > Line | Ctrl+L | EditorView.cpp:465 OnOptionsIncreaseSelectionToLine |  |
| ID_SELECTION_TO_QUOTE | Selection > More Selection Tools > To Quote | Document > Selection > Extend Selection To > Quoted Text | Ctrl+Shift+A | EditorView.cpp:464 OnOptionsIncreaseSelectionToQuote |  |
| ID_SELECTION_TO_WORD_LEFT | Selection > More Selection Tools > To Word Left | Document > Selection > Extend Selection To > Word Left | Ctrl+Shift+Left | EditorView.cpp:294 OnOptionsSelectToWordLeft |  |
| ID_SELECTION_TO_WORD_RIGHT | Selection > More Selection Tools > To Word Right | Document > Selection > Extend Selection To > Word Right | Ctrl+Shift+Right | EditorView.cpp:295 OnOptionsSelectToWordRight |  |
| ID_SELECTION_TO_PART_LEFT | Selection > More Selection Tools > To Part Left | Document > Selection > Extend Selection To > Word Part Left | Ctrl+Shift+/ | EditorView.cpp:296 OnOptionsSelectToPartLeft |  |
| ID_SELECTION_TO_PART_RIGHT | Selection > More Selection Tools > To Part Right | Document > Selection > Extend Selection To > Word Part Right | Ctrl+Shift+\\ | EditorView.cpp:297 OnOptionsSelectToPartRight |  |
| ID_SELECTION_TO_PREV_PARAGRAPH | Selection > More Selection Tools > To Previous Paragraph | Document > Selection > Extend Selection To > Previous Paragraph | Ctrl+Shift+[ | EditorView.cpp:228 OnOptionsEditSelectionToPrevParagraph |  |
| ID_SELECTION_TO_NEXT_PARAGRAPH | Selection > More Selection Tools > To Next Paragraph | Document > Selection > Extend Selection To > Next Paragraph | Ctrl+Shift+] | EditorView.cpp:227 OnOptionsEditSelectionToNextParagraph |  |
| ID_SELECTION_TO_BEGIN_FILE | Selection > More Selection Tools > To Begin File | Document > Selection > Extend Selection To > Start of File | Ctrl+Shift+Home | EditorView.cpp:293 OnOptionsSelectToBegin |  |
| ID_SELECTION_TO_END_FILE | Selection > More Selection Tools > To End File | Document > Selection > Extend Selection To > End of File | Ctrl+Shift+End | EditorView.cpp:292 OnOptionsSelectToEnd |  |
| ID_ADD_PREIVOUS_LINE_SELECTION | Selection > Add Cursor Above | Document > Selection > Add Cursor Above | Ctrl+Alt+Up | EditorView.cpp:475 OnOptionsSelectionAddPreviousLine | yes |
| ID_ADD_NEXT_LINE_SELECTION | Selection > Add Cursor Below | Document > Selection > Add Cursor Below | Ctrl+Alt+Down | EditorView.cpp:476 OnOptionsSelectionAddNextLine | yes |
| ID_SELECTION_ADD_CURSORS_TO_LINE_ENDS | Selection > Add Cursors to Line Ends | Document > Selection > Add Cursors to Line Ends | Shift+Alt+I | EditorView.cpp:483 OnSelectionAddCursorsToLineEnds | yes |
| ID_SPLIT_SELECTION_INTO_LINES | Selection > More Selection Tools > Split Selection Into Lines | Document > Selection > Split Selection into Lines | Alt+L | EditorView.cpp:474 OnOptionsSplitSelectionIntoLines |  |
| ID_EDIT_SWAP_TWO_SELECTIONS | Selection > More Selection Tools > Swap Two Selections | Document > Selection > Swap Two Selections |  | EditorView.cpp:394 OnOptionsSwapTwoSelections |  |
| ID_SELECTION_ADD_NEXT_OCCURRENCE | Selection > Add Next Occurrence | Document > Selection > Select Next Occurrence | Ctrl+D | EditorView.cpp:484 OnSelectionAddNextOccurrence | yes |
| ID_SELECTION_ADD_PREVIOUS_OCCURRENCE | Selection > Add Previous Occurrence | Document > Selection > Select Previous Occurrence |  | EditorView.cpp:485 OnSelectionAddPreviousOccurrence | yes |
| ID_SELECTION_SELECT_ALL_OCCURRENCES | Selection > Select All Occurrences | Document > Selection > Select All Occurrences > Current Word or Selection | Ctrl+Shift+L | EditorView.cpp:486 OnSelectionSelectAllOccurrences | yes |
| ID_EDIT_SELECT_ALL_SELECTION | Selection > More Selection Tools > All Sensitive Matched | Document > Selection > Select All Occurrences > Match Case |  | EditorView.cpp:252 OnOptionsEditSelectAllOccurrences |  |
| ID_EDIT_SELECT_ALL_SELECTION_NOT_MC_MW | Selection > More Selection Tools > All Insensitive Matched | Document > Selection > Select All Occurrences > Ignore Case | Ctrl+Shift+A | EditorView.cpp:253 OnOptionsEditSelectAllOccurrencesNotMCMW |  |
| ID_SELECTION_WITH_COLUMN_MODE | Selection > Column Selection Mode | Document > Selection > Column Selection Mode |  | EditorView.cpp:467 OnOptionsSelectionColumnMode | yes |
| ID_SELECTION_CTRL_CLICK_MULTI_CURSOR | Selection > Switch to Ctrl+Click for Multi-Cursor | Document > Selection > Switch to Ctrl+Click for Multi-Cursor |  | EditorView.cpp:487 OnSelectionToggleCtrlClickMultiCursor | yes |
| ID_QUICK_SEARCH | Edit > Search And Replace > Quick Search Dialog | Document > Search > Find... | Ctrl+F | MainFrm.cpp:117 CMainFrame::OnQuickSearch | yes |
| ID_QUICK_REPLACE | Edit > Search And Replace > Quick Replace Dialog | Document > Search > Replace... | Ctrl+H | MainFrm.cpp:118 CMainFrame::OnQuickReplace | yes |
| ID_EDIT_FIND | Edit > Search And Replace > Search In Files | Document > Search > Find in Files... | Ctrl+Shift+F | EditorView.cpp:267 OnOptionSearch |  |
| ID_EDIT_REPLACE | Edit > Search And Replace > Replace In Files | Document > Search > Replace in Files... | Ctrl+Shift+H | EditorView.cpp:268 OnOptionReplace |  |
| ID_OPTIONS_GOTOLINE | Edit > Go To > Go to Line... | Document > Search > Go to Line... | Ctrl+G | EditorView.cpp:264 OnOptionGotoline |  |
| ID_OPTIONS_GOTO_PREV_PARAGRAPH | Edit > Go To > Go to Previous Paragraph | Document > Search > Go To > Previous Paragraph | Ctrl+[ | EditorView.cpp:230 OnOptionsEditGotoPrevParagraph |  |
| ID_OPTIONS_GOTO_NEXT_PARAGRAPH | Edit > Go To > Go to Next Paragraph | Document > Search > Go To > Next Paragraph | Ctrl+] | EditorView.cpp:229 OnOptionsEditGotoNextParagraph |  |
| ID_EDIT_SCROLL_TO_CARET | Edit > Go To > Go to Caret | Document > Search > Go To > Cursor | Middle Mouse | EditorView.cpp:415 OnOptionsScrollToCaret |  |
| ID_OPTIONS_ADD_BOOKMARK | Edit > Line Bookmark > Add New Bookmark | Document > Search > Line Bookmarks > Add Bookmark | F8 | EditorView.cpp:275 OnOptionsAddBookmark | yes |
| ID_OPTIONS_FIND_NEXT_BOOKMARK | Edit > Line Bookmark > Go to Next Bookmark | Document > Search > Line Bookmarks > Next Bookmark |  | EditorView.cpp:279 OnOptionsFindNextBookmark |  |
| ID_OPTIONS_FIND_PREV_BOOKMARK | Edit > Line Bookmark > Go to Previous Bookmark | Document > Search > Line Bookmarks > Previous Bookmark |  | EditorView.cpp:280 OnOptionsFindPrevBookmark |  |
| ID_OPTIONS_DELETE_BOOKMARK | Edit > Line Bookmark > Remove Bookmark | Document > Search > Line Bookmarks > Remove Bookmark | F8 | EditorView.cpp:277 OnOptionsDeleteBookmark |  |
| ID_OPTIONS_DELETE_ALL_BOOKMARK | Edit > Line Bookmark > Remove All Bookmarks | Document > Search > Line Bookmarks > Remove All Bookmarks |  | EditorView.cpp:278 OnOptionsDeleteAllBookmark |  |
| ID_MDI_TAB_BOOKMARK_FILE | (not in this menu) | Workspace > Bookmark This File | Ctrl+B | MainFrm.cpp:259 CMainFrame::OnDocumentBookMark | yes |
| ID_PATH_VINATEXT_BOOKMARK_TABLE | Explorer > Open Path Bookmark Table | Workspace > Bookmarked Paths... | Ctrl+Shift+B | MainFrm.cpp:240 CMainFrame::OnToolsOpenBookMarkPathTable |  |
| ID_PANE_FILE_EXPLORER | View > File Explorer | View > Panels > File Explorer |  | MainFrm.cpp:116 CMainFrame::OnViewFileExplorerWindow | yes |
| ID_PANE_SEARCH_AND_REPLACE_WINDOW | View > Search Text Window | View > Panels > Find and Replace |  | MainFrm.cpp:124 CMainFrame::OnViewSearchAndReplaceWindow | yes |
| ID_PANE_TEXT_RESULT_WINDOW | View > Search Result Window | View > Panels > Text Search Results |  | MainFrm.cpp:126 CMainFrame::OnViewSearchResultPane | yes |
| ID_PANE_FILE_RESULT_WINDOW | View > Path Result Window | View > Panels > Path Search Results |  | MainFrm.cpp:130 CMainFrame::OnViewFileResultPane | yes |
| ID_PANE_BOOKMARK_WINDOW | View > Bookmark Window | View > Panels > Bookmarks |  | MainFrm.cpp:128 CMainFrame::OnViewBookmarkPane | yes |
| ID_PANE_OUTPUT_WINDOW | View > Output | View > Panels > Output |  | MainFrm.cpp:122 CMainFrame::OnViewOutputPane | yes |
| ID_SHOW_ALL_DOCKWINDOW | View > Show All Dock Windows | View > Panels > Show All Panels |  | MainFrm.cpp:115 CMainFrame::OnShowAllWindows |  |
| ID_HIDE_ALL_DOCKWINDOW | View > Hide All Dock Windows | View > Panels > Hide All Panels |  | MainFrm.cpp:114 CMainFrame::OnHideAllWindows |  |
| ID_CLEAN_UP_ALL_WINDOW | View > Clear All Dock Windows | View > Panels > Clear All Panels |  | MainFrm.cpp:113 CMainFrame::OnCleanUpAllWindows |  |
| ID_VIEW_STATUS_BAR | View > Bottom Status Bar | View > Status Bar |  | MFC |  |
| ID_VIEW_MINIMAP | View > Right Tracking Bar | View > Minimap > Show Minimap (minimap menu: Hide Minimap) |  | MainFrm.cpp CMainFrame::OnViewMinimap | yes |
| ID_VIEW_MINIMAP_SETTINGS | (new) | View > Minimap > Minimap Settings... (also in the minimap menu) |  | MainFrm.cpp CMainFrame::OnViewMinimapSettings |  |
| ID_OPTIONS_WRAPLINE | Edit > Toggle Render Mode > Word Wrap Mode | View > Word Wrap | Ctrl+Alt+Z | EditorView.cpp:282 OnOptionsWrapLine | yes |
| ID_OPTIONS_VIEW_LINENUMBERS | Edit > Margin Bar Look > Show Line Number Margin | View > Margins > Line Numbers |  | EditorView.cpp:241 OnOptionsViewLinenumbers | yes |
| ID_OPTIONS_SELECTION_MARGIN | Edit > Margin Bar Look > Show Bookmark / Breakpoint Margin | View > Margins > Bookmark Margin |  | EditorView.cpp:273 OnOptionsSelectionMargin | yes |
| ID_OPTIONS_FOLD_MARGIN | Edit > Margin Bar Look > Show Folding Margin | View > Margins > Folding Margin |  | EditorView.cpp:271 OnOptionsFoldMargin | yes |
| ID_EDIT_SHOW_ALL_CHARACTOR | Edit > Toggle Render Mode > All Hidden Characters | View > Symbols and Guides > All Hidden Characters | Ctrl+Q | EditorView.cpp:368 OnEditShowAllCharacter | yes |
| ID_DOCUMENT_DISPLAY_WHITE_SPACE | Edit > Toggle Render Mode > Whitespace And Tab Hint | View > Symbols and Guides > Spaces and Tabs |  | EditorView.cpp:286 OnDocumentDisplayWhiteSpace | yes |
| ID_DOCUMENT_DISPLAY_EOL | Edit > Toggle Render Mode > End Of Line Character | View > Symbols and Guides > Line Endings |  | EditorView.cpp:343 OnDocumentDisplayEOL | yes |
| ID_DISPLAY_TAB_INDENT | Edit > Toggle Render Mode > Tab Indentation Hint | View > Symbols and Guides > Indentation Guides |  | EditorView.cpp:460 OnViewDisplayTabIndentation | yes |
| ID_DISPLAY_LONG_LINE_CHECKER | Edit > Toggle Render Mode > Long Line Checker | View > Symbols and Guides > Long Line Marker |  | EditorView.cpp:284 OnOptionsLongLineChecker | yes |
| ID_DOCUMENT_TOGGLE_CURRENT_BRACKET | Edit > Folding Level > At Current Line | View > Code Folding > Toggle Current Fold | Ctrl+M | EditorView.cpp:437 OnDocumentToggleCurrentBracket |  |
| ID_DOCUMENT_TOGGLE_ALL_BRACKETS | (new) | View > Code Folding > Toggle All Folds | Ctrl+Shift+M | EditorView.cpp CEditorView::OnDocumentToggleAllBrackets |  |
| ID_DOCUMENT_COLLAPSE_BRACKETS | Edit > Folding Level > Fold All | View > Code Folding > Fold All |  | EditorView.cpp:436 OnDocumentCollapseAllBrackets |  |
| ID_DOCUMENT_EXPAND_BRACKETS | Edit > Folding Level > Unfold All | View > Code Folding > Unfold All |  | EditorView.cpp:435 OnDocumentExpandAllBrackets |  |
| ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_1 | Edit > Folding Level > Toggle As Level > Level 1 | View > Code Folding > Toggle Level 1 |  | EditorView.cpp:438 OnDocumentToggleBracketlevel1 |  |
| ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_2 | Edit > Folding Level > Toggle As Level > Level 2 | View > Code Folding > Toggle Level 2 |  | EditorView.cpp:439 OnDocumentToggleBracketlevel2 |  |
| ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_3 | Edit > Folding Level > Toggle As Level > Level 3 | View > Code Folding > Toggle Level 3 |  | EditorView.cpp:440 OnDocumentToggleBracketlevel3 |  |
| ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_4 | Edit > Folding Level > Toggle As Level > Level 4 | View > Code Folding > Toggle Level 4 |  | EditorView.cpp:441 OnDocumentToggleBracketlevel4 |  |
| ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_5 | Edit > Folding Level > Toggle As Level > Level 5 | View > Code Folding > Toggle Level 5 |  | EditorView.cpp:442 OnDocumentToggleBracketlevel5 |  |
| ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_6 | Edit > Folding Level > Toggle As Level > Level 6 | View > Code Folding > Toggle Level 6 |  | EditorView.cpp:443 OnDocumentToggleBracketlevel6 |  |
| ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_7 | Edit > Folding Level > Toggle As Level > Level 7 | View > Code Folding > Toggle Level 7 |  | EditorView.cpp:444 OnDocumentToggleBracketlevel7 |  |
| ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_8 | Edit > Folding Level > Toggle As Level > Level 8 | View > Code Folding > Toggle Level 8 |  | EditorView.cpp:445 OnDocumentToggleBracketlevel8 |  |
| ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_9 | Edit > Folding Level > Toggle As Level > Level 9 | View > Code Folding > Toggle Level 9 |  | EditorView.cpp:446 OnDocumentToggleBracketlevel9 |  |
| ID_DOCUMENT_HIDE_LINES | Edit > Toggle Render Mode > Hide Selected Line(s) | View > Hide Selected Lines |  | EditorView.cpp:454 OnDocumentHideLines |  |
| ID_CHANGE_TEXT_BIDIRECTIONAL | Edit > Toggle Render Mode > Right To Left Document | View > Right-to-Left Text | Ctrl+Shift+R | EditorView.cpp:382 OnEditChangeBidirectional | yes |
| ID_VIEW_ZOOM_IN | Edit > Synchronize Views > Zoom View In | View > Zoom > Zoom In | Ctrl+ScrollUp | EditorView.cpp:400 OnOptionsSyncZoomInView |  |
| ID_VIEW_ZOOM_OUT | Edit > Synchronize Views > Zoom View Out | View > Zoom > Zoom Out | Ctrl+ScrollDown | EditorView.cpp:401 OnOptionsSyncZoomOutView |  |
| ID_VIEW_ZOOM_RESET | Edit > Synchronize Views > Reset Zoom | View > Zoom > Reset Zoom |  | EditorView.cpp:402 OnOptionsZoomResetView |  |
| ID_WINDOW_NEW | Window > Split Current View | View > Split View | Ctrl+F1 | MFC |  |
| ID_EDIT_SYNC_SCROLL_VIEW | Edit > Synchronize Views > Enable Sync. Scrolling | View > Synchronize Scrolling |  | EditorView.cpp:403 OnOptionsEnableSyncScrolling | yes |
| ID_EDITOR_FULL_SCREEN_MODE | Window > Full Screen Mode | View > Full Screen | Alt+F11 | MainFrm.cpp:112 CMainFrame::OnFullScreeenMode |  |
| ID_LANGUAGE_MODE_SELECT | Text > Change Language Mode... | Document > Programming Language... |  | EditorView.cpp:488 OnLanguageModeSelect |  |
| ID_ENCODING_RELOAD_ANSI | Encoding > Reload as ANSI | Document > Encoding > Reload as ANSI |  | EditorView.cpp:346 OnEncodingReloadUnicode | yes |
| ID_ENCODING_RELOAD_UTF8 | Encoding > Reload as UTF-8 | Document > Encoding > Reload as UTF-8 |  | EditorView.cpp:346 OnEncodingReloadUnicode | yes |
| ID_ENCODING_RELOAD_UTF16LE | Encoding > Reload as UTF-16 LE | Document > Encoding > Reload as UTF-16 LE |  | EditorView.cpp:346 OnEncodingReloadUnicode | yes |
| ID_ENCODING_RELOAD_UTF16BE | Encoding > Reload as UTF-16 BE | Document > Encoding > Reload as UTF-16 BE |  | EditorView.cpp:346 OnEncodingReloadUnicode | yes |
| ID_ENCODING_RELOAD_UTF32LE | Encoding > Reload as UTF-32 LE | Document > Encoding > Reload as UTF-32 LE |  | EditorView.cpp:346 OnEncodingReloadUnicode | yes |
| ID_ENCODING_RELOAD_UTF32BE | Encoding > Reload as UTF-32 BE | Document > Encoding > Reload as UTF-32 BE |  | EditorView.cpp:346 OnEncodingReloadUnicode | yes |
| ID_ENCODING_RELOAD_CHARSET | Encoding > Reload With Character Set > (character sets) | Document > Encoding > Reload with Character Set > (character sets) |  | MFC | yes |
| ID_FILE_OPEN_AS_ENCODING | Encoding > Reload With Other Code Page... | Document > Encoding > Reload with Other Code Page... |  | EditorView.cpp:354 OnEncodingReloadOther | yes |
| ID_ENCODING_CONVERT_ANSI | Encoding > Convert to ANSI | Document > Encoding > Convert to ANSI |  | EditorView.cpp:348 OnEncodingConvertUnicode | yes |
| ID_ENCODING_CONVERT_UTF8 | Encoding > Convert to UTF-8 | Document > Encoding > Convert to UTF-8 |  | EditorView.cpp:348 OnEncodingConvertUnicode | yes |
| ID_ENCODING_CONVERT_UTF8_BOM | Encoding > Convert to UTF-8 BOM | Document > Encoding > Convert to UTF-8 BOM |  | EditorView.cpp:348 OnEncodingConvertUnicode | yes |
| ID_ENCODING_CONVERT_UTF16LE_BOM | Encoding > Convert to UTF-16 LE BOM | Document > Encoding > Convert to UTF-16 LE BOM |  | EditorView.cpp:348 OnEncodingConvertUnicode | yes |
| ID_ENCODING_CONVERT_UTF16BE_BOM | Encoding > Convert to UTF-16 BE BOM | Document > Encoding > Convert to UTF-16 BE BOM |  | EditorView.cpp:348 OnEncodingConvertUnicode | yes |
| ID_ENCODING_CONVERT_UTF32LE_BOM | Encoding > Convert to UTF-32 LE BOM | Document > Encoding > Convert to UTF-32 LE BOM |  | EditorView.cpp:348 OnEncodingConvertUnicode | yes |
| ID_ENCODING_CONVERT_UTF32BE_BOM | Encoding > Convert to UTF-32 BE BOM | Document > Encoding > Convert to UTF-32 BE BOM |  | EditorView.cpp:348 OnEncodingConvertUnicode | yes |
| ID_ENCODING_CONVERT_CHARSET | Encoding > Convert to Character Set > (character sets) | Document > Encoding > Convert to Character Set > (character sets) |  | MFC | yes |
| ID_FILE_SAVE_AS_ENCODING | Encoding > Convert to Other Code Page... | Document > Encoding > Convert to Other Code Page... |  | EditorView.cpp:356 OnEncodingConvertOther | yes |
| ID_EOL_WINDOW_CRLF | Text > Convert > EOL To Window Type (CR-LF)<br>Encoding > EOL Conversion > Windows (CR LF) | Document > Line Endings > Windows (CR LF) |  | EditorView.cpp:345 OnOptionsEOLToCRLF | yes |
| ID_EOL_LINUX_LF | Text > Convert > EOL To Unix Type (LF)<br>Encoding > EOL Conversion > Unix (LF) | Document > Line Endings > Unix (LF) |  | EditorView.cpp:360 OnOptionsEOLToLF | yes |
| ID_EOL_MACOS_CR | Text > Convert > EOL To Macintosh Type (CR)<br>Encoding > EOL Conversion > Macintosh (CR) | Document > Line Endings > Macintosh (CR) |  | EditorView.cpp:361 OnOptionsEOLToCR | yes |
| ID_INCREASE_TAB_INDENTATION | Text > Alignment > Increase Tab Indentation | Document > Indentation > Increase Indentation | Tab | EditorView.cpp:291 OnOptionsIncreaseTabIndentation | yes |
| ID_DECREASE_TAB_INDENTATION | Text > Alignment > Decrease Tab Indentation | Document > Indentation > Decrease Indentation | Shift+Tab | EditorView.cpp:290 OnOptionsDecreaseTabIndentation | yes |
| ID_OPTIONS_REPLACE_SPACE_BY_TAB | Text > Convert > From 4 Spaces To Tab | Document > Indentation > Convert 4 Spaces to Tab |  | EditorView.cpp:288 OnReplace4SpacesByTab | yes |
| ID_OPTIONS_REPLACE_TAB_BY_SPACE | Text > Convert > From Tab To 4 Spaces | Document > Indentation > Convert Tab to 4 Spaces |  | EditorView.cpp:289 OnReplaceTabBy4Spaces | yes |
| ID_EDIT_ALIGN_LEFT | Text > Alignment > Line Alignment \| Left | Document > Alignment > Align Lines Left |  | EditorView.cpp:386 OnOptionAlignLeft | yes |
| ID_EDIT_ALIGN_RIGHT | Text > Alignment > Line Alignment \| Right | Document > Alignment > Align Lines Right |  | EditorView.cpp:387 OnOptionAlignRight | yes |
| ID_EDIT_ALIGN_CENTER | Text > Alignment > Line Alignment \| Center | Document > Alignment > Align Lines Center |  | EditorView.cpp:388 OnOptionAlignCenter | yes |
| ID_EDIT_ALIGN_JUSTIFY | Text > Alignment > Line Alignment \| Justify | Document > Alignment > Justify Lines |  | EditorView.cpp:389 OnOptionAlignJustify | yes |
| ID_EDIT_ALIGN_LEFT_MOT_KEEP_LINE | Text > Alignment > File Alignment \| Left | Document > Alignment > Align File Left |  | EditorView.cpp:390 OnOptionAlignLeftNotKeepLine | yes |
| ID_EDIT_ALIGN_RIGHT_MOT_KEEP_LINE | Text > Alignment > File Alignment \| Right | Document > Alignment > Align File Right |  | EditorView.cpp:391 OnOptionAlignRightNotKeepLine | yes |
| ID_EDIT_ALIGN_CENTER_MOT_KEEP_LINE | Text > Alignment > File Alignment \| Center | Document > Alignment > Align File Center |  | EditorView.cpp:392 OnOptionAlignCenterNotKeepLine | yes |
| ID_EDIT_ALIGN_JUSTIFY_MOT_KEEP_LINE | Text > Alignment > File Alignment \| Justify | Document > Alignment > Justify File |  | EditorView.cpp:393 OnOptionAlignJustifyNotKeepLine | yes |
| ID_DOCUMENT_TO_UPPER_CASE | Text > Convert > Text Case On Selection > To Upper Case | Document > Convert Case > Uppercase | Ctrl+Shift+U | EditorView.cpp:327 OnOptionsToUpperCase | yes |
| ID_DOCUMENT_TO_LOWER_CASE | Text > Convert > Text Case On Selection > To Lower Case | Document > Convert Case > Lowercase | Ctrl+U | EditorView.cpp:328 OnOptionsToLowerCase | yes |
| ID_DOCUMENT_TO_TIILE_UPPER | Text > Convert > Text Case On Selection > To Title Upper Case | Document > Convert Case > Title Case |  | EditorView.cpp:338 OnOptionsToTitleUpperCase | yes |
| ID_DOCUMENT_TO_SENTENCE_CASE | Text > Convert > Text Case On Selection > To Sentence Case | Document > Convert Case > Sentence Case |  | EditorView.cpp:340 OnOptionsToSentenceCase | yes |
| ID_DOCUMENT_TO_INVERT_CASE | Text > Convert > Text Case On Selection > To Invert Case | Document > Convert Case > Invert Case | Ctrl+I | EditorView.cpp:377 OnEditConvertToInvertCase | yes |
| ID_DOCUMENT_TO_RANDOM_CASE | Text > Convert > Text Case On Selection > To Random Case | Document > Convert Case > Random Case |  | EditorView.cpp:378 OnEditConvertToRandomCase | yes |
| ID_DOCUMENT_TO_UPPER_CASE_CAMEL | Text > Convert > Text Case On Selection > To Camel Case | Document > Convert Case > Camel Case |  | EditorView.cpp:330 OnOptionsToCamelCase | yes |
| ID_DOCUMENT_TO_PASCAL_CASE | Text > Convert > Text Case On Selection > To Pascal Case | Document > Convert Case > Pascal Case |  | EditorView.cpp:331 OnOptionsToPascalCase | yes |
| ID_DOCUMENT_TO_DOT_CASE | Text > Convert > Text Case On Selection > To Dot Case | Document > Convert Case > Dot Case |  | EditorView.cpp:339 OnOptionsToDotCase | yes |
| ID_DOCUMENT_TO_LOWER_CASE_SNAKE | Text > Convert > Text Case On Selection > To Lower Snake Case | Document > Convert Case > Lower Snake Case |  | EditorView.cpp:332 OnOptionsToLowerSnakeCase | yes |
| ID_DOCUMENT_TO_UPPER_CASE_SNAKE | Text > Convert > Text Case On Selection > To Upper Snake Case | Document > Convert Case > Upper Snake Case |  | EditorView.cpp:333 OnOptionsToUpperSnakeCase | yes |
| ID_DOCUMENT_TO_PASCAL_SNAKE_CASE | Text > Convert > Text Case On Selection > To Title - Snake Case | Document > Convert Case > Title Snake Case |  | EditorView.cpp:334 OnOptionsToPascalSnakeCase | yes |
| ID_DOCUMENT_TO_LOWER_KEBAB_CASE | Text > Convert > Text Case On Selection > To Lower Kebab - Case | Document > Convert Case > Lower Kebab Case |  | EditorView.cpp:336 OnOptionsToLowerKebabCase | yes |
| ID_DOCUMENT_TO_UPPER_KEBAB_CASE | Text > Convert > Text Case On Selection > To Upper Kebab - Case | Document > Convert Case > Upper Kebab Case |  | EditorView.cpp:337 OnOptionsToUpperKebabCase | yes |
| ID_DOCUMENT_TO_PASCAL_KEBAB_CASE | Text > Convert > Text Case On Selection > To Title - Kebab Case | Document > Convert Case > Title Kebab Case |  | EditorView.cpp:335 OnOptionsToPascalKebabCase | yes |
| ID_DOCUMENT_PASCAL_CASE_TO_SPLIT_CASE | Text > Convert > Text Case On Selection > From Pascal Case To Split Case | Document > Convert Case > Split Pascal Case Words |  | EditorView.cpp:341 OnOptionsPascalCaseToSplitCase | yes |
| ID_DOCUMENT_SNAKE_CASE_TO_SPLIT_CASE | Text > Convert > Text Case On Selection > From Snake Case To Split Case | Document > Convert Case > Split Snake Case Words |  | EditorView.cpp:342 OnOptionsSnakeCaseToSplitCase | yes |
| ID_DOCUMENT_TO_REVERSE_TEXT | Text > Convert > Text Case On Selection > To Reverse Case | Document > Convert Text > Reverse Text | Ctrl+R | EditorView.cpp:329 OnOptionsToReverseText | yes |
| ID_EDIT_SELECTION_TO_DOUBLE_QUOTE | Text > Convert > To Double Quote | Document > Convert Text > Add Double Quotes |  | EditorView.cpp:226 OnOptionsEditSelectionToDoubleQuote | yes |
| ID_EDIT_CONVERT_BACKSLASH_TO_FOWARDSLASH | Text > Convert > From \\ To / | Document > Convert Text > Backslash (\\) to Slash (/) |  | EditorView.cpp:395 OnOptionsConvertBackSlashToForwardSlash | yes |
| ID_EDIT_CONVERT_FOWARDSLASH_TO_BACKSLASH | Text > Convert > From / To \\ | Document > Convert Text > Slash (/) to Backslash (\\) |  | EditorView.cpp:396 OnOptionsConvertForwardSlashToBackSlash | yes |
| ID_EDIT_CONVERT_BACKSLASH_TO_DOUBLESLASH | Text > Convert > From \\ To \\\\ | Document > Convert Text > Backslash (\\) to Double Backslash (\\\\) |  | EditorView.cpp:397 OnOptionsConvertBackSlashToDoubleSlash | yes |
| ID_EDIT_SORT_LINE_AZ | Text > Miscellaneous > Sort Line A-Z Alphabet | Document > Sort Lines > A to Z |  | EditorView.cpp:323 OnOptionsSortLineAZ | yes |
| ID_EDIT_SORT_LINE_ZA | Text > Miscellaneous > Sort Line Z-A Alphabet | Document > Sort Lines > Z to A |  | EditorView.cpp:324 OnOptionsSortLineZA | yes |
| ID_EDIT_SORT_LINE_ASCENDING | Text > Miscellaneous > Sort Line Length Ascending | Document > Sort Lines > Shortest First |  | EditorView.cpp:321 OnOptionsSortLineAscending | yes |
| ID_EDIT_SORT_LINE_DECENDING | Text > Miscellaneous > Sort Line Length Descending | Document > Sort Lines > Longest First |  | EditorView.cpp:322 OnOptionsSortLineDescending | yes |
| ID_EDIT_REMOVE_DUPLICATE_LINE | Text > Remove > Remove Duplicate Lines (Keep Line) | Document > Remove Duplicates > Duplicate Lines (Keep One) |  | EditorView.cpp:298 OnOptionsRemoveDuplicateLine | yes |
| ID_EDIT_REMOVE_DUPLICATE_LINE_NOT_KEEP | Text > Remove > Remove Duplicate Lines (Include Line) | Document > Remove Duplicates > Duplicate Lines (Remove All Copies) |  | EditorView.cpp:299 OnOptionsRemoveDuplicateLineNotKeep | yes |
| ID_EDIT_REMOVE_DUPLICATE_WORD_IN_LINE | Text > Remove > Remove Duplicate Words In Each Line | Document > Remove Duplicates > Duplicate Words in Each Line |  | EditorView.cpp:300 OnOptionsRemoveDuplicateWordInLine | yes |
| ID_EDIT_REMOVE_DUPLICATE_MACTCH_CASE_WORD | Text > Remove > Remove Duplicate Words (Match Case) | Document > Remove Duplicates > Duplicate Words (Match Case) |  | EditorView.cpp:302 OnOptionsRemoveDuplicateMatchCaseWord | yes |
| ID_EDIT_REMOVE_DUPLICATE_WORD | Text > Remove > Remove Duplicate Words | Document > Remove Duplicates > Duplicate Words (Ignore Case) |  | EditorView.cpp:301 OnOptionsRemoveDuplicateWord | yes |
| ID_EDIT_TRIM_SPACE_LINE | Text > Miscellaneous > Trim Space Line ->\| \|<- | Document > Clean Up Whitespace > Trim Both Ends of Lines |  | EditorView.cpp:306 OnOptionsTrimLine | yes |
| ID_EDIT_REMOVE_HEADING_SPACE_LINE | Text > Miscellaneous > Trim Heading Space Line ->\| | Document > Clean Up Whitespace > Trim Leading Spaces |  | EditorView.cpp:308 OnOptionsTrimHeadingLine | yes |
| ID_EDIT_REMOVE_TRAILING_SPACE_LINE | Text > Miscellaneous > Trim Trailing Space Line \|<- | Document > Clean Up Whitespace > Trim Trailing Spaces |  | EditorView.cpp:307 OnOptionsTrimTrailingLine | yes |
| ID_EDIT_REMOVE_SPACE | Text > Remove > Remove Spaces | Document > Clean Up Whitespace > Remove Spaces |  | EditorView.cpp:375 OnEditRemoveSpace | yes |
| ID_EDIT_REMOVE_EMPTY_LINE | Text > Remove > Remove Empty Lines | Document > Clean Up Whitespace > Remove Empty Lines |  | EditorView.cpp:303 OnOptionsRemoveEmptyLine | yes |
| ID_EDIT_COUNT_WORD | Text > Count > Count Total Words | Document > Count > Words |  | EditorView.cpp:365 OnEditCountWords |  |
| ID_EDIT_COUNT_DUPLICATE_WORD | Text > Count > Count Total Unique Words | Document > Count > Unique Words |  | EditorView.cpp:366 OnEditCountDuplicateWords |  |
| ID_EDIT_COUNT_DUPLICATE_LINE | Text > Count > Count Total Duplicate Lines | Document > Count > Duplicate Lines |  | EditorView.cpp:367 OnEditCountDuplicateLines |  |
| ID_DOCUMENT_SET_READ_ONLY | (not in this menu) | Document > Read-Only | Ctrl+J | EditorView.cpp:450 OnDocumentSetReadOnly | yes |
| ID_DOCUMENT_SET_EDIT_LARGE_FILE | Edit > Large File Edit Mode | Document > Large File Mode |  | EditorView.cpp:452 OnDocumentSetLargeFileEditMode | yes |
| ID_START_MONITER_FILE | (not in this menu) | Document > Monitor File Changes |  | EditorView.cpp:384 OnOptionsStartMoniterFile | yes |
| ID_DOCUMENT_FILE_SUMMARY | Tools > Print Message Output > Print File Information | Document > File Information... |  | MainFrm.cpp CMainFrame::OnFileInformation (opens the File Information window) | yes |
| ID_TOOL_TO_BASE64 | Text > Format > Convert Text To Base64 | Document > Edit > Encode Text > To Base64 |  | EditorView.cpp:405 OnOptionsEncodeToBase64 |  |
| ID_TOOLS_CONVERT_TEXT_TO_HEXA | Text > Format > Convert Text to Hexadecimal | Document > Edit > Encode Text > To Hexadecimal |  | EditorView.cpp:406 OnOptionsEncodeToHexa |  |
| ID_TOOLS_CONVERT_TEXT_TO_DECIMAL | Text > Format > Convert Text To Decimal | Document > Edit > Encode Text > To Decimal |  | EditorView.cpp:407 OnOptionsEncodeToDecimal |  |
| ID_TOOLS_CONVERT_TEXT_TO_BINARY | Text > Format > Convert Text To Binary | Document > Edit > Encode Text > To Binary |  | EditorView.cpp:408 OnOptionsEncodeToBinary |  |
| ID_TOOLS_CONVERT_TEXT_TO_OCTA | Text > Format > Convert Text to Octal | Document > Edit > Encode Text > To Octal |  | EditorView.cpp:409 OnOptionsEncodeToOcta |  |
| ID_TOOL_FROM_BASE64 | Text > Format > Get Text From Base64 | Document > Edit > Decode Text > From Base64 |  | EditorView.cpp:410 OnOptionsDecodeFromBase64 |  |
| ID_TOOLS_CONVERT_TEXT_FROM_HEXA | Text > Format > Get Text from Hexadecimal | Document > Edit > Decode Text > From Hexadecimal |  | EditorView.cpp:411 OnOptionsDecodeFromHexa |  |
| ID_TOOLS_CONVERT_TEXT_FROM_DECIMAL | Text > Format > Get Text From Decimal | Document > Edit > Decode Text > From Decimal |  | EditorView.cpp:412 OnOptionsDecodeFromDecimal |  |
| ID_TOOLS_CONVERT_TEXT_FROM_BINARY | Text > Format > Get Text From Binary | Document > Edit > Decode Text > From Binary |  | EditorView.cpp:413 OnOptionsDecodeFromBinary |  |
| ID_TOOLS_CONVERT_TEXT_FROM_OCTA | Text > Format > Get Text from Octal | Document > Edit > Decode Text > From Octal |  | EditorView.cpp:414 OnOptionsDecodeFromOcta |  |
| ID_TOOL_CREATE_MD5 | Tools > String Generator > Generate MD5 String | Tools > Hash and Generate > MD5 |  | EditorView.cpp:519 OnToolCreateMd5 |  |
| ID_TOOL_CREATE_SHA1 | Tools > String Generator > Generate SHA-1 String | Tools > Hash and Generate > SHA-1 |  | EditorView.cpp:522 OnToolCreateSha1 |  |
| ID_TOOL_CREATE_SHA256 | Tools > String Generator > Generate SHA-256 String | Tools > Hash and Generate > SHA-256 |  | EditorView.cpp:521 OnToolCreateSha256 |  |
| ID_TOOL_CREATE_CRC | Tools > String Generator > Generate CRC32 String | Tools > Hash and Generate > CRC32 |  | EditorView.cpp:520 OnToolCreateCRC |  |
| ID_TOOL_CREATE_GUID | Tools > String Generator > Generate GUID String | Tools > Hash and Generate > GUID |  | EditorView.cpp:518 OnToolCreateGUID |  |
| ID_TOOL_CREATE_TIMEDATE | Tools > String Generator > Generate Time-Date String | Tools > Hash and Generate > Date and Time |  | EditorView.cpp:523 OnOptionsGenerateTimeDate |  |
| ID_OPEN_NEW_CMD_TAB | Terminal > New CMD Terminal Tab | Terminal > New Command Prompt Tab |  | MainFrm.cpp:244 CMainFrame::OnTerminalOpenNewCMDWindow |  |
| ID_OPEN_NEW_POWERSHELL_TAB | Terminal > New PowerShell Terminal Tab | Terminal > New PowerShell Tab | Ctrl+Alt+T | MainFrm.cpp:245 CMainFrame::OnTerminalOpenNewPowerShellWindow |  |
| ID_OPEN_NEW_WSL_TAB | Terminal > New WSL Terminal Tab | Terminal > New WSL Tab |  | MainFrm.cpp:246 CMainFrame::OnTerminalOpenNewWSLWindow |  |
| ID_MDI_TAB_OPEN_CMD | Terminal > Open CMD Terminal | Terminal > Open Command Prompt Window |  | MainFrm.cpp:281 CMainFrame::OnOpenCMDHere |  |
| ID_MDI_TAB_OPEN_POWERSHELL | Terminal > Open PowerShell Terminal | Terminal > Open PowerShell Window |  | MainFrm.cpp:288 CMainFrame::OnOpenPowerShellHere |  |
| ID_MDI_TAB_OPEN_WSL | Terminal > Open WSL Terminal | Terminal > Open WSL Window |  | MainFrm.cpp:285 CMainFrame::OnOpenWSLHere |  |
| ID_RUN_ACTIVE_FILE | Terminal > Run Active File | Tools > Run > Run Active File |  | EditorView.cpp:422 OnTerminalRunActiveFile | yes |
| ID_RUN_ACTIVE_FILE_AS_ADMIN | Terminal > Run Active File As Administrator | Tools > Run > Run Active File as Administrator |  | EditorView.cpp:424 OnTerminalRunActiveFileAsAdmin | yes |
| ID_RUN_SELECTED_TEXT | Terminal > Run Selected Text | Tools > Run > Run Selected Text |  | EditorView.cpp:420 OnTerminalRunSelectedText | yes |
| ID_EXTENSION_CONFIGURATION | Extensions > Manage Extensions... > User Extensions | Tools > Extensions > Manage Extensions... |  | MainFrm.cpp:342 CMainFrame::OnUserExtensions |  |
| ID_IMAGE_PREVIOUS | Plugins > Image Viewer > Previous Image | Image > Navigate > Previous Image | Left | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_NEXT | Plugins > Image Viewer > Next Image | Image > Navigate > Next Image | Right | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_FIRST | Plugins > Image Viewer > First Image | Image > Navigate > First Image | Home | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_LAST | Plugins > Image Viewer > Last Image | Image > Navigate > Last Image | End | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_ZOOM_IN | Plugins > Image Viewer > Zoom In | Image > Zoom > Zoom In | Ctrl+Plus | ImageView.cpp:230 CImageView::OnCommandRange | yes |
| ID_IMAGE_ZOOM_OUT | Plugins > Image Viewer > Zoom Out | Image > Zoom > Zoom Out | Ctrl+Minus | ImageView.cpp:230 CImageView::OnCommandRange | yes |
| ID_IMAGE_ZOOM_ACTUAL | Plugins > Image Viewer > Actual Size | Image > Zoom > Actual Size | Ctrl+0 | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_ZOOM_FIT | Plugins > Image Viewer > Fit Window | Image > Zoom > Fit Window | Ctrl+9 | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_ZOOM_FIT_WIDTH | Plugins > Image Viewer > Fit Width | Image > Zoom > Fit Width |  | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_ZOOM_FIT_HEIGHT | Plugins > Image Viewer > Fit Height | Image > Zoom > Fit Height |  | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_FULLSCREEN | Plugins > Image Viewer > Full Screen | Image > Full Screen | F11 | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_SLIDESHOW | Plugins > Image Viewer > Slideshow | Image > Slideshow |  | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_GIF_PAUSE | Plugins > Image Viewer > Pause / Play Animation | Image > Play or Pause Animation | Space | ImageView.cpp:232 CImageView::OnCommandRange | yes |
| ID_IMAGE_LEFT_ROTATE | Plugins > Image Viewer > Rotate Left (View) | Image > Rotate and Flip > Rotate Left (View) | Ctrl+L | ImageView.cpp:230 CImageView::OnCommandRange | yes |
| ID_IMAGE_RIGHT_ROTATE | Plugins > Image Viewer > Rotate Right (View) | Image > Rotate and Flip > Rotate Right (View) | Ctrl+R | ImageView.cpp:230 CImageView::OnCommandRange | yes |
| ID_IMAGE_MIRROR | Plugins > Image Viewer > Flip Horizontal (View) | Image > Rotate and Flip > Flip Horizontal (View) |  | ImageView.cpp:230 CImageView::OnCommandRange | yes |
| ID_IMAGE_FLIP | Plugins > Image Viewer > Flip Vertical (View) | Image > Rotate and Flip > Flip Vertical (View) |  | ImageView.cpp:230 CImageView::OnCommandRange | yes |
| ID_IMAGE_RETURN_ORIGINAL | Plugins > Image Viewer > Reset View | Image > Rotate and Flip > Reset View |  | ImageView.cpp:232 CImageView::OnCommandRange | yes |
| ID_IMAGE_EDIT | Plugins > Image Viewer > Edit Image... | Image > Edit > Edit Image... | Ctrl+E | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_CROP | Plugins > Image Viewer > Crop and Rotate... | Image > Edit > Crop and Rotate... |  | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_ADJUST | Plugins > Image Viewer > Adjust Colors... | Image > Edit > Adjust Colors... |  | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_MARKUP | Plugins > Image Viewer > Markup... | Image > Edit > Markup... |  | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_RESIZE | Plugins > Image Viewer > Resize... | Image > Edit > Resize... |  | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_EDIT_COPY | Plugins > Image Viewer > Copy Image To Clipboard | Image > File > Copy Image | Ctrl+C | ImageView.cpp:236 CImageView::OnCommandRange | yes |
| ID_IMAGE_RENAME | Plugins > Image Viewer > Rename... | Image > File > Rename... | F2 | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_RELOAD | Plugins > Image Viewer > Reload | Image > File > Reload | F5 | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_OPEN_LOCATION | Plugins > Image Viewer > Open File Location | Image > File > Open File Location |  | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_FILMSTRIP | Plugins > Image Viewer > Filmstrip | Image > Filmstrip |  | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_INFO | Plugins > Image Viewer > Image Information | Image > Image Information | Ctrl+I | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_IMAGE_DELETE | Plugins > Image Viewer > Delete | Image > File > Delete | Delete | ImageView.cpp:227 CImageView::OnCommandRange | yes |
| ID_PDF_FIND_TEXT | Plugins > PDF Viewer > Find... | PDF > Find > Find... | Ctrl+F | PdfView.cpp:901 CPdfView::OnCommandRange | yes |
| ID_PDF_FIND_NEXT | Plugins > PDF Viewer > Find Next | PDF > Find > Find Next | F3 | PdfView.cpp:903 CPdfView::OnCommandRange | yes |
| ID_PDF_FIND_PREVIOUS | Plugins > PDF Viewer > Find Previous | PDF > Find > Find Previous | Shift+F3 | PdfView.cpp:903 CPdfView::OnCommandRange | yes |
| ID_PDF_GOTO_PAGE | Plugins > PDF Viewer > Go to Page... | PDF > Go To > Go to Page... | Ctrl+G | PdfView.cpp:901 CPdfView::OnCommandRange | yes |
| ID_PDF_PAGING_DECREMENT | Plugins > PDF Viewer > Previous Page | PDF > Go To > Previous Page |  | PdfView.cpp:901 CPdfView::OnCommandRange | yes |
| ID_PDF_PAGING_INCREMENT | Plugins > PDF Viewer > Next Page | PDF > Go To > Next Page |  | PdfView.cpp:901 CPdfView::OnCommandRange | yes |
| ID_PDF_MINIMUM_DOCUMENT | Plugins > PDF Viewer > First Page | PDF > Go To > First Page | Ctrl+Home | PdfView.cpp:901 CPdfView::OnCommandRange | yes |
| ID_PDF_MAXIMUM_DOCUMENT | Plugins > PDF Viewer > Last Page | PDF > Go To > Last Page | Ctrl+End | PdfView.cpp:901 CPdfView::OnCommandRange | yes |
| ID_PDF_ZOOM_INCREMENT | Plugins > PDF Viewer > Zoom In | PDF > Zoom > Zoom In | Ctrl+Plus | PdfView.cpp:901 CPdfView::OnCommandRange | yes |
| ID_PDF_ZOOM_DECREMENT | Plugins > PDF Viewer > Zoom Out | PDF > Zoom > Zoom Out | Ctrl+Minus | PdfView.cpp:901 CPdfView::OnCommandRange | yes |
| ID_PDF_ZOOM_ONE_TO_ONE | Plugins > PDF Viewer > Actual Size | PDF > Zoom > Actual Size | Ctrl+0 | PdfView.cpp:901 CPdfView::OnCommandRange | yes |
| ID_PDF_ZOOM_FIT_PAGE | Plugins > PDF Viewer > Fit Page | PDF > Zoom > Fit Page |  | PdfView.cpp:903 CPdfView::OnCommandRange | yes |
| ID_PDF_ZOOM_FIT_WIDTH | Plugins > PDF Viewer > Fit Width | PDF > Zoom > Fit Width |  | PdfView.cpp:901 CPdfView::OnCommandRange | yes |
| ID_PDF_ROTATE_LEFT | Plugins > PDF Viewer > Rotate Left | PDF > Rotate > Rotate Left |  | PdfView.cpp:903 CPdfView::OnCommandRange | yes |
| ID_PDF_ROTATE_RIGHT | Plugins > PDF Viewer > Rotate Right | PDF > Rotate > Rotate Right |  | PdfView.cpp:903 CPdfView::OnCommandRange | yes |
| ID_PDF_TOOL_SELECT | Plugins > PDF Viewer > Select Text | PDF > Select Text |  | PdfView.cpp:903 CPdfView::OnCommandRange | yes |
| ID_PDF_TOOL_HAND | Plugins > PDF Viewer > Hand Tool | PDF > Hand Tool |  | PdfView.cpp:903 CPdfView::OnCommandRange | yes |
| ID_PDF_TOGGLE_SIDEBAR | Plugins > PDF Viewer > Thumbnails and Bookmarks | PDF > Thumbnails and Bookmarks |  | PdfView.cpp:903 CPdfView::OnCommandRange | yes |
| ID_MEDIA_PLAY | Plugins > Media Player > Play | Media > Play | Space | MediaView.cpp:50 OnPlayVideo | yes |
| ID_MEDIA_PAUSE | Plugins > Media Player > Pause | Media > Pause | Space | MediaView.cpp:51 OnPauseVideo | yes |
| ID_MEDIA_STOP | Plugins > Media Player > Stop | Media > Stop | Ctrl+Space | MediaView.cpp:52 OnStopVideo |  |
| ID_MEDIA_VOLUME_UP | Plugins > Media Player > Adjust Volume Up | Media > Volume > Volume Up | Mouse Wheel Up | MediaView.cpp:53 OnVolumeUp |  |
| ID_MEDIA_VOLUME_DOWN | Plugins > Media Player > Adjust Volume Down | Media > Volume > Volume Down | Mouse Wheel Down | MediaView.cpp:54 OnVolumeDown |  |
| ID_MEDIA_NEXT_FRAME | Plugins > Media Player > Fast Forward | Media > Fast Forward | Right Arrow | MediaView.cpp:55 OnNextFrame |  |
| ID_MEDIA_PREVIOUS_FRAME | Plugins > Media Player > Fast Reverse | Media > Rewind | Left Arrow | MediaView.cpp:56 OnPreviousFrame |  |
| ID_SWITCH_EPLORER_TO_ACTIVE_TAB | Explorer > Switch Focus To Active Tab | Workspace > Reveal Active File in Explorer | Ctrl+Shift+Q | MainFrm.cpp:208 CMainFrame::OnToolsSwitchFocusToActiveTab | yes |
| ID_TOOLS_AUTOREFRESH | Explorer > Enable Auto Refresh | Workspace > Refresh Explorer Automatically |  | MainFrm.cpp:204 CMainFrame::OnToolsAutoRefresh | yes |
| ID_TOOLS_PREVIEW_MODE | Explorer > Enable Preview Mode | Workspace > Preview Files on Selection |  | MainFrm.cpp:206 CMainFrame::OnToolsPreviewMode | yes |
| ID_MDI_SWITCH_TO_NEXT_TAB | Window > Switch To Next Tab | Workspace > Next Tab | Ctrl+Tab | MainFrm.cpp:296 CMainFrame::OnSwitchToNextTab | yes |
| ID_MDI_SWITCH_TO_PREVIOUS_TAB | Window > Switch To Previous Tab | Workspace > Previous Tab | Ctrl+Shift+Tab | MainFrm.cpp:297 CMainFrame::OnSwitchToPreviousTab | yes |
| ID_CURRENT_WINDOWS | (not in this menu) | Workspace > Manage Open Tabs... | Ctrl+Shift+W | MainFrm.cpp:132 CMainFrame::OnWindowManager | yes |
| ID_MDI_TAB_NEW_VERTICAL_TAB | Window > Move To Vertical Tab Group | Workspace > Tab Groups > New Vertical Tab Group | Ctrl+Numpad1 | MainFrm.cpp:294 CMainFrame::OnNewVerticalTabGroup | yes |
| ID_MDI_TAB_NEW_HORIZONTAL_TAB | Window > Move To Horizontal Tab Group | Workspace > Tab Groups > New Horizontal Tab Group | Ctrl+Numpad2 | MainFrm.cpp:295 CMainFrame::OnNewHorizontalTabGroup | yes |
| ID_MDI_TAB_MOVE_NEW_WINDOW | Window > Move To New VinaText Instance | Workspace > Move to New Window | Ctrl+Shift+N | MainFrm.cpp:298 CMainFrame::OnMDITabMoveToNewVinaText | yes |
| ID_VIEW_APP_SETTINGS | Settings > Application Settings | Settings > Settings Center... |  | MainFrm.cpp:234 CMainFrame::OnVinaTextSettings |  |
| ID_SYNTAX_CONFIGURATION | Settings > Language && Syntax Configuration... | Settings > Language && Syntax Configuration... |  | MainFrm.cpp:235 CMainFrame::OnSyntaxConfiguration |  |
| ID_VINATEXT_RELEASE_NOTE | Help > Release Notes... | Help > Release Notes |  | VinaTextApp.cpp:101 CVinaTextApp::OnHelpReleaseNotes |  |
| ID_VINATEXT_REPORT_ISSUE | Help > Report An Issue | Help > Report an Issue |  | VinaTextApp.cpp:100 CVinaTextApp::OnHelpReportIssue |  |
| ID_APP_ABOUT | Help > About VinaText | Help > About VinaText |  | VinaTextApp.cpp:103 CVinaTextApp::OnHelpAppAbout |  |

## IDR_TREEFILECTRL_POPUP

| Command ID | Old location | New location | Shortcut | Handler | State handler |
|---|---|---|---|---|---|
| ID_TREEFILECTRL_OPEN | Open Path > Open By Default Application | Open with Default Application | Ctrl+Enter | FileExplorerCtrl.cpp:163 CFileExplorerCtrl::OnOpen | yes |
| ID_TREEFILECTRL_OPEN_ALL_BY_VINATEXT | Open Path > Open All Files In Folder | Open All Files in Folder |  | FileExplorerCtrl.cpp:219 CFileExplorerCtrl::OnOpenAllFileByVinaText |  |
| ID_TREEFILECTRL_CLOSE | Close Active File | Close File | Ctrl+W | FileExplorerCtrl.cpp:165 CFileExplorerCtrl::OnClose |  |
| ID_TREEFILECTRL_CREATEFILE | Create New > New File | New > File | Ctrl+N | FileExplorerCtrl.cpp:180 CFileExplorerCtrl::OnCreateFile |  |
| ID_TREEFILECTRL_CREATEFOLDER | Create New > New Folder | New > Folder | Ctrl+M | FileExplorerCtrl.cpp:168 CFileExplorerCtrl::OnCreateFolder |  |
| ID_TREEFILECTRL_FILE_SAVE_AS | Save Active File At Here | Save Active File Here... | Ctrl+S | FileExplorerCtrl.cpp:204 CFileExplorerCtrl::OnOptionsEditFileSaveAs |  |
| ID_TREEFILECTRL_CUT | (not in this menu) | Cut | Ctrl+X | FileExplorerCtrl.cpp:205 CFileExplorerCtrl::OnCut |  |
| ID_TREEFILECTRL_COPY | (not in this menu) | Copy | Ctrl+C | FileExplorerCtrl.cpp:206 CFileExplorerCtrl::OnCopy |  |
| ID_TREEFILECTRL_PASTE | (not in this menu) | Paste | Ctrl+V | FileExplorerCtrl.cpp:207 CFileExplorerCtrl::OnPaste | yes |
| ID_TREEFILECTRL_RENAME | Rename | Rename | F2 | FileExplorerCtrl.cpp:161 CFileExplorerCtrl::OnRename | yes |
| ID_TREEFILECTRL_DELETE | Send To Recycle Bin | Move to Recycle Bin | Delete | FileExplorerCtrl.cpp:166 CFileExplorerCtrl::OnDelete | yes |
| ID_TREEFILECTRL_REMOVE_FOLDER | Remove From Explorer | Remove from Explorer | Ctrl+Delete | FileExplorerCtrl.cpp:175 CFileExplorerCtrl::OnRemoveFolderFromWorkSpace |  |
| ID_TREEFILECTRL_SHOW_RECYCLE_BIN | Restore From Recycle Bin | Open Recycle Bin |  | FileExplorerCtrl.cpp:181 CFileExplorerCtrl::OnOpenRecycleBin |  |
| ID_TREEFILECTRL_GET_FULL_FILE_PATH | Get Path String > Get Full Path | Copy Path > Full Path | Ctrl+Shift+C | FileExplorerCtrl.cpp:182 CFileExplorerCtrl::OnGetFullPath |  |
| ID_TREEFILECTRL_GET_FULL_FILE_PATH_DOUBLE_SLASH | Get Path String > Get Full Path Double Slash (\\) | Copy Path > Full Path with Double Backslashes (\\\\) |  | FileExplorerCtrl.cpp:184 CFileExplorerCtrl::OnGetFullPathDoubleSlash |  |
| ID_TREEFILECTRL_GET_FULL_FILE_PATH_FORWARD_SLASH | Get Path String > Get Full Path Forward Slash (/) | Copy Path > Full Path with Forward Slashes (/) |  | FileExplorerCtrl.cpp:185 CFileExplorerCtrl::OnGetFullPathForwardSlash |  |
| ID_TREEFILECTRL_GET_FULL_FILE_PATH_DOUBLE_QUOTE | Get Path String > Get Full Path Double Quote | Copy Path > Full Path with Double Quotes |  | FileExplorerCtrl.cpp:183 CFileExplorerCtrl::OnGetFullPathDoubleQuote |  |
| ID_TREEFILECTRL_GET_FOLDER_PATH | Get Path String > Get Container Path | Copy Path > Containing Folder Path |  | FileExplorerCtrl.cpp:186 CFileExplorerCtrl::OnGetContainerPath |  |
| ID_TREEFILECTRL_GET_FILE_NAME | Get Path String > Get Path Name | Copy Path > Name |  | FileExplorerCtrl.cpp:187 CFileExplorerCtrl::OnGetName |  |
| ID_TREEFILECTRL_SEARCH_FILES | Folder Operations > Search/Navigate At Path | Search in Folder > Find Files... | Ctrl+F | FileExplorerCtrl.cpp:203 CFileExplorerCtrl::OnOptionsEditSearchFiles |  |
| ID_TREEFILECTRL_SEARCH_ON_FOLDER | Folder Operations > Search Text At Path | Search in Folder > Find Text... | Ctrl+Shift+F | FileExplorerCtrl.cpp:201 CFileExplorerCtrl::OnOptionsEditSearchText |  |
| ID_TREEFILECTRL_REPLACE_ON_FOLDER | Folder Operations > Replace Text At Path | Search in Folder > Replace Text... | Ctrl+Shift+H | FileExplorerCtrl.cpp:202 CFileExplorerCtrl::OnOptionsEditReplaceOnfolder |  |
| ID_TREEFILECTRL_LIST_ALL_FILE | Folder Operations > Search All Files At Path | Search in Folder > List All Files | Ctrl+D | FileExplorerCtrl.cpp:199 CFileExplorerCtrl::OnOptionsEditListAllFile |  |
| ID_TREEFILECTRL_LIST_ALL_FOLDER | Folder Operations > Search All Folders At Path | Search in Folder > List All Folders | Ctrl+Shift+D | FileExplorerCtrl.cpp:200 CFileExplorerCtrl::OnOptionsEditListAllFolder |  |
| ID_TREEFILECTRL_OPEN_NEW_CMD_TAB | Open Terminal > New CMD Terminal Tab | Terminal > New Command Prompt Tab |  | FileExplorerCtrl.cpp:188 CFileExplorerCtrl::OnTerminalOpenNewCMDTab |  |
| ID_TREEFILECTRL_OPEN_NEW_POWERSHELL_TAB | Open Terminal > New Power Shell Terminal Tab | Terminal > New PowerShell Tab | Ctrl+Alt+T | FileExplorerCtrl.cpp:189 CFileExplorerCtrl::OnTerminalOpenNewPowerShellTab |  |
| ID_TREEFILECTRL_OPEN_NEW_WSL_TAB | Open Terminal > New WSL Terminal Tab | Terminal > New WSL Tab |  | FileExplorerCtrl.cpp:190 CFileExplorerCtrl::OnTerminalOpenNewWSLTab |  |
| ID_TREEFILECTRL_OPEN_CMD | Open Terminal > Open CMD Window | Terminal > Open Command Prompt Window |  | FileExplorerCtrl.cpp:193 CFileExplorerCtrl::OnOpenCMDHere |  |
| ID_TREEFILECTRL_OPEN_POWERSHELL | Open Terminal > Open Power Shell Window | Terminal > Open PowerShell Window |  | FileExplorerCtrl.cpp:197 CFileExplorerCtrl::OnOpenPowerShellHere |  |
| ID_TREEFILECTRL_OPEN_WSL | Open Terminal > Open WSL Window | Terminal > Open WSL Window |  | FileExplorerCtrl.cpp:198 CFileExplorerCtrl::OnOpenGitWslHere |  |
| ID_TREEFILECTRL_RUN_ACTIVE_FILE | Open Terminal > Run Selected Path | Terminal > Run Selected Path |  | FileExplorerCtrl.cpp:191 CFileExplorerCtrl::OnTerminalRunActiveFile | yes |
| ID_TREEFILECTRL_SETSELECTEDPATH | Go to Path | Navigate > Go to Path... | Ctrl+G | FileExplorerCtrl.cpp:176 CFileExplorerCtrl::OnJumpToPath |  |
| ID_TREEFILECTRL_UPONELEVEL | Go to Parent Folder | Navigate > Go to Parent Folder | Backspace | FileExplorerCtrl.cpp:210 CFileExplorerCtrl::OnUpOneLevel | yes |
| ID_TREEFILECTRL_SETROOTFOLDER | Display This Path Only | Navigate > Show This Folder Only | Tab | FileExplorerCtrl.cpp:177 CFileExplorerCtrl::OnSetAsWorkspaceFolder |  |
| ID_TREEFILECTRL_BACK_TO_ORIGINAL | Back To Desktop | Navigate > Back to Desktop | Shift+Tab | FileExplorerCtrl.cpp:178 CFileExplorerCtrl::OnBackToOriginalExplorer |  |
| ID_TREEFILECTRL_EXPAND_ALL | Expand Folder (All Sub) | Navigate > Expand All Subfolders | Ctrl+Shift+N | FileExplorerCtrl.cpp:170 CFileExplorerCtrl::OnExpandAll |  |
| ID_TREEFILECTRL_COLLAPSE_ALL | Collapse Folder (All Sub) | Navigate > Collapse All Subfolders | Ctrl+Shift+M | FileExplorerCtrl.cpp:171 CFileExplorerCtrl::OnCollapseAll |  |
| ID_TREEFILECTRL_COLLAPSE_PARENT | Collapse Current Folder | Navigate > Collapse Containing Folder | Ctrl+Shift+M | FileExplorerCtrl.cpp:172 CFileExplorerCtrl::OnCollapseParent |  |
| ID_TREEFILECTRL_FILENAME_FILTER | Set File Extension Filter | Navigate > Filter by Extension... |  | FileExplorerCtrl.cpp:179 CFileExplorerCtrl::OnSetFileExtensionFilter |  |
| ID_TREEFILECTRL_BOOKMARKPATH | Bookmark Path | Bookmark Path | Ctrl+B | FileExplorerCtrl.cpp:174 CFileExplorerCtrl::OnBookMarkPath |  |
| ID_TREEFILECTRL_LOAD_AUTOCOMPLETE | Add Autocomplete Dataset | Use as Autocomplete Word List |  | FileExplorerCtrl.cpp:222 CFileExplorerCtrl::OnLoadAutoCompleteDataset |  |
| ID_TREEFILECTRL_REFRESH | Refresh | Refresh | F5 | FileExplorerCtrl.cpp:209 CFileExplorerCtrl::OnRefresh |  |
| ID_TREEFILECTRL_OPEN_CONTAINER | Open Path > Open Container Folder | Show in Windows Explorer | Ctrl+E | FileExplorerCtrl.cpp:220 CFileExplorerCtrl::OnOpenFileContainer |  |
| ID_TREEFILECTRL_SHOW_SYSTEM_MENU | Show System Menu | Windows Context Menu | Shift+Right-click | FileExplorerCtrl.cpp:215 CFileExplorerCtrl::OnShowSystemMenu |  |
| ID_TREEFILECTRL_PROPERTIES | Show Properties | Properties | Ctrl+P | FileExplorerCtrl.cpp:159 CFileExplorerCtrl::OnProperties | yes |

## IDR_MDI_TAB_POPUP

| Command ID | Old location | New location | Shortcut | Handler | State handler |
|---|---|---|---|---|---|
| ID_FILE_SAVE | Save | Save | Ctrl+S | EditorDoc.cpp:47 OnFileSave, ImageDoc.cpp:125 OnFileSave | yes |
| ID_FILE_SAVE_AS | Save As... | Save As... | Ctrl+Shift+S | EditorDoc.cpp:48 OnFileSaveAs, ImageDoc.cpp:126 OnFileSaveAs | yes |
| ID_FILE_SAVE_ALL | Save All | Save All |  | EditorDoc.cpp:49 OnFileSaveAll, ImageDoc.cpp:127 OnFileSaveAll |  |
| ID_MDI_TAB_RELOAD | File Operation > Reload File | Reload from Disk | F4 | MainFrm.cpp:291 CMainFrame::OnReLoadDocument | yes |
| ID_MDI_TAB_CLOSE | Close | Close | Ctrl+W | MainFrm.cpp:265 CMainFrame::OnCloseDocument | yes |
| ID_MDI_TAB_CLOSE_ALL_DOC_BUT_THIS | Close All > Close All But This | Close Multiple > Close Others |  | MainFrm.cpp:261 CMainFrame::OnCloseAllDocumentButThis |  |
| ID_MDI_TAB_CLOSE_ALL_DOC_LEFT | Close All > Close All Left | Close Multiple > Close Tabs to the Left |  | MainFrm.cpp:263 CMainFrame::OnCloseAllDocumentLeft |  |
| ID_MDI_TAB_CLOSE_ALL_DOC_RIGHT | Close All > Close All Right | Close Multiple > Close Tabs to the Right |  | MainFrm.cpp:264 CMainFrame::OnCloseAllDocumentRight |  |
| ID_MDI_TAB_CLOSE_ALL_UNCHANGE_FILE | Close All > Close All Unchanged | Close Multiple > Close Unchanged |  | MainFrm.cpp:266 CMainFrame::OnCloseAllDocumentUnmodified |  |
| ID_MDI_TAB_CLOSE_ALL_DOC | Close All > Close All | Close Multiple > Close All | Ctrl+Alt+F4 | MainFrm.cpp:262 CMainFrame::OnCloseAllDocument | yes |
| ID_MDI_TAB_NEW_FILE | New File | New File | Ctrl+N | MainFrm.cpp:304 CMainFrame::OnMDINewFile |  |
| ID_MDI_TAB_NEW_FILE_VERTICAL_GROUP | New File In New Tab Group | New File in New Tab Group |  | MainFrm.cpp:305 CMainFrame::OnMDINewFileInNewGroup |  |
| ID_MDI_TAB_GET_FULL_FILE_PATH | Get Path String > Get Full Path | Copy Name or Path > Full Path |  | MainFrm.cpp:270 CMainFrame::OnGetFullPath |  |
| ID_MDI_TAB_GET_FULL_FILE_PATH_DOUBLE_SLASH | Get Path String > Get Full Path Double Slash (\\) | Copy Name or Path > Full Path with Double Backslashes (\\\\) |  | MainFrm.cpp:271 CMainFrame::OnGetFullPathDoubleSlash |  |
| ID_MDI_TAB_GET_FULL_FILE_PATH_FORWARD_SLASH | Get Path String > Get Full Path Forward Slash (/) | Copy Name or Path > Full Path with Forward Slashes (/) |  | MainFrm.cpp:272 CMainFrame::OnGetFullPathForwardSlash |  |
| ID_MDI_TAB_GET_FULL_FILE_PATH_DOUBLE_QUOTE | Get Path String > Get Full Path Double Quote | Copy Name or Path > Full Path with Double Quotes |  | MainFrm.cpp:258 CMainFrame::OnOptionGetFullFilePathDoubleQuote |  |
| ID_MDI_TAB_GET_FOLDER_PATH | Get Path String > Get Container Path | Copy Name or Path > Containing Folder Path |  | MainFrm.cpp:273 CMainFrame::OnGetFolderPath |  |
| ID_MDI_TAB_GET_FILE_NAME | Get Path String > Get Tab Name | Copy Name or Path > File Name |  | MainFrm.cpp:274 CMainFrame::OnGetFileName |  |
| ID_MDI_TAB_GET_FILE_NAME_NO_EXTENSION | Get Path String > Get Tab Name No Extension | Copy Name or Path > File Name without Extension |  | MainFrm.cpp:275 CMainFrame::OnGetFileNameNoExtension |  |
| ID_MDI_TAB_RENAME | File Operation > Rename File | File Operations > Rename... | F2 | MainFrm.cpp:290 CMainFrame::OnRenameDocument | yes |
| ID_MDI_TAB_CLONE_FILE | File Operation > Clone File | File Operations > Clone File | Ctrl+F3 | MainFrm.cpp:301 CMainFrame::OnMDITabCloneFile | yes |
| ID_MDI_TAB_FILE_COPY | File Operation > Copy File To Clipboard | File Operations > Copy File to Clipboard |  | MainFrm.cpp:292 CMainFrame::OnCopyDocument | yes |
| ID_MDI_TAB_BOOKMARK_FILE | File Operation > Bookmark File | File Operations > Bookmark File | Ctrl+B | MainFrm.cpp:259 CMainFrame::OnDocumentBookMark | yes |
| ID_MDI_TAB_FILE_CHROME | File Operation > Open File In Chrome | File Operations > Open in Chrome |  | MainFrm.cpp:306 CMainFrame::OnMDITabOpenInChrome | yes |
| ID_MDI_TAB_FILE_EDGE | File Operation > Open File In Edge | File Operations > Open in Edge |  | MainFrm.cpp:307 CMainFrame::OnMDITabOpenInEdge | yes |
| ID_MDI_TAB_FILE_FIREFOX | File Operation > Open File In Firefox | File Operations > Open in Firefox |  | MainFrm.cpp:308 CMainFrame::OnMDITabOpenInFireFox | yes |
| ID_MDI_TAB_DELETE_FILE | File Operation > Send File To Recycle Bin | File Operations > Move to Recycle Bin | Delete | MainFrm.cpp:269 CMainFrame::OnDeleteFile | yes |
| ID_MDI_TAB_OPEN_CONTAINER_FOLDER | Reveal in Container Folder | Open Containing Folder | Ctrl+E | MainFrm.cpp:276 CMainFrame::OnOpenContainerFolder | yes |
| ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER | Reveal in File Explorer | Reveal in File Explorer Panel | Ctrl+Shift+Q | MainFrm.cpp:278 CMainFrame::OnOpenFileExplorer | yes |
| ID_MDI_TAB_NEW_VERTICAL_TAB | New Vertical Tab Group | Move Tab > New Vertical Tab Group | Ctrl+Numpad1 | MainFrm.cpp:294 CMainFrame::OnNewVerticalTabGroup | yes |
| ID_MDI_TAB_NEW_HORIZONTAL_TAB | New Horizontal Tab Group | Move Tab > New Horizontal Tab Group | Ctrl+Numpad2 | MainFrm.cpp:295 CMainFrame::OnNewHorizontalTabGroup | yes |
| ID_MDI_TAB_MOVE_NEXT_TAB | Move To Next Tab Group | Move Tab > Next Tab Group |  | MainFrm.cpp:299 CMainFrame::OnMDITabMoveToNextGroup |  |
| ID_MDI_TAB_MOVE_PREVIOUS_TAB | Move To Previous Tab Group | Move Tab > Previous Tab Group |  | MainFrm.cpp:300 CMainFrame::OnMDITabMoveToPreviousGroup | yes |
| ID_MDI_TAB_MOVE_ALL_NEXT_TAB | Move All To Next Tab Group | Move Tab > All to Next Tab Group |  | MainFrm.cpp:302 CMainFrame::OnMDITabMoveAllToNextGroup |  |
| ID_MDI_TAB_MOVE_ALL_PREVIOUS_TAB | Move All To Previous Tab Group | Move Tab > All to Previous Tab Group |  | MainFrm.cpp:303 CMainFrame::OnMDITabMoveAllToPreviousGroup |  |
| ID_MDI_TAB_MOVE_NEW_WINDOW | Move To New VinaText Instance | Move Tab > New Window | Ctrl+Shift+N | MainFrm.cpp:298 CMainFrame::OnMDITabMoveToNewVinaText | yes |

## IDR_EDITOR_POPUP

| Command ID | Old location | New location | Shortcut | Handler | State handler |
|---|---|---|---|---|---|
| ID_EDIT_OPEN_FROM_SELECTION | Open Path | Open Path |  | EditorView.cpp:379 OnEditOpenFromSelection |  |
| ID_EDIT_REVEAL_PATH_FROM_SELECTION | Reveal Path In Explorer | Reveal Path in Explorer |  | EditorView.cpp:380 OnEditRevealFromSelection |  |
| ID_EDIT_UNDO | (not in this menu) | Undo | Ctrl+Z | EditorView.cpp:231 OnOptionsEditUndo, ImageView.cpp:240 CImageView::OnEditUndo | yes |
| ID_EDIT_REDO | (not in this menu) | Redo | Ctrl+Y | EditorView.cpp:249 OnOptionsEditRedo, ImageView.cpp:241 CImageView::OnEditRedo | yes |
| ID_EDIT_CUT | Cut | Cut | Ctrl+X | EditorView.cpp:133 OnOptionsEditCut, ProjectManager.cpp:39 OnEditCut | yes |
| ID_EDIT_COPY | Copy > Copy Selection/Line | Copy | Ctrl+C | BookmarkWindow.cpp:822 CBookmarkList::OnEditCopy, EditorView.cpp:129 OnOptionsEditCopy | yes |
| ID_EDIT_PASTE | Paste > Paste As Plain Text | Paste | Ctrl+V | EditorView.cpp:214 OnOptionsEditPaste | yes |
| ID_OPTIONS_COPY_WITH_QUOTE | Copy > Copy With Double Quote | Copy Special > Copy with Double Quotes |  | EditorView.cpp:130 OnOptionsEditCopyWithQuote |  |
| ID_EDIT_COPY_VISIBLE_LINE | Copy > Copy All Visible Lines | Copy Special > Copy All Visible Lines |  | EditorView.cpp:131 OnOptionsEditVisibleCopy |  |
| ID_EDIT_PASTE_HTML | Paste > Paste As HTML | Paste Special > Paste as HTML |  | EditorView.cpp:216 OnOptionsEditPasteHTML | yes |
| ID_EDIT_PASTE_RFT | Paste > Paste As Rich Text Format | Paste Special > Paste as Rich Text |  | EditorView.cpp:218 OnOptionsEditPasteRFT | yes |
| ID_EDIT_PATSE_DOUBLE_QUOTE | Paste > Paste As Double Quote | Paste Special > Paste with Double Quotes | Ctrl+Shift+V | EditorView.cpp:220 OnPasteWithDoubleQuote | yes |
| ID_EDIT_PATSE_FORWARD_SLASH | Paste > Paste As Forward Slash (/) | Paste Special > Paste with Forward Slashes (/) |  | EditorView.cpp:222 OnPasteWithForwardSlash | yes |
| ID_EDIT_PATSE_BEGIN_ALL_FILE | Paste > Paste At Beginning All Files | Paste Special > Paste at Start of All Files |  | EditorView.cpp:224 OnPasteAtBeginAllFile | yes |
| ID_EDIT_PATSE_END_ALL_FILE | Paste > Paste At Ending All Files | Paste Special > Paste at End of All Files |  | EditorView.cpp:225 OnPasteAtEndAllFile | yes |
| ID_EDIT_COPY_HISTORY | Paste > Show Copy History | Paste Special > Clipboard History | Windows+V | EditorView.cpp:132 OnOptionsEditShowCopyHistory |  |
| ID_EDIT_EMPTY_CLIPBOARD | Paste > Clear Copy History | Paste Special > Clear Clipboard |  | EditorView.cpp:462 OnEmptyClipboard |  |
| ID_EDIT_SELECT_ALL | Select All | Select All | Ctrl+A | BookmarkWindow.cpp:825 CBookmarkList::OnEditSelectAll, EditorView.cpp:251 OnOptionsEditSelectAll | yes |
| ID_EDIT_DUPLICATE_SELECTION | (not in this menu) | Lines > Duplicate Line or Selection | Ctrl+Shift+D | EditorView.cpp:312 OnOptionsDuplicateSelection | yes |
| ID_EDIT_MOVE_SELECTED_LINE_UP | (not in this menu) | Lines > Move Line Up | Alt+Up | EditorView.cpp:325 OnOptionsMoveSelectedLineUp | yes |
| ID_EDIT_MOVE_SELECTED_LINE_DOWN | (not in this menu) | Lines > Move Line Down | Alt+Down | EditorView.cpp:326 OnOptionsMoveSelectedLineDown | yes |
| ID_EDIT_DELETE_LINE | (not in this menu) | Lines > Delete Line |  | EditorView.cpp:466 OnOptionsDeleteLine | yes |
| ID_EDITOR_COMMENT | Comment | Comment | Ctrl+Shift+C | EditorView.cpp:260 OnEditComment | yes |
| ID_EDITOR_UNCOMMENT | Uncomment | Uncomment | Ctrl+Shift+X | EditorView.cpp:262 OnEditUnComment | yes |
| ID_EDIT_SPELL_CHECK | Spell Checking | Check Spelling |  | EditorView.cpp OnOptionsEditSpellChecker | yes |
| ID_EDIT_SPELL_CHECK_REPLACE | (not in this menu) | Replace Misspelled Word... |  | EditorView.cpp OnOptionsEditMisspelledReplaceWith | yes
| ID_SPELL_SUGGESTION_FIRST..LAST | (new) | top of the menu, on a misspelled word: up to 5 suggestions, the best one in bold |  | EditorView.cpp OnSpellSuggestion |  |
| ID_SPELL_ADD_TO_DICTIONARY | (new) | top of the menu, on a misspelled word: Add to Dictionary |  | EditorView.cpp OnSpellAddToDictionary |  |
| ID_SPELL_IGNORE_ALL | (new) | top of the menu, on a misspelled word: Ignore All |  | EditorView.cpp OnSpellIgnoreAll |  |
| ID_OPTIONS_WRAPLINE | Word Wrap Mode | Word Wrap | Ctrl+Alt+Z | EditorView.cpp:282 OnOptionsWrapLine | yes |
| ID_DOCUMENT_SET_READ_ONLY | Disable Edit Mode | Read-Only | Ctrl+J | EditorView.cpp:450 OnDocumentSetReadOnly | yes |
| ID_START_MONITER_FILE | Realtime Update Content | Monitor File Changes |  | EditorView.cpp:384 OnOptionsStartMoniterFile | yes |
| ID_DOCUMENT_FILE_SUMMARY | Dump File Information | File Information... |  | MainFrm.cpp CMainFrame::OnFileInformation (opens the File Information window) | yes |
| ID_DOCUMENT_SHOW_MENU_SYSTEM | Show System Menu | Windows Context Menu | Shift+Right-click | EditorView.cpp:433 OnDocumentShowSystemMenu |  |

## IDR_TEXT_RESULT_WINDOW_CONTEXT_MENU

| Command ID | Old location | New location | Shortcut | Handler | State handler |
|---|---|---|---|---|---|
| ID_EDIT_SEARCH_RESULT_WINDOWN_REVEALPATH | Reveal In Explorer | Reveal in File Explorer Panel | Double Click | SearchResultWindow.cpp:1075 CSearchResultList::OnEditRevealPath |  |
| ID_EDIT_LOG_TO_EDITOR | View In Editor | View in Editor | Ctrl+E | BookmarkWindow.cpp:827 CBookmarkList::OnEditViewLogInEditor, FindResult.cpp:277 CResultList::OnEditViewLogInEditor |  |
| ID_EDIT_COPY | Copy Full Row | Copy Rows | Ctrl+C | BookmarkWindow.cpp:822 CBookmarkList::OnEditCopy, EditorView.cpp:129 OnOptionsEditCopy | yes |
| ID_EDIT_COPY_FULL_PATH | Copy Full Path | Copy Full Path | Ctrl+Shift+C | PathResultWindow.cpp:1068 CPathResultList::OnEditCopyFullPath, SearchResultWindow.cpp:1076 CSearchResultList::OnEditCopyFullPath |  |
| ID_EDIT_SELECT_ALL | Select All | Select All | Ctrl+A | BookmarkWindow.cpp:825 CBookmarkList::OnEditSelectAll, EditorView.cpp:251 OnOptionsEditSelectAll | yes |
| ID_EDIT_COUNT_SELECTION | Count Selection | Count Selection | Ctrl+R | PathResultWindow.cpp:1069 CPathResultList::OnEditCountSelection, SearchResultWindow.cpp:1077 CSearchResultList::OnEditCountSelection |  |
| ID_EDIT_SAVE_LOG_TO_FILE | Save As File Excel | Save to Excel... | Ctrl+S | BookmarkWindow.cpp:826 CBookmarkList::OnEditSaveToFile, FindResult.cpp:276 CResultList::OnEditSaveToFile |  |
| ID_EDIT_DELETE_FROM_LIST | Delete Rows | Remove Rows | Delete | PathResultWindow.cpp:1064 CPathResultList::OnEditDelete, SearchResultWindow.cpp:1071 CSearchResultList::OnEditDelete |  |
| ID_EDIT_CLEAR_ALL | Delete All | Clear Results | Ctrl+Delete | BookmarkWindow.cpp:823 CBookmarkList::OnEditClear, BracketOutLineDlg.cpp:213 CBracketOutLineDlg::OnEditClear |  |
| ID_EDIT_SEND_RECYCLE_BIN | Send File To Recycle Bin | Move File to Recycle Bin | Shift+Delete | PathResultWindow.cpp:1071 CPathResultList::OnEditSendToRecyclebin, SearchResultWindow.cpp:1078 CSearchResultList::OnEditSendToRecyclebin |  |

## IDR_PATH_RESULT_WINDOW_CONTEXT_MENU

| Command ID | Old location | New location | Shortcut | Handler | State handler |
|---|---|---|---|---|---|
| ID_EDIT_PATH_RESULT_WINDOWN_REVEALPATH | Reveal In Explorer | Reveal in File Explorer Panel | Ctrl+Shift+Q | PathResultWindow.cpp:1067 CPathResultList::OnEditRevealPath |  |
| ID_EDIT_LOG_TO_EDITOR | View In Editor | View in Editor | Ctrl+E | BookmarkWindow.cpp:827 CBookmarkList::OnEditViewLogInEditor, FindResult.cpp:277 CResultList::OnEditViewLogInEditor |  |
| ID_EDIT_COPY | Copy Full Row | Copy Rows | Ctrl+C | BookmarkWindow.cpp:822 CBookmarkList::OnEditCopy, EditorView.cpp:129 OnOptionsEditCopy | yes |
| ID_EDIT_COPY_FULL_PATH | Copy Full Path | Copy Full Path | Ctrl+Shift+C | PathResultWindow.cpp:1068 CPathResultList::OnEditCopyFullPath, SearchResultWindow.cpp:1076 CSearchResultList::OnEditCopyFullPath |  |
| ID_EDIT_SELECT_ALL | Select All | Select All | Ctrl+A | BookmarkWindow.cpp:825 CBookmarkList::OnEditSelectAll, EditorView.cpp:251 OnOptionsEditSelectAll | yes |
| ID_EDIT_COUNT_SELECTION | Count Selection | Count Selection | Ctrl+R | PathResultWindow.cpp:1069 CPathResultList::OnEditCountSelection, SearchResultWindow.cpp:1077 CSearchResultList::OnEditCountSelection |  |
| ID_EDIT_SAVE_LOG_TO_FILE | Save As File Excel | Save to Excel... | Ctrl+S | BookmarkWindow.cpp:826 CBookmarkList::OnEditSaveToFile, FindResult.cpp:276 CResultList::OnEditSaveToFile |  |
| ID_EDIT_DELETE_FROM_LIST | Delete Rows | Remove Rows | Delete | PathResultWindow.cpp:1064 CPathResultList::OnEditDelete, SearchResultWindow.cpp:1071 CSearchResultList::OnEditDelete |  |
| ID_EDIT_CLEAR_ALL | Delete All | Clear Results | Ctrl+Delete | BookmarkWindow.cpp:823 CBookmarkList::OnEditClear, BracketOutLineDlg.cpp:213 CBracketOutLineDlg::OnEditClear |  |
| ID_EDIT_SEND_RECYCLE_BIN | Send Path To Recycle Bin | Move Path to Recycle Bin | Shift+Delete | PathResultWindow.cpp:1071 CPathResultList::OnEditSendToRecyclebin, SearchResultWindow.cpp:1078 CSearchResultList::OnEditSendToRecyclebin |  |

## IDR_BOOKMARK_WINDOW_CONTEXT_MENU

| Command ID | Old location | New location | Shortcut | Handler | State handler |
|---|---|---|---|---|---|
| ID_EDIT_BOOKMARK_WINDOWN_REVEALPATH | Reveal In Explorer | Reveal in File Explorer Panel | Double Click | BookmarkWindow.cpp:828 CBookmarkList::OnEditRevealPath |  |
| ID_EDIT_LOG_TO_EDITOR | View In Editor | View in Editor | Ctrl+E | BookmarkWindow.cpp:827 CBookmarkList::OnEditViewLogInEditor, FindResult.cpp:277 CResultList::OnEditViewLogInEditor |  |
| ID_EDIT_COPY | Copy Full Row | Copy Rows | Ctrl+C | BookmarkWindow.cpp:822 CBookmarkList::OnEditCopy, EditorView.cpp:129 OnOptionsEditCopy | yes |
| ID_EDIT_SELECT_ALL | Select All | Select All | Ctrl+A | BookmarkWindow.cpp:825 CBookmarkList::OnEditSelectAll, EditorView.cpp:251 OnOptionsEditSelectAll | yes |
| ID_EDIT_SAVE_LOG_TO_FILE | Save As File Excel | Save to Excel... | Ctrl+S | BookmarkWindow.cpp:826 CBookmarkList::OnEditSaveToFile, FindResult.cpp:276 CResultList::OnEditSaveToFile |  |
| ID_EDIT_CLEAR_SELECTED | Delete Bookmark | Remove Bookmark | Delete | BookmarkWindow.cpp:824 CBookmarkList::OnEditClearSelected |  |
| ID_EDIT_CLEAR_ALL | Delete All | Remove All Bookmarks | Ctrl+Delete | BookmarkWindow.cpp:823 CBookmarkList::OnEditClear, BracketOutLineDlg.cpp:213 CBracketOutLineDlg::OnEditClear |  |

## Minimap shortcut menu

Built in code (MinimapWnd.cpp, CMinimapWnd::OnContextMenu). The main frame runs the commands.

| Command ID | Item | Handler | State handler |
|---|---|---|---|
| ID_VIEW_MINIMAP | Hide Minimap | MainFrm.cpp CMainFrame::OnViewMinimap | yes |
| ID_MINIMAP_CHARACTERS | Characters | MainFrm.cpp CMainFrame::OnMinimapOption | yes (radio) |
| ID_MINIMAP_BLOCKS | Blocks | MainFrm.cpp CMainFrame::OnMinimapOption | yes (radio) |
| ID_MINIMAP_MOVE_LEFT, ID_MINIMAP_MOVE_RIGHT | Move to Left or Move to Right (only the one that applies) | MainFrm.cpp CMainFrame::OnMinimapOption | yes |
| ID_VIEW_MINIMAP_SETTINGS | Minimap Settings... | MainFrm.cpp CMainFrame::OnViewMinimapSettings |  |
