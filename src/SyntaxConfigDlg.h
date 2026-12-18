/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "DialogBase.h"

#include "SyntaxEngine.h"
#include "Editor.h"
#include "ThemedTabCtrl.h"

// Preference > Language & Syntax Configuration
// Every change is made on working copies; Apply/OK writes the user configuration (AppData\syntax\user)
// and refreshes the open editors, Cancel discards the working copies.
class CSyntaxConfigDlg : public CDlgBase
{
public:
	explicit CSyntaxConfigDlg(const CString& strInitialLanguage = CString(), CWnd* pParent = nullptr);
	virtual ~CSyntaxConfigDlg();

protected:
	enum Tab { TAB_GENERAL, TAB_LEXER, TAB_STYLES, TAB_KEYWORDS, TAB_FILES, TAB_COMMENTS, TAB_INDENT, TAB_FOLDING, TAB_ADVANCED, TAB_PREVIEW, TAB_COUNT };
	struct Cell { CWnd* wnd; int width; };            // width: >0 fixed (pixels at 96 dpi), 0 flexible
	struct Row { std::vector<Cell> cells; int height; }; // height: >0 fixed, 0 flexible

	virtual BOOL OnInitDialog();
	virtual void OnOK();
	virtual void OnCancel();
	virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam);
	virtual BOOL OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnGetMinMaxInfo(MINMAXINFO* lpMMI);
	DECLARE_MESSAGE_MAP()

	// construction helpers
	CWnd* MakeLabel(int tab, LPCTSTR text);
	void MakeEdit(CEdit& edit, int tab, UINT id, DWORD extraStyle = 0);
	void MakeButton(CButton& button, int tab, UINT id, LPCTSTR text, DWORD style = BS_PUSHBUTTON);
	void MakeCombo(CComboBox& combo, int tab, UINT id, DWORD style = CBS_DROPDOWNLIST);
	void MakeList(CListCtrl& list, int tab, UINT id, std::initializer_list<std::pair<LPCTSTR, int>> columns, DWORD extraStyle = 0);
	void AddRow(int tab, std::initializer_list<Cell> cells, int height = 24);
	void BuildTabs();
	void Layout();
	int CellWidth(const Cell& c);
	void LayoutRows(std::vector<Row>& rows, const CRect& rc);
	int Scale(int px) const { return MulDiv(px, m_nDpi, 96); }
	void ShowTab(int tab);

	// working copies
	void LoadWorkingCopies();
	Syntax::LanguageDefinition* Current();
	picojson::object& CurrentUserJson();
	void RebuildCurrent();
	void SetUserKey(const char* key, const picojson::value& value);
	void EraseUserKey(const char* key);
	void UpdateResolvedTheme();
	Syntax::ApplyContext WorkingContext();
	Syntax::Theme* EditableTheme(bool bAskToDuplicate);
	std::string NewUniqueId(const std::string& base, bool bLanguage) const;

	// UI refresh
	void FillLanguageList();
	void FillThemeCombo();
	void SelectLanguage(const std::string& id);
	void RefreshAllTabs();
	void RefreshGeneral();
	void RefreshLexer();
	void RefreshStyles();
	void LoadStyleEditor();
	void RefreshKeywords();
	void RefreshFiles();
	void RefreshComments();
	void RefreshIndent();
	void RefreshFolding();
	void RefreshAdvanced();
	void RefreshPreview(bool bReloadSample);
	void UpdateDetectionTest();

	// actions
	void CommitGeneral();
	void CommitComments();
	void CommitIndent();
	void CommitFileRules();
	void OnLexerChanged();
	void OnSetProperty(bool bReset, bool bResetAll);
	Syntax::StyleSpec* StyleTarget(bool bCreate);
	int SelectedStyleId() const;
	std::string SelectedStyleCategory() const;
	void OnStyleColor(bool bForeground, bool bPick);
	void OnStyleFlags();
	void OnStyleFont();
	void OnStyleReset(bool bAllLanguageStyles);
	void OnStyleCopyPaste(bool bPaste);
	void OnStyleApplyRelated();
	void OnStylesChanged(bool bThemeChanged);
	void OnKeywordAction(UINT id);
	void OnAssociationAction(bool bAdd);
	void OnFoldingPropertyToggled(int item);
	void OnAdvancedApplyJson(bool bValidateOnly);
	void OnLanguageAction(UINT id);
	void OnThemeAction(UINT id);
	void OnThemeSelected();
	bool ApplyChanges();
	void ResetToDefaults();
	void ImportFile();
	void ExportCurrentLanguage();

	CString m_strInitialLanguage;
	int m_nDpi = 96;
	CFont m_Font, m_FontFixed;
	bool m_bInitialized = false;
	bool m_bUpdatingUI = false;
	int m_nCurrentTab = TAB_GENERAL;

	// working state
	std::map<std::string, Syntax::LanguageDefinition> m_Working;
	std::map<std::string, picojson::object> m_UserJson;
	std::set<std::string> m_DirtyLanguages, m_RemovedLanguages;
	std::map<std::string, Syntax::Theme> m_Themes;
	std::set<std::string> m_DirtyThemes, m_DeletedThemes;
	std::string m_ThemeId; // "" = automatic
	Syntax::Theme m_ResolvedTheme;
	Syntax::UserOverrides m_Overrides;
	bool m_bOverridesDirty = false;
	std::map<std::string, std::string> m_Assoc;
	bool m_bAssocDirty = false;
	bool m_bThemeSelectionDirty = false;
	std::string m_CurrentId;
	std::vector<std::string> m_ListIds;
	Syntax::StyleSpec m_StyleClipboard;
	bool m_bHasStyleClipboard = false;
	std::vector<int> m_StyleListIds;

	// controls
	std::deque<CWnd> m_Labels;
	std::vector<CWnd*> m_TabControls[TAB_COUNT];
	std::vector<Row> m_TabRows[TAB_COUNT];
	CEdit m_Search;
	CListCtrl m_LanguageList;
	CButton m_BtnLangAdd, m_BtnLangImport, m_BtnLangDuplicate, m_BtnLangRemove, m_BtnLangReset;
	CWnd* m_pThemeLabel = nullptr;
	CComboBox m_ThemeCombo;
	CButton m_BtnThemeNew, m_BtnThemeDuplicate, m_BtnThemeRename, m_BtnThemeImport, m_BtnThemeExport, m_BtnThemeDelete, m_BtnThemeReset;
	CThemedTabCtrl m_Tabs;   // tabs drawn in the theme colors
	CEditorCtrl m_Preview;
	CButton m_BtnDefaults, m_BtnImport, m_BtnExport, m_BtnOK, m_BtnCancel, m_BtnApply;
	CStatic m_Status;
	// general
	CEdit m_GenId, m_GenName, m_GenAliases, m_GenDescription, m_GenCategory, m_GenInfo;
	CButton m_GenHighlight;
	// lexer
	CComboBox m_LexProvider, m_LexName;
	CEdit m_LexInfo, m_LexValue;
	CListCtrl m_LexProps;
	CButton m_BtnPropSet, m_BtnPropReset, m_BtnPropResetAll;
	// styles
	CEdit m_StyleFilter, m_StyleFore, m_StyleBack, m_StyleFont, m_StyleSize;
	CComboBox m_StyleCategoryFilter, m_StyleTarget;
	CListCtrl m_StyleList;
	CButton m_BtnForePick, m_BtnBackPick, m_BtnForeSet, m_BtnBackSet, m_StyleBold, m_StyleItalic, m_StyleUnderline, m_BtnFontSet;
	CButton m_BtnStyleReset, m_BtnStyleResetAll, m_BtnStyleCopy, m_BtnStylePaste, m_BtnStyleRelated;
	// keywords
	CComboBox m_KwSet;
	CEdit m_KwBuiltin, m_KwAdd, m_KwRemove, m_KwSearch, m_KwInfo;
	CButton m_BtnKwSort, m_BtnKwDedupe, m_BtnKwImport, m_BtnKwExport, m_BtnKwReplace, m_BtnKwReset;
	// file associations
	CEdit m_FileExt, m_FileNames, m_FilePatterns, m_FileFirstLine, m_FilePriority, m_FileAssocPattern, m_FileTest, m_FileTestResult, m_FileConflicts;
	CListCtrl m_FileAssocList;
	CButton m_BtnFileApply, m_BtnAssocAdd, m_BtnAssocRemove;
	// comments & brackets
	CEdit m_ComLine, m_ComBlockStart, m_ComBlockEnd, m_ComBrackets, m_ComAutoClose, m_ComSurround, m_ComWordChars;
	CButton m_BtnComApply;
	// indentation
	CEdit m_IndTab, m_IndInfo;
	CComboBox m_IndSpaces;
	CButton m_BtnIndApply;
	// folding
	CButton m_FoldEnabled;
	CComboBox m_FoldMethod;
	CListCtrl m_FoldProps;
	// advanced
	CEdit m_AdvJson, m_AdvDiagnostics;
	CButton m_BtnAdvValidate, m_BtnAdvApply;
	// preview
	CButton m_PrevEditable, m_BtnPrevReload;
	CEdit m_PrevInfo;
};
