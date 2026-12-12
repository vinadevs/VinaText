/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "EditorDoc.h"
#include "MinimapWnd.h"
#include "Editor.h"
#include "ViewBase.h"
#include "StringHelper.h"
#include "SpellChecker.h"

class CMainFrame;

#define UMW_EDITOR_TEXT_MODIFIED (WM_APP + 321) // coalesced "text changed" side effects
#define UMW_UNDO_SELECTION_COMMIT (WM_APP + 322) // record the selections after a multi-selection edit
#define UMW_UNDO_SELECTION_RESTORE (WM_APP + 323) // restore selections after an undo/redo
#define UMW_EDITOR_TAKE_FOCUS (WM_APP + 324) // a new document: the keyboard goes to its editor

// One Scintilla selection (positions are document byte offsets)
struct EditorSelectionRange
{
	int caret = 0;
	int anchor = 0;
	int caretVS = 0;  // virtual space after caret
	int anchorVS = 0; // virtual space after anchor
	int Start() const { return caret < anchor ? caret : anchor; }
	int End() const { return caret < anchor ? anchor : caret; }
	bool operator==(const EditorSelectionRange& o) const { return caret == o.caret && anchor == o.anchor && caretVS == o.caretVS && anchorVS == o.anchorVS; }
};
using EditorSelectionSnapshot = std::vector<EditorSelectionRange>;

// Selections before/after one multi-selection edit, restored by undo/redo
struct EditorUndoSelectionState
{
	EditorSelectionSnapshot selections;
	int nMain = 0;
	bool bRectangular = false;
	EditorSelectionRange rectangular; // anchor/caret (+ virtual space) of a column selection
};
struct EditorUndoSelectionEntry
{
	EditorUndoSelectionState before;
	EditorUndoSelectionState after;
	bool bHasAfter = false;
};

class CEditorView : public CViewBase
{
public:
	CEditorView();
	DECLARE_DYNCREATE(CEditorView)

	// global helpers
	CEditorDoc* GetEditorDocument() const;
	CLanguageDatabase* GetLanguageDatabase() const;
	CEditorCtrl *GetEditorCtrl() { return &m_EditorCtrl; };
	unsigned int GetModificationCounter() const { return m_nDocModificationCounter; }   // changes with every edit
	VINATEXT_SUPPORTED_LANGUAGE GetCurrentDocLanguague() { return m_CurrentDocLanguage; }
	BOOL SaveFileAndInitilizeEditor(const CString& szPath);
	void RenderIndicatorWordsAndCount(const CString & strWord, int nSearchOption = SCFIND_WHOLEWORD | SCFIND_MATCHCASE, BOOL bClearSelection = TRUE);
	int SelectAllOccurrences(const CString& strWord, int nSearchOption = SCFIND_WHOLEWORD | SCFIND_MATCHCASE);
	int BookmarkAllOccurrences(const CString& strWord, int nSearchOption = SCFIND_WHOLEWORD | SCFIND_MATCHCASE);
	CString DetectCurrentDocLanguage();
	void AddAutoCompleteFromFile(const CString & strFilePath);
	void AddAutoCompleteFromFolder(const CString & strFolderPath);
	void RelayoutEditor();           // the editor and the minimap after a minimap setting changed
	CMinimapWnd* GetMinimap() { return &m_Minimap; }
	void ToggleAddBookmark();
	void SetEncodingFromUser(int newEncoding) { m_encodingUser = newEncoding; }
	void ApplyColumnSelectionKeymap(); // apply AppSettingMgr.m_bColumnSelectionMode to this editor
	void SetLanguageMode(const CString& strLanguageId); // empty = automatic detection; never modifies the document
	static void RefreshAllEditorSyntax(); // re-apply the syntax configuration to every open editor
#ifdef _DEBUG
	static int s_nTestPasteProbe; // tests: >= 0 counts Edit > Paste commands instead of reading the clipboard
#endif
	BOOL GetAutoClosingPair(int ch, int& closer); // language configuration (or legacy defaults)

protected: 
	virtual int OnCreate(LPCREATESTRUCT lpCreateStruct);
	virtual void OnDraw(CDC* pDC);
	virtual BOOL PreCreateWindow(CREATESTRUCT& cs);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual void OnInitialUpdate();
	virtual void OnActivateView(BOOL bActivate, CView* pActivateView, CView* pDeactiveView);
	virtual BOOL OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult);
	virtual void OnUpdate(CView* pSender, LPARAM lHint, CObject* pHint);
	virtual void UpdateFileLastWriteTime(const CString& strFilePath);
public:
	// the file on disk differs from what this document was loaded from / last saved to (external change kept
	// with local unsaved edits, or a change not noticed yet): saving must ask before overwriting it
	BOOL IsFileChangedOnDisk(const CString& strFilePath) const;
	// Encoding menu
	static constexpr int RELOAD_KEEP_ENCODING = INT_MIN;
	BOOL ConfirmDiscardForReload();                    // unsaved changes: save / discard / cancel
	BOOL ReloadFromDisk(int nEncoding = RELOAD_KEEP_ENCODING);
	void ConvertToEncoding(int nEncoding, bool bBOM);
	CString GetEOLStatusText();
	void UpdateReloadCommand(CCmdUI* pCmdUI, int nEncoding);
	void UpdateConvertCommand(CCmdUI* pCmdUI, int nEncoding, bool bBOM);
	afx_msg void OnEncodingReloadUnicode(UINT nID);
	afx_msg void OnUpdateEncodingReloadUnicode(CCmdUI* pCmdUI);
	afx_msg void OnEncodingConvertUnicode(UINT nID);
	afx_msg void OnUpdateEncodingConvertUnicode(CCmdUI* pCmdUI);
	afx_msg void OnEncodingReloadCharset(UINT nID);
	afx_msg void OnUpdateEncodingReloadCharset(CCmdUI* pCmdUI);
	afx_msg void OnEncodingConvertCharset(UINT nID);
	afx_msg void OnUpdateEncodingConvertCharset(CCmdUI* pCmdUI);
	afx_msg void OnEncodingReloadOther();
	afx_msg void OnUpdateEncodingReloadOther(CCmdUI* pCmdUI);
	afx_msg void OnEncodingConvertOther();
	afx_msg void OnUpdateEncodingConvertOther(CCmdUI* pCmdUI);
	afx_msg void OnUpdateEncodingPlaceholder(CCmdUI* pCmdUI);
	CString m_strEolStatusCache;
	int m_nUrlRenderFirstLine = -1;          // visible range / text revision the URL links were detected for
	int m_nUrlRenderLines = -1;
	unsigned int m_nUrlRenderCounter = 0;
	unsigned int m_nEolStatusCounter = 0;
	int m_nEolStatusMode = -1;
	bool m_bEolMixed = false;
	BOOL m_bExternalChangeKept = FALSE; // external change not loaded because the document had unsaved edits
	BOOL m_bFileMissingKept = FALSE;    // file deleted on disk, document kept open
protected:
	virtual int WatchFileSystemState();

// Implementation
public:
	virtual ~CEditorView();
	virtual void UpdatePreviewFileContent();

#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif
	DECLARE_MESSAGE_MAP()
// Generated message map functions
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint point);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnSetFocus(CWnd * pOldWnd);

public:
	// from edit menu
	afx_msg void OnOptionsEditCopy();
	afx_msg void OnOptionsEditCopyWithQuote();
	afx_msg void OnOptionsEditVisibleCopy();
	afx_msg void OnOptionsEditShowCopyHistory();
	afx_msg void OnEmptyClipboard();
	afx_msg void OnOptionsEditCut();
	afx_msg void OnUpdateEditableCommand(CCmdUI* pCmdUI);
	afx_msg void OnShowCompletions();
	afx_msg void OnUpdateOptionsEditCut(CCmdUI* pCmdUI);
	afx_msg void OnOptionsEditPaste();
	afx_msg void OnUpdateOptionsEditPaste(CCmdUI* pCmdUI);
	afx_msg void OnOptionsEditPasteHTML();
	afx_msg void OnUpdateOptionsEditPasteHTML(CCmdUI* pCmdUI);
	afx_msg void OnOptionsEditPasteRFT();
	afx_msg void OnUpdateOptionsEditPasteRFT(CCmdUI* pCmdUI);
	afx_msg void OnPasteWithDoubleQuote();
	afx_msg void OnUpdateOptionsPasteWithDoubleQuote(CCmdUI* pCmdUI);
	afx_msg void OnPasteAtBeginAllFile();
	afx_msg void OnPasteAtEndAllFile();
	afx_msg void OnPasteWithForwardSlash();
	afx_msg void OnUpdateOptionsPasteWithForwardSlash(CCmdUI* pCmdUI);
	afx_msg void OnOptionsEditSelectionToDoubleQuote();
	afx_msg void OnOptionsEditSelectionToNextParagraph();
	afx_msg void OnOptionsEditSelectionToPrevParagraph();
	afx_msg void OnOptionsEditGotoNextParagraph();
	afx_msg void OnOptionsEditGotoPrevParagraph();
	afx_msg void OnOptionsEditUndo();
	afx_msg void OnUpdateOptionsEditUndo(CCmdUI* pCmdUI);
	afx_msg void OnOptionsEditUndoAll();
	afx_msg void OnUpdateOptionsEditUndoAll(CCmdUI* pCmdUI);
	afx_msg void OnOptionsEditRedoAll();
	afx_msg void OnUpdateOptionsEditRedoAll(CCmdUI* pCmdUI);
	afx_msg void OnOptionsEditUndoAllFile();
	afx_msg void OnUpdateOptionsEditUndoAllFile(CCmdUI* pCmdUI);
	afx_msg void OnOptionsEditRedoAllFile();
	afx_msg void OnUpdateOptionsEditRedoAllFile(CCmdUI* pCmdUI);
	afx_msg void OnUpdateOptionsEOLInfo(CCmdUI* pCmdUI);
	afx_msg void OnUpdateOptionsCaretInfo(CCmdUI* pCmdUI);
	afx_msg void OnUpdateOptionsLength(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorIndentation(CCmdUI* pCmdUI);
	afx_msg void OnUpdateOptionsFileType(CCmdUI* pCmdUI);
	afx_msg void OnUpdateOptionsEncoding(CCmdUI* pCmdUI);
	afx_msg void OnOptionsEditRedo();
	afx_msg void OnUpdateOptionsEditRedo(CCmdUI* pCmdUI);
	afx_msg void OnOptionsEditSelectAll();
	afx_msg void OnOptionsEditSelectAllOccurrences();
	afx_msg void OnOptionsEditSelectAllOccurrencesNotMCMW();
	afx_msg void OnOptionsViewLinenumbers();
	afx_msg void OnUpdateOptionsViewLinenumbers(CCmdUI* pCmdUI);
	afx_msg void OnOptionsAddBookmark();
	afx_msg void OnUpdateOptionsAddBookmark(CCmdUI* pCmdUI);
	afx_msg void OnOptionsDeleteBookmark();
	afx_msg void OnUpdateOptionsDeleteBookmark(CCmdUI* pCmdUI);
	afx_msg void OnOptionsDeleteAllBookmark();
	afx_msg void OnUpdateOptionsDeleteAllBookmark(CCmdUI* pCmdUI);
	afx_msg void OnOptionsToggleAutoComplete();
	afx_msg void OnUpdateOptionsToggleAutoComplete(CCmdUI* pCmdUI);
	afx_msg void OnOptionsFindNextBookmark();
	afx_msg void OnOptionsFindPrevBookmark();
	afx_msg void OnOptionGotoline();
	afx_msg void OnOptionSearch();
	afx_msg void OnOptionReplace();
	afx_msg void OnOptionsWrapLine();
	afx_msg void OnUpdateOptionsWrapLine(CCmdUI* pCmdUI);
	afx_msg void OnOptionsLongLineChecker();
	afx_msg void OnUpdateOptionsLongLineChecker(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorMode(CCmdUI* pCmdUI);
	afx_msg void OnOptionsToggleInsert();
	afx_msg void OnOptionsFoldMargin();
	afx_msg void OnOptionsSelectionMargin();
	afx_msg void OnUpdateOptionsSelectionMargin(CCmdUI* pCmdUI);
	afx_msg void OnUpdateOptionsFoldMargin(CCmdUI* pCmdUI);
	afx_msg void OnEditComment();
	afx_msg void OnEditUnComment();
	afx_msg void OnUpdateEditUnComment(CCmdUI* pCmdUI);
	afx_msg void OnUpdateEditComment(CCmdUI* pCmdUI);
	afx_msg void OnToggleComment();
	afx_msg void OnBlockComment();
	afx_msg void OnBlockUnComment();
	afx_msg void OnUpdateEditToggleComment(CCmdUI* pCmdUI);
	afx_msg void OnUpdateEditBlockComment(CCmdUI* pCmdUI);
	afx_msg void OnUpdateEditBlockUnComment(CCmdUI* pCmdUI);
	afx_msg void OnOptionsSelectToEnd();
	afx_msg void OnOptionsSelectToBegin();
	afx_msg void OnOptionsSelectToWordLeft();
	afx_msg void OnOptionsSelectToWordRight();
	afx_msg void OnOptionsSelectToPartLeft();
	afx_msg void OnOptionsSelectToPartRight();
	afx_msg void OnOptionsRemoveDuplicateLineNotKeep();
	afx_msg void OnOptionsRemoveDuplicateLine ();
	afx_msg void OnOptionsRemoveDuplicateWordInLine();
	afx_msg void OnOptionsRemoveDuplicateWord();
	afx_msg void OnOptionsRemoveDuplicateMatchCaseWord();
	afx_msg void OnOptionsRemoveEmptyLine();
	afx_msg void OnOptionsRemoveLineContainX();
	afx_msg void OnOptionsRemoveLineNotContainX();
	afx_msg void OnOptionsTrimLine();
	afx_msg void OnOptionsTrimTrailingLine();
	afx_msg void OnOptionsTrimHeadingLine();
	afx_msg void OnOptionsInsertFileAsText();
	afx_msg void OnOptionsInsertLineAbove();
	afx_msg void OnOptionsInsertLineBelow();
	afx_msg void OnOptionsDuplicateSelection();
	afx_msg void OnOptionsIncreaseSelectionToWordLeft();
	afx_msg void OnOptionsIncreaseSelectionToWordRight();
	afx_msg void OnOptionsIncreaseSelectionToPartLeft();
	afx_msg void OnOptionsIncreaseSelectionToPartRight();
	afx_msg void OnOptionsIncreaseSelectionToQuote();
	afx_msg void OnOptionsIncreaseSelectionToLine();
	afx_msg void OnOptionsDeleteLine();
	afx_msg void OnOptionsSelectionColumnMode();
	afx_msg void OnOptionsInsertXAtBeginLine();
	afx_msg void OnOptionsInsertXAtEndLine();
	afx_msg void OnOptionsInsertEndLineNumberIndex();
	afx_msg void OnOptionsInsertLineNumberIndex();
	afx_msg void OnOptionsInsertLineAlphabetIndex();
	afx_msg void OnOptionsInsertLineRomanIndex();
	afx_msg void OnOptionsSplitLineWithDelimiter();
	afx_msg void OnOptionsJoinLineWithDelimiter();
	afx_msg void OnOptionsSortLineAscending();
	afx_msg void OnOptionsSortLineDescending();
	afx_msg void OnOptionsSortLineAZ();
	afx_msg void OnOptionsSortLineZA();
	afx_msg void OnOptionsMoveSelectedLineUp();
	afx_msg void OnOptionsMoveSelectedLineDown();
	afx_msg void OnOptionsToUpperCase();
	afx_msg void OnOptionsToLowerCase();
	afx_msg void OnOptionsToReverseText();
	afx_msg void OnOptionsToCamelCase();
	afx_msg void OnOptionsToPascalCase();
	afx_msg void OnOptionsToLowerSnakeCase();
	afx_msg void OnOptionsToUpperSnakeCase();
	afx_msg void OnOptionsToPascalSnakeCase();
	afx_msg void OnOptionsToPascalKebabCase();
	afx_msg void OnOptionsToLowerKebabCase();
	afx_msg void OnOptionsToUpperKebabCase();
	afx_msg void OnOptionsToTitleUpperCase();
	afx_msg void OnOptionsToDotCase();
	afx_msg void OnOptionsToSentenceCase();
	afx_msg void OnOptionsPascalCaseToSplitCase();
	afx_msg void OnOptionsSnakeCaseToSplitCase();
	afx_msg void OnOptionsEOLToCRLF();
	afx_msg void OnOptionsEOLToLF();
	afx_msg void OnOptionsEOLToCR();
	afx_msg void OnUpdateOptionsEOLToCRLF(CCmdUI* pCmdUI);
	afx_msg void OnUpdateOptionsEOLToLF(CCmdUI* pCmdUI);
	afx_msg void OnUpdateOptionsEOLToCR(CCmdUI* pCmdUI);
	afx_msg void OnEditCountWords();
	afx_msg void OnEditCountDuplicateWords();
	afx_msg void OnEditCountDuplicateLines();
	afx_msg void OnEditShowAllCharacter();
	afx_msg void OnEditRemoveFromXToYLine();
	afx_msg void OnEditRemoveAfterWordLine();
	afx_msg void OnEditRemoveBeforWordLine();
	afx_msg void OnEditInsertAfterWordLine();
	afx_msg void OnEditInsertBetweenLines();
	afx_msg void OnEditRemoveSpace();
	afx_msg void OnEditInsertBeforeWordLine();
	afx_msg void OnEditInsertAtPositionLine();
	afx_msg void OnEditConvertToInvertCase();
	afx_msg void OnEditConvertToRandomCase();
	afx_msg void OnEditOpenFromSelection();
	afx_msg void OnEditRevealFromSelection();
	afx_msg void OnMarkdownOpenPreview();
	afx_msg void OnUpdateMarkdownOpenPreview(CCmdUI* pCmdUI);
	afx_msg void OnUpdateEditShowAllCharacter(CCmdUI * pCmdUI);
	afx_msg void OnEditChangeBidirectional();
	afx_msg void OnUpdateEditChangeBidirectional(CCmdUI * pCmdUI);
	afx_msg void OnOptionsStartMoniterFile();
	afx_msg void OnUpdateStartMoniterFile(CCmdUI * pCmdUI);
	afx_msg void OnOptionAlignLeft();
	afx_msg void OnOptionAlignRight();
	afx_msg void OnOptionAlignCenter();
	afx_msg void OnOptionAlignJustify();
	afx_msg void OnOptionAlignLeftNotKeepLine();
	afx_msg void OnOptionAlignRightNotKeepLine();
	afx_msg void OnOptionAlignCenterNotKeepLine();
	afx_msg void OnOptionAlignJustifyNotKeepLine();
	afx_msg void OnOptionsSwapTwoSelections();
	afx_msg void OnOptionsConvertBackSlashToForwardSlash();
	afx_msg void OnOptionsConvertForwardSlashToBackSlash();
	afx_msg void OnOptionsConvertBackSlashToDoubleSlash();
	afx_msg void OnOptionsEncodeToBase64();
	afx_msg void OnOptionsDecodeFromBase64();
	afx_msg void OnOptionsEncodeToHexa();
	afx_msg void OnOptionsDecodeFromHexa();
	afx_msg void OnOptionsEncodeToDecimal();
	afx_msg void OnOptionsDecodeFromDecimal();
	afx_msg void OnOptionsEncodeToBinary();
	afx_msg void OnOptionsDecodeFromBinary();
	afx_msg void OnOptionsEncodeToOcta();
	afx_msg void OnOptionsDecodeFromOcta();
	afx_msg void OnOptionsGenerateTimeDate();
	afx_msg void OnOptionsDeleteLeftWord();
	afx_msg void OnOptionsDeleteRightWord();
	afx_msg void OnOptionsDeleteToBeginLine();
	afx_msg void OnOptionsDeleteToEndLine();
	afx_msg void OnOptionsRemoveFromCharXToYInLine();
	afx_msg void OnOptionsLineTranspose();
	afx_msg void OnOptionsSplitSelectionIntoLines();
	afx_msg void OnOptionsSelectionAddPreviousLine(); // Add Cursor Above
	afx_msg void OnOptionsSelectionAddNextLine(); // Add Cursor Below
	afx_msg void OnOptionsSelectionInvert();

	// VS Code style selection commands (EditorViewSelection.cpp)
	afx_msg void OnSelectionExpand();
	afx_msg void OnSelectionShrink();
	afx_msg void OnSelectionCopyLineUp();
	afx_msg void OnSelectionCopyLineDown();
	afx_msg void OnSelectionAddCursorsToLineEnds();
	afx_msg void OnSelectionAddNextOccurrence();
	afx_msg void OnSelectionAddPreviousOccurrence();
	afx_msg void OnSelectionSelectAllOccurrences();
	afx_msg void OnSelectionToggleCtrlClickMultiCursor();
	afx_msg void OnLanguageModeSelect();
	afx_msg void OnUpdateSelectionReadCommand(CCmdUI* pCmdUI);
	afx_msg void OnUpdateSelectionEditCommand(CCmdUI* pCmdUI);
	afx_msg void OnUpdateSelectionMultiCursorCommand(CCmdUI* pCmdUI);
	afx_msg void OnUpdateSelectionShrink(CCmdUI* pCmdUI);
	afx_msg void OnUpdateSelectionMoveLineUp(CCmdUI* pCmdUI);
	afx_msg void OnUpdateSelectionMoveLineDown(CCmdUI* pCmdUI);
	afx_msg void OnUpdateSelectionCtrlClickMultiCursor(CCmdUI* pCmdUI);
	afx_msg void OnUpdateSelectionColumnMode(CCmdUI* pCmdUI);

	// run codes

	// from document menu
	afx_msg void OnDocumentShowSystemMenu();
	afx_msg void OnDocumentSelectToSync();
	afx_msg void OnDocumentExpandAllBrackets();
	afx_msg void OnDocumentCollapseAllBrackets();
	afx_msg void OnDocumentToggleCurrentBracket();
	afx_msg void OnDocumentToggleAllBrackets();
	afx_msg void OnDocumentToggleBracketlevel1();
	afx_msg void OnDocumentToggleBracketlevel2();
	afx_msg void OnDocumentToggleBracketlevel3();
	afx_msg void OnDocumentToggleBracketlevel4();
	afx_msg void OnDocumentToggleBracketlevel5();
	afx_msg void OnDocumentToggleBracketlevel6();
	afx_msg void OnDocumentToggleBracketlevel7();
	afx_msg void OnDocumentToggleBracketlevel8();
	afx_msg void OnDocumentToggleBracketlevel9();
	afx_msg void OnDocumentSetReadOnly();
	afx_msg void OnUpdateDocumentSetReadOnly(CCmdUI * pCmdUI);
	afx_msg void OnDocumentSetLargeFileEditMode();
	afx_msg void OnUpdateDocumentSetLargeFileEditMode(CCmdUI * pCmdUI);
	afx_msg void OnDocumentHideLines();
	afx_msg void OnDocumentDisplayWhiteSpace();
	afx_msg void OnUpdateDocumentDisplayWhiteSpace(CCmdUI * pCmdUI);
	afx_msg void OnDocumentDisplayEOL();
	afx_msg void OnUpdateDocumentDisplayEOL(CCmdUI * pCmdUI);
	afx_msg void OnViewDisplayTabIndentation();
	afx_msg void OnUpdateDisplayTabIndentation(CCmdUI * pCmdUI);
	afx_msg void OnReplace4SpacesByTab();
	afx_msg void OnReplaceTabBy4Spaces();
	afx_msg void OnOptionsDecreaseTabIndentation();
	afx_msg void OnOptionsIncreaseTabIndentation();
	afx_msg void OnOptionsScrollRightView();
	afx_msg	void OnOptionsScrollLeftView();
	afx_msg void OnOptionsSyncZoomInView();
	afx_msg void OnOptionsSyncZoomOutView();
	afx_msg void OnOptionsZoomResetView();
	afx_msg void OnOptionsEnableSyncScrolling();
	afx_msg void OnOptionsScrollToCaret();
	afx_msg void OnUpdateOptionsSyncVerticalScrolling(CCmdUI * pCmdUI);
	afx_msg void OnAddAutoCompleteFromFile();
	afx_msg void OnAddAutoCompleteFromFolder();
	afx_msg void OnAddAutoCompleteEnglishDataset();
	afx_msg void OnClearAutoCompleteDataset();
	afx_msg void OnOptionsEditSpellChecker();
	afx_msg void OnOptionsEditMisspelledReplaceWith();
	afx_msg void OnOptionsUpdateEditSpellChecker(CCmdUI * pCmdUI);
	afx_msg void OnUpdateSpellReplace(CCmdUI* pCmdUI);
	afx_msg void OnSpellSuggestion(UINT nID);
	afx_msg void OnSpellAddToDictionary();
	afx_msg void OnSpellIgnoreAll();
	afx_msg void OnSpellLanguage();
	void AddSpellingSuggestionsToMenu(CMenu* pMenu, CPoint point);
	void ReplaceSpellingRange(Sci_Position start, Sci_Position end, const CString& strNew);

	// from build menu

	// from terminal
	afx_msg void OnTerminalRunSelectedText();
	afx_msg void OnTerminalRunActiveFile();
	afx_msg void OnTerminalRunActiveFileAsAdmin();
	afx_msg void OnUpdateTerminalRunActiveFileAsAdmin(CCmdUI* pCmdUI);
	afx_msg void OnUpdateTerminalRunActiveFile(CCmdUI* pCmdUI);
	afx_msg void OnUpdateTerminalRunSelectedText(CCmdUI* pCmdUI);

	// from worker threads
	afx_msg LRESULT OnEditorTextModified(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnEditorTakeFocus(WPARAM wParam, LPARAM lParam);
	bool TakeEditorFocusIfFree();
	int m_nFocusRetries = 0;
public:
	void RequestEditorFocus(); // a new document: the keyboard goes to its editor once the tab is made
public:
	afx_msg LRESULT OnUndoSelectionCommit(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnUndoSelectionRestore(WPARAM wParam, LPARAM lParam);

	// from Tools menu
	afx_msg void OnToolCreateGUID();
	afx_msg void OnToolCreateMd5();
	afx_msg void OnToolCreateCRC();
	afx_msg void OnToolCreateSha256();
	afx_msg void OnToolCreateSha1();


protected:

	// general helpers
	void SortLineByOptions(SORT_LINE_OPT sortOptions);
	void TrimLine(int trimOption);
	void GetAutoCompleteList(const CString& strWord, std::vector<CString>& listWord);
	void AutoIndentationText();
	void ProcessIndentationTab();
	void ShowAutoCompleteByAddedWord(const CString& strWord);
	void ActiveDockWindow(DOCKABLE_PANE_TYPE type);
	void Replace4SpacesByTab(BOOL bTabToSpace);
	BOOL BlockComment(BLOCK_COMMENT_OPERATION blockCommentOperation);
	BOOL Comment();
	BOOL UnComment(BOOL bBlockComment = TRUE);
	BOOL CommentEachSelection(const std::function<BOOL()>& operation, BOOL bLineBased);
	BOOL CanResetHightlight();
	void DoFileSaveAs();
	BOOL IsCommentLineCode(const CString& strLine);
	void PushTextToClipBoard(const CString & str);
	void ConvertSlash(int option);
	void TextAlignment(CTextAlignment::Alignment option);
	void TextAlignmentNotKeepLine(CTextAlignment::Alignment option);
	CString GetClipboardPlainText();
	CString GetClipboardAsFormatID(UINT idFormatID);
	void UpdateEditCommandComment(CCmdUI * pCmdUI);
	void GetMatchedWordsOnFile(std::vector<CString>& listWord, const CString & inputChars);
	void ToggleBracketAslevel(int level);
	void SyncScrollOtherViews();                    // Synchronize Scrolling: this view scrolled
	void FollowSyncScroll(int nLines, int nPixels); // Synchronize Scrolling: another view scrolled
	int m_nSyncFirstLine = 0;                       // the scroll position seen last (to know how far it moved)
	int m_nSyncXOffset = 0;
	bool m_bSyncPositionKnown = false;
	// line commands (Edit > Insert, Delete, Lines): the selected lines, or every line
	void GetCommandLineRange(int& firstLine, int& lastLine, BOOL bAllLinesWhenNoSelection = TRUE);
	// Edit > Convert Case and Text: each selection, else the word at the caret
	void InsertTextAtSelections(const CString& text);
	void PasteInAllFiles(BOOL bAtStart);
	afx_msg void OnUpdatePasteInAllFiles(CCmdUI* pCmdUI);
	BOOL TransformSelections(const std::function<CString(const CString&)>& fn);
	BOOL EditCommandLines(const std::function<void(std::vector<CString>&)>& fn, BOOL bAllLinesWhenNoSelection = TRUE);
	void StartSpellChecker();
public:
	void UpdateSpellCheckerSettings(); // the spelling language changed in the Settings Center
protected:
	BOOL CHAR_ADDED_PROCESSOR(SCNotification *pScinNotification);
	void AdjustEditorPosition(int cx, int cy);
	void UpdateDockPaneBookmark(int nLineNumber, BOOL bDeleteFromList, const CString& strPathName);

	// run program...

	void DoConvertTextFormat(CONVERT_TEXT_FORMAT formatText, BOOL bEncode);

protected:
	int m_nSpaceDelta = 0;
	int m_nIndicatorPos = 0;
	int m_nIndicatorCount = 0;
	int m_nFirstVisualLineModified = 0;
	int m_encodingUser = TF_INT;
	CString m_czLexerFromFile;
	CString m_strTab;
	CString m_strCurrentDocLanguageName;
	BOOL m_bChangedExtensionFile = FALSE;
	BOOL m_bToggleMoniterFileRealTime = FALSE;
	BOOL m_bToggleShowAllCharater = FALSE;
	BOOL m_bIsIndicatorChar = FALSE;
	BOOL m_bIsDeltaSpaceEnable = FALSE;
	BOOL m_bDocumentReadOnly = FALSE;
	BOOL m_bIsWatchFileProcessing = FALSE;
	BOOL m_bEnableSpellChecker = FALSE;
	BOOL m_bCtrlPress = FALSE;
	BOOL m_bAlreadyRepainted = FALSE;
	BOOL m_bAlreadyRestoreState = FALSE;
	BOOL m_bBackSpaceKeyDown = FALSE;
	BOOL m_bEnableLargeFileEditMode = FALSE;
	FILETIME m_FileSystemTime = {};

	// VS Code style selection state (per view, see EditorViewSelection.cpp)
	enum class SelectionMouseTracking { None, AltAddCursor, ColumnDrag };
	unsigned int m_nDocModificationCounter = 0;   // incremented on every text change
	BOOL m_bTextModifiedNotifyPending = FALSE;     // UMW_EDITOR_TEXT_MODIFIED already posted
	// undo/redo keeps every cursor of a multi-selection edit (Scintilla 5.0 restores a single caret)
	std::map<int, EditorUndoSelectionEntry> m_UndoSelections; // container undo action token -> selections
	size_t m_nUndoSelectionStoredRanges = 0;
	int m_nUndoSelectionNextToken = 0x40000000;    // distinct from other SCI_ADDUNDOACTION tokens (positions)
	int m_nUndoSelectionOpenToken = -1;            // edit in progress, "after" not recorded yet
	int m_nUndoSelectionRestoreToken = -1;         // reached by the running undo/redo
	BOOL m_bUndoSelectionRestoreUndo = TRUE;       // restore "before" (undo) or "after" (redo)
	std::vector<EditorSelectionSnapshot> m_SmartSelectHistory; // Expand Selection history (for Shrink)
	EditorSelectionSnapshot m_SmartSelectLastApplied;
	unsigned int m_nSmartSelectDocVersion = 0;
	int m_nAddCursorDesiredX = -1; // desired document x (pixels) for chained Add Cursor Above/Below
	EditorSelectionSnapshot m_AddCursorLastSelections;
	unsigned int m_nAddCursorDocVersion = 0;
	std::string m_strOccurrenceWordSession; // word selected from an empty caret => whole word matching
	BOOL m_bAltComboUsed = FALSE; // swallow the Alt key-up after an Alt shortcut / Alt+Click
	SelectionMouseTracking m_MouseTracking = SelectionMouseTracking::None;
	int m_nMouseTrackSelection = -1;
	int m_nColumnDragAnchor = 0;
	int m_nColumnDragAnchorVS = 0;
	DWORD m_dwLastColumnClickTime = 0;
	CPoint m_ptLastColumnClick;
	BOOL m_bSelectionInfoDirty = TRUE;
	CString m_strSelectionInfoCache;

	LRESULT Sci(UINT msg, WPARAM wParam = 0, LPARAM lParam = 0) { return m_EditorCtrl.DoCommand(msg, wParam, lParam); }
	EditorSelectionSnapshot GetSelectionSnapshot();
	void ApplySelectionSnapshot(const EditorSelectionSnapshot& snapshot, int nMainSelection);
	void SetSelectionsInPlace(const EditorSelectionSnapshot& snapshot, int nMainSelection);
	void ConvertRectangularToMultipleSelection();
	std::string GetTextBytes(int nStart, int nEnd);
	std::string GetDocumentEOL();
	BOOL MoveSelectedLines(int nDirection);
	BOOL CopySelectedLines(BOOL bDown);
	void AddCursorVertical(int nDirection);
	void AddOccurrence(BOOL bForward);
	int SelectAllOccurrencesOfSelection();
	int GetOccurrenceSearchFlags(const std::string& strText);
	BOOL HandleSelectionMouseMessage(MSG* pMsg);
	BOOL HandleSelectionKeyMessage(MSG* pMsg);
	void UpdateColumnDrag(CPoint pt);
	BOOL GetPositionWithVirtualSpace(CPoint pt, int& nPos, int& nVirtualSpace);
	BOOL IsPointInEditorMargin(CPoint pt);
	BOOL CopyMultipleSelectionsToClipboard(BOOL bCut);
	BOOL PasteDistributedToCursors();
	void ProcessMultiCaretCharAdded(int ch);
	BOOL ProcessMultiCaretEnter();
	BOOL ProcessMultiCaretBackspace();
	CString GetSelectionStatusText();
	void CaptureUndoSelectionState(EditorUndoSelectionState& state);
	void RestoreUndoSelectionState(const EditorUndoSelectionState& state);
	void OnUndoSelectionBeforeModify(int nModificationType);
	void OnUndoSelectionContainerAction(int nModificationType, int nToken);
	void ApplyPendingUndoSelection();
	CEditorCtrl m_EditorCtrl;
	CMinimapWnd m_Minimap;           // next to the editor (Text Editor > Minimap)
	// Auto Complete Dataset
	typedef std::vector<CString> LangKeywordDataset;
	typedef std::set<CString> AutoCompelteDataset;
	typedef std::set<CString> UpdateWordsDataset;
	LangKeywordDataset    m_LangKeywordDataset;
	AutoCompelteDataset   m_AutoCompelteDataset;
	UpdateWordsDataset    m_UpdateWordsDataset;
	CSpellChecker         m_SpellChecker;
	// the misspelled word of the open context menu
	CString               m_SpellMenuWord;
	Sci_Position          m_SpellMenuStart = 0, m_SpellMenuEnd = 0;
	std::vector<CString>  m_SpellMenuSuggestions;
	VINATEXT_SUPPORTED_LANGUAGE m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_TEXT;

};

#ifndef _DEBUG  
inline CEditorDoc* CEditorView::GetEditorDocument() const
{
	return reinterpret_cast<CEditorDoc*>(m_pDocument);
}
#endif