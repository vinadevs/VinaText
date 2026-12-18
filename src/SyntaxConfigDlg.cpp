/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Messages.h"
#include "resource.h"
#include "SyntaxConfigDlg.h"
#include "EditorDatabase.h"
#include "EditorView.h"
#include "EditWithXDlg.h"
#include "AppSettings.h"
#include "LanguageUI.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using namespace Syntax;

namespace
{
	enum
	{
		IDC_SC_SEARCH = 3000, IDC_SC_LANGLIST, IDC_SC_LANG_ADD, IDC_SC_LANG_IMPORT, IDC_SC_LANG_DUP, IDC_SC_LANG_REMOVE, IDC_SC_LANG_RESET,
		IDC_SC_THEME, IDC_SC_THEME_NEW, IDC_SC_THEME_DUP, IDC_SC_THEME_RENAME, IDC_SC_THEME_IMPORT, IDC_SC_THEME_EXPORT, IDC_SC_THEME_DELETE, IDC_SC_THEME_RESET,
		IDC_SC_TABS, IDC_SC_PREVIEW, IDC_SC_DEFAULTS, IDC_SC_IMPORT, IDC_SC_EXPORT, IDC_SC_APPLY, IDC_SC_STATUS,
		IDC_SC_GEN_ID, IDC_SC_GEN_NAME, IDC_SC_GEN_ALIASES, IDC_SC_GEN_DESC, IDC_SC_GEN_CATEGORY, IDC_SC_GEN_INFO, IDC_SC_GEN_HIGHLIGHT,
		IDC_SC_LEX_PROVIDER, IDC_SC_LEX_NAME, IDC_SC_LEX_INFO, IDC_SC_LEX_PROPS, IDC_SC_LEX_VALUE, IDC_SC_LEX_SET, IDC_SC_LEX_RESET, IDC_SC_LEX_RESETALL,
		IDC_SC_STY_FILTER, IDC_SC_STY_CATFILTER, IDC_SC_STY_TARGET, IDC_SC_STY_LIST, IDC_SC_STY_FORE, IDC_SC_STY_BACK, IDC_SC_STY_FOREPICK, IDC_SC_STY_BACKPICK,
		IDC_SC_STY_FORESET, IDC_SC_STY_BACKSET, IDC_SC_STY_BOLD, IDC_SC_STY_ITALIC, IDC_SC_STY_UNDERLINE, IDC_SC_STY_FONT, IDC_SC_STY_SIZE, IDC_SC_STY_FONTSET,
		IDC_SC_STY_RESET, IDC_SC_STY_RESETALL, IDC_SC_STY_COPY, IDC_SC_STY_PASTE, IDC_SC_STY_RELATED,
		IDC_SC_KW_SET, IDC_SC_KW_BUILTIN, IDC_SC_KW_ADD, IDC_SC_KW_REMOVE, IDC_SC_KW_SEARCH, IDC_SC_KW_INFO, IDC_SC_KW_SORT, IDC_SC_KW_DEDUPE,
		IDC_SC_KW_IMPORT, IDC_SC_KW_EXPORT, IDC_SC_KW_REPLACE, IDC_SC_KW_RESET,
		IDC_SC_FILE_EXT, IDC_SC_FILE_NAMES, IDC_SC_FILE_PATTERNS, IDC_SC_FILE_FIRSTLINE, IDC_SC_FILE_PRIORITY, IDC_SC_FILE_APPLY, IDC_SC_FILE_ASSOCLIST,
		IDC_SC_FILE_ASSOCPATTERN, IDC_SC_FILE_ASSOCADD, IDC_SC_FILE_ASSOCREMOVE, IDC_SC_FILE_TEST, IDC_SC_FILE_TESTRESULT, IDC_SC_FILE_CONFLICTS,
		IDC_SC_COM_LINE, IDC_SC_COM_BSTART, IDC_SC_COM_BEND, IDC_SC_COM_BRACKETS, IDC_SC_COM_AUTOCLOSE, IDC_SC_COM_SURROUND, IDC_SC_COM_WORDCHARS, IDC_SC_COM_APPLY,
		IDC_SC_IND_TAB, IDC_SC_IND_SPACES, IDC_SC_IND_INFO, IDC_SC_IND_APPLY,
		IDC_SC_FOLD_ENABLED, IDC_SC_FOLD_METHOD, IDC_SC_FOLD_PROPS,
		IDC_SC_ADV_JSON, IDC_SC_ADV_DIAG, IDC_SC_ADV_VALIDATE, IDC_SC_ADV_APPLY,
		IDC_SC_PREV_EDITABLE, IDC_SC_PREV_RELOAD, IDC_SC_PREV_INFO,
	};
	LPCTSTR TabName(int n)
	{
		const LPCTSTR names[] = { Loc::T("common.general", L"General"), Loc::T("syntax.lexer", L"Lexer"), Loc::T("syntax.syntax_styles", L"Syntax Styles"), Loc::T("syntax.keywords", L"Keywords"), Loc::T("syntax.file_associations", L"File Associations"),
		Loc::T("syntax.comments_brackets", L"Comments && Brackets"), Loc::T("syntax.indentation", L"Indentation"), Loc::T("syntax.code_folding", L"Code Folding"), Loc::T("syntax.advanced", L"Advanced"), Loc::T("syntax.preview", L"Preview") };
		return names[n];
	}
	COLORREF g_CustomColors[16] = {}; // "recently used colors" of the color picker (session)

	CString GetText(const CWnd& wnd) { CString s; wnd.GetWindowText(s); return s; }
	std::string GetTextUtf8(const CWnd& wnd) { return ToUtf8(GetText(wnd)); }
	CString ToLines(const std::vector<std::string>& v, LPCTSTR sep = _T("\r\n"))
	{
		CString r;
		for (size_t i = 0; i < v.size(); ++i) { if (i) r += sep; r += FromUtf8(v[i]); }
		return r;
	}
	std::vector<std::string> SplitTokens(const CString& text, LPCTSTR seps = _T(" ,;\t\r\n"))
	{
		std::vector<std::string> r;
		CString t = text;
		int pos = 0;
		for (CString tok = t.Tokenize(seps, pos); !tok.IsEmpty(); tok = t.Tokenize(seps, pos)) r.push_back(ToUtf8(tok));
		return r;
	}
	std::vector<std::string> SplitLines(const CString& text) { return SplitTokens(text, _T("\r\n")); }
	picojson::value StringArray(const std::vector<std::string>& v)
	{
		picojson::array a;
		for (const auto& s : v) a.push_back(picojson::value(s));
		return picojson::value(a);
	}
	CString PairsToText(const std::vector<std::pair<std::string, std::string>>& pairs)
	{
		CString r;
		for (const auto& p : pairs) { if (!r.IsEmpty()) r += _T("  "); r += FromUtf8(p.first) + FromUtf8(p.second); }
		return r;
	}
	// "{} [] () <!---->" : each token is split in the middle
	picojson::value TextToPairs(const CString& text)
	{
		picojson::array a;
		for (const auto& tok : SplitTokens(text, _T(" \t")))
		{
			const CString w = FromUtf8(tok);
			if (w.GetLength() < 2 || w.GetLength() % 2) continue;
			picojson::array pair{ picojson::value(ToUtf8(w.Left(w.GetLength() / 2))), picojson::value(ToUtf8(w.Mid(w.GetLength() / 2))) };
			a.push_back(picojson::value(pair));
		}
		return picojson::value(a);
	}
	// the words of the language files ("supportLevel", where a definition comes from), for people
	CString LevelText(const std::string& s)
	{
		if (s == "native") return Loc::T("syntax.level_native", L"native");
		if (s == "shared") return Loc::T("syntax.level_shared", L"shared");
		if (s == "approximate") return Loc::T("syntax.approximate", L"approximate");
		if (s == "plain") return Loc::T("syntax.level_plain", L"plain");
		if (s == "native-generic") return Loc::T("syntax.level_native_generic", L"native-generic");
		return FromUtf8(s);
	}
	CString SourceText(const std::string& s)
	{
		if (s == "built-in") return Loc::T("syntax.source_built_in", L"built-in");
		if (s == "user") return Loc::T("syntax.source_user", L"user");
		if (s == "user-override") return Loc::T("syntax.source_user_override", L"user-override");
		if (s == "lexilla-auto") return Loc::T("syntax.source_lexilla_auto", L"lexilla-auto");
		return FromUtf8(s);
	}
	CString ColorText(int c) { return c < 0 ? CString(Loc::T("syntax.inherited", L"(inherit)")) : FromUtf8(ColorToHex(c)); }
}

BEGIN_MESSAGE_MAP(CSyntaxConfigDlg, CDlgBase)
	ON_WM_SIZE()
	ON_WM_GETMINMAXINFO()
END_MESSAGE_MAP()

CSyntaxConfigDlg::CSyntaxConfigDlg(const CString& strInitialLanguage, CWnd* pParent)
	: CDlgBase(IDD_SYNTAX_CONFIG, pParent), m_strInitialLanguage(strInitialLanguage)
{
}

CSyntaxConfigDlg::~CSyntaxConfigDlg()
{
}

//////////////////////////////////////////////////////////////////////////////////////////
// construction

CWnd* CSyntaxConfigDlg::MakeLabel(int tab, LPCTSTR text)
{
	m_Labels.emplace_back();
	CWnd& w = m_Labels.back();
	w.Create(_T("STATIC"), text, WS_CHILD | SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, CRect(0, 0, 1, 1), this, IDC_STATIC);
	w.SetFont(&m_Font);
	if (tab >= 0) m_TabControls[tab].push_back(&w); else w.ShowWindow(SW_SHOW);
	return &w;
}

void CSyntaxConfigDlg::MakeEdit(CEdit& edit, int tab, UINT id, DWORD extraStyle)
{
	edit.CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), _T(""), WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL | extraStyle, CRect(0, 0, 1, 1), this, id);
	edit.SetFont((extraStyle & ES_MULTILINE) ? &m_FontFixed : &m_Font);
	if (extraStyle & ES_MULTILINE) edit.SetLimitText(4 * 1024 * 1024);
	if (tab >= 0) m_TabControls[tab].push_back(&edit); else edit.ShowWindow(SW_SHOW);
}

void CSyntaxConfigDlg::MakeButton(CButton& button, int tab, UINT id, LPCTSTR text, DWORD style)
{
	button.Create(text, WS_CHILD | WS_TABSTOP | style, CRect(0, 0, 1, 1), this, id);
	button.SetFont(&m_Font);
	if (tab >= 0) m_TabControls[tab].push_back(&button); else button.ShowWindow(SW_SHOW);
}

void CSyntaxConfigDlg::MakeCombo(CComboBox& combo, int tab, UINT id, DWORD style)
{
	combo.Create(WS_CHILD | WS_TABSTOP | WS_VSCROLL | style, CRect(0, 0, 1, 300), this, id);
	combo.SetFont(&m_Font);
	if (tab >= 0) m_TabControls[tab].push_back(&combo); else combo.ShowWindow(SW_SHOW);
}

void CSyntaxConfigDlg::MakeList(CListCtrl& list, int tab, UINT id, std::initializer_list<std::pair<LPCTSTR, int>> columns, DWORD extraStyle)
{
	list.CreateEx(WS_EX_CLIENTEDGE, WS_CHILD | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL | extraStyle, CRect(0, 0, 1, 1), this, id);
	list.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
	list.SetFont(&m_Font);
	int col = 0;
	for (const auto& c : columns) list.InsertColumn(col++, c.first, LVCFMT_LEFT, Scale(c.second));
	if (tab >= 0) m_TabControls[tab].push_back(&list); else list.ShowWindow(SW_SHOW);
}

void CSyntaxConfigDlg::AddRow(int tab, std::initializer_list<Cell> cells, int height)
{
	m_TabRows[tab].push_back({ cells, height });
}

BOOL CSyntaxConfigDlg::OnInitDialog()
{
	CDlgBase::OnInitDialog();
	HDC hdc = ::GetDC(m_hWnd);
	m_nDpi = ::GetDeviceCaps(hdc, LOGPIXELSY);
	::ReleaseDC(m_hWnd, hdc);
	NONCLIENTMETRICS ncm = { sizeof(ncm) };
	::SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
	m_Font.CreateFontIndirect(&ncm.lfMessageFont);
	LOGFONT lf = ncm.lfMessageFont;
	_tcscpy_s(lf.lfFaceName, _T("Consolas"));
	m_FontFixed.CreateFontIndirect(&lf);

	// left: language explorer
	MakeEdit(m_Search, -1, IDC_SC_SEARCH);
	m_Search.SetCueBanner(Loc::T("syntax.search_languages", L"Search languages..."));
	MakeList(m_LanguageList, -1, IDC_SC_LANGLIST, { { Loc::T("syntax.language", L"Language"), 150 }, { Loc::T("syntax.lexer", L"Lexer"), 80 }, { Loc::T("syntax.support", L"Support"), 80 }, { Loc::T("syntax.source", L"Source"), 80 } });
	MakeButton(m_BtnLangAdd, -1, IDC_SC_LANG_ADD, Loc::T("common.add", L"Add..."));
	MakeButton(m_BtnLangImport, -1, IDC_SC_LANG_IMPORT, Loc::T("common.import", L"Import..."));
	MakeButton(m_BtnLangDuplicate, -1, IDC_SC_LANG_DUP, Loc::T("common.duplicate", L"Duplicate"));
	MakeButton(m_BtnLangRemove, -1, IDC_SC_LANG_REMOVE, Loc::T("common.remove", L"Remove"));
	MakeButton(m_BtnLangReset, -1, IDC_SC_LANG_RESET, Loc::T("common.reset", L"Reset"));
	// top: themes
	m_pThemeLabel = MakeLabel(-1, Loc::T("syntax.theme", L"Theme:"));
	MakeCombo(m_ThemeCombo, -1, IDC_SC_THEME);
	MakeButton(m_BtnThemeNew, -1, IDC_SC_THEME_NEW, Loc::T("syntax.new", L"New..."));
	MakeButton(m_BtnThemeDuplicate, -1, IDC_SC_THEME_DUP, Loc::T("common.duplicate", L"Duplicate"));
	MakeButton(m_BtnThemeRename, -1, IDC_SC_THEME_RENAME, Loc::T("syntax.rename", L"Rename..."));
	MakeButton(m_BtnThemeImport, -1, IDC_SC_THEME_IMPORT, Loc::T("common.import", L"Import..."));
	MakeButton(m_BtnThemeExport, -1, IDC_SC_THEME_EXPORT, Loc::T("common.export", L"Export..."));
	MakeButton(m_BtnThemeDelete, -1, IDC_SC_THEME_DELETE, Loc::T("common.delete", L"Delete"));
	MakeButton(m_BtnThemeReset, -1, IDC_SC_THEME_RESET, Loc::T("common.reset", L"Reset"));
	// tabs + preview
	m_Tabs.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | TCS_MULTILINE, CRect(0, 0, 1, 1), this, IDC_SC_TABS);
	m_Tabs.SetFont(&m_Font);
	for (int i = 0; i < TAB_COUNT; ++i) m_Tabs.InsertItem(i, TabName(i));
	m_Preview.Create(_T("SyntaxPreview"), WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, CRect(0, 0, 1, 1), this, IDC_SC_PREVIEW);
	// bottom
	MakeButton(m_BtnDefaults, -1, IDC_SC_DEFAULTS, Loc::T("syntax.reset_to_defaults", L"Reset to Defaults"));
	MakeButton(m_BtnImport, -1, IDC_SC_IMPORT, Loc::T("common.import", L"Import..."));
	MakeButton(m_BtnExport, -1, IDC_SC_EXPORT, Loc::T("common.export", L"Export..."));
	MakeButton(m_BtnOK, -1, IDOK, Loc::T("common.ok", L"OK"), BS_DEFPUSHBUTTON);
	MakeButton(m_BtnCancel, -1, IDCANCEL, Loc::T("common.cancel", L"Cancel"));
	MakeButton(m_BtnApply, -1, IDC_SC_APPLY, Loc::T("common.apply", L"Apply"));
	m_Status.Create(_T(""), WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS, CRect(0, 0, 1, 1), this, IDC_SC_STATUS);
	m_Status.SetFont(&m_Font);

	BuildTabs();
	LoadWorkingCopies();
	FillThemeCombo();
	FillLanguageList();
	std::string initial = ToUtf8(m_strInitialLanguage);
	const LanguageDefinition* pInitial = SyntaxEngineMgr.FindLanguage(initial);
	SelectLanguage(pInitial ? pInitial->id : (m_Working.count("cpp") ? "cpp" : m_Working.begin()->first));
	m_bInitialized = true;
	ShowTab(TAB_STYLES);
	m_Tabs.SetCurSel(TAB_STYLES);
	CRect rc;
	GetWindowRect(&rc);
	// the dialog is wider when the names of the tabs or of the buttons of the themes are longer
	int tabsWidth = Scale(60);
	{
		CClientDC dc(this);
		CFont* pOld = dc.SelectObject(&m_Font);
		for (int i = 0; i < TAB_COUNT; ++i) tabsWidth += dc.GetTextExtent(CString(TabName(i))).cx + Scale(16);
		dc.SelectObject(pOld);
	}
	int themesWidth = Scale(260), leftNeeded = Scale(70);
	for (CButton* b : { &m_BtnThemeNew, &m_BtnThemeDuplicate, &m_BtnThemeRename, &m_BtnThemeImport, &m_BtnThemeExport, &m_BtnThemeDelete, &m_BtnThemeReset }) themesWidth += (std::max)(Scale(66), LanguageUI::ButtonWidth(*b)) + Scale(4);
	for (CButton* b : { &m_BtnLangAdd, &m_BtnLangImport, &m_BtnLangDuplicate, &m_BtnLangRemove, &m_BtnLangReset }) leftNeeded += LanguageUI::ButtonWidth(*b);
	const int needed = (std::max)(tabsWidth, themesWidth) + (std::max)(Scale(400), leftNeeded);
	int width = (std::max)((std::max)(rc.Width(), Scale(1180)), needed), height = (std::max)(rc.Height(), Scale(760));
	// never larger than the work area of the monitor, otherwise OK/Cancel/Apply end up off screen
	MONITORINFO mi = { sizeof(mi) };
	if (::GetMonitorInfo(::MonitorFromWindow(GetParent() ? GetParent()->GetSafeHwnd() : m_hWnd, MONITOR_DEFAULTTONEAREST), &mi))
	{
		width = (std::min)(width, static_cast<int>(mi.rcWork.right - mi.rcWork.left));
		height = (std::min)(height, static_cast<int>(mi.rcWork.bottom - mi.rcWork.top));
	}
	MoveWindow(rc.left, rc.top, width, height);
	CenterWindow();
	Layout();
	// the list had its final size only now: scroll the current language into view
	const int selected = m_LanguageList.GetNextItem(-1, LVNI_SELECTED);
	if (selected >= 0) m_LanguageList.EnsureVisible(selected, FALSE);
	ApplyTheme(); // the controls are created here, after CDlgBase::OnInitDialog themed the (empty) template
	return TRUE;
}

void CSyntaxConfigDlg::BuildTabs()
{
	const int LW = 130; // label width
	// General
	MakeEdit(m_GenId, TAB_GENERAL, IDC_SC_GEN_ID, ES_READONLY);
	MakeEdit(m_GenName, TAB_GENERAL, IDC_SC_GEN_NAME);
	MakeEdit(m_GenAliases, TAB_GENERAL, IDC_SC_GEN_ALIASES);
	MakeEdit(m_GenDescription, TAB_GENERAL, IDC_SC_GEN_DESC);
	MakeEdit(m_GenCategory, TAB_GENERAL, IDC_SC_GEN_CATEGORY);
	MakeButton(m_GenHighlight, TAB_GENERAL, IDC_SC_GEN_HIGHLIGHT, Loc::T("syntax.syntax_highlighting_enabled", L"Syntax highlighting enabled"), BS_AUTOCHECKBOX);
	MakeEdit(m_GenInfo, TAB_GENERAL, IDC_SC_GEN_INFO, ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL);
	AddRow(TAB_GENERAL, { { MakeLabel(TAB_GENERAL, Loc::T("syntax.language_id", L"Language ID:")), LW }, { &m_GenId, 0 } });
	AddRow(TAB_GENERAL, { { MakeLabel(TAB_GENERAL, Loc::T("syntax.display_name", L"Display name:")), LW }, { &m_GenName, 0 } });
	AddRow(TAB_GENERAL, { { MakeLabel(TAB_GENERAL, Loc::T("syntax.aliases", L"Aliases:")), LW }, { &m_GenAliases, 0 } });
	AddRow(TAB_GENERAL, { { MakeLabel(TAB_GENERAL, Loc::T("syntax.description", L"Description:")), LW }, { &m_GenDescription, 0 } });
	AddRow(TAB_GENERAL, { { MakeLabel(TAB_GENERAL, Loc::T("syntax.category", L"Category:")), LW }, { &m_GenCategory, 0 } });
	AddRow(TAB_GENERAL, { { MakeLabel(TAB_GENERAL, _T("")), LW }, { &m_GenHighlight, 0 } });
	AddRow(TAB_GENERAL, { { &m_GenInfo, 0 } }, 0);

	// Lexer
	MakeCombo(m_LexProvider, TAB_LEXER, IDC_SC_LEX_PROVIDER);
	m_LexProvider.AddString(_T("lexilla"));
	m_LexProvider.AddString(_T("none"));
	MakeCombo(m_LexName, TAB_LEXER, IDC_SC_LEX_NAME, CBS_DROPDOWNLIST | CBS_SORT);
	for (const auto& name : SyntaxEngineMgr.LexerNames()) m_LexName.AddString(FromUtf8(name));
	MakeEdit(m_LexInfo, TAB_LEXER, IDC_SC_LEX_INFO, ES_READONLY);
	MakeList(m_LexProps, TAB_LEXER, IDC_SC_LEX_PROPS, { { Loc::T("syntax.property", L"Property"), 200 }, { Loc::T("common.type", L"Type"), 60 }, { Loc::T("common.value", L"Value"), 90 }, { Loc::T("syntax.source", L"Source"), 70 }, { Loc::T("common.description", L"Description"), 420 } });
	MakeEdit(m_LexValue, TAB_LEXER, IDC_SC_LEX_VALUE);
	MakeButton(m_BtnPropSet, TAB_LEXER, IDC_SC_LEX_SET, Loc::T("syntax.set_value", L"Set Value"));
	MakeButton(m_BtnPropReset, TAB_LEXER, IDC_SC_LEX_RESET, Loc::T("syntax.reset_property", L"Reset Property"));
	MakeButton(m_BtnPropResetAll, TAB_LEXER, IDC_SC_LEX_RESETALL, Loc::T("syntax.reset_all", L"Reset All"));
	AddRow(TAB_LEXER, { { MakeLabel(TAB_LEXER, Loc::T("syntax.lexer_provider", L"Lexer provider:")), LW }, { &m_LexProvider, 160 }, { MakeLabel(TAB_LEXER, Loc::T("syntax.lexer_2", L"   Lexer:")), 70 }, { &m_LexName, 200 }, { MakeLabel(TAB_LEXER, _T("")), 0 } });
	AddRow(TAB_LEXER, { { MakeLabel(TAB_LEXER, Loc::T("syntax.lexer_information", L"Lexer information:")), LW }, { &m_LexInfo, 0 } });
	AddRow(TAB_LEXER, { { &m_LexProps, 0 } }, 0);
	AddRow(TAB_LEXER, { { MakeLabel(TAB_LEXER, Loc::T("syntax.value", L"Value:")), 60 }, { &m_LexValue, 0 }, { &m_BtnPropSet, 100 }, { &m_BtnPropReset, 110 }, { &m_BtnPropResetAll, 90 } });

	// Syntax styles
	MakeEdit(m_StyleFilter, TAB_STYLES, IDC_SC_STY_FILTER);
	m_StyleFilter.SetCueBanner(Loc::T("syntax.filter_styles_by_name", L"Filter styles by name..."));
	MakeCombo(m_StyleCategoryFilter, TAB_STYLES, IDC_SC_STY_CATFILTER);
	m_StyleCategoryFilter.AddString(Loc::T("syntax.all_token_categories", L"(all token categories)"));
	for (const auto& c : TokenCategories()) m_StyleCategoryFilter.AddString(FromUtf8(c));
	m_StyleCategoryFilter.SetCurSel(0);
	MakeList(m_StyleList, TAB_STYLES, IDC_SC_STY_LIST, { { _T("ID"), 40 }, { Loc::T("syntax.style", L"Style"), 190 }, { Loc::T("syntax.token_category", L"Token category"), 120 }, { Loc::T("syntax.foreground", L"Foreground"), 80 }, { Loc::T("syntax.background", L"Background"), 80 }, { Loc::T("syntax.font", L"Font"), 90 }, { Loc::T("syntax.resolved_from", L"Resolved from"), 170 }, { Loc::T("common.description", L"Description"), 260 } });
	MakeCombo(m_StyleTarget, TAB_STYLES, IDC_SC_STY_TARGET);
	for (LPCTSTR t : { Loc::T("syntax.my_override_this_language", L"My override: this language"), Loc::T("syntax.my_override_token_category_all_languages", L"My override: token category (all languages)"), Loc::T("syntax.my_override_this_lexer_all_languages_using_it", L"My override: this lexer (all languages using it)"), Loc::T("syntax.theme_token_category", L"Theme: token category"), Loc::T("syntax.theme_this_language", L"Theme: this language") })
		m_StyleTarget.AddString(t);
	m_StyleTarget.SetCurSel(0);
	MakeEdit(m_StyleFore, TAB_STYLES, IDC_SC_STY_FORE);
	MakeEdit(m_StyleBack, TAB_STYLES, IDC_SC_STY_BACK);
	MakeButton(m_BtnForePick, TAB_STYLES, IDC_SC_STY_FOREPICK, Loc::T("syntax.pick", L"Pick..."));
	MakeButton(m_BtnBackPick, TAB_STYLES, IDC_SC_STY_BACKPICK, Loc::T("syntax.pick", L"Pick..."));
	MakeButton(m_BtnForeSet, TAB_STYLES, IDC_SC_STY_FORESET, Loc::T("syntax.set", L"Set"));
	MakeButton(m_BtnBackSet, TAB_STYLES, IDC_SC_STY_BACKSET, Loc::T("syntax.set", L"Set"));
	MakeButton(m_StyleBold, TAB_STYLES, IDC_SC_STY_BOLD, Loc::T("syntax.bold", L"Bold"), BS_AUTO3STATE);
	MakeButton(m_StyleItalic, TAB_STYLES, IDC_SC_STY_ITALIC, Loc::T("syntax.italic", L"Italic"), BS_AUTO3STATE);
	MakeButton(m_StyleUnderline, TAB_STYLES, IDC_SC_STY_UNDERLINE, Loc::T("syntax.underline", L"Underline"), BS_AUTO3STATE);
	MakeEdit(m_StyleFont, TAB_STYLES, IDC_SC_STY_FONT);
	MakeEdit(m_StyleSize, TAB_STYLES, IDC_SC_STY_SIZE, ES_NUMBER);
	MakeButton(m_BtnFontSet, TAB_STYLES, IDC_SC_STY_FONTSET, Loc::T("syntax.set_font", L"Set Font"));
	MakeButton(m_BtnStyleReset, TAB_STYLES, IDC_SC_STY_RESET, Loc::T("syntax.reset_style", L"Reset Style"));
	MakeButton(m_BtnStyleResetAll, TAB_STYLES, IDC_SC_STY_RESETALL, Loc::T("syntax.reset_all_language_styles", L"Reset All Language Styles"));
	MakeButton(m_BtnStyleCopy, TAB_STYLES, IDC_SC_STY_COPY, Loc::T("common.copy", L"Copy"));
	MakeButton(m_BtnStylePaste, TAB_STYLES, IDC_SC_STY_PASTE, Loc::T("syntax.paste", L"Paste"));
	MakeButton(m_BtnStyleRelated, TAB_STYLES, IDC_SC_STY_RELATED, Loc::T("syntax.apply_to_related_languages", L"Apply to Related Languages"));
	AddRow(TAB_STYLES, { { &m_StyleFilter, 0 }, { &m_StyleCategoryFilter, 220 } });
	AddRow(TAB_STYLES, { { &m_StyleList, 0 } }, 0);
	AddRow(TAB_STYLES, { { MakeLabel(TAB_STYLES, Loc::T("syntax.edit", L"Edit:")), 50 }, { &m_StyleTarget, 330 }, { MakeLabel(TAB_STYLES, _T("")), 0 } });
	AddRow(TAB_STYLES, { { MakeLabel(TAB_STYLES, Loc::T("syntax.foreground_2", L"Foreground:")), 80 }, { &m_StyleFore, 90 }, { &m_BtnForePick, 55 }, { &m_BtnForeSet, 45 },
		{ MakeLabel(TAB_STYLES, Loc::T("syntax.background_2", L"  Background:")), 85 }, { &m_StyleBack, 90 }, { &m_BtnBackPick, 55 }, { &m_BtnBackSet, 45 }, { MakeLabel(TAB_STYLES, _T("")), 0 } });
	AddRow(TAB_STYLES, { { &m_StyleBold, 60 }, { &m_StyleItalic, 60 }, { &m_StyleUnderline, 85 }, { MakeLabel(TAB_STYLES, Loc::T("syntax.font_2", L"  Font:")), 45 }, { &m_StyleFont, 0 },
		{ MakeLabel(TAB_STYLES, Loc::T("syntax.size", L"  Size:")), 45 }, { &m_StyleSize, 50 }, { &m_BtnFontSet, 75 } });
	AddRow(TAB_STYLES, { { &m_BtnStyleCopy, 55 }, { &m_BtnStylePaste, 55 }, { &m_BtnStyleRelated, 175 }, { MakeLabel(TAB_STYLES, _T("")), 0 }, { &m_BtnStyleReset, 90 }, { &m_BtnStyleResetAll, 170 } });

	// Keywords
	MakeCombo(m_KwSet, TAB_KEYWORDS, IDC_SC_KW_SET);
	MakeEdit(m_KwSearch, TAB_KEYWORDS, IDC_SC_KW_SEARCH);
	m_KwSearch.SetCueBanner(Loc::T("syntax.search_a_keyword", L"Search a keyword..."));
	MakeEdit(m_KwInfo, TAB_KEYWORDS, IDC_SC_KW_INFO, ES_READONLY);
	MakeEdit(m_KwBuiltin, TAB_KEYWORDS, IDC_SC_KW_BUILTIN, ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL);
	MakeEdit(m_KwAdd, TAB_KEYWORDS, IDC_SC_KW_ADD, ES_MULTILINE | WS_VSCROLL | ES_AUTOVSCROLL | ES_WANTRETURN);
	MakeEdit(m_KwRemove, TAB_KEYWORDS, IDC_SC_KW_REMOVE, ES_MULTILINE | WS_VSCROLL | ES_AUTOVSCROLL | ES_WANTRETURN);
	MakeButton(m_BtnKwSort, TAB_KEYWORDS, IDC_SC_KW_SORT, Loc::T("syntax.sort", L"Sort"));
	MakeButton(m_BtnKwDedupe, TAB_KEYWORDS, IDC_SC_KW_DEDUPE, Loc::T("syntax.remove_duplicates", L"Remove Duplicates"));
	MakeButton(m_BtnKwImport, TAB_KEYWORDS, IDC_SC_KW_IMPORT, Loc::T("common.import", L"Import..."));
	MakeButton(m_BtnKwExport, TAB_KEYWORDS, IDC_SC_KW_EXPORT, Loc::T("common.export", L"Export..."));
	MakeButton(m_BtnKwReplace, TAB_KEYWORDS, IDC_SC_KW_REPLACE, Loc::T("syntax.replace_built_in_set", L"Replace Built-in Set"));
	MakeButton(m_BtnKwReset, TAB_KEYWORDS, IDC_SC_KW_RESET, Loc::T("syntax.reset_set", L"Reset Set"));
	AddRow(TAB_KEYWORDS, { { MakeLabel(TAB_KEYWORDS, Loc::T("syntax.keyword_set", L"Keyword set:")), 90 }, { &m_KwSet, 300 }, { MakeLabel(TAB_KEYWORDS, _T("")), 10 }, { &m_KwSearch, 160 }, { &m_KwInfo, 0 } });
	AddRow(TAB_KEYWORDS, { { MakeLabel(TAB_KEYWORDS, Loc::T("syntax.built_in_keywords_read_only", L"Built-in keywords (read-only):")), 0 } }, 20);
	AddRow(TAB_KEYWORDS, { { &m_KwBuiltin, 0 } }, 0);
	AddRow(TAB_KEYWORDS, { { MakeLabel(TAB_KEYWORDS, Loc::T("syntax.my_additional_keywords", L"My additional keywords:")), 0 }, { MakeLabel(TAB_KEYWORDS, Loc::T("syntax.my_removed_keywords", L"My removed keywords:")), 0 } }, 20);
	AddRow(TAB_KEYWORDS, { { &m_KwAdd, 0 }, { &m_KwRemove, 0 } }, 0);
	AddRow(TAB_KEYWORDS, { { &m_BtnKwSort, 60 }, { &m_BtnKwDedupe, 130 }, { &m_BtnKwImport, 80 }, { &m_BtnKwExport, 80 }, { MakeLabel(TAB_KEYWORDS, _T("")), 0 }, { &m_BtnKwReplace, 150 }, { &m_BtnKwReset, 90 } });

	// File associations
	MakeEdit(m_FileExt, TAB_FILES, IDC_SC_FILE_EXT);
	MakeEdit(m_FileNames, TAB_FILES, IDC_SC_FILE_NAMES);
	MakeEdit(m_FilePatterns, TAB_FILES, IDC_SC_FILE_PATTERNS);
	MakeEdit(m_FileFirstLine, TAB_FILES, IDC_SC_FILE_FIRSTLINE);
	MakeEdit(m_FilePriority, TAB_FILES, IDC_SC_FILE_PRIORITY, ES_NUMBER);
	MakeButton(m_BtnFileApply, TAB_FILES, IDC_SC_FILE_APPLY, Loc::T("syntax.apply_rules", L"Apply Rules"));
	MakeEdit(m_FileConflicts, TAB_FILES, IDC_SC_FILE_CONFLICTS, ES_READONLY);
	MakeList(m_FileAssocList, TAB_FILES, IDC_SC_FILE_ASSOCLIST, { { Loc::T("syntax.my_association_extension_file_name_or_pattern", L"My association (extension, file name or pattern)"), 300 }, { Loc::T("syntax.language", L"Language"), 200 } });
	MakeEdit(m_FileAssocPattern, TAB_FILES, IDC_SC_FILE_ASSOCPATTERN);
	m_FileAssocPattern.SetCueBanner(Loc::T("syntax.ext_filename_or_pattern_like_conf", L".ext, FileName or pattern like *.conf"));
	MakeButton(m_BtnAssocAdd, TAB_FILES, IDC_SC_FILE_ASSOCADD, Loc::T("syntax.associate_with_this_language", L"Associate With This Language"));
	MakeButton(m_BtnAssocRemove, TAB_FILES, IDC_SC_FILE_ASSOCREMOVE, Loc::T("common.remove", L"Remove"));
	MakeEdit(m_FileTest, TAB_FILES, IDC_SC_FILE_TEST);
	m_FileTest.SetCueBanner(Loc::T("syntax.type_a_file_name_to_test_detection_e_g", L"Type a file name to test detection, e.g. Dockerfile or main.h"));
	MakeEdit(m_FileTestResult, TAB_FILES, IDC_SC_FILE_TESTRESULT, ES_READONLY);
	AddRow(TAB_FILES, { { MakeLabel(TAB_FILES, Loc::T("syntax.extensions", L"Extensions:")), LW }, { &m_FileExt, 0 } });
	AddRow(TAB_FILES, { { MakeLabel(TAB_FILES, Loc::T("syntax.exact_file_names", L"Exact file names:")), LW }, { &m_FileNames, 0 } });
	AddRow(TAB_FILES, { { MakeLabel(TAB_FILES, Loc::T("syntax.file_name_patterns", L"File name patterns:")), LW }, { &m_FilePatterns, 0 } });
	AddRow(TAB_FILES, { { MakeLabel(TAB_FILES, Loc::T("syntax.first_line_regex", L"First-line regex:")), LW }, { &m_FileFirstLine, 0 } });
	AddRow(TAB_FILES, { { MakeLabel(TAB_FILES, Loc::T("syntax.detection_priority", L"Detection priority:")), LW }, { &m_FilePriority, 60 }, { MakeLabel(TAB_FILES, _T("")), 0 }, { &m_BtnFileApply, 110 } });
	AddRow(TAB_FILES, { { MakeLabel(TAB_FILES, Loc::T("syntax.conflicts", L"Conflicts:")), LW }, { &m_FileConflicts, 0 } });
	AddRow(TAB_FILES, { { &m_FileAssocList, 0 } }, 0);
	AddRow(TAB_FILES, { { &m_FileAssocPattern, 0 }, { &m_BtnAssocAdd, 200 }, { &m_BtnAssocRemove, 80 } });
	AddRow(TAB_FILES, { { MakeLabel(TAB_FILES, Loc::T("syntax.test_detection", L"Test detection:")), LW }, { &m_FileTest, 260 }, { &m_FileTestResult, 0 } });

	// Comments & brackets
	MakeEdit(m_ComLine, TAB_COMMENTS, IDC_SC_COM_LINE);
	MakeEdit(m_ComBlockStart, TAB_COMMENTS, IDC_SC_COM_BSTART);
	MakeEdit(m_ComBlockEnd, TAB_COMMENTS, IDC_SC_COM_BEND);
	MakeEdit(m_ComBrackets, TAB_COMMENTS, IDC_SC_COM_BRACKETS);
	MakeEdit(m_ComAutoClose, TAB_COMMENTS, IDC_SC_COM_AUTOCLOSE);
	MakeEdit(m_ComSurround, TAB_COMMENTS, IDC_SC_COM_SURROUND);
	MakeEdit(m_ComWordChars, TAB_COMMENTS, IDC_SC_COM_WORDCHARS);
	MakeButton(m_BtnComApply, TAB_COMMENTS, IDC_SC_COM_APPLY, Loc::T("common.apply", L"Apply"));
	AddRow(TAB_COMMENTS, { { MakeLabel(TAB_COMMENTS, Loc::T("syntax.line_comment", L"Line comment:")), LW }, { &m_ComLine, 120 }, { MakeLabel(TAB_COMMENTS, _T("")), 0 } });
	AddRow(TAB_COMMENTS, { { MakeLabel(TAB_COMMENTS, Loc::T("syntax.block_comment", L"Block comment:")), LW }, { &m_ComBlockStart, 120 }, { &m_ComBlockEnd, 120 }, { MakeLabel(TAB_COMMENTS, _T("")), 0 } });
	AddRow(TAB_COMMENTS, { { MakeLabel(TAB_COMMENTS, Loc::T("syntax.bracket_pairs", L"Bracket pairs:")), LW }, { &m_ComBrackets, 0 } });
	AddRow(TAB_COMMENTS, { { MakeLabel(TAB_COMMENTS, Loc::T("syntax.auto_closing_pairs", L"Auto-closing pairs:")), LW }, { &m_ComAutoClose, 0 } });
	AddRow(TAB_COMMENTS, { { MakeLabel(TAB_COMMENTS, Loc::T("syntax.surrounding_pairs", L"Surrounding pairs:")), LW }, { &m_ComSurround, 0 } });
	AddRow(TAB_COMMENTS, { { MakeLabel(TAB_COMMENTS, Loc::T("syntax.word_characters", L"Word characters:")), LW }, { &m_ComWordChars, 0 } });
	AddRow(TAB_COMMENTS, { { MakeLabel(TAB_COMMENTS, Loc::T("syntax.pairs_one_token_per_pair_e_g_a_token", L"Pairs: one token per pair, e.g.  {} [] () \"\"  (a token is split in the middle). Word characters: empty = editor default. Comment commands, auto-closing and the language database use these settings.")), 0 } }, 40);
	AddRow(TAB_COMMENTS, { { MakeLabel(TAB_COMMENTS, _T("")), 0 }, { &m_BtnComApply, 90 } });

	// Indentation
	MakeEdit(m_IndTab, TAB_INDENT, IDC_SC_IND_TAB, ES_NUMBER);
	MakeCombo(m_IndSpaces, TAB_INDENT, IDC_SC_IND_SPACES);
	m_IndSpaces.AddString(Loc::T("syntax.keep_file_application_setting", L"Keep file / application setting"));
	m_IndSpaces.AddString(Loc::T("syntax.insert_spaces", L"Insert spaces"));
	m_IndSpaces.AddString(Loc::T("syntax.insert_tabs", L"Insert tabs"));
	MakeButton(m_BtnIndApply, TAB_INDENT, IDC_SC_IND_APPLY, Loc::T("common.apply", L"Apply"));
	MakeEdit(m_IndInfo, TAB_INDENT, IDC_SC_IND_INFO, ES_MULTILINE | ES_READONLY);
	AddRow(TAB_INDENT, { { MakeLabel(TAB_INDENT, Loc::T("syntax.tab_size", L"Tab size:")), LW }, { &m_IndTab, 60 }, { MakeLabel(TAB_INDENT, Loc::T("syntax.0_application_default", L"(0 = application default)")), 0 } });
	AddRow(TAB_INDENT, { { MakeLabel(TAB_INDENT, Loc::T("syntax.indentation_2", L"Indentation:")), LW }, { &m_IndSpaces, 240 }, { MakeLabel(TAB_INDENT, _T("")), 0 }, { &m_BtnIndApply, 90 } });
	AddRow(TAB_INDENT, { { &m_IndInfo, 0 } }, 0);

	// Folding
	MakeButton(m_FoldEnabled, TAB_FOLDING, IDC_SC_FOLD_ENABLED, Loc::T("syntax.enable_code_folding_for_this_language", L"Enable code folding for this language"), BS_AUTOCHECKBOX);
	MakeCombo(m_FoldMethod, TAB_FOLDING, IDC_SC_FOLD_METHOD);
	m_FoldMethod.AddString(_T("lexer"));
	m_FoldMethod.AddString(_T("indentation"));
	MakeList(m_FoldProps, TAB_FOLDING, IDC_SC_FOLD_PROPS, { { Loc::T("syntax.folding_property_of_the_lexer", L"Folding property of the lexer"), 230 }, { Loc::T("common.value", L"Value"), 60 }, { Loc::T("common.description", L"Description"), 460 } });
	m_FoldProps.SetExtendedStyle(m_FoldProps.GetExtendedStyle() | LVS_EX_CHECKBOXES);
	AddRow(TAB_FOLDING, { { &m_FoldEnabled, 300 }, { MakeLabel(TAB_FOLDING, Loc::T("syntax.folding_method", L"   Folding method:")), 120 }, { &m_FoldMethod, 140 }, { MakeLabel(TAB_FOLDING, _T("")), 0 } });
	AddRow(TAB_FOLDING, { { MakeLabel(TAB_FOLDING, Loc::T("syntax.only_folding_properties_exposed_by_the", L"Only folding properties exposed by the selected Lexilla lexer are listed (check = 1). Indentation folding is used by lexers that fold by indentation (e.g. Python).")), 0 } }, 36);
	AddRow(TAB_FOLDING, { { &m_FoldProps, 0 } }, 0);

	// Advanced
	MakeEdit(m_AdvJson, TAB_ADVANCED, IDC_SC_ADV_JSON, ES_MULTILINE | WS_VSCROLL | WS_HSCROLL | ES_AUTOVSCROLL | ES_WANTRETURN);
	MakeEdit(m_AdvDiagnostics, TAB_ADVANCED, IDC_SC_ADV_DIAG, ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL);
	MakeButton(m_BtnAdvValidate, TAB_ADVANCED, IDC_SC_ADV_VALIDATE, Loc::T("syntax.validate", L"Validate"));
	MakeButton(m_BtnAdvApply, TAB_ADVANCED, IDC_SC_ADV_APPLY, Loc::T("syntax.apply_json", L"Apply JSON"));
	AddRow(TAB_ADVANCED, { { MakeLabel(TAB_ADVANCED, Loc::T("syntax.my_override_of_this_language_raw_json_top", L"My override of this language (raw JSON, top level keys replace the built-in definition):")), 0 } }, 20);
	AddRow(TAB_ADVANCED, { { &m_AdvJson, 0 } }, 0);
	AddRow(TAB_ADVANCED, { { MakeLabel(TAB_ADVANCED, _T("")), 0 }, { &m_BtnAdvValidate, 90 }, { &m_BtnAdvApply, 100 } });
	AddRow(TAB_ADVANCED, { { MakeLabel(TAB_ADVANCED, Loc::T("syntax.diagnostics", L"Diagnostics:")), 0 } }, 20);
	AddRow(TAB_ADVANCED, { { &m_AdvDiagnostics, 0 } }, 120);

	// Preview
	MakeButton(m_PrevEditable, TAB_PREVIEW, IDC_SC_PREV_EDITABLE, Loc::T("syntax.allow_editing_the_preview_sample_never_saved", L"Allow editing the preview sample (never saved)"), BS_AUTOCHECKBOX);
	MakeButton(m_BtnPrevReload, TAB_PREVIEW, IDC_SC_PREV_RELOAD, Loc::T("syntax.reload_sample", L"Reload Sample"));
	MakeEdit(m_PrevInfo, TAB_PREVIEW, IDC_SC_PREV_INFO, ES_MULTILINE | ES_READONLY);
	AddRow(TAB_PREVIEW, { { &m_PrevEditable, 320 }, { MakeLabel(TAB_PREVIEW, _T("")), 0 }, { &m_BtnPrevReload, 110 } });
	AddRow(TAB_PREVIEW, { { &m_PrevInfo, 0 } }, 0);
}

//////////////////////////////////////////////////////////////////////////////////////////
// layout

// the width of a button or a label: at least that of its text, which is longer in some languages
int CSyntaxConfigDlg::CellWidth(const Cell& c)
{
	return (std::max)(Scale(c.width), LanguageUI::ButtonWidth(*c.wnd));
}

void CSyntaxConfigDlg::LayoutRows(std::vector<Row>& rows, const CRect& rc)
{
	const int gap = Scale(6);
	int fixedHeight = 0, flexibleRows = 0;
	for (const Row& r : rows) { if (r.height > 0) fixedHeight += Scale(r.height); else ++flexibleRows; }
	fixedHeight += gap * (static_cast<int>(rows.size()) - 1);
	const int flexHeight = flexibleRows ? (std::max)(Scale(40), (rc.Height() - fixedHeight) / flexibleRows) : 0;
	int y = rc.top;
	for (Row& r : rows)
	{
		const int h = r.height > 0 ? Scale(r.height) : flexHeight;
		int fixedWidth = 0, flexibleCells = 0;
		for (const Cell& c : r.cells) { if (c.width > 0) fixedWidth += CellWidth(c); else ++flexibleCells; }
		fixedWidth += gap * (static_cast<int>(r.cells.size()) - 1);
		const int flexWidth = flexibleCells ? (std::max)(Scale(20), (rc.Width() - fixedWidth) / flexibleCells) : 0;
		int x = rc.left;
		for (const Cell& c : r.cells)
		{
			const int w = c.width > 0 ? CellWidth(c) : flexWidth;
			// combo boxes need their drop-down height
			CRect cell(x, y, x + w, y + h);
			TCHAR cls[32] = {};
			::GetClassName(c.wnd->GetSafeHwnd(), cls, 32);
			if (_tcsicmp(cls, _T("COMBOBOX")) == 0) cell.bottom = y + Scale(300);
			c.wnd->MoveWindow(cell);
			x += w + gap;
		}
		y += h + gap;
	}
}

void CSyntaxConfigDlg::Layout()
{
	if (!m_Tabs.GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	rc.DeflateRect(Scale(8), Scale(8));
	const int h = Scale(24), gap = Scale(6);
	CButton* left[] = { &m_BtnLangAdd, &m_BtnLangImport, &m_BtnLangDuplicate, &m_BtnLangRemove, &m_BtnLangReset };
	int leftNeeded = 4 * gap;
	for (CButton* b : left) leftNeeded += LanguageUI::ButtonWidth(*b);
	const int leftWidth = (std::max)(Scale(380), leftNeeded);
	// bottom buttons
	const int bottom = rc.bottom - h;
	auto width = [this](CButton& b, int least) { return (std::max)(Scale(least), LanguageUI::ButtonWidth(b)); };
	int at = rc.left, to = rc.right;
	for (CButton* b : { &m_BtnDefaults, &m_BtnImport, &m_BtnExport })
	{
		const int w = width(*b, b == &m_BtnDefaults ? 130 : 80);
		b->MoveWindow(at, bottom, w, h);
		at += w + gap;
	}
	for (CButton* b : { &m_BtnApply, &m_BtnCancel, &m_BtnOK })
	{
		const int w = width(*b, 80);
		b->MoveWindow(to - w, bottom, w, h);
		to -= w + gap;
	}
	m_Status.MoveWindow(at + gap, bottom, (std::max)(0, to - at - 2 * gap), h);
	const int contentBottom = bottom - gap;
	// left panel
	m_Search.MoveWindow(rc.left, rc.top, leftWidth, h);
	const int listBottom = contentBottom - h - gap;
	m_LanguageList.MoveWindow(rc.left, rc.top + h + gap, leftWidth, listBottom - (rc.top + h + gap));
	const int spare = (leftWidth - leftNeeded) / 5;
	at = rc.left;
	for (CButton* b : left)
	{
		const int w = LanguageUI::ButtonWidth(*b) + spare;
		b->MoveWindow(at, contentBottom - h, w, h);
		at += w + gap;
	}
	// top theme bar
	const int x0 = rc.left + leftWidth + Scale(10);
	const int labelWidth = (std::max)(Scale(50), LanguageUI::ButtonWidth(*m_pThemeLabel));
	m_pThemeLabel->MoveWindow(x0, rc.top, labelWidth, h);
	// theme combo takes the space left by the 7 buttons
	CButton* const themes[] = { &m_BtnThemeNew, &m_BtnThemeDuplicate, &m_BtnThemeRename, &m_BtnThemeImport, &m_BtnThemeExport, &m_BtnThemeDelete, &m_BtnThemeReset };
	int themeWidth = 0;
	for (CButton* b : themes) themeWidth += width(*b, 66) + Scale(4);
	int x = x0 + labelWidth + Scale(2);
	const int comboWidth = (std::max)(Scale(120), static_cast<int>(rc.right) - x - themeWidth - gap);
	m_ThemeCombo.MoveWindow(x, rc.top, comboWidth, Scale(400));
	x += comboWidth + gap;
	for (CButton* b : themes)
	{
		const int w = width(*b, 66);
		b->MoveWindow(x, rc.top, w, h);
		x += w + Scale(4);
	}
	// tabs (60%) and preview (40%)
	const int top = rc.top + h + gap;
	const int previewHeight = (contentBottom - top) * 2 / 5;
	CRect tabRect(x0, top, rc.right, contentBottom - previewHeight - gap);
	m_Tabs.MoveWindow(tabRect);
	m_Preview.MoveWindow(x0, contentBottom - previewHeight, rc.right - x0, previewHeight);
	CRect page;
	m_Tabs.GetClientRect(&page);
	m_Tabs.AdjustRect(FALSE, &page);
	m_Tabs.ClientToScreen(&page);
	ScreenToClient(&page);
	page.DeflateRect(Scale(6), Scale(6));
	for (int t = 0; t < TAB_COUNT; ++t) LayoutRows(m_TabRows[t], page);
	for (int t = 0; t < TAB_COUNT; ++t) for (CWnd* w : m_TabControls[t]) w->SetWindowPos(&CWnd::wndTop, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void CSyntaxConfigDlg::OnSize(UINT nType, int cx, int cy)
{
	CDlgBase::OnSize(nType, cx, cy);
	Layout();
}

void CSyntaxConfigDlg::OnGetMinMaxInfo(MINMAXINFO* lpMMI)
{
	CPoint minSize(Scale(1000), Scale(620));
	MONITORINFO mi = { sizeof(mi) };
	if (m_hWnd && ::GetMonitorInfo(::MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST), &mi))
	{
		minSize.x = (std::min)(minSize.x, static_cast<LONG>(mi.rcWork.right - mi.rcWork.left));
		minSize.y = (std::min)(minSize.y, static_cast<LONG>(mi.rcWork.bottom - mi.rcWork.top));
	}
	lpMMI->ptMinTrackSize = minSize;
	CDlgBase::OnGetMinMaxInfo(lpMMI);
}

void CSyntaxConfigDlg::ShowTab(int tab)
{
	m_nCurrentTab = tab;
	for (int t = 0; t < TAB_COUNT; ++t)
		for (CWnd* w : m_TabControls[t]) w->ShowWindow(t == tab ? SW_SHOW : SW_HIDE);
}

//////////////////////////////////////////////////////////////////////////////////////////
// working copies

void CSyntaxConfigDlg::LoadWorkingCopies()
{
	m_Working.clear();
	m_UserJson.clear();
	for (const LanguageDefinition* d : SyntaxEngineMgr.Languages())
	{
		m_Working[d->id] = *d;
		m_UserJson[d->id] = d->userJson;
	}
	m_Themes.clear();
	for (const Theme* t : SyntaxEngineMgr.Themes()) m_Themes[t->id] = *t;
	m_ThemeId = ToUtf8(AppSettingMgr.m_strSyntaxThemeId);
	if (!m_ThemeId.empty() && !m_Themes.count(m_ThemeId)) m_ThemeId.clear();
	m_Overrides = SyntaxEngineMgr.Overrides();
	m_Assoc = SyntaxEngineMgr.UserAssociations();
	m_DirtyLanguages.clear(); m_RemovedLanguages.clear(); m_DirtyThemes.clear(); m_DeletedThemes.clear();
	m_bOverridesDirty = m_bAssocDirty = m_bThemeSelectionDirty = false;
	UpdateResolvedTheme();
}

LanguageDefinition* CSyntaxConfigDlg::Current()
{
	auto it = m_Working.find(m_CurrentId);
	return it == m_Working.end() ? nullptr : &it->second;
}

picojson::object& CSyntaxConfigDlg::CurrentUserJson()
{
	return m_UserJson[m_CurrentId];
}

void CSyntaxConfigDlg::RebuildCurrent()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	// built-in   : shipped file (+ optional user override)
	// automatic  : generic Lexilla definition without file (+ optional user override)
	// user       : exists only in the user configuration
	const bool bAutomatic = d->builtinJson.empty() && d->source != "user";
	const bool bBuiltin = !d->builtinJson.empty();
	const picojson::object builtin = bAutomatic ? Engine::SynthesizeBuiltinJson(*d) : d->builtinJson;
	std::string source = "user";
	if (bBuiltin || bAutomatic) source = CurrentUserJson().empty() ? (bAutomatic ? "lexilla-auto" : "built-in") : "user-override";
	LanguageDefinition rebuilt;
	std::string error;
	if (!Engine::BuildLanguage(builtin, CurrentUserJson(), source, rebuilt, error))
	{
		m_Status.SetWindowText(Loc::F("syntax.invalid_configuration", L"Invalid configuration: {1}", FromUtf8(error)));
		return;
	}
	if (bAutomatic) rebuilt.builtinJson.clear(); // keep the "no shipped file" marker
	SyntaxEngineMgr.FinalizeLanguage(rebuilt);
	*d = rebuilt;
	m_DirtyLanguages.insert(m_CurrentId);
	m_Status.SetWindowText(Loc::T("syntax.unapplied_changes_apply_or_ok_saves_them", L"Unapplied changes (Apply or OK saves them, Cancel discards them)"));
}

void CSyntaxConfigDlg::SetUserKey(const char* key, const picojson::value& value)
{
	CurrentUserJson()[key] = value;
	RebuildCurrent();
}

void CSyntaxConfigDlg::EraseUserKey(const char* key)
{
	CurrentUserJson().erase(key);
	RebuildCurrent();
}

void CSyntaxConfigDlg::UpdateResolvedTheme()
{
	const std::string id = m_ThemeId.empty() ? SyntaxEngineMgr.AutomaticThemeId() : m_ThemeId;
	m_ResolvedTheme = Engine::ResolveThemeIn(m_Themes, id);
}

ApplyContext CSyntaxConfigDlg::WorkingContext()
{
	ApplyContext ctx;
	ctx.theme = &m_ResolvedTheme;
	ctx.overrides = &m_Overrides;
	return ctx;
}

std::string CSyntaxConfigDlg::NewUniqueId(const std::string& base, bool bLanguage) const
{
	std::string clean;
	for (char c : base) clean += (isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '.' || c == '+') ? static_cast<char>(tolower(static_cast<unsigned char>(c))) : '-';
	if (clean.empty()) clean = bLanguage ? "language" : "theme";
	clean = clean.substr(0, 48);
	std::string id = clean;
	for (int n = 2; bLanguage ? m_Working.count(id) > 0 : m_Themes.count(id) > 0; ++n) id = clean + "-" + std::to_string(n);
	return id;
}

Theme* CSyntaxConfigDlg::EditableTheme(bool bAskToDuplicate)
{
	const std::string id = m_ThemeId.empty() ? SyntaxEngineMgr.AutomaticThemeId() : m_ThemeId;
	auto it = m_Themes.find(id);
	if (it == m_Themes.end()) return nullptr;
	if (it->second.source == "user") return &it->second;
	if (!bAskToDuplicate) return nullptr;
	if (Msg::Show("Syntax.Theme.CopyBuiltin") != IDYES) return nullptr;
	Theme copy = it->second;
	copy.id = NewUniqueId(it->second.id + "-custom", false);
	copy.name = it->second.name + " (Custom)";
	copy.source = "user";
	m_Themes[copy.id] = copy;
	m_DirtyThemes.insert(copy.id);
	m_ThemeId = copy.id;
	m_bThemeSelectionDirty = true;
	FillThemeCombo();
	UpdateResolvedTheme();
	return &m_Themes[copy.id];
}

//////////////////////////////////////////////////////////////////////////////////////////
// lists

void CSyntaxConfigDlg::FillLanguageList()
{
	CString filter = GetText(m_Search);
	filter.Trim();
	filter.MakeLower();
	std::vector<const LanguageDefinition*> list;
	for (const auto& kv : m_Working)
	{
		if (m_RemovedLanguages.count(kv.first)) continue;
		const LanguageDefinition& d = kv.second;
		CString text = FromUtf8(d.displayName + " " + d.id + " " + d.lexer + " " + d.category);
		for (const auto& e : d.extensions) text += _T(" ") + FromUtf8(e);
		text.MakeLower();
		if (filter.IsEmpty() || text.Find(filter) >= 0) list.push_back(&d);
	}
	std::sort(list.begin(), list.end(), [](const LanguageDefinition* a, const LanguageDefinition* b) { return _stricmp(a->displayName.c_str(), b->displayName.c_str()) < 0; });
	m_bUpdatingUI = true;
	m_LanguageList.SetRedraw(FALSE);
	m_LanguageList.DeleteAllItems();
	m_ListIds.clear();
	int selected = -1;
	for (const LanguageDefinition* d : list)
	{
		const int i = m_LanguageList.InsertItem(static_cast<int>(m_ListIds.size()), FromUtf8(d->displayName));
		m_LanguageList.SetItemText(i, 1, d->lexer.empty() ? CString(Loc::T("syntax.none", L"(none)")) : FromUtf8(d->lexer));
		m_LanguageList.SetItemText(i, 2, LevelText(d->supportLevel));
		CString source = SourceText(d->source);
		if (m_DirtyLanguages.count(d->id)) source += _T(" *");
		m_LanguageList.SetItemText(i, 3, source);
		m_ListIds.push_back(d->id);
		if (d->id == m_CurrentId) selected = i;
	}
	if (selected >= 0)
	{
		m_LanguageList.SetItemState(selected, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		m_LanguageList.EnsureVisible(selected, FALSE);
	}
	m_LanguageList.SetRedraw(TRUE);
	m_bUpdatingUI = false;
}

void CSyntaxConfigDlg::FillThemeCombo()
{
	m_bUpdatingUI = true;
	m_ThemeCombo.ResetContent();
	const std::string autoId = SyntaxEngineMgr.AutomaticThemeId();
	m_ThemeCombo.AddString(Loc::F("syntax.automatic", L"Automatic ({1})", FromUtf8(m_Themes.count(autoId) ? m_Themes[autoId].name : autoId)));
	int select = 0, index = 1;
	std::vector<const Theme*> sorted;
	for (const auto& kv : m_Themes) if (!m_DeletedThemes.count(kv.first)) sorted.push_back(&kv.second);
	std::sort(sorted.begin(), sorted.end(), [](const Theme* a, const Theme* b) { return _stricmp(a->name.c_str(), b->name.c_str()) < 0; });
	for (const Theme* t : sorted)
	{
		CString label = FromUtf8(t->name);
		if (t->source == "user") label += _T("  [custom]");
		const int i = m_ThemeCombo.AddString(label);
		m_ThemeCombo.SetItemDataPtr(i, const_cast<Theme*>(t));
		if (t->id == m_ThemeId) select = index;
		++index;
	}
	// AddString without CBS_SORT keeps the insertion order
	m_ThemeCombo.SetCurSel(select);
	m_bUpdatingUI = false;
}

void CSyntaxConfigDlg::SelectLanguage(const std::string& id)
{
	if (!m_Working.count(id)) return;
	m_CurrentId = id;
	FillLanguageList();
	RefreshAllTabs();
	RefreshPreview(true);
}

void CSyntaxConfigDlg::RefreshAllTabs()
{
	m_bUpdatingUI = true;
	RefreshGeneral();
	RefreshLexer();
	RefreshStyles();
	RefreshKeywords();
	RefreshFiles();
	RefreshComments();
	RefreshIndent();
	RefreshFolding();
	RefreshAdvanced();
	m_bUpdatingUI = false;
}

void CSyntaxConfigDlg::RefreshGeneral()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	m_GenId.SetWindowText(FromUtf8(d->id));
	m_GenName.SetWindowText(FromUtf8(d->displayName));
	m_GenAliases.SetWindowText(ToLines(d->aliases, _T(" ")));
	m_GenDescription.SetWindowText(FromUtf8(d->description));
	m_GenCategory.SetWindowText(FromUtf8(d->category));
	m_GenHighlight.SetCheck(d->highlightingEnabled ? BST_CHECKED : BST_UNCHECKED);
	CString info;
	info = Loc::F("syntax.configuration_source_lexer_provider_effective", L"Configuration source: {1}\r\nLexer provider: {2}   Effective lexer: {3}\r\nSupport level: {4}\r\n{5}\r\n\r\nSupport levels: native = Lexilla lexer of this language; shared = language family lexer with the keywords of this language; approximate = related lexer, partial highlighting; plain = no lexer provider (detection and editor settings only); native-generic = Lexilla lexer without curated keywords.\r\nBuilt-in definitions are never modified: your changes are stored as an override in AppData\\syntax\\user\\languages.", SourceText(d->source).GetString(), FromUtf8(d->provider).GetString(), d->lexer.empty() ? Loc::T("syntax.plain_text_2", L"(plain text)") : FromUtf8(d->lexer).GetString(), LevelText(d->supportLevel).GetString(), d->supportNote.empty() ? CString() : CString(Loc::F("syntax.note", L"Note: {1}", FromUtf8(d->supportNote))));
	m_GenInfo.SetWindowText(info);
}

void CSyntaxConfigDlg::RefreshLexer()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	m_LexProvider.SelectString(-1, FromUtf8(d->provider == "textmate" ? "none" : d->provider));
	if (m_LexName.SelectString(-1, FromUtf8(d->configuredLexer)) < 0) m_LexName.SetCurSel(-1);
	m_LexName.EnableWindow(d->provider == "lexilla");
	m_LexProps.DeleteAllItems();
	if (d->lexer.empty())
	{
		m_LexInfo.SetWindowText(Loc::T("syntax.plain_text_no_lexer", L"Plain text: no lexer"));
		return;
	}
	const LexerInfo& info = SyntaxEngineMgr.GetLexerInfo(d->lexer);
	CString text;
	text = Loc::F("syntax.lexilla_5_0_1_lexer_properties_keyword_sets", L"Lexilla 5.0.1 lexer \"{1}\": {2} properties, {3} keyword sets, {4} styles ({5})", FromUtf8(d->lexer).GetString(), static_cast<int>(info.properties.size()), static_cast<int>(info.keywordSets.size()), static_cast<int>(info.styles.size()), info.hasNamedStyles ? Loc::T("syntax.style_metadata_from_the_lexer", L"style metadata from the lexer") : Loc::T("syntax.style_names_from_scilexer_h", L"style names from SciLexer.h"));
	m_LexInfo.SetWindowText(text);
	Scintilla::ILexer5* pLexer = static_cast<Scintilla::ILexer5*>(SyntaxEngineMgr.CreateLexer(d->lexer)); // defaults
	for (const auto& p : info.properties)
	{
		const int i = m_LexProps.InsertItem(m_LexProps.GetItemCount(), FromUtf8(p.name));
		m_LexProps.SetItemText(i, 1, p.type == 0 ? _T("boolean") : p.type == 1 ? _T("integer") : _T("string"));
		auto it = d->properties.find(p.name);
		CString value, source = _T("default");
		if (it != d->properties.end()) { value = FromUtf8(it->second); source = CurrentUserJson().count("properties") ? _T("custom") : _T("language"); }
		else if (pLexer) { const char* v = pLexer->PropertyGet(p.name.c_str()); value = v ? FromUtf8(v) : CString(); }
		m_LexProps.SetItemText(i, 2, value);
		m_LexProps.SetItemText(i, 3, source);
		CString desc = FromUtf8(p.description);
		desc.Replace(_T("\n"), _T(" "));
		m_LexProps.SetItemText(i, 4, desc);
	}
	if (pLexer) pLexer->Release();
}

int CSyntaxConfigDlg::SelectedStyleId() const
{
	const int sel = m_StyleList.GetNextItem(-1, LVNI_SELECTED);
	return (sel >= 0 && sel < static_cast<int>(m_StyleListIds.size())) ? m_StyleListIds[sel] : -1;
}

std::string CSyntaxConfigDlg::SelectedStyleCategory() const
{
	const int sel = m_StyleList.GetNextItem(-1, LVNI_SELECTED);
	return sel >= 0 ? ToUtf8(m_StyleList.GetItemText(sel, 2)) : std::string("default");
}

void CSyntaxConfigDlg::RefreshStyles()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	const int previous = SelectedStyleId();
	CString filter = GetText(m_StyleFilter);
	filter.MakeLower();
	CString category;
	if (m_StyleCategoryFilter.GetCurSel() > 0) m_StyleCategoryFilter.GetLBText(m_StyleCategoryFilter.GetCurSel(), category);
	m_StyleList.SetRedraw(FALSE);
	m_StyleList.DeleteAllItems();
	m_StyleListIds.clear();
	if (!d->lexer.empty())
	{
		const LexerInfo& info = SyntaxEngineMgr.GetLexerInfo(d->lexer);
		const ApplyContext ctx = WorkingContext();
		int select = -1;
		for (const auto& s : info.styles)
		{
			CString name = FromUtf8(s.name);
			CString lname = name; lname.MakeLower();
			if (!filter.IsEmpty() && lname.Find(filter) < 0) continue;
			if (!category.IsEmpty() && FromUtf8(s.category).Find(category) != 0) continue;
			std::string source;
			const StyleSpec r = SyntaxEngineMgr.ResolveStyle(*d, s.id, s.category, ctx, &source);
			CString id; id.Format(_T("%d"), s.id);
			const int i = m_StyleList.InsertItem(m_StyleList.GetItemCount(), id);
			m_StyleList.SetItemText(i, 1, name);
			m_StyleList.SetItemText(i, 2, FromUtf8(s.category));
			m_StyleList.SetItemText(i, 3, ColorText(r.fore));
			m_StyleList.SetItemText(i, 4, ColorText(r.back));
			CString font;
			if (r.bold > 0) font += _T("B ");
			if (r.italic > 0) font += _T("I ");
			if (r.underline > 0) font += _T("U ");
			if (!r.font.empty()) font += FromUtf8(r.font) + _T(" ");
			if (r.size > 0) { CString sz; sz.Format(_T("%dpt"), r.size); font += sz; }
			m_StyleList.SetItemText(i, 5, font);
			m_StyleList.SetItemText(i, 6, FromUtf8(source));
			m_StyleList.SetItemText(i, 7, FromUtf8(s.description.empty() ? s.tags : s.description));
			m_StyleListIds.push_back(s.id);
			if (s.id == previous) select = i;
		}
		if (select < 0 && m_StyleList.GetItemCount() > 0) select = 0;
		if (select >= 0) m_StyleList.SetItemState(select, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
	}
	m_StyleList.SetRedraw(TRUE);
	LoadStyleEditor();
}

StyleSpec* CSyntaxConfigDlg::StyleTarget(bool bCreate)
{
	LanguageDefinition* d = Current();
	const int style = SelectedStyleId();
	if (!d || style < 0) return nullptr;
	const std::string category = SelectedStyleCategory();
	switch (m_StyleTarget.GetCurSel())
	{
	case 0:
	{
		auto& m = m_Overrides.languages[d->id];
		if (!bCreate && !m.count(style)) return nullptr;
		return &m[style];
	}
	case 1:
		if (!bCreate && !m_Overrides.tokens.count(category)) return nullptr;
		return &m_Overrides.tokens[category];
	case 2:
	{
		auto& m = m_Overrides.lexers[d->lexer];
		if (!bCreate && !m.count(style)) return nullptr;
		return &m[style];
	}
	case 3:
	case 4:
	{
		Theme* t = EditableTheme(bCreate);
		if (!t) return nullptr;
		if (m_StyleTarget.GetCurSel() == 3)
		{
			if (!bCreate && !t->tokens.count(category)) return nullptr;
			return &t->tokens[category];
		}
		auto& m = t->languages[d->id];
		if (!bCreate && !m.count(style)) return nullptr;
		return &m[style];
	}
	}
	return nullptr;
}

void CSyntaxConfigDlg::LoadStyleEditor()
{
	const bool bOld = m_bUpdatingUI;
	m_bUpdatingUI = true;
	const StyleSpec* s = StyleTarget(false);
	const StyleSpec empty;
	if (!s) s = &empty;
	m_StyleFore.SetWindowText(s->fore >= 0 ? FromUtf8(ColorToHex(s->fore)) : CString());
	m_StyleBack.SetWindowText(s->back >= 0 ? FromUtf8(ColorToHex(s->back)) : CString());
	m_StyleFore.SetCueBanner(Loc::T("syntax.inherit", L"inherit"));
	m_StyleBack.SetCueBanner(Loc::T("syntax.inherit", L"inherit"));
	m_StyleBold.SetCheck(s->bold < 0 ? BST_INDETERMINATE : s->bold ? BST_CHECKED : BST_UNCHECKED);
	m_StyleItalic.SetCheck(s->italic < 0 ? BST_INDETERMINATE : s->italic ? BST_CHECKED : BST_UNCHECKED);
	m_StyleUnderline.SetCheck(s->underline < 0 ? BST_INDETERMINATE : s->underline ? BST_CHECKED : BST_UNCHECKED);
	m_StyleFont.SetWindowText(FromUtf8(s->font));
	m_StyleFont.SetCueBanner(Loc::T("syntax.inherit", L"inherit"));
	CString size;
	if (s->size > 0) size.Format(_T("%d"), s->size);
	m_StyleSize.SetWindowText(size);
	m_bUpdatingUI = bOld;
}

void CSyntaxConfigDlg::OnStylesChanged(bool bThemeChanged)
{
	if (bThemeChanged)
	{
		Theme* t = EditableTheme(false);
		if (t) m_DirtyThemes.insert(t->id);
	}
	else m_bOverridesDirty = true;
	UpdateResolvedTheme();
	m_bUpdatingUI = true;
	RefreshStyles();
	m_bUpdatingUI = false;
	RefreshPreview(false);
	m_Status.SetWindowText(Loc::T("syntax.unapplied_changes_apply_or_ok_saves_them", L"Unapplied changes (Apply or OK saves them, Cancel discards them)"));
}

void CSyntaxConfigDlg::OnStyleColor(bool bForeground, bool bPick)
{
	const bool bTheme = m_StyleTarget.GetCurSel() >= 3;
	int color = -1;
	if (bPick)
	{
		const StyleSpec* current = StyleTarget(false);
		COLORREF initial = current ? (bForeground ? current->fore : current->back) : RGB(0, 0, 0);
		if (static_cast<int>(initial) < 0) initial = RGB(0, 0, 0);
		CColorDialog dlg(initial, CC_FULLOPEN | CC_RGBINIT, this);
		dlg.m_cc.lpCustColors = g_CustomColors;
		if (dlg.DoModal() != IDOK) return;
		color = static_cast<int>(dlg.GetColor());
		// keep recently used colors in the custom color row
		for (int i = 15; i > 0; --i) g_CustomColors[i] = g_CustomColors[i - 1];
		g_CustomColors[0] = dlg.GetColor();
	}
	else
	{
		const CString text = GetText(bForeground ? m_StyleFore : m_StyleBack).Trim();
		if (!text.IsEmpty())
		{
			color = HexToColor(ToUtf8(text));
			if (color < 0) { Msg::Show("Syntax.Color.Invalid"); return; }
		}
	}
	StyleSpec* s = StyleTarget(true);
	if (!s) return;
	(bForeground ? s->fore : s->back) = color;
	OnStylesChanged(bTheme);
}

void CSyntaxConfigDlg::OnStyleFlags()
{
	const bool bTheme = m_StyleTarget.GetCurSel() >= 3;
	StyleSpec* s = StyleTarget(true);
	if (!s) return;
	auto State = [](CButton& b) { const int c = b.GetCheck(); return c == BST_INDETERMINATE ? -1 : c == BST_CHECKED ? 1 : 0; };
	s->bold = State(m_StyleBold);
	s->italic = State(m_StyleItalic);
	s->underline = State(m_StyleUnderline);
	OnStylesChanged(bTheme);
}

void CSyntaxConfigDlg::OnStyleFont()
{
	const bool bTheme = m_StyleTarget.GetCurSel() >= 3;
	StyleSpec* s = StyleTarget(true);
	if (!s) return;
	s->font = GetTextUtf8(m_StyleFont);
	s->size = _ttoi(GetText(m_StyleSize));
	if (s->size < 0 || s->size > 200) s->size = 0;
	OnStylesChanged(bTheme);
}

void CSyntaxConfigDlg::OnStyleReset(bool bAllLanguageStyles)
{
	LanguageDefinition* d = Current();
	if (!d) return;
	const int target = m_StyleTarget.GetCurSel();
	if (bAllLanguageStyles)
	{
		if (Msg::Show("Syntax.Style.ResetLanguage") != IDYES) return;
		m_Overrides.languages.erase(d->id);
		OnStylesChanged(false);
		return;
	}
	const int style = SelectedStyleId();
	if (style < 0) return;
	const std::string category = SelectedStyleCategory();
	switch (target)
	{
	case 0: m_Overrides.languages[d->id].erase(style); break;
	case 1: m_Overrides.tokens.erase(category); break;
	case 2: m_Overrides.lexers[d->lexer].erase(style); break;
	default:
		if (Theme* t = EditableTheme(false))
		{
			if (target == 3) t->tokens.erase(category); else t->languages[d->id].erase(style);
		}
		break;
	}
	OnStylesChanged(target >= 3);
}

void CSyntaxConfigDlg::OnStyleCopyPaste(bool bPaste)
{
	if (!bPaste)
	{
		LanguageDefinition* d = Current();
		const int style = SelectedStyleId();
		if (!d || style < 0) return;
		m_StyleClipboard = SyntaxEngineMgr.ResolveStyle(*d, style, SelectedStyleCategory(), WorkingContext());
		m_bHasStyleClipboard = true;
		m_Status.SetWindowText(Loc::T("syntax.style_copied", L"Style copied"));
		return;
	}
	if (!m_bHasStyleClipboard) return;
	const bool bTheme = m_StyleTarget.GetCurSel() >= 3;
	StyleSpec* s = StyleTarget(true);
	if (!s) return;
	*s = m_StyleClipboard;
	OnStylesChanged(bTheme);
}

void CSyntaxConfigDlg::OnStyleApplyRelated()
{
	LanguageDefinition* d = Current();
	const int style = SelectedStyleId();
	if (!d || style < 0 || d->lexer.empty()) return;
	auto own = m_Overrides.languages.find(d->id);
	if (own == m_Overrides.languages.end() || !own->second.count(style))
	{
		Msg::Show("Syntax.Style.ApplyRelatedFirst");
		return;
	}
	int count = 0;
	for (const auto& kv : m_Working)
		if (kv.first != d->id && kv.second.lexer == d->lexer) { m_Overrides.languages[kv.first][style] = own->second[style]; ++count; }
	OnStylesChanged(false);
	CString msg;
	msg = Loc::F("syntax.style_applied_to_other_languages_using_the", L"Style applied to {1} other languages using the \"{2}\" lexer", count, FromUtf8(d->lexer).GetString());
	m_Status.SetWindowText(msg);
}

void CSyntaxConfigDlg::RefreshKeywords()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	int set = m_KwSet.GetCurSel();
	if (set < 0) set = 0;
	m_KwSet.ResetContent();
	std::vector<std::string> names;
	if (!d->lexer.empty()) names = SyntaxEngineMgr.GetLexerInfo(d->lexer).keywordSets;
	const int count = (std::max)(static_cast<int>(names.size()), 1);
	for (int i = 0; i < count && i < 9; ++i)
	{
		CString label;
		label.Format(_T("%d: %s"), i, i < static_cast<int>(names.size()) ? FromUtf8(names[i]).GetString() : Loc::T("syntax.keywords", L"Keywords"));
		m_KwSet.AddString(label);
	}
	if (set >= m_KwSet.GetCount()) set = 0;
	m_KwSet.SetCurSel(set);
	const bool bReplaced = CurrentUserJson().count("keywords") > 0;
	auto it = d->keywords.find(set);
	CString builtin = it != d->keywords.end() ? FromUtf8(it->second) : CString();
	m_KwBuiltin.SetWindowText(builtin);
	auto add = d->keywordsAdd.find(set);
	m_KwAdd.SetWindowText(add != d->keywordsAdd.end() ? FromUtf8(add->second) : CString());
	auto rem = d->keywordsRemove.find(set);
	m_KwRemove.SetWindowText(rem != d->keywordsRemove.end() ? FromUtf8(rem->second) : CString());
	const std::string effective = d->EffectiveKeywords(set);
	const size_t n = SplitTokens(FromUtf8(effective)).size();
	CString info;
	info = bReplaced ? Loc::F("syntax.keywords_replaced", L"{1} effective {1|keyword|keywords} (built-in sets replaced by your definition)", static_cast<int>(n)) : Loc::F("syntax.keyword_count", L"{1} effective {1|keyword|keywords}", static_cast<int>(n));
	const CString search = GetText(m_KwSearch).Trim();
	if (!search.IsEmpty())
	{
		const std::string w = ToUtf8(search);
		bool found = false;
		for (const auto& k : SplitTokens(FromUtf8(effective))) if (k == w) { found = true; break; }
		info += found ? Loc::F("syntax.is_a_keyword", L" - \"{1}\" is a keyword", search) : Loc::F("syntax.is_not_a_keyword", L" - \"{1}\" is not a keyword", search);
	}
	m_KwInfo.SetWindowText(info);
	m_BtnKwSort.EnableWindow(!d->lexer.empty());
}

void CSyntaxConfigDlg::OnKeywordAction(UINT id)
{
	LanguageDefinition* d = Current();
	if (!d) return;
	const int set = (std::max)(0, m_KwSet.GetCurSel());
	const std::string key = std::to_string(set);
	auto WriteSetMap = [&](const char* name, const std::string& value)
	{
		picojson::object o;
		if (CurrentUserJson().count(name) && CurrentUserJson()[name].is<picojson::object>()) o = CurrentUserJson()[name].get<picojson::object>();
		if (value.empty()) o.erase(key); else o[key] = picojson::value(value);
		if (o.empty()) CurrentUserJson().erase(name); else CurrentUserJson()[name] = picojson::value(o);
	};
	auto Join = [](const std::vector<std::string>& v) { std::string r; for (const auto& w : v) { if (!r.empty()) r += ' '; r += w; } return r; };
	switch (id)
	{
	case IDC_SC_KW_ADD:
	case IDC_SC_KW_REMOVE: // committed on focus lost
		WriteSetMap("keywordsAdd", Join(SplitTokens(GetText(m_KwAdd))));
		WriteSetMap("keywordsRemove", Join(SplitTokens(GetText(m_KwRemove))));
		break;
	case IDC_SC_KW_SORT:
	case IDC_SC_KW_DEDUPE:
	{
		std::vector<std::string> words = SplitTokens(GetText(m_KwAdd));
		if (id == IDC_SC_KW_SORT) std::sort(words.begin(), words.end());
		std::vector<std::string> unique;
		std::set<std::string> seen;
		const std::vector<std::string> builtin = SplitTokens(GetText(m_KwBuiltin));
		std::set<std::string> builtinSet(builtin.begin(), builtin.end());
		for (const auto& w : words) if (seen.insert(w).second && (id == IDC_SC_KW_SORT || !builtinSet.count(w))) unique.push_back(w);
		WriteSetMap("keywordsAdd", Join(unique));
		break;
	}
	case IDC_SC_KW_IMPORT:
	{
		CFileDialog dlg(TRUE, _T("txt"), NULL, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY, Loc::T("syntax.keyword_list_txt_txt_all_files", L"Keyword list (*.txt)|*.txt|All files (*.*)|*.*||"), this);
		if (dlg.DoModal() != IDOK) return;
		std::string text;
		if (!ReadTextFile(dlg.GetPathName(), 4 * 1024 * 1024, text)) { Msg::Show("Syntax.File.ReadFailed"); return; }
		std::vector<std::string> words = SplitTokens(GetText(m_KwAdd));
		for (const auto& w : SplitTokens(FromUtf8(text))) words.push_back(w);
		WriteSetMap("keywordsAdd", Join(words));
		break;
	}
	case IDC_SC_KW_EXPORT:
	{
		CFileDialog dlg(FALSE, _T("txt"), FromUtf8(d->id) + _T("-keywords.txt"), OFN_OVERWRITEPROMPT, Loc::T("syntax.keyword_list_txt_txt", L"Keyword list (*.txt)|*.txt||"), this);
		if (dlg.DoModal() != IDOK) return;
		std::string text = d->EffectiveKeywords(set);
		std::replace(text.begin(), text.end(), ' ', '\n');
		if (!WriteTextFileAtomic(dlg.GetPathName(), text)) Msg::Show("Syntax.File.WriteFailed", {}, Msg::Details(dlg.GetPathName()));
		return;
	}
	case IDC_SC_KW_REPLACE:
	{
		// the effective set becomes the language keyword set (built-in list replaced)
		picojson::object kw;
		for (const auto& kv : d->keywords) kw[std::to_string(kv.first)] = picojson::value(kv.second);
		kw[key] = picojson::value(d->EffectiveKeywords(set));
		CurrentUserJson()["keywords"] = picojson::value(kw);
		WriteSetMap("keywordsAdd", std::string());
		WriteSetMap("keywordsRemove", std::string());
		break;
	}
	case IDC_SC_KW_RESET:
		WriteSetMap("keywordsAdd", std::string());
		WriteSetMap("keywordsRemove", std::string());
		if (CurrentUserJson().count("keywords") && CurrentUserJson()["keywords"].is<picojson::object>())
		{
			picojson::object kw = CurrentUserJson()["keywords"].get<picojson::object>();
			kw.erase(key);
			if (kw.empty()) CurrentUserJson().erase("keywords"); else CurrentUserJson()["keywords"] = picojson::value(kw);
		}
		break;
	}
	RebuildCurrent();
	m_bUpdatingUI = true;
	RefreshKeywords();
	RefreshAdvanced();
	m_bUpdatingUI = false;
	RefreshPreview(false);
}

void CSyntaxConfigDlg::RefreshFiles()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	m_FileExt.SetWindowText(ToLines(d->extensions, _T(" ")));
	m_FileNames.SetWindowText(ToLines(d->filenames, _T(" ")));
	m_FilePatterns.SetWindowText(ToLines(d->filenamePatterns, _T(" ")));
	m_FileFirstLine.SetWindowText(ToLines(d->firstLine, _T("  ||  ")));
	CString p; p.Format(_T("%d"), d->priority);
	m_FilePriority.SetWindowText(p);
	// conflicts: other languages claiming the same extensions / file names
	CString conflicts;
	for (const auto& kv : m_Working)
	{
		if (kv.first == d->id || m_RemovedLanguages.count(kv.first)) continue;
		for (const auto& e : d->extensions)
			if (std::find(kv.second.extensions.begin(), kv.second.extensions.end(), e) != kv.second.extensions.end())
			{
				CString c;
				c = Loc::F("syntax.also_claimed_by_priority_vs", L"{1} also claimed by {2} (priority {3} vs {4}); ", FromUtf8(e).GetString(), FromUtf8(kv.second.displayName).GetString(), kv.second.priority, d->priority);
				conflicts += c;
			}
	}
	m_FileConflicts.SetWindowText(conflicts.IsEmpty() ? _T("none") : conflicts);
	m_FileAssocList.DeleteAllItems();
	for (const auto& kv : m_Assoc)
	{
		const int i = m_FileAssocList.InsertItem(m_FileAssocList.GetItemCount(), FromUtf8(kv.first));
		auto lang = m_Working.find(kv.second);
		m_FileAssocList.SetItemText(i, 1, lang != m_Working.end() ? FromUtf8(lang->second.displayName) : FromUtf8(kv.second) + Loc::T("syntax.unknown", L" (unknown)"));
	}
	UpdateDetectionTest();
}

void CSyntaxConfigDlg::UpdateDetectionTest()
{
	const CString name = GetText(m_FileTest).Trim();
	if (name.IsEmpty()) { m_FileTestResult.SetWindowText(_T("")); return; }
	std::string reason;
	const std::string id = SyntaxEngineMgr.DetectWith(name, std::string(), m_Assoc, &m_Working, &reason);
	auto lang = m_Working.find(id);
	m_FileTestResult.SetWindowText((lang != m_Working.end() ? FromUtf8(lang->second.displayName) : CString(Loc::T("syntax.none", L"(none)"))) + _T("  -  ") + FromUtf8(reason));
}

void CSyntaxConfigDlg::CommitFileRules()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	SetUserKey("extensions", StringArray(SplitTokens(GetText(m_FileExt))));
	CurrentUserJson()["filenames"] = StringArray(SplitTokens(GetText(m_FileNames), _T(" \t;\r\n")));
	CurrentUserJson()["filenamePatterns"] = StringArray(SplitTokens(GetText(m_FilePatterns), _T(" \t;\r\n")));
	std::vector<std::string> lines;
	CString first = GetText(m_FileFirstLine);
	int pos = 0;
	for (CString tok = first.Tokenize(_T("|"), pos); pos >= 0; tok = first.Tokenize(_T("|"), pos))
	{
		tok.Trim();
		if (tok.IsEmpty()) continue;
		try { std::regex r(ToUtf8(tok)); }
		catch (const std::exception&) { Msg::Show("Syntax.Regex.Invalid", { { L"pattern", tok } }); return; }
		lines.push_back(ToUtf8(tok));
	}
	CurrentUserJson()["firstLine"] = StringArray(lines);
	CurrentUserJson()["priority"] = picojson::value(static_cast<double>(_ttoi(GetText(m_FilePriority))));
	RebuildCurrent();
	m_bUpdatingUI = true;
	RefreshFiles();
	RefreshAdvanced();
	m_bUpdatingUI = false;
	FillLanguageList();
}

void CSyntaxConfigDlg::OnAssociationAction(bool bAdd)
{
	if (bAdd)
	{
		const CString pattern = GetText(m_FileAssocPattern).Trim();
		if (pattern.IsEmpty() || !Current()) return;
		const std::string key = ToUtf8(pattern);
		auto existing = m_Assoc.find(key);
		if (existing != m_Assoc.end() && existing->second != m_CurrentId)
		{
			auto other = m_Working.find(existing->second);
			if (Msg::Show("Syntax.Association.Replace", { { L"pattern", pattern }, { L"language", other != m_Working.end() ? FromUtf8(other->second.displayName) : FromUtf8(existing->second) } }) != IDYES)
				return;
		}
		m_Assoc[key] = m_CurrentId;
	}
	else
	{
		const int sel = m_FileAssocList.GetNextItem(-1, LVNI_SELECTED);
		if (sel < 0) return;
		m_Assoc.erase(ToUtf8(m_FileAssocList.GetItemText(sel, 0)));
	}
	m_bAssocDirty = true;
	m_bUpdatingUI = true;
	RefreshFiles();
	m_bUpdatingUI = false;
	m_Status.SetWindowText(Loc::T("syntax.unapplied_changes_apply_or_ok_saves_them", L"Unapplied changes (Apply or OK saves them, Cancel discards them)"));
}

void CSyntaxConfigDlg::RefreshComments()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	m_ComLine.SetWindowText(FromUtf8(d->lineComment));
	m_ComBlockStart.SetWindowText(FromUtf8(d->blockCommentStart));
	m_ComBlockEnd.SetWindowText(FromUtf8(d->blockCommentEnd));
	m_ComBrackets.SetWindowText(PairsToText(d->brackets));
	m_ComAutoClose.SetWindowText(PairsToText(d->autoClosingPairs));
	m_ComSurround.SetWindowText(PairsToText(d->surroundingPairs));
	m_ComWordChars.SetWindowText(FromUtf8(d->wordChars));
}

void CSyntaxConfigDlg::CommitComments()
{
	picojson::object comments;
	const std::string line = ToUtf8(GetText(m_ComLine).Trim());
	if (!line.empty()) comments["lineComment"] = picojson::value(line);
	const std::string bs = ToUtf8(GetText(m_ComBlockStart).Trim()), be = ToUtf8(GetText(m_ComBlockEnd).Trim());
	if (!bs.empty() && !be.empty()) comments["blockComment"] = StringArray({ bs, be });
	CurrentUserJson()["comments"] = picojson::value(comments);
	CurrentUserJson()["brackets"] = TextToPairs(GetText(m_ComBrackets));
	CurrentUserJson()["autoClosingPairs"] = TextToPairs(GetText(m_ComAutoClose));
	CurrentUserJson()["surroundingPairs"] = TextToPairs(GetText(m_ComSurround));
	const std::string wc = GetTextUtf8(m_ComWordChars);
	if (wc.empty()) CurrentUserJson().erase("wordChars"); else CurrentUserJson()["wordChars"] = picojson::value(wc);
	RebuildCurrent();
	m_bUpdatingUI = true;
	RefreshComments();
	RefreshAdvanced();
	m_bUpdatingUI = false;
	RefreshPreview(false);
}

void CSyntaxConfigDlg::RefreshIndent()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	CString tab; tab.Format(_T("%d"), d->tabSize);
	m_IndTab.SetWindowText(tab);
	m_IndSpaces.SetCurSel(d->insertSpaces < 0 ? 0 : d->insertSpaces ? 1 : 2);
	m_IndInfo.SetWindowText(Loc::T("syntax.precedence_highest_first_1_settings", L"Precedence (highest first):\r\n1. Settings > Application Settings > user indentation settings (when enabled)\r\n2. Indentation detected in the opened file\r\n3. This language: tab size and spaces/tabs\r\n4. Application default (tab width 4)\r\n\r\nAuto-indentation on Enter uses the indentation of the previous line (and adds one level after an opening bracket). Indentation guides and whitespace visualization are global editor settings."));
}

void CSyntaxConfigDlg::CommitIndent()
{
	picojson::object editor;
	if (CurrentUserJson().count("editor") && CurrentUserJson()["editor"].is<picojson::object>()) editor = CurrentUserJson()["editor"].get<picojson::object>();
	else if (Current() && Current()->builtinJson.count("editor") && Current()->builtinJson["editor"].is<picojson::object>()) editor = Current()->builtinJson["editor"].get<picojson::object>();
	editor["tabSize"] = picojson::value(static_cast<double>((std::min)(16, (std::max)(0, _ttoi(GetText(m_IndTab))))));
	const int sel = m_IndSpaces.GetCurSel();
	if (sel <= 0) editor.erase("insertSpaces"); else editor["insertSpaces"] = picojson::value(sel == 1);
	SetUserKey("editor", picojson::value(editor));
	m_bUpdatingUI = true;
	RefreshIndent();
	RefreshAdvanced();
	m_bUpdatingUI = false;
}

void CSyntaxConfigDlg::RefreshFolding()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	m_FoldEnabled.SetCheck(d->foldingEnabled ? BST_CHECKED : BST_UNCHECKED);
	m_FoldMethod.SelectString(-1, FromUtf8(d->foldingMethod));
	m_FoldProps.DeleteAllItems();
	if (d->lexer.empty()) return;
	Scintilla::ILexer5* pLexer = static_cast<Scintilla::ILexer5*>(SyntaxEngineMgr.CreateLexer(d->lexer));
	for (const auto& p : SyntaxEngineMgr.GetLexerInfo(d->lexer).properties)
	{
		if (p.name.compare(0, 4, "fold") != 0) continue;
		const int i = m_FoldProps.InsertItem(m_FoldProps.GetItemCount(), FromUtf8(p.name));
		auto it = d->properties.find(p.name);
		std::string value = it != d->properties.end() ? it->second : std::string();
		if (it == d->properties.end() && pLexer) { const char* v = pLexer->PropertyGet(p.name.c_str()); value = v ? v : ""; }
		if (value.empty()) value = "0";
		m_FoldProps.SetItemText(i, 1, FromUtf8(value));
		CString desc = FromUtf8(p.description); desc.Replace(_T("\n"), _T(" "));
		m_FoldProps.SetItemText(i, 2, desc);
		m_FoldProps.SetCheck(i, value != "0");
	}
	if (pLexer) pLexer->Release();
}

void CSyntaxConfigDlg::OnFoldingPropertyToggled(int item)
{
	LanguageDefinition* d = Current();
	if (!d || item < 0) return;
	picojson::object props;
	for (const auto& kv : d->properties) props[kv.first] = picojson::value(kv.second);
	const std::string name = ToUtf8(m_FoldProps.GetItemText(item, 0));
	props[name] = picojson::value(std::string(m_FoldProps.GetCheck(item) ? "1" : "0"));
	SetUserKey("properties", picojson::value(props));
	m_bUpdatingUI = true;
	m_FoldProps.SetItemText(item, 1, m_FoldProps.GetCheck(item) ? _T("1") : _T("0"));
	RefreshLexer();
	RefreshAdvanced();
	m_bUpdatingUI = false;
	RefreshPreview(false);
}

void CSyntaxConfigDlg::RefreshAdvanced()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	m_AdvJson.SetWindowText(FromUtf8(JsonPretty(picojson::value(CurrentUserJson()))).IsEmpty() ? _T("{}") : FromUtf8(JsonPretty(picojson::value(CurrentUserJson()))));
	CString diag = FromUtf8(SyntaxEngineMgr.StartupInfo()) + _T("\r\n");
	for (const auto& dg : SyntaxEngineMgr.Diagnostics()) diag += FromUtf8(dg.file) + _T(": ") + FromUtf8(dg.message) + _T("\r\n");
	if (SyntaxEngineMgr.Diagnostics().empty()) diag += Loc::T("syntax.no_configuration_problems", L"No configuration problems.\r\n");
	diag += Loc::T("syntax.large_files_syntax_highlighting_follows_the", L"\r\nLarge files: syntax highlighting follows the existing large-file edit mode. TextMate grammars, semantic highlighting and embedded grammar injection are not available with the Lexilla provider (embedded languages are supported where the Lexilla lexer supports them, e.g. HTML with JavaScript/CSS/PHP).");
	m_AdvDiagnostics.SetWindowText(diag);
}

void CSyntaxConfigDlg::OnAdvancedApplyJson(bool bValidateOnly)
{
	LanguageDefinition* d = Current();
	if (!d) return;
	picojson::value v;
	std::string error;
	if (!ParseJson(GetTextUtf8(m_AdvJson), v, error, true) || !v.is<picojson::object>())
	{
		Msg::Show("Syntax.Json.Invalid", { { L"error", FromUtf8(error.empty() ? "The root must be an object." : error) } });
		return;
	}
	picojson::object user = v.get<picojson::object>();
	user.erase("id"); // the id of an existing language cannot be changed here
	LanguageDefinition test;
	const picojson::object builtin = d->builtinJson.empty() ? Engine::SynthesizeBuiltinJson(*d) : d->builtinJson;
	if (!Engine::BuildLanguage(builtin, user, "user", test, error))
	{
		Msg::Show("Syntax.Language.Invalid", { { L"error", FromUtf8(error) } });
		return;
	}
	for (const auto& pattern : test.firstLine)
	{
		try { std::regex r(pattern); }
		catch (const std::exception&) { Msg::Show("Syntax.Regex.Invalid", { { L"pattern", FromUtf8(pattern) } }); return; }
	}
	if (bValidateOnly) { m_Status.SetWindowText(Loc::T("syntax.json_is_valid", L"JSON is valid")); return; }
	CurrentUserJson() = user;
	RebuildCurrent();
	RefreshAllTabs();
	FillLanguageList();
	RefreshPreview(false);
}

void CSyntaxConfigDlg::RefreshPreview(bool bReloadSample)
{
	LanguageDefinition* d = Current();
	if (!d || !m_Preview.GetSafeHwnd()) return;
	m_Preview.SetSyntaxPreview(d, WorkingContext());
	CLanguageDatabase database;
	m_Preview.InitilizeSetting(&database);
	if (bReloadSample)
	{
		m_Preview.DoCommand(SCI_SETREADONLY, 0);
		m_Preview.SetTextToEditor(FromUtf8(SyntaxEngineMgr.ReadSample(*d)));
		m_Preview.DoCommand(SCI_EMPTYUNDOBUFFER);
		m_Preview.DoCommand(SCI_SETSAVEPOINT);
		m_PrevInfo.SetWindowText(Loc::F("syntax.sample_the_preview_is_a_real_vinatext_editor", L"Sample: {1}\r\nThe preview is a real VinaText editor using the syntax engine with the unsaved settings of this dialog.", (d->previewFile.empty() ? CString(Loc::T("syntax.generated_from_the_language_keywords", L"generated from the language keywords")) : FromUtf8(d->previewFile))));
	}
	m_Preview.DoCommand(SCI_SETREADONLY, m_PrevEditable.GetCheck() ? 0 : 1);
	m_Preview.DoCommand(SCI_COLOURISE, 0, -1);
}

//////////////////////////////////////////////////////////////////////////////////////////
// commit helpers

void CSyntaxConfigDlg::CommitGeneral()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	const std::string name = ToUtf8(GetText(m_GenName).Trim());
	if (!name.empty() && name != d->displayName) CurrentUserJson()["displayName"] = picojson::value(name);
	CurrentUserJson()["aliases"] = StringArray(SplitTokens(GetText(m_GenAliases)));
	CurrentUserJson()["description"] = picojson::value(ToUtf8(GetText(m_GenDescription)));
	CurrentUserJson()["category"] = picojson::value(ToUtf8(GetText(m_GenCategory).Trim()));
	CurrentUserJson()["highlightingEnabled"] = picojson::value(m_GenHighlight.GetCheck() == BST_CHECKED);
	RebuildCurrent();
	FillLanguageList();
	m_bUpdatingUI = true;
	RefreshAdvanced();
	m_bUpdatingUI = false;
	RefreshPreview(false);
}

void CSyntaxConfigDlg::OnLexerChanged()
{
	CString provider, lexer;
	if (m_LexProvider.GetCurSel() >= 0) m_LexProvider.GetLBText(m_LexProvider.GetCurSel(), provider);
	if (m_LexName.GetCurSel() >= 0) m_LexName.GetLBText(m_LexName.GetCurSel(), lexer);
	picojson::object o;
	o["provider"] = picojson::value(ToUtf8(provider));
	o["name"] = picojson::value(ToUtf8(lexer));
	CurrentUserJson()["supportLevel"] = picojson::value(std::string(provider == _T("lexilla") ? "native" : "plain"));
	SetUserKey("lexer", picojson::value(o));
	RefreshAllTabs();
	FillLanguageList();
	RefreshPreview(false);
}

void CSyntaxConfigDlg::OnSetProperty(bool bReset, bool bResetAll)
{
	LanguageDefinition* d = Current();
	if (!d) return;
	if (bResetAll)
	{
		EraseUserKey("properties");
	}
	else
	{
		const int sel = m_LexProps.GetNextItem(-1, LVNI_SELECTED);
		if (sel < 0) return;
		const std::string name = ToUtf8(m_LexProps.GetItemText(sel, 0));
		picojson::object props;
		for (const auto& kv : d->properties) props[kv.first] = picojson::value(kv.second);
		if (bReset) props.erase(name);
		else props[name] = picojson::value(GetTextUtf8(m_LexValue));
		SetUserKey("properties", picojson::value(props));
	}
	m_bUpdatingUI = true;
	RefreshLexer();
	RefreshFolding();
	RefreshAdvanced();
	m_bUpdatingUI = false;
	RefreshPreview(false);
}

//////////////////////////////////////////////////////////////////////////////////////////
// languages and themes

void CSyntaxConfigDlg::OnLanguageAction(UINT id)
{
	LanguageDefinition* d = Current();
	switch (id)
	{
	case IDC_SC_LANG_ADD:
	case IDC_SC_LANG_DUP:
	{
		CEditWithXDlg dlg(this);
		dlg.m_strDlgCaption = id == IDC_SC_LANG_ADD ? Loc::T("syntax.new_language_display_name", L"New Language - Display Name") : Loc::T("syntax.duplicate_language_display_name", L"Duplicate Language - Display Name");
		if (id == IDC_SC_LANG_DUP && d) dlg.m_sXInput = Loc::F("syntax.copy", L"{1} (Copy)", FromUtf8(d->displayName));
		if (dlg.DoModal() != IDOK || dlg.m_sXInput.Trim().IsEmpty()) return;
		const std::string name = ToUtf8(dlg.m_sXInput.Trim());
		const std::string newId = NewUniqueId(name, true);
		picojson::object user;
		if (id == IDC_SC_LANG_DUP && d)
		{
			user = d->builtinJson.empty() ? Engine::SynthesizeBuiltinJson(*d) : d->builtinJson;
			for (const auto& kv : CurrentUserJson()) user[kv.first] = kv.second;
			user.erase("legacyKey");
			user["aliases"] = StringArray({ newId });
			user["extensions"] = StringArray({});
			user["filenames"] = StringArray({});
		}
		else
		{
			picojson::object lexer;
			lexer["provider"] = picojson::value(std::string("none"));
			lexer["name"] = picojson::value(std::string());
			user["lexer"] = picojson::value(lexer);
			user["category"] = picojson::value(std::string("Custom"));
		}
		user["schemaVersion"] = picojson::value(1.0);
		user["id"] = picojson::value(newId);
		user["displayName"] = picojson::value(name);
		LanguageDefinition nd;
		std::string error;
		if (!Engine::BuildLanguage(picojson::object(), user, "user", nd, error)) { Msg::Show("Syntax.Language.CreateFailed", { { L"error", FromUtf8(error) } }); return; }
		SyntaxEngineMgr.FinalizeLanguage(nd);
		m_Working[newId] = nd;
		m_UserJson[newId] = user;
		m_DirtyLanguages.insert(newId);
		SelectLanguage(newId);
		break;
	}
	case IDC_SC_LANG_IMPORT:
		ImportFile();
		break;
	case IDC_SC_LANG_REMOVE:
		if (!d) return;
		if (d->source != "user")
		{
			Msg::Show("Syntax.Language.CannotRemoveBuiltin");
			return;
		}
		if (Msg::Show("Syntax.Language.RemoveConfirm", { { L"name", FromUtf8(d->displayName) } }) != IDYES) return;
		m_RemovedLanguages.insert(d->id);
		m_DirtyLanguages.insert(d->id);
		FillLanguageList();
		if (!m_ListIds.empty()) SelectLanguage(m_ListIds.front());
		break;
	case IDC_SC_LANG_RESET:
		if (!d) return;
		if (d->source != "user")
		{
			CurrentUserJson().clear();
			m_Overrides.languages.erase(d->id);
			m_bOverridesDirty = true;
			RebuildCurrent();
			SelectLanguage(d->id);
		}
		else Msg::Show("Syntax.Language.CustomOnly");
		break;
	}
}

void CSyntaxConfigDlg::OnThemeSelected()
{
	const int sel = m_ThemeCombo.GetCurSel();
	const Theme* t = sel > 0 ? static_cast<const Theme*>(m_ThemeCombo.GetItemDataPtr(sel)) : nullptr;
	m_ThemeId = t ? t->id : std::string();
	m_bThemeSelectionDirty = true;
	UpdateResolvedTheme();
	m_bUpdatingUI = true;
	RefreshStyles();
	m_bUpdatingUI = false;
	RefreshPreview(false);
	m_Status.SetWindowText(Loc::T("syntax.unapplied_changes_apply_or_ok_saves_them", L"Unapplied changes (Apply or OK saves them, Cancel discards them)"));
}

void CSyntaxConfigDlg::OnThemeAction(UINT id)
{
	const std::string currentId = m_ThemeId.empty() ? SyntaxEngineMgr.AutomaticThemeId() : m_ThemeId;
	auto it = m_Themes.find(currentId);
	switch (id)
	{
	case IDC_SC_THEME_NEW:
	case IDC_SC_THEME_DUP:
	{
		if (it == m_Themes.end()) return;
		CEditWithXDlg dlg(this);
		dlg.m_strDlgCaption = Loc::T("syntax.theme_name", L"Theme Name");
		dlg.m_sXInput = FromUtf8(it->second.name) + (id == IDC_SC_THEME_NEW ? Loc::T("syntax.new_2", L" (New)") : Loc::T("syntax.copy_2", L" (Copy)"));
		if (dlg.DoModal() != IDOK || dlg.m_sXInput.Trim().IsEmpty()) return;
		Theme t;
		if (id == IDC_SC_THEME_DUP) t = it->second;
		else { t.extends = it->second.id; t.type = it->second.type; } // new theme: only the differences from the current theme
		t.name = ToUtf8(dlg.m_sXInput.Trim());
		t.id = NewUniqueId(t.name, false);
		t.source = "user";
		m_Themes[t.id] = t;
		m_DirtyThemes.insert(t.id);
		m_ThemeId = t.id;
		break;
	}
	case IDC_SC_THEME_RENAME:
	{
		if (it == m_Themes.end() || it->second.source != "user") { Msg::Show("Syntax.Theme.RenameCustomOnly"); return; }
		CEditWithXDlg dlg(this);
		dlg.m_strDlgCaption = Loc::T("syntax.rename_theme", L"Rename Theme");
		dlg.m_sXInput = FromUtf8(it->second.name);
		if (dlg.DoModal() != IDOK || dlg.m_sXInput.Trim().IsEmpty()) return;
		it->second.name = ToUtf8(dlg.m_sXInput.Trim());
		m_DirtyThemes.insert(it->first);
		break;
	}
	case IDC_SC_THEME_IMPORT:
	{
		CFileDialog dlg(TRUE, _T("json"), NULL, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY, Loc::T("syntax.theme_json_json_all_files", L"Theme (*.json)|*.json|All files (*.*)|*.*||"), this);
		if (dlg.DoModal() != IDOK) return;
		std::string text, error, report;
		picojson::value v;
		Theme t;
		bool ok = false;
		if (ReadTextFile(dlg.GetPathName(), 4 * 1024 * 1024, text) && ParseJson(text, v, error, true) && v.is<picojson::object>()
			&& v.get<picojson::object>().count("tokens") && Theme::FromJson(v, t, error))
		{
			ok = true;
			report = "VinaText theme imported.";
		}
		else
		{
			ok = SyntaxEngineMgr.ImportVSCodeTheme(dlg.GetPathName(), t, report);
		}
		if (!ok) { Msg::Show("Syntax.Theme.ImportFailed", { { L"error", FromUtf8(report.empty() ? error : report) } }); return; }
		t.source = "user";
		if (m_Themes.count(t.id)) t.id = NewUniqueId(t.id, false);
		m_Themes[t.id] = t;
		m_DirtyThemes.insert(t.id);
		m_ThemeId = t.id;
		Msg::Show("Syntax.Theme.Imported", { { L"report", FromUtf8(report) } });
		break;
	}
	case IDC_SC_THEME_EXPORT:
	{
		if (it == m_Themes.end()) return;
		CFileDialog dlg(FALSE, _T("json"), FromUtf8(it->second.id) + _T(".json"), OFN_OVERWRITEPROMPT, Loc::T("syntax.vinatext_theme_json_json", L"VinaText theme (*.json)|*.json||"), this);
		if (dlg.DoModal() != IDOK) return;
		if (!SyntaxEngineMgr.ExportTheme(it->second, dlg.GetPathName())) Msg::Show("Syntax.File.WriteFailed", {}, Msg::Details(dlg.GetPathName()));
		return;
	}
	case IDC_SC_THEME_DELETE:
		if (it == m_Themes.end() || it->second.source != "user") { Msg::Show("Syntax.Theme.DeleteCustomOnly"); return; }
		if (Msg::Show("Syntax.Theme.DeleteConfirm", { { L"name", FromUtf8(it->second.name) } }) != IDYES) return;
		m_DeletedThemes.insert(it->first);
		m_DirtyThemes.erase(it->first);
		m_Themes.erase(it);
		m_ThemeId.clear();
		break;
	case IDC_SC_THEME_RESET:
		if (it == m_Themes.end()) return;
		if (const Theme* saved = SyntaxEngineMgr.FindTheme(it->first)) { it->second = *saved; m_DirtyThemes.erase(it->first); }
		break;
	}
	m_bThemeSelectionDirty = true;
	FillThemeCombo();
	UpdateResolvedTheme();
	m_bUpdatingUI = true;
	RefreshStyles();
	m_bUpdatingUI = false;
	RefreshPreview(false);
	m_Status.SetWindowText(Loc::T("syntax.unapplied_changes_apply_or_ok_saves_them", L"Unapplied changes (Apply or OK saves them, Cancel discards them)"));
}

void CSyntaxConfigDlg::ImportFile()
{
	CFileDialog dlg(TRUE, _T("json"), NULL, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY, Loc::T("syntax.language_or_theme_json_json_all_files", L"Language or theme (*.json)|*.json|All files (*.*)|*.*||"), this);
	if (dlg.DoModal() != IDOK) return;
	std::string text, error;
	picojson::value v;
	if (!ReadTextFile(dlg.GetPathName(), 4 * 1024 * 1024, text) || !ParseJson(text, v, error, true) || !v.is<picojson::object>())
	{
		Msg::Show("Syntax.Json.Invalid", { { L"error", FromUtf8(error) } });
		return;
	}
	const picojson::object& o = v.get<picojson::object>();
	if (o.count("tokens") || o.count("tokenColors"))
	{
		Msg::Show("Syntax.Import.IsTheme");
		return;
	}
	LanguageDefinition nd;
	if (!Engine::BuildLanguage(picojson::object(), o, "user", nd, error)) { Msg::Show("Syntax.Language.Invalid", { { L"error", FromUtf8(error) } }); return; }
	if (m_Working.count(nd.id) && Msg::Show("Syntax.Language.ImportOverride", { { L"id", FromUtf8(nd.id) } }) != IDYES) return;
	m_UserJson[nd.id] = o;
	if (m_Working.count(nd.id))
	{
		m_CurrentId = nd.id;
		RebuildCurrent();
	}
	else
	{
		SyntaxEngineMgr.FinalizeLanguage(nd);
		m_Working[nd.id] = nd;
		m_DirtyLanguages.insert(nd.id);
	}
	m_RemovedLanguages.erase(nd.id);
	SelectLanguage(nd.id);
}

void CSyntaxConfigDlg::ExportCurrentLanguage()
{
	LanguageDefinition* d = Current();
	if (!d) return;
	picojson::object merged = d->builtinJson.empty() ? Engine::SynthesizeBuiltinJson(*d) : d->builtinJson;
	for (const auto& kv : CurrentUserJson()) merged[kv.first] = kv.second;
	CFileDialog dlg(FALSE, _T("json"), FromUtf8(d->id) + _T(".json"), OFN_OVERWRITEPROMPT, Loc::T("syntax.language_definition_json_json", L"Language definition (*.json)|*.json||"), this);
	if (dlg.DoModal() != IDOK) return;
	if (!WriteTextFileAtomic(dlg.GetPathName(), JsonPretty(picojson::value(merged)))) Msg::Show("Syntax.File.WriteFailed", {}, Msg::Details(dlg.GetPathName()));
}

void CSyntaxConfigDlg::ResetToDefaults()
{
	if (Msg::Show("Syntax.Reset.Confirm") != IDYES)
		return;
	for (auto& kv : m_UserJson)
	{
		if (kv.second.empty()) continue;
		kv.second.clear();
		m_DirtyLanguages.insert(kv.first);
		const LanguageDefinition& d = m_Working[kv.first];
		if (d.builtinJson.empty() && d.source != "lexilla-auto") m_RemovedLanguages.insert(kv.first);
	}
	m_Overrides = UserOverrides();
	m_bOverridesDirty = true;
	m_Assoc.clear();
	m_bAssocDirty = true;
	m_ThemeId.clear();
	m_bThemeSelectionDirty = true;
	for (const std::string& id : m_DirtyLanguages)
	{
		if (m_RemovedLanguages.count(id)) continue;
		const std::string keep = m_CurrentId;
		m_CurrentId = id;
		RebuildCurrent();
		m_CurrentId = keep;
	}
	FillThemeCombo();
	UpdateResolvedTheme();
	FillLanguageList();
	if (m_RemovedLanguages.count(m_CurrentId)) m_CurrentId = "cpp";
	SelectLanguage(m_CurrentId);
}

bool CSyntaxConfigDlg::ApplyChanges()
{
	CString errors;
	for (const std::string& id : m_DirtyLanguages)
	{
		std::string error;
		if (m_RemovedLanguages.count(id) || m_UserJson[id].empty())
		{
			SyntaxEngineMgr.RemoveUserLanguage(id);
			continue;
		}
		picojson::object json = m_UserJson[id];
		auto working = m_Working.find(id);
		if (working != m_Working.end() && working->second.builtinJson.empty() && working->second.source != "user")
		{
			// generic Lexilla definitions have no shipped file: save the complete definition
			picojson::object merged = Engine::SynthesizeBuiltinJson(working->second);
			for (const auto& kv : json) merged[kv.first] = kv.second;
			json = merged;
		}
		if (!SyntaxEngineMgr.SaveUserLanguage(id, json, error))
			errors += FromUtf8(id) + _T(": ") + FromUtf8(error) + _T("\n");
	}
	for (const std::string& id : m_DeletedThemes) SyntaxEngineMgr.DeleteUserTheme(id);
	for (const std::string& id : m_DirtyThemes)
	{
		std::string error;
		auto it = m_Themes.find(id);
		if (it != m_Themes.end() && !SyntaxEngineMgr.SaveUserTheme(it->second, error)) errors += FromUtf8(id) + _T(": ") + FromUtf8(error) + _T("\n");
	}
	if (m_bOverridesDirty && !SyntaxEngineMgr.SaveOverrides(m_Overrides)) errors += Loc::T("syntax.cannot_save_syntax_overrides_json", L"Cannot save syntax-overrides.json\n");
	if (m_bAssocDirty && !SyntaxEngineMgr.SaveUserAssociations(m_Assoc)) errors += Loc::T("syntax.cannot_save_file_associations_json", L"Cannot save file-associations.json\n");
	AppSettingMgr.m_strSyntaxThemeId = FromUtf8(m_ThemeId);
	SyntaxEngineMgr.SetActiveThemeId(m_ThemeId);
	SyntaxEngineMgr.ReloadConfiguration();
	CEditorView::RefreshAllEditorSyntax();
	const std::string keep = m_CurrentId;
	LoadWorkingCopies();
	FillThemeCombo();
	m_CurrentId = m_Working.count(keep) ? keep : "cpp";
	FillLanguageList();
	RefreshAllTabs();
	RefreshPreview(false);
	if (!errors.IsEmpty())
	{
		Msg::Show("Syntax.Apply.Partial", { { L"errors", errors } });
		return false;
	}
	m_Status.SetWindowText(Loc::T("syntax.configuration_saved_and_applied_to_the_open", L"Configuration saved and applied to the open editors"));
	return true;
}

//////////////////////////////////////////////////////////////////////////////////////////
// messages

BOOL CSyntaxConfigDlg::OnCommand(WPARAM wParam, LPARAM lParam)
{
	const UINT id = LOWORD(wParam), code = HIWORD(wParam);
	if (!m_bInitialized || m_bUpdatingUI) return CDlgBase::OnCommand(wParam, lParam);
	switch (code)
	{
	case BN_CLICKED:
		switch (id)
		{
		case IDC_SC_LANG_ADD: case IDC_SC_LANG_IMPORT: case IDC_SC_LANG_DUP: case IDC_SC_LANG_REMOVE: case IDC_SC_LANG_RESET: OnLanguageAction(id); return TRUE;
		case IDC_SC_THEME_NEW: case IDC_SC_THEME_DUP: case IDC_SC_THEME_RENAME: case IDC_SC_THEME_IMPORT: case IDC_SC_THEME_EXPORT: case IDC_SC_THEME_DELETE: case IDC_SC_THEME_RESET: OnThemeAction(id); return TRUE;
		case IDC_SC_DEFAULTS: ResetToDefaults(); return TRUE;
		case IDC_SC_IMPORT: ImportFile(); return TRUE;
		case IDC_SC_EXPORT: ExportCurrentLanguage(); return TRUE;
		case IDC_SC_APPLY: ApplyChanges(); return TRUE;
		case IDC_SC_GEN_HIGHLIGHT: CommitGeneral(); return TRUE;
		case IDC_SC_LEX_SET: OnSetProperty(false, false); return TRUE;
		case IDC_SC_LEX_RESET: OnSetProperty(true, false); return TRUE;
		case IDC_SC_LEX_RESETALL: OnSetProperty(false, true); return TRUE;
		case IDC_SC_STY_FOREPICK: OnStyleColor(true, true); return TRUE;
		case IDC_SC_STY_BACKPICK: OnStyleColor(false, true); return TRUE;
		case IDC_SC_STY_FORESET: OnStyleColor(true, false); return TRUE;
		case IDC_SC_STY_BACKSET: OnStyleColor(false, false); return TRUE;
		case IDC_SC_STY_BOLD: case IDC_SC_STY_ITALIC: case IDC_SC_STY_UNDERLINE: OnStyleFlags(); return TRUE;
		case IDC_SC_STY_FONTSET: OnStyleFont(); return TRUE;
		case IDC_SC_STY_RESET: OnStyleReset(false); return TRUE;
		case IDC_SC_STY_RESETALL: OnStyleReset(true); return TRUE;
		case IDC_SC_STY_COPY: OnStyleCopyPaste(false); return TRUE;
		case IDC_SC_STY_PASTE: OnStyleCopyPaste(true); return TRUE;
		case IDC_SC_STY_RELATED: OnStyleApplyRelated(); return TRUE;
		case IDC_SC_KW_SORT: case IDC_SC_KW_DEDUPE: case IDC_SC_KW_IMPORT: case IDC_SC_KW_EXPORT: case IDC_SC_KW_REPLACE: case IDC_SC_KW_RESET: OnKeywordAction(id); return TRUE;
		case IDC_SC_FILE_APPLY: CommitFileRules(); return TRUE;
		case IDC_SC_FILE_ASSOCADD: OnAssociationAction(true); return TRUE;
		case IDC_SC_FILE_ASSOCREMOVE: OnAssociationAction(false); return TRUE;
		case IDC_SC_COM_APPLY: CommitComments(); return TRUE;
		case IDC_SC_IND_APPLY: CommitIndent(); return TRUE;
		case IDC_SC_FOLD_ENABLED:
		{
			picojson::object folding;
			folding["enabled"] = picojson::value(m_FoldEnabled.GetCheck() == BST_CHECKED);
			if (Current()) folding["method"] = picojson::value(Current()->foldingMethod);
			SetUserKey("folding", picojson::value(folding));
			RefreshPreview(false);
			return TRUE;
		}
		case IDC_SC_ADV_VALIDATE: OnAdvancedApplyJson(true); return TRUE;
		case IDC_SC_ADV_APPLY: OnAdvancedApplyJson(false); return TRUE;
		case IDC_SC_PREV_EDITABLE: RefreshPreview(false); return TRUE;
		case IDC_SC_PREV_RELOAD: RefreshPreview(true); return TRUE;
		}
		break;
	case CBN_SELCHANGE:
		switch (id)
		{
		case IDC_SC_THEME: OnThemeSelected(); return TRUE;
		case IDC_SC_LEX_PROVIDER: case IDC_SC_LEX_NAME: OnLexerChanged(); return TRUE;
		case IDC_SC_STY_CATFILTER: m_bUpdatingUI = true; RefreshStyles(); m_bUpdatingUI = false; return TRUE;
		case IDC_SC_STY_TARGET: LoadStyleEditor(); return TRUE;
		case IDC_SC_KW_SET: m_bUpdatingUI = true; RefreshKeywords(); m_bUpdatingUI = false; return TRUE;
		case IDC_SC_FOLD_METHOD:
		{
			picojson::object folding;
			folding["enabled"] = picojson::value(m_FoldEnabled.GetCheck() == BST_CHECKED);
			folding["method"] = picojson::value(std::string(m_FoldMethod.GetCurSel() == 1 ? "indentation" : "lexer"));
			SetUserKey("folding", picojson::value(folding));
			return TRUE;
		}
		}
		break;
	case EN_CHANGE:
		switch (id)
		{
		case IDC_SC_SEARCH: FillLanguageList(); return TRUE;
		case IDC_SC_STY_FILTER: m_bUpdatingUI = true; RefreshStyles(); m_bUpdatingUI = false; return TRUE;
		case IDC_SC_KW_SEARCH: m_bUpdatingUI = true; RefreshKeywords(); m_bUpdatingUI = false; return TRUE;
		case IDC_SC_FILE_TEST: UpdateDetectionTest(); return TRUE;
		}
		break;
	case EN_KILLFOCUS:
		switch (id)
		{
		case IDC_SC_GEN_NAME: case IDC_SC_GEN_ALIASES: case IDC_SC_GEN_DESC: case IDC_SC_GEN_CATEGORY: CommitGeneral(); return TRUE;
		case IDC_SC_KW_ADD: case IDC_SC_KW_REMOVE: OnKeywordAction(id); return TRUE;
		}
		break;
	}
	return CDlgBase::OnCommand(wParam, lParam);
}

BOOL CSyntaxConfigDlg::OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult)
{
	const NMHDR* hdr = reinterpret_cast<const NMHDR*>(lParam);
	if (m_bInitialized && !m_bUpdatingUI)
	{
		if (hdr->idFrom == IDC_SC_TABS && hdr->code == TCN_SELCHANGE)
		{
			ShowTab(m_Tabs.GetCurSel());
			return TRUE;
		}
		if (hdr->code == LVN_ITEMCHANGED)
		{
			const NMLISTVIEW* lv = reinterpret_cast<const NMLISTVIEW*>(lParam);
			if (hdr->idFrom == IDC_SC_LANGLIST && (lv->uNewState & LVIS_SELECTED) && !(lv->uOldState & LVIS_SELECTED))
			{
				if (lv->iItem >= 0 && lv->iItem < static_cast<int>(m_ListIds.size()) && m_ListIds[lv->iItem] != m_CurrentId)
					SelectLanguage(m_ListIds[lv->iItem]);
				return TRUE;
			}
			if (hdr->idFrom == IDC_SC_STY_LIST && (lv->uNewState & LVIS_SELECTED)) { LoadStyleEditor(); return TRUE; }
			if (hdr->idFrom == IDC_SC_LEX_PROPS && (lv->uNewState & LVIS_SELECTED))
			{
				m_bUpdatingUI = true;
				m_LexValue.SetWindowText(m_LexProps.GetItemText(lv->iItem, 2));
				m_bUpdatingUI = false;
				return TRUE;
			}
			if (hdr->idFrom == IDC_SC_FILE_ASSOCLIST && (lv->uNewState & LVIS_SELECTED))
			{
				m_bUpdatingUI = true;
				m_FileAssocPattern.SetWindowText(m_FileAssocList.GetItemText(lv->iItem, 0));
				m_bUpdatingUI = false;
				return TRUE;
			}
			if (hdr->idFrom == IDC_SC_FOLD_PROPS && ((lv->uNewState ^ lv->uOldState) & LVIS_STATEIMAGEMASK) && (lv->uOldState & LVIS_STATEIMAGEMASK))
			{
				OnFoldingPropertyToggled(lv->iItem);
				return TRUE;
			}
		}
	}
	return CDlgBase::OnNotify(wParam, lParam, pResult);
}

void CSyntaxConfigDlg::OnOK()
{
	// Enter in an edit box commits that field instead of closing the dialog
	CWnd* pFocus = GetFocus();
	if (pFocus && pFocus != &m_BtnOK && pFocus->GetDlgCtrlID() != IDOK && (pFocus->IsKindOf(RUNTIME_CLASS(CEdit)) || dynamic_cast<CEdit*>(pFocus)))
	{
		const UINT id = pFocus->GetDlgCtrlID();
		if (id == IDC_SC_STY_FORE) { OnStyleColor(true, false); return; }
		if (id == IDC_SC_STY_BACK) { OnStyleColor(false, false); return; }
		if (id == IDC_SC_STY_FONT || id == IDC_SC_STY_SIZE) { OnStyleFont(); return; }
		if (id == IDC_SC_LEX_VALUE) { OnSetProperty(false, false); return; }
		if (id == IDC_SC_FILE_ASSOCPATTERN) { OnAssociationAction(true); return; }
		if (id == IDC_SC_GEN_NAME || id == IDC_SC_GEN_ALIASES || id == IDC_SC_GEN_DESC || id == IDC_SC_GEN_CATEGORY) { CommitGeneral(); return; }
		if (id >= IDC_SC_FILE_EXT && id <= IDC_SC_FILE_PRIORITY) { CommitFileRules(); return; }
		if (id >= IDC_SC_COM_LINE && id <= IDC_SC_COM_WORDCHARS) { CommitComments(); return; }
		if (id == IDC_SC_IND_TAB) { CommitIndent(); return; }
		if (id == IDC_SC_SEARCH || id == IDC_SC_STY_FILTER || id == IDC_SC_KW_SEARCH || id == IDC_SC_FILE_TEST) return;
	}
	if (ApplyChanges()) CDlgBase::OnOK();
}

void CSyntaxConfigDlg::OnCancel()
{
	m_Preview.SetSyntaxPreview(nullptr, ApplyContext());
	CDlgBase::OnCancel(); // working copies are discarded
}
