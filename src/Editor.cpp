/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Messages.h"
#include "Log.h"
#include "IconManager.h"
#include "Editor.h"
#include "FileIO.h"
#include "EncodingCatalog.h"
#include "LexerParser.h"
#include "EditorDatabase.h"
#include "AppSettings.h"
#include "AppTheme.h"
#include "TemporarySettings.h"
#include "VinaTextApp.h"

#include "StringHelper.h"

#include "Hpsutils.h"
#include "GuiUtils.h"
#include "PathUtil.h"
#include "OSUtil.h"
#include "AppUtil.h"

#include "TextFile.h"

#include "EditorLexerDark.h"
#include "EditorLexerLight.h"
#include "EditorColorDark.h"
#include "EditorColorLight.h"

#include "UserCustomizeData.h"


CEditorCtrl::CEditorCtrl()
{
	m_wideBuf = std::make_unique<wchar_t[]>(m_wideBufSize);
	m_charBuf = std::make_unique<char[]>(m_charBufSize);
}

CEditorCtrl::~CEditorCtrl()
{
	m_CreateLexerFunc = NULL;
	m_GetLexerNameFromID = NULL;
}

void CEditorCtrl::ReleaseDocument()
{
	DoCommand(SCI_SETDOCPOINTER, 0, 0);
	if (m_DocumentID > 0)
	{
		DoCommand(SCI_RELEASEDOCUMENT, 0, m_DocumentID);
	}
}

BOOL CEditorCtrl::Create(const CString& strWindowName, DWORD dwStyle, const RECT& rect, CWnd* pParentWnd, UINT nID)
{
	if (!CWnd::CreateEx(WS_EX_CLIENTEDGE | WS_EX_COMPOSITED, STR_SCINTILLAWND, strWindowName, dwStyle, rect, pParentWnd, (UINT)nID))
	{
		return FALSE;
	}
	// load dll lexers
	CVinaTextApp* pApp = AppUtils::GetVinaTextApp();
	if (pApp)
	{
		FARPROC pFunCreateLexer = GetProcAddress(pApp->m_hDllLexer, LEXILLA_CREATELEXER);
		m_CreateLexerFunc = (Lexilla::CreateLexerFn)(pFunCreateLexer);
		if (!m_CreateLexerFunc)
		{
			ASSERT(m_CreateLexerFunc); return FALSE;
		}
#if 0
		FARPROC pFunGetLexerNameFromID = GetProcAddress(pApp->m_hDllLexer, LEXILLA_LEXERNAMEFROMID);
		m_GetLexerNameFromID = (Lexilla::LexerNameFromIDFn)(pFunGetLexerNameFromID);
#endif
	}
	// retrieve a pointer to the message handling function of the Scintilla Edit Control and call it directly to execute a command
	m_DirectFunc = (DirectFunc)::SendMessage(this->m_hWnd, SCI_GETDIRECTFUNCTION, 0, 0);
	m_pDirectPtr = (DirectPtr)::SendMessage(this->m_hWnd, SCI_GETDIRECTPOINTER, 0, 0);
	if (!m_DirectFunc)
	{
		ASSERT(m_DirectFunc); return FALSE;
	}
	if (!m_pDirectPtr)
	{
		ASSERT(m_pDirectPtr); return FALSE;
	}
	// bind Delete key to clear selected text or delete character at caret
	//SendMessage(SCI_ASSIGNCMDKEY, (SCK_DELETE + (SCMOD_NORM << 16)), SCI_CLEAR);
	return TRUE;
}

void CEditorCtrl::InitilizeSetting(CLanguageDatabase* pDatabase)
{
	DoCommand(SCI_SETIMEINTERACTION, SC_IME_WINDOWED);

	// Preset theme colors
	if (IS_LIGHT_THEME)
	{
		m_AppThemeColorSet._lineNumberColor = EditorColorLight::linenumber;
		m_AppThemeColorSet._selectionTextColor = EditorColorLight::black;
		m_AppThemeColorSet._editorTextColor = EditorColorLight::editorTextColor;
		m_AppThemeColorSet._editorMarginBarColor = EditorColorLight::editorMarginBarColor;
		m_AppThemeColorSet._editorFolderBackColor = EditorColorLight::editorFolderBackColor;
		m_AppThemeColorSet._editorFolderForeColor = EditorColorLight::editorFolderForeColor;
		m_AppThemeColorSet._editorCaretColor = EditorColorLight::editorCaretColor;
		m_AppThemeColorSet._editorIndicatorColor = EditorColorLight::editorIndicatorColor;
		m_AppThemeColorSet._editorSpellCheckColor = EditorColorLight::editorSpellCheckColor;
		m_AppThemeColorSet._editorTagMatchColor = EditorColorLight::editorTagMatchColor;
	}
	else
	{
		m_AppThemeColorSet._lineNumberColor = EditorColorDark::linenumber;
		m_AppThemeColorSet._selectionTextColor = EditorColorDark::white;
		m_AppThemeColorSet._editorTextColor = EditorColorDark::editorTextColor;
		m_AppThemeColorSet._editorMarginBarColor = EditorColorDark::editorMarginBarColor;
		m_AppThemeColorSet._editorFolderBackColor = EditorColorDark::editorFolderBackColor;
		m_AppThemeColorSet._editorFolderForeColor = EditorColorDark::editorFolderForeColor;
		m_AppThemeColorSet._editorCaretColor = EditorColorDark::editorCaretColor;
		m_AppThemeColorSet._editorIndicatorColor = EditorColorDark::editorIndicatorColor;
		m_AppThemeColorSet._editorSpellCheckColor = EditorColorDark::editorSpellCheckColor;
		m_AppThemeColorSet._editorTagMatchColor = EditorColorDark::editorTagMatchColor;
	}

	// the margins (line numbers, folding) follow the colors of the editor: those of the syntax theme, or else
	// the application theme's background, so they fit every theme
	{
		COLORREF back = AppSettingMgr.m_AppThemeColor, fore = m_AppThemeColorSet._editorTextColor;
		if (SyntaxEngineMgr.IsReady() && !AppSettingMgr.m_bUseLegacySyntaxEngine)
		{
			const Syntax::Theme theme = SyntaxEngineMgr.ResolveTheme(SyntaxEngineMgr.ActiveThemeId());
			if (!theme.useApplicationEditorColors)
			{
				if (theme.editor.back >= 0) back = static_cast<COLORREF>(theme.editor.back);
				if (theme.editor.fore >= 0) fore = static_cast<COLORREF>(theme.editor.fore);
			}
		}
		m_AppThemeColorSet._editorMarginBarColor = AppTheme::Mix(back, fore, 7);
		m_AppThemeColorSet._lineNumberColor = AppTheme::Mix(fore, back, 40);
		m_AppThemeColorSet._editorFolderForeColor = m_AppThemeColorSet._editorMarginBarColor;
		m_AppThemeColorSet._editorFolderBackColor = AppTheme::Mix(fore, back, 50);
	}

	// Editor font settings
	SetColorForStyle(STYLE_DEFAULT,
		m_AppThemeColorSet._editorTextColor,
		AppSettingMgr.m_AppThemeColor,
		AppSettingMgr.m_EditorFontSetting._iPointSize,
		AppUtils::CStringToStd(AppSettingMgr.m_EditorFontSetting._lfFaceName).c_str());

	DoCommand(SCI_STYLESETBOLD, STYLE_DEFAULT, AppSettingMgr.m_EditorFontSetting._isBold);
	DoCommand(SCI_STYLESETITALIC, STYLE_DEFAULT, AppSettingMgr.m_EditorFontSetting._isItalic);
	DoCommand(SCI_STYLESETUNDERLINE, STYLE_DEFAULT, AppSettingMgr.m_EditorFontSetting._isUnderline);

	// This message sets all styles to have the same attributes as STYLE_DEFAULT.
	// If you are setting up Scintilla for syntax colouring, it is likely that the
	// lexical styles you set will be very similar.
	DoCommand(SCI_STYLECLEARALL);

	// init lexer editor
	if (m_strLexerName.IsEmpty()) {
		m_strLexerName = LEXER_PLAIN_TEXT;
	}
	// if user choose lexers from app menu then we wont load default lexer
	if (m_bUseUserLexer) {
		m_strLexerName = m_strUserLexerName;
	}
	// configuration-driven syntax engine (Packages\syntax), legacy tables as fallback
	const Syntax::LanguageDefinition* pLanguage = m_pPreviewLanguage;
	if (!pLanguage && !AppSettingMgr.m_bUseLegacySyntaxEngine && SyntaxEngineMgr.IsReady())
	{
		pLanguage = SyntaxEngineMgr.FindLanguage(m_strLexerName);
		if (!pLanguage) pLanguage = SyntaxEngineMgr.FindLanguage(std::string("plaintext"));
	}
	if (m_bLargeFileMode && SyntaxEngineMgr.IsReady())
	{
		if (const Syntax::LanguageDefinition* pPlain = SyntaxEngineMgr.FindLanguage(std::string("plaintext"))) pLanguage = pPlain;
	}
	if (pLanguage)
	{
		ApplySyntaxLanguage(*pLanguage, pDatabase);
	}
	else
	{
		m_strLanguageId.Empty();
		const CString strLexer = m_bLargeFileMode ? CString(LEXER_PLAIN_TEXT) : m_strLexerName;
		IS_LIGHT_THEME ?
			EditorLexerLight::LoadLexer(pDatabase, this, strLexer) :
			EditorLexerDark::LoadLexer(pDatabase, this, strLexer);
	}

	// indentation precedence: user global setting > indentation of the file > language default > application default
	if (AppSettingMgr.m_bUseUserIndentationSettings) { // use user customize settings
		SetTabSettings(AppSettingMgr.m_editorIndentationType, AppSettingMgr.m_nEditorIndentationWidth);
		m_tabSpace = AppSettingMgr.m_editorIndentationType;
	}
	else if (pLanguage && m_tabSpace == TabSpace::Default && pLanguage->insertSpaces >= 0)
	{
		SetTabSettings(pLanguage->insertSpaces ? TabSpace::Spaces : TabSpace::Tabs, pLanguage->tabSize > 0 ? pLanguage->tabSize : SC_DEFAUFT_TAB_WIDTH);
	}
	else SetTabSettings(m_tabSpace, (pLanguage && pLanguage->tabSize > 0) ? pLanguage->tabSize : SC_DEFAUFT_TAB_WIDTH); // default from file

	SetDisplayLinenumbers(TRUE);

	SetColorForStyle(STYLE_LINENUMBER,
		m_AppThemeColorSet._lineNumberColor,
		m_AppThemeColorSet._editorMarginBarColor,
		AppSettingMgr.m_EditorFontSetting._iPointSize,
		AppUtils::CStringToStd(AppSettingMgr.m_EditorFontSetting._lfFaceName).c_str());

	// folding
	DoCommand(SCI_SETPROPERTY, (WPARAM)"fold", reinterpret_cast<LPARAM>("1"));
	DoCommand(SCI_SETPROPERTY, (WPARAM)"fold.compact", reinterpret_cast<LPARAM>("0"));
	DoCommand(SCI_SETPROPERTY, (WPARAM)"fold.html", reinterpret_cast<LPARAM>("1"));
	DoCommand(SCI_SETPROPERTY, (WPARAM)"fold.html.preprocessor", reinterpret_cast<LPARAM>("1"));
	DoCommand(SCI_SETPROPERTY, (WPARAM)"fold.comment", reinterpret_cast<LPARAM>("1"));
	DoCommand(SCI_SETPROPERTY, (WPARAM)"fold.at.else", reinterpret_cast<LPARAM>("1"));
	DoCommand(SCI_SETPROPERTY, (WPARAM)"fold.flags", reinterpret_cast<LPARAM>("1"));
	DoCommand(SCI_SETPROPERTY, (WPARAM)"fold.preprocessor", reinterpret_cast<LPARAM>("1"));
	DoCommand(SCI_SETPROPERTY, (WPARAM)"styling.within.preprocessor", reinterpret_cast<LPARAM>("1"));
	DoCommand(SCI_SETPROPERTY, (WPARAM)"asp.default.language", reinterpret_cast<LPARAM>("1"));
	if (pLanguage)
	{
		SyntaxEngineMgr.ApplyLanguageProperties(*this, *pLanguage); // language and user properties override the global defaults
	}
	if (AppSettingMgr.m_bDrawFoldingLineUnderLineStyle)
	{
		DoCommand(SCI_SETFOLDFLAGS, SC_FOLDFLAG_LINEAFTER_CONTRACTED, 0);
	}
	DoCommand(SCI_FOLDDISPLAYTEXTSETSTYLE, SC_FOLDDISPLAYTEXT_BOXED, 0);

	if (m_strLexerName == _T("cpp") || m_strLexerName == _T("c") || m_strLexerName == _T("cs")
		|| m_strLexerName == _T("java") || m_strLexerName == _T("javascript") || m_strLexerName == _T("typescript")
		|| m_strLexerName == _T("phpscript") || m_strLexerName == _T("rust") || m_strLexerName == _T("kix")
		|| m_strLexerName == _T("markdown") || m_strLexerName == _T("css") || m_strLexerName == _T("bash"))
	{
		DoCommand(SCI_SETDEFAULTFOLDDISPLAYTEXT, 0, reinterpret_cast<LPARAM>(FOLDED_MARKER_CPP));
	}
	else if (m_strLexerName == _T("hypertext") || m_strLexerName == _T("xml"))
	{
		DoCommand(SCI_SETDEFAULTFOLDDISPLAYTEXT, 0, reinterpret_cast<LPARAM>(FOLDED_MARKER_HTML));
	}
	else
	{
		DoCommand(SCI_SETDEFAULTFOLDDISPLAYTEXT, 0, reinterpret_cast<LPARAM>(FOLDED_MARKER_TEXT));
	}

	if (m_strLexerName == _T("python"))
	{
		DoCommand(SCI_SETINDENTATIONGUIDES, SC_IV_LOOKFORWARD, 0);
	}
	else
	{
		DoCommand(SCI_SETINDENTATIONGUIDES, SC_IV_LOOKBOTH, 0);
	}

	//There are 32 markers available, and numbers 0 to 24 have no pre - defined use.The numbers 25 to 31 are used for folding, but if you don't need that, you could use those numbers as well.
	//The first step is to choose a number for each of the markers you want to set up : let's say 4 for arrows, and 5 for circles (probably some constants should be defined for these).
	//The margin mask is a 32 - bit value.To set it, you need to flip the bit that corresponds with each of the marker numbers that should be enabled for that margin :
	//There are 32 markers available, and numbers 0 to 24 have no pre - defined use.The numbers 25 to 31 are used for folding
	//Then you need to define the markers themselves
	//So we have 3 types of margin are line number, bookmark, foldding from left to right 2, 1 ,0
	DoCommand(SCI_SETMARGINS, VINATEXT_MAXIMUM_MARGIN);
	DoCommand(SCI_SETMARGINTYPEN, SC_SETMARGINTYPE_LINENUM, SC_MARGIN_NUMBER);
	DoCommand(SCI_SETMARGINTYPEN, SC_SETMARGINTYPE_MAKER, SC_MARGIN_SYMBOL);
	DoCommand(SCI_SETMARGINTYPEN, SC_SETMARGINTYPE_FOLDING, SC_MARGIN_SYMBOL);
	DoCommand(SCI_SETMARGINMASKN, SC_SETMARGINTYPE_LINENUM, ~SC_MASK_FOLDERS);
	DoCommand(SCI_SETMARGINMASKN, SC_SETMARGINTYPE_MAKER, ~SC_MASK_FOLDERS);
	DoCommand(SCI_SETMARGINMASKN, SC_SETMARGINTYPE_MAKER, 1 << SC_MARKER_BOOKMARK);
	DoCommand(SCI_SETMARGINMASKN, SC_SETMARGINTYPE_FOLDING, 1 << SC_MARKER_FOLDING);
	DoCommand(SCI_SETMARGINMASKN, SC_SETMARGINTYPE_LINENUM, 1 << SC_MARKER_LINE_NUMBER);
	DoCommand(SCI_SETMARGINMASKN, SC_SETMARGINTYPE_FOLDING, SC_MASK_FOLDERS);

	//Register bookmark maker (themed RGBA image, vector shape with the classic icons)
	UpdateBookmarkMarker();

	DoCommand(SCI_SETMARGINSENSITIVEN, SC_SETMARGINTYPE_FOLDING, TRUE);
	DoCommand(SCI_SETMARGINSENSITIVEN, SC_SETMARGINTYPE_MAKER, TRUE);
	if (AppSettingMgr.m_bUseFolderMarginClassic)
	{
		DoCommand(SCI_SETFOLDMARGINCOLOUR, 1, RGB(0, 0, 0));
		DoCommand(SCI_SETFOLDMARGINHICOLOUR, 1, RGB(96, 96, 96));
	}
	else
	{
		DoCommand(SCI_SETFOLDMARGINCOLOUR, 1, m_AppThemeColorSet._editorMarginBarColor);
		DoCommand(SCI_SETFOLDMARGINHICOLOUR, 1, m_AppThemeColorSet._editorMarginBarColor);
	}

	// folder style
	if (AppSettingMgr.m_FolderMarginStyle == FOLDER_MARGIN_STYPE::STYLE_ARROW)
	{
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDEROPEN, SC_MARK_ARROWDOWN);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDER, SC_MARK_ARROW);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDERSUB, SC_MARK_EMPTY);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDERTAIL, SC_MARK_EMPTY);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDEREND, SC_MARK_EMPTY);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDEROPENMID, SC_MARK_EMPTY);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDERMIDTAIL, SC_MARK_EMPTY);
	}
	else if (AppSettingMgr.m_FolderMarginStyle == FOLDER_MARGIN_STYPE::STYLE_PLUS_MINUS)
	{
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDEROPEN, SC_MARK_MINUS);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDER, SC_MARK_PLUS);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDERSUB, SC_MARK_EMPTY);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDERTAIL, SC_MARK_EMPTY);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDEREND, SC_MARK_EMPTY);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDEROPENMID, SC_MARK_EMPTY);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDERMIDTAIL, SC_MARK_EMPTY);
	}
	else if (AppSettingMgr.m_FolderMarginStyle == FOLDER_MARGIN_STYPE::STYLE_TREE_CIRCLE)
	{
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDEROPEN, SC_MARK_CIRCLEMINUS);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDER, SC_MARK_CIRCLEPLUS);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDERSUB, SC_MARK_VLINE);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDERTAIL, SC_MARK_LCORNERCURVE);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDEREND, SC_MARK_CIRCLEPLUSCONNECTED);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDEROPENMID, SC_MARK_CIRCLEMINUSCONNECTED);
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDERMIDTAIL, SC_MARK_TCORNERCURVE);
	}
	else if (AppSettingMgr.m_FolderMarginStyle == FOLDER_MARGIN_STYPE::STYLE_TREE_BOX)
	{
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDEROPEN, SC_MARK_BOXMINUS);
		DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDEROPEN, RGB(255, 255, 255));
		DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDEROPEN, RGB(128, 128, 128));
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDER, SC_MARK_BOXPLUS);
		DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDER, RGB(255, 255, 255));
		DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDER, RGB(128, 128, 128));
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDERSUB, SC_MARK_VLINE);
		DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDERSUB, RGB(255, 255, 255));
		DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDERSUB, RGB(128, 128, 128));
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDERTAIL, SC_MARK_LCORNER);
		DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDERTAIL, RGB(255, 255, 255));
		DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDERTAIL, RGB(0, 0, 0));
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDEREND, SC_MARK_BOXPLUSCONNECTED);
		DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDEREND, RGB(255, 255, 255));
		DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDEREND, RGB(0, 0, 0));
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDEROPENMID, SC_MARK_BOXMINUSCONNECTED);
		DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDEROPENMID, RGB(255, 255, 255));
		DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDEROPENMID, RGB(0, 0, 0));
		DoCommand(SCI_MARKERDEFINE, SC_MARKNUM_FOLDERMIDTAIL, SC_MARK_TCORNER);
		DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDERMIDTAIL, RGB(255, 255, 255));
		DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDERMIDTAIL, RGB(0, 0, 0));
	}
	DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDEROPEN, m_AppThemeColorSet._editorFolderForeColor);
	DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDEROPEN, m_AppThemeColorSet._editorFolderBackColor);
	DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDER, m_AppThemeColorSet._editorFolderForeColor);
	DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDER, m_AppThemeColorSet._editorFolderBackColor);
	DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDERSUB, m_AppThemeColorSet._editorFolderForeColor);
	DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDERSUB, m_AppThemeColorSet._editorFolderBackColor);
	DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDERTAIL, m_AppThemeColorSet._editorFolderForeColor);
	DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDERTAIL, m_AppThemeColorSet._editorFolderBackColor);
	DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDEREND, m_AppThemeColorSet._editorFolderForeColor);
	DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDEREND, m_AppThemeColorSet._editorFolderBackColor);
	DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDEROPENMID, m_AppThemeColorSet._editorFolderForeColor);
	DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDEROPENMID, m_AppThemeColorSet._editorFolderBackColor);
	DoCommand(SCI_MARKERSETFORE, SC_MARKNUM_FOLDERMIDTAIL, m_AppThemeColorSet._editorFolderForeColor);
	DoCommand(SCI_MARKERSETBACK, SC_MARKNUM_FOLDERMIDTAIL, m_AppThemeColorSet._editorFolderBackColor);

	if (AppSettingMgr.m_bEnableHightLightFolder)
	{
		DoCommand(SCI_MARKERENABLEHIGHLIGHT, 1);
	}
	else
	{
		DoCommand(SCI_MARKERENABLEHIGHLIGHT, 0);
	}

	SetDisplayLinenumbers(TRUE);
	SetDisplaySelection(TRUE);
	m_strLexerName == LEXER_PLAIN_TEXT ? SetDisplayFolding(FALSE) : SetDisplayFolding(TRUE);

	// change cursor when hover margin bar
	DoCommand(SCI_SETMARGINCURSORN, SC_SETMARGINTYPE_LINENUM, SC_CURSOR_RIGHT_HAND);
	DoCommand(SCI_SETMARGINCURSORN, SC_SETMARGINTYPE_MAKER, SC_CURSOR_RIGHT_HAND);
	DoCommand(SCI_SETMARGINCURSORN, SC_SETMARGINTYPE_FOLDING, SC_CURSOR_RIGHT_HAND);

	// auto complete options
	if (AppSettingMgr.m_bAutoCompleteIgnoreCase)
	{
		DoCommand(SCI_AUTOCSETIGNORECASE, 1);
	}
	DoCommand(SCI_AUTOCSETSEPARATOR, WORD_AUTOCSETSEPARATOR);
	DoCommand(SCI_AUTOCSETTYPESEPARATOR, IMAGE_AUTOCSETSEPARATOR);
	DoCommand(SCI_AUTOCSETMAXWIDTH, 100);

	// set icon for auto complete list box
	int iconWidth = GetSystemMetrics(SM_CXSMICON);
	int iconHeight = GetSystemMetrics(SM_CYSMICON);
	DoCommand(SCI_RGBAIMAGESETWIDTH, iconWidth);
	DoCommand(SCI_RGBAIMAGESETHEIGHT, iconHeight);
	HICON hIcon = GuiUtils::LoadIconWithSize(AfxGetApp()->m_hInstance, MAKEINTRESOURCE(IDR_AUTO_COMPLETE), iconWidth, iconHeight);
	std::unique_ptr<UINT[]> pImageBytes = GuiUtils::HIconToImageByte(hIcon);
	if (hIcon) ::DestroyIcon(hIcon); // only its pixels are kept (this ran on every settings change and theme change)
	if (pImageBytes) DoCommand(SCI_REGISTERRGBAIMAGE, 0, reinterpret_cast<sptr_t>(pImageBytes.get()));

	// ensure that all of the lines currently displayed can be completely scrolled
	DoCommand(SCI_SETSCROLLWIDTHTRACKING, 1);
	// Now the horizontal scroll bars should only appear if anydisplayed lines exceed the width of the window
	DoCommand(SCI_SETSCROLLWIDTH, 1);
	// Setting this to 0 allows scrolling one page below the last line.
	DoCommand(SCI_SETENDATLASTLINE, 0);
	
	if (!m_bEditorInitiated)
	{
		DoCommand(SCI_SETWRAPMODE, SC_WRAP_NONE);
	}
	DoCommand(SCI_SETWRAPVISUALFLAGS, SC_WRAPVISUALFLAG_END);

	DoCommand(SCI_SETCARETFORE, m_AppThemeColorSet._editorCaretColor);
	DoCommand(SCI_SETADDITIONALCARETFORE, m_AppThemeColorSet._editorCaretColor);

	if (AppSettingMgr.m_bDrawCaretLineFrame)
	{
		DoCommand(SCI_SETCARETLINEFRAME, 1);
	}
	else
	{
		DoCommand(SCI_SETCARETLINEFRAME, 0);
	}
	DoCommand(SCI_SETCARETLINEVISIBLE, 1);
	DoCommand(SCI_SETCARETLINEVISIBLEALWAYS, 1);
	DoCommand(SCI_SETCARETLINEBACK, m_AppThemeColorSet._editorTextColor);
	DoCommand(SCI_SETCARETLINEBACKALPHA, 100);
	DoCommand(SCI_SETCARETWIDTH, 2);

	if (AppSettingMgr.m_bEnableUrlHighlight)
	{
		RenderVisibleUrlLinks();
	}

	// menu pop up
	DoCommand(SCI_USEPOPUP, 0, 0);
	// long line checker
	DoCommand(SCI_SETEDGECOLUMN, AppSettingMgr.m_nLongLineMaximum);
	// selection
	SetSelectionTextColor(m_AppThemeColorSet._selectionTextColor, 60);

	if (AppSettingMgr.m_bEnableCaretBlink)
	{
		DoCommand(SCI_SETCARETPERIOD, 500, 0);
		DoCommand(SCI_SETADDITIONALCARETSBLINK, TRUE);
	}
	else
	{
		DoCommand(SCI_SETCARETPERIOD, 0, 0);
		DoCommand(SCI_SETADDITIONALCARETSBLINK, FALSE);
	}

	EnableMultiCursorMode(AppSettingMgr.m_bEnableMultipleCursor);

	// set dwell timer, change to 0 if we want to use feature showhide folding bar
	DoCommand(SCI_SETMOUSEDWELLTIME, SC_TIME_FOREVER);

	// disable SCEN_CHANGE to avoid averhead
	DoCommand(SCI_SETCOMMANDEVENTS, 0);

	// set space line ascent
	DoCommand(SCI_SETEXTRAASCENT, AppSettingMgr.m_nLineSpaceAbove);
	DoCommand(SCI_SETEXTRADESCENT, AppSettingMgr.m_nLineSpaceBelow);

	DoCommand(SCI_SETMOUSEWHEELCAPTURES, 0);

	// set indicator styles (foreground and alpha maybe overridden by style settings)
	DoCommand(SCI_INDICSETSTYLE, STYLE_BRACELIGHT, INDIC_FULLBOX);
	DoCommand(SCI_STYLESETFORE, STYLE_BRACELIGHT, BasicColors::red);
	DoCommand(SCI_INDICSETALPHA, STYLE_BRACELIGHT, 120);
	DoCommand(SCI_INDICSETOUTLINEALPHA, STYLE_BRACELIGHT, 120);
	DoCommand(SCI_STYLESETBOLD, STYLE_BRACELIGHT, 1);
	DoCommand(SCI_INDICSETSTYLE, STYLE_BRACEBAD, INDIC_FULLBOX);
	DoCommand(SCI_STYLESETFORE, STYLE_BRACEBAD, BasicColors::blue);
	DoCommand(SCI_INDICSETALPHA, STYLE_BRACEBAD, 120);
	DoCommand(SCI_INDICSETOUTLINEALPHA, STYLE_BRACEBAD, 120);
	DoCommand(SCI_STYLESETBOLD, STYLE_BRACEBAD, 1);
	//DoCommand(SCI_INDICSETSTYLE, INDIC_BRACEMATCH, INDIC_ROUNDBOX);
	//DoCommand(SCI_INDICSETALPHA, INDIC_BRACEMATCH, 30);
	//DoCommand(SCI_INDICSETOUTLINEALPHA, INDIC_BRACEMATCH, 0);
	//DoCommand(SCI_INDICSETUNDER, INDIC_BRACEMATCH, true);
	//DoCommand(SCI_INDICSETFORE, INDIC_BRACEMATCH, RGB(0, 150, 0));
	DoCommand(SCI_INDICSETFORE, INDIC_TAGMATCH, m_AppThemeColorSet._editorTagMatchColor);
	DoCommand(SCI_INDICSETFORE, INDIC_TAGATTR, m_AppThemeColorSet._editorTagMatchColor);
	DoCommand(SCI_INDICSETSTYLE, INDIC_TAGMATCH, INDIC_DASH);
	DoCommand(SCI_INDICSETSTYLE, INDIC_TAGATTR, INDIC_DASH);
	DoCommand(SCI_INDICSETALPHA, INDIC_TAGMATCH, 50);
	DoCommand(SCI_INDICSETALPHA, INDIC_TAGATTR, 50);
	DoCommand(SCI_INDICSETUNDER, INDIC_TAGMATCH, 1);
	DoCommand(SCI_INDICSETUNDER, INDIC_TAGATTR, 1);
	// spell checker inicator
	DoCommand(SCI_INDICSETSTYLE, INDIC_SPELL_CHECKER, INDIC_SQUIGGLELOW);
	DoCommand(SCI_INDICSETFORE, INDIC_SPELL_CHECKER, m_AppThemeColorSet._editorSpellCheckColor);
	// set saved zoom factor
	DoCommand(SCI_SETZOOM, AppSettingMgr.m_nEditorZoomFactor);
	if (m_bLargeFileMode)
	{
		DoCommand(SCI_SETILEXER, 0, 0);                         // no lexing: styling a big file is the slowest operation
		DoCommand(SCI_SETIDLESTYLING, SC_IDLESTYLING_NONE);
		DoCommand(SCI_SETWRAPMODE, SC_WRAP_NONE);                // wrapping lays out every line
		DoCommand(SCI_SETMARGINWIDTHN, SC_SETMARGINTYPE_FOLDING, 0);
	}
}

void CEditorCtrl::ResetUndoSavePoint()
{
	DoCommand(SCI_EMPTYUNDOBUFFER);
	DoCommand(SCI_SETSAVEPOINT, 0, 0);
}

void CEditorCtrl::LoadExternalSettings(CLanguageDatabase* pDatabase)
{
	CString strLanguageSettingFilePath = PathUtils::GetLanguageSettingFilePath(pDatabase->GetLanguageName());

	if (!PathFileExists(strLanguageSettingFilePath)) return;

	CStdioFile stdFile;
	if (stdFile.Open(strLanguageSettingFilePath, CFile::modeRead))
	{
		// the file can also contain "@@ compiler path:" / "@@ debugger path:" sections of older versions: ignored
		CString strLine;
		BOOL bStartReadAutoCompleteSession = FALSE;
		CString strAutoCompletes;
		while (stdFile.ReadString(strLine))
		{
			if (strLine.IsEmpty()) continue;
			if (strLine.Find(_T("@@ ")) == 0)
			{
				bStartReadAutoCompleteSession = strLine.Find(_T("@@ auto complete:")) == 0;
				continue;
			}
			if (bStartReadAutoCompleteSession)
			{
				strAutoCompletes += CSTRING_SPACE + strLine.Trim();
			}
		}
		pDatabase->SetLanguageAutoComplete(strAutoCompletes);
	}
	stdFile.Close();
}

void CEditorCtrl::SetColorForStyle(int style, COLORREF fore, COLORREF back, int size, const char* face)
{
	DoCommand(SCI_STYLESETFORE, style, fore);
	DoCommand(SCI_STYLESETBACK, style, back);
	if (size >= 1)
	{
		DoCommand(SCI_STYLESETSIZE, style, size);
	}
	if (face)
	{
		DoCommand(SCI_STYLESETFONT, style, reinterpret_cast<LPARAM>(face));
	}
}

void CEditorCtrl::SetTextToEditor(const CString& strText)
{
	if (IsReadOnlyEditor()) return;
	CT2A bufferUTF8(strText, TF_UTF8);
	LPCTSTR szUTF8 = (LPCTSTR)bufferUTF8.m_psz;
	if (szUTF8 != NULL)
	{
		DoCommand(SCI_SETTEXT, 0, reinterpret_cast<LPARAM>(szUTF8));
	}
	SetFocus();
}

void CEditorCtrl::GetText(CString& strText)
{
	auto GetTextFromEditor = [&]() -> char*
	{
		int lLen = (int)DoCommand(SCI_GETLENGTH) + 1;
		if (lLen > 0)
		{
			char* pReturn = new char[lLen + 1];
			if (pReturn != NULL)
			{
				*pReturn = '\0';
				DoCommand(SCI_GETTEXT, lLen, reinterpret_cast<LPARAM>(pReturn));
				return pReturn;
			}
		}
		return NULL;
	};

	std::unique_ptr<char> szText;
	szText.reset(GetTextFromEditor());
	if (szText != NULL)
	{
		auto uiCodePage = AppUtils::GetCurrentCodePage();
		AppUtils::SetCurrentCodePage(TF_UTF8);
		CString str = AppUtils::ArrayCharToCString(szText.get());
		AppUtils::SetCurrentCodePage(uiCodePage);
		strText = str;
	}
}

void CEditorCtrl::GetTextRange(Sci_TextRange* txtRange)
{
	DoCommand(SCI_GETTEXTRANGE, 0, sptr_t(txtRange));
}

void CEditorCtrl::AddText(const CString& strText)
{
	if (strText.GetLength() <= 0) return;

	char* bufUtf8 = NULL;
	CREATE_BUFFER_FROM_CSTRING(bufUtf8, strText);
	if (bufUtf8 != NULL)
	{
		DoCommand(SCI_INSERTTEXT, 0, reinterpret_cast<LPARAM>(bufUtf8));
	}
	DELETE_POINTER_CPP_ARRAY(bufUtf8);
}

void CEditorCtrl::InsertText(const CString& strText, int pos)
{
	if (strText.GetLength() <= 0) return;
	CT2A bufferUTF8(strText, TF_UTF8);
	LPCTSTR szUTF8 = (LPCTSTR)bufferUTF8.m_psz;
	if (szUTF8 != NULL)
	{
		DoCommand(SCI_INSERTTEXT, pos, reinterpret_cast<LPARAM>(szUTF8));
	}
}

void CEditorCtrl::InsertTextAtCurrentPos(const CString& strText)
{
	if (strText.GetLength() <= 0) return;

	int nSelections = GetSelectionNumber();

	if (nSelections > SINGLE_SELECTION) return;

	CT2A bufferUTF8(strText, TF_UTF8);
	LPCTSTR szUTF8 = (LPCTSTR)bufferUTF8.m_psz;
	if (szUTF8 != NULL)
	{
		DoCommand(SCI_INSERTTEXT, GetCurrentPosition(), reinterpret_cast<LPARAM>(szUTF8));
		SetCurrentPosition(GetCurrentPosition() + strText.GetLength());
	}
}

void CEditorCtrl::InsertTextAtSelectionNumber(const CString& strText, int lSelectionCaretPosN)
{
	CT2A bufferUTF8(strText, TF_UTF8);
	LPCTSTR szUTF8 = (LPCTSTR)bufferUTF8.m_psz;
	if (szUTF8 != NULL)
	{
		DoCommand(SCI_INSERTTEXT, lSelectionCaretPosN, reinterpret_cast<LPARAM>(szUTF8));
	}
}

int CEditorCtrl::GetSelectionNumberCaret(int nSelectionNumber)
{
	return (int)DoCommand(SCI_GETSELECTIONNCARET, nSelectionNumber);
}

int CEditorCtrl::GetSelectionNumberAnchor(int nSelectionNumber)
{
	return (int)DoCommand(SCI_GETSELECTIONNANCHOR, nSelectionNumber);
}

void CEditorCtrl::InsertTextInMultiSelectionMode(const CString& strText, int nSelections, BOOL bIsBracket)
{
	std::vector<int> vecCaret;
	vecCaret.reserve(nSelections);
	for (int i = 0; i < nSelections; ++i)
	{
		int lSelectionCaretPosN = GetSelectionNumberCaret(i);
		vecCaret.push_back(lSelectionCaretPosN);
		InsertTextAtSelectionNumber(strText, lSelectionCaretPosN + strText.GetLength());
	}
	if (bIsBracket)
	{
		for (int i = 0; i < vecCaret.size(); ++i)
		{
			if (i == 0)
			{
				DoCommand(SCI_SETSELECTION, vecCaret[i] + strText.GetLength() - 1, vecCaret[i] + strText.GetLength() - 1);
			}
			else
			{
				DoCommand(SCI_ADDSELECTION, vecCaret[i] + strText.GetLength() - 1, vecCaret[i] + strText.GetLength() - 1);
			}
		}
	}
	else
	{
		for (int i = 0; i < vecCaret.size(); ++i)
		{
			if (i == 0)
			{
				DoCommand(SCI_SETSELECTION, vecCaret[i] + strText.GetLength(), vecCaret[i] + strText.GetLength());
			}
			else
			{
				DoCommand(SCI_ADDSELECTION, vecCaret[i] + strText.GetLength(), vecCaret[i] + strText.GetLength());
			}
		}
	}
}

void CEditorCtrl::AppendText(const CString& strText, int pos)
{
	if (strText.GetLength() <= 0) return;

	CT2A bufferUTF8(strText, TF_UTF8);
	LPCTSTR szUTF8 = (LPCTSTR)bufferUTF8.m_psz;
	if (szUTF8 != NULL)
	{
		DoCommand(SCI_APPENDTEXT, pos, reinterpret_cast<LPARAM>(szUTF8));
	}
}

void CEditorCtrl::ReplaceSelectionWithText(const CString& strText)
{
	CT2A bufferUTF8(strText, TF_UTF8);
	const char* szUTF8 = bufferUTF8.m_psz;
	if (szUTF8 != NULL)
	{
		// Scintilla positions are UTF-8 bytes: never use the UTF-16 CString length here
		const LRESULT nBytes = static_cast<LRESULT>(strlen(szUTF8));
		const int nMain = static_cast<int>(DoCommand(SCI_GETMAINSELECTION));
		const LRESULT start = DoCommand(SCI_GETSELECTIONNSTART, nMain);
		const LRESULT end = DoCommand(SCI_GETSELECTIONNEND, nMain);
		if (DoCommand(SCI_GETSELECTIONS) > 1)
		{
			// SCI_REPLACESEL would clear every selection: replace only the main selection
			DoCommand(SCI_BEGINUNDOACTION);
			DoCommand(SCI_SETTARGETRANGE, start, end);
			DoCommand(SCI_REPLACETARGET, nBytes, reinterpret_cast<LPARAM>(szUTF8));
			DoCommand(SCI_ENDUNDOACTION);
			DoCommand(SCI_SETSEL, start, start + nBytes);
			return;
		}
		DoCommand(SCI_REPLACESEL, 0, (LPARAM)"");
		DoCommand(SCI_ADDTEXT, nBytes, reinterpret_cast<LPARAM>(szUTF8));
		DoCommand(SCI_SETSEL, start, start + nBytes);
	}
}

void CEditorCtrl::ReplaceSelectionNWithText(const CString& strText, int nSel)
{
	int anchorPos = GetSelectionNumberAnchor(nSel);
	int curPos = GetSelectionNumberCaret(nSel);
	CString strSelectedText;
	if (anchorPos > curPos)
	{
		RemoveTextRange(curPos, anchorPos - curPos);
	}
	else if (anchorPos < curPos)
	{
		RemoveTextRange(anchorPos, curPos - anchorPos);
	}
	else
	{
		int lLine = GetLineFromPosition(curPos);
		RemoveLine(lLine);
	}
}

void CEditorCtrl::ReplaceCurrentWord(const CString& strNewWord)
{
	int currentPos = int(DoCommand(SCI_GETCURRENTPOS));
	int startPos = int(DoCommand(SCI_WORDSTARTPOSITION, currentPos, 1));
	int endPos = int(DoCommand(SCI_WORDENDPOSITION, currentPos, true));
	SetSelectionRange(startPos, endPos);
	ReplaceSelectionWithText(strNewWord);
}

void CEditorCtrl::ReplaceLine(int lLine, const CString& strText)
{
	if (lLine < 0) return;
	int StartLinePos = GetLineStartPosition(lLine);
	int EndLinePos = GetLineEndPosition(lLine);
	SetStartSelection(StartLinePos);
	SetEndSelection(EndLinePos);
	ReplaceSelectionWithText(strText);
}

void CEditorCtrl::RemoveLine(int lLine)
{
	if (lLine < 0) return;
	int StartLinePos = GetLineStartPosition(lLine);
	int EndLinePos = GetLineEndPosition(lLine);
	RemoveTextRange(StartLinePos, GetLineLength(lLine));
}

void CEditorCtrl::RemoveTextRange(int lStart, int lLengthDelete)
{
	DoCommand(SCI_DELETERANGE, lStart, lLengthDelete);
}

void CEditorCtrl::RemoveSelectionText()
{
	DoCommand(SCI_TARGETFROMSELECTION, 0, 0);
	DoCommand(SCI_REPLACETARGET, 0, reinterpret_cast<LPARAM>(""));
}

void CEditorCtrl::GetTextFromLine(int nline, CString& strText)
{
	auto GetTextFromEditor = [&]() -> char*
	{
		int lLen = (int)DoCommand(SCI_LINELENGTH, nline - 1);
		if (lLen > 0)
		{
			char* pReturn = new char[lLen + 1];
			if (pReturn != NULL)
			{
				*pReturn = '\0';
				DoCommand(SCI_GETLINE, nline - 1, reinterpret_cast<LPARAM>(pReturn));
				pReturn[lLen] = '\0';
				return pReturn;
			}
		}
		return NULL;
	};

	std::unique_ptr<char> szText;
	szText.reset(GetTextFromEditor());
	if (szText != NULL)
	{
		auto uiCodePage = AppUtils::GetCurrentCodePage();
		AppUtils::SetCurrentCodePage(TF_UTF8);
		CString st = AppUtils::ArrayCharToCString(szText.get());
		st.Replace(EDITOR_NEW_LINE_CR, _T(""));
		st.Replace(EDITOR_NEW_LINE_LF, _T(""));
		AppUtils::SetCurrentCodePage(uiCodePage);
		strText = st;
	}
}

CString CEditorCtrl::GetTextFromCurrentLine()
{
	CString strLine;
	GetTextFromLine(GetCurrentLine(), strLine);
	return strLine;
}

CString CEditorCtrl::GetRecentAddedText()
{
	CString strWord;
	int curPos = int(DoCommand(SCI_GETCURRENTPOS));
	int startPos = int(DoCommand(SCI_WORDSTARTPOSITION, curPos, 1));
	if (curPos == startPos) return strWord;
	GetTextRange(strWord, startPos, curPos);
	return strWord;
}

CString CEditorCtrl::GetCurrentWord()
{
	int currentPos = int(DoCommand(SCI_GETCURRENTPOS));
	int startPos = int(DoCommand(SCI_WORDSTARTPOSITION, currentPos, 1));
	int endPos = int(DoCommand(SCI_WORDENDPOSITION, currentPos, true));
	CString strWord;
	GetTextRange(strWord, startPos, endPos);
	return strWord;
}

void CEditorCtrl::Cut()
{
	DoCommand(SCI_CUT);
}

void CEditorCtrl::CutLine()
{
	int nCurrentLine = GetCurrentLine();
	SetStartSelection(GetLineStartPosition(nCurrentLine - 1));
	SetEndSelection(GetLineEndPosition(nCurrentLine - 1));
	DoCommand(SCI_CUT);
}

void CEditorCtrl::Copy()
{
	DoCommand(SCI_COPY);
}

void CEditorCtrl::CopyLine()
{
	DoCommand(SCI_COPYALLOWLINE);
}

void CEditorCtrl::CopyText(const CString& strText, int length)
{
	char* bufUtf8 = NULL;
	CREATE_BUFFER_FROM_CSTRING(bufUtf8, strText);
	if (bufUtf8 != NULL)
	{
		DoCommand(SCI_COPYTEXT, length, reinterpret_cast<LPARAM>(bufUtf8));
	}
	DELETE_POINTER_CPP_ARRAY(bufUtf8);
}

void CEditorCtrl::CopyRange(int posStart, int posEnd)
{
	DoCommand(SCI_COPYRANGE, posStart, posEnd);
}

void CEditorCtrl::Paste()
{
	DoCommand(SCI_PASTE);
}

void CEditorCtrl::Clear()
{
	DoCommand(SCI_CLEAR);
}

void CEditorCtrl::SelectAll()
{
	DoCommand(SCI_SELECTALL);
}

void CEditorCtrl::ClearSelection(int lCaret)
{
	DoCommand(SCI_SETEMPTYSELECTION, lCaret);
}

void CEditorCtrl::DropSelections()
{
	int anchorPos = GetSelectionNumberAnchor(0);
	int curPos = GetSelectionNumberCaret(0);
	ClearSelection(curPos);
	SetCurrentAnchor(anchorPos);
	SetCurrentPosition(curPos);
}

int CEditorCtrl::GetSelectionStartPosition()
{
	return (int)DoCommand(SCI_GETSELECTIONSTART);
}

int CEditorCtrl::GetSelectionEndPosition()
{
	return (int)DoCommand(SCI_GETSELECTIONEND);
}

CString CEditorCtrl::GetSelectedText()
{
	int nSelections = GetSelectionNumber();
	if (nSelections == 1)
	{
		int lLen = (GetSelectionEndPosition() - GetSelectionStartPosition()) + 1;
		if (lLen > 0)
		{
			char* pReturn = new char[lLen + 1];
			if (pReturn != NULL)
			{
				*pReturn = '\0';
				DoCommand(SCI_GETSELTEXT, 0, reinterpret_cast<LPARAM>(pReturn));
				auto uiCodePage = AppUtils::GetCurrentCodePage();
				AppUtils::SetCurrentCodePage(TF_UTF8);
				CString strReturn = AppUtils::ArrayCharToCString(pReturn);
				AppUtils::SetCurrentCodePage(uiCodePage);
				DELETE_POINTER_CPP_ARRAY(pReturn)
					return strReturn;
			}
		}
	}
	return _T("");
}

CString CEditorCtrl::GetSelectedTextAtSelection(int nSel)
{
	int anchorPos = GetSelectionNumberAnchor(nSel);
	int curPos = GetSelectionNumberCaret(nSel);
	CString strSelectedText;
	if (anchorPos > curPos)
	{
		GetTextRange(strSelectedText, curPos, anchorPos);
	}
	else if (anchorPos < curPos)
	{
		GetTextRange(strSelectedText, anchorPos, curPos);
	}
	else
	{
		int lLine = GetLineFromPosition(curPos);
		GetTextFromLine(lLine + 1, strSelectedText);
	}
	return strSelectedText;
}

CString CEditorCtrl::GetFileExtension()
{
	return m_strFileExtension;
}

CString CEditorCtrl::GetLexerName()
{
	return m_strLexerName;
}

BOOL CEditorCtrl::CanPaste()
{
	return DoCommand(SCI_CANPASTE) != 0;
}

void CEditorCtrl::SetLexer(const char* m_strLexerNameName)
{
	if (m_strLexerNameName != NULL)
	{
		void* pLexer = m_CreateLexerFunc(m_strLexerNameName);
		DoCommand(SCI_SETILEXER, 0, reinterpret_cast<LPARAM>(pLexer));
	}
}

void CEditorCtrl::SetKeywords(const char* keywords, int nKeyWordSet)
{
	DoCommand(SCI_SETKEYWORDS, nKeyWordSet, reinterpret_cast<LPARAM>(keywords));
}

int CEditorCtrl::GetLineIndentPos(int nLine)
{
	int nIndPos = (int)DoCommand(SCI_GETLINEINDENTPOSITION, (WPARAM)nLine);
	return nIndPos;
}

int CEditorCtrl::GetCurrentLine()
{
	int lPos = (int)DoCommand(SCI_GETCURRENTPOS);
	return (int)DoCommand(SCI_LINEFROMPOSITION, lPos, 0) + 1;
}

// The return value is 0 if position <= 0. The return value is the last line if position is beyond the end of the document.
int CEditorCtrl::GetLineFromPosition(int position)
{
	return (int)DoCommand(SCI_LINEFROMPOSITION, position, 0);
}

CString CEditorCtrl::GetWordFromPosition(int lPosition)
{
	char word[10000];
	int wordStart = GetWordStartPosition(lPosition, TRUE);
	int wordEnd = GetWordEndPosition(lPosition, TRUE);
	Sci_TextRange tr;
	tr.chrg.cpMin = wordStart;
	tr.chrg.cpMax = wordEnd;
	tr.lpstrText = word;
	DoCommand(SCI_GETTEXTRANGE, 0, sptr_t(&tr));
	CString strWord(word);
	return strWord;
}

void CEditorCtrl::SelectWordFromPosition(int lPosition)
{
	int wordStart = GetWordStartPosition(lPosition, TRUE);
	int wordEnd = GetWordEndPosition(lPosition, TRUE);
	SetSelectionRange(wordStart, wordEnd);
}

int CEditorCtrl::GetWordStartPosition(int lPosition, BOOL bOnlyWordCharacters)
{
	return (int)DoCommand(SCI_WORDSTARTPOSITION, lPosition, bOnlyWordCharacters);
}

int CEditorCtrl::GetWordEndPosition(int lPosition, BOOL bOnlyWordCharacters)
{
	return (int)DoCommand(SCI_WORDENDPOSITION, lPosition, bOnlyWordCharacters);
}

int CEditorCtrl::GetCurrentColumn()
{
	int lPos = (int)DoCommand(SCI_GETCURRENTPOS);
	return (int)DoCommand(SCI_GETCOLUMN, lPos, 0);
}

int CEditorCtrl::GetCurrentPosition()
{
	return (int)DoCommand(SCI_GETCURRENTPOS);
}

int CEditorCtrl::GetCurrentAnchor()
{
	return (int)DoCommand(SCI_GETANCHOR);
}

void CEditorCtrl::SetCurrentPosition(int lPos)
{
	if (lPos < 0) return;
	DoCommand(SCI_SETCURRENTPOS, lPos, 0);
}

void CEditorCtrl::SetCurrentAnchor(int lPos)
{
	if (lPos < 0) return;
	DoCommand(SCI_SETANCHOR, lPos, 0);
}

void CEditorCtrl::SetFirstVisibleLine(int line)
{
	if (line < 0) return;
	int nDisplayedLine = static_cast<int>(DoCommand(SCI_GETFIRSTVISIBLELINE));
	int nDocLine = static_cast<int>(DoCommand(SCI_DOCLINEFROMVISIBLE, nDisplayedLine));
	if (nDocLine != line)
	{
		int nLineToShow = static_cast<int>(DoCommand(SCI_VISIBLEFROMDOCLINE, line));
		DoCommand(SCI_SETFIRSTVISIBLELINE, nLineToShow);
	}
}

int CEditorCtrl::GetFirstVisibleLine()
{
	if (IsEditorInWrapMode())
	{
		return GetFirstVisibleDocumentLine();
	}
	else
	{
		return (int)DoCommand(SCI_GETFIRSTVISIBLELINE);
	}
}

int CEditorCtrl::GetFirstVisibleDocumentLine()
{
	int nFirstVisibleLine = (int)DoCommand(SCI_GETFIRSTVISIBLELINE);
	return GetDocumentLineFromVisibleLine(nFirstVisibleLine);
}

int CEditorCtrl::GetVisibleLineFromDocumentLine(int nDocLine)
{
	return (int)DoCommand(SCI_VISIBLEFROMDOCLINE, nDocLine);
}

int CEditorCtrl::GetDocumentLineFromVisibleLine(int nVisibleLine)
{
	return (int)DoCommand(SCI_DOCLINEFROMVISIBLE, nVisibleLine);
}

int CEditorCtrl::GetEndVisibleLine()
{
	int nFirstVisualLine = GetFirstVisibleLine();
	auto nbLineOnScreen = GetLineOnScreen();
	auto nbLines = min(nbLineOnScreen, 400);
	auto nEndLineOnScreen = nFirstVisualLine + nbLines;
	return nEndLineOnScreen;
}

BOOL CEditorCtrl::IsSelectionEmpty()
{
	return (BOOL)DoCommand(SCI_GETSELECTIONEMPTY, 0, 0);
}

BOOL CEditorCtrl::IsTextSelected()
{
	int lPos = (int)DoCommand(SCI_GETCURRENTPOS);
	int lAnc = (int)DoCommand(SCI_GETANCHOR);
	if (lPos == lAnc)
	{
		return FALSE;
	}
	else
	{
		return TRUE;
	}
}

void CEditorCtrl::GotoPosition(int lPos)
{
	// open the folds that hide the target line (the other folds stay as they are)
	EnsureLineVisible(static_cast<int>(DoCommand(SCI_LINEFROMPOSITION, lPos)));
	DoCommand(SCI_GOTOPOS, lPos, 0);
}

void CEditorCtrl::GotoPointXY(int lX, int lY)
{	int lPos = (int)DoCommand(SCI_POSITIONFROMPOINT, lX, lY);
	GotoPosition(lPos);
}

int CEditorCtrl::GetLineNumberWidth(int nLineOnScreen)
{
	LRESULT lrFirstVisibleLineVis = DoCommand(SCI_GETFIRSTVISIBLELINE);
	LRESULT lrLastVisibleLineVis = nLineOnScreen + lrFirstVisibleLineVis + 1;
	LRESULT lrLastVisibleLineDoc = DoCommand(SCI_DOCLINEFROMVISIBLE, lrLastVisibleLineVis);
	int lineNumberDigits = 0;
	if (lrLastVisibleLineDoc < 10) lrLastVisibleLineDoc = 1;
	else if (lrLastVisibleLineDoc < 100) lineNumberDigits = 2;
	else if (lrLastVisibleLineDoc < 1000) lineNumberDigits = 3;
	else if (lrLastVisibleLineDoc < 10000) lineNumberDigits = 4;
	else if (lrLastVisibleLineDoc < 100000) lineNumberDigits = 5;
	else if (lrLastVisibleLineDoc < 1000000) lineNumberDigits = 6;
	else
	{
		lineNumberDigits = 7;
		lrLastVisibleLineDoc /= 1000000;
		while (lrLastVisibleLineDoc)
		{
			lrLastVisibleLineDoc /= 10;
			++lineNumberDigits;
		}
	}
	lineNumberDigits = lineNumberDigits < 3 ? 3 : lineNumberDigits;
	return 8 + lineNumberDigits * static_cast<int>(DoCommand(SCI_TEXTWIDTH, STYLE_LINENUMBER, reinterpret_cast<LPARAM>("8")));
}

int CEditorCtrl::GetLinenumberChars()
{
	LRESULT lLines = DoCommand(SCI_GETLINECOUNT, 0, 0);

	int nChars = 2; // Added an extra char to allow until 9999 lines even with maximum zoom
	while (lLines > 0)
	{
		lLines = lLines / 10;
		nChars++;
	}
	return nChars;
}

void CEditorCtrl::IndentAll()
{
	DoCommand(SCI_SELECTALL);
	DoCommand(SCI_TAB);
}

BOOL CEditorCtrl::IsBraceCharacter(int nCharValue)
{
	switch (nCharValue)
	{
	case '(':
	case ')':
	case '[':
	case ']':
	case '{':
	case '}':
	case '<':
	case '>':
		return TRUE;
	}
	return FALSE;
}

int CEditorCtrl::GetCharacterAtPosition(int nPos)
{
	return static_cast<int>(DoCommand(SCI_GETCHARAT, nPos));
}

int CEditorCtrl::GetColumnAtPosition(int nPos)
{
	return static_cast<int>(DoCommand(SCI_GETCOLUMN, nPos));
}

void CEditorCtrl::DoBraceMatchHighlight()
{
	int lStart = static_cast<int>(DoCommand(SCI_GETCURRENTPOS));
	int lEnd = static_cast<int>(DoCommand(SCI_BRACEMATCH, lStart - 1, 0));
	// if there is a matching brace highlight it
	if (lEnd >= 0)
	{
		DoCommand(SCI_BRACEHIGHLIGHT, lStart - 1, lEnd);
		int nColumnHightlight = static_cast<int>(DoCommand(SCI_GETCOLUMN, lStart - 1));
		DoCommand(SCI_SETHIGHLIGHTGUIDE, nColumnHightlight);
	}
	// if there is NO matching brace erase old highlight
	else
	{
		DoCommand(SCI_BRACEHIGHLIGHT, -1, -1);
		DoCommand(SCI_SETHIGHLIGHTGUIDE, 0);
	}
}

SearchResult CEditorCtrl::FindTextXmlHTMLResult(const char* text, sptr_t start, sptr_t end, int flags)
{
	SearchResult returnValue = { 0 };
	Sci_TextToFind search{};
	search.lpstrText = const_cast<char*>(text);
	search.chrg.cpMin = static_cast<Sci_PositionCR>(start);
	search.chrg.cpMax = static_cast<Sci_PositionCR>(end);
	auto result = DoCommand(SCI_FINDTEXT, flags, reinterpret_cast<LPARAM>(&search));
	if (-1 == result)
	{
		returnValue.success = false;
	}
	else
	{
		returnValue.success = true;
		returnValue.start = search.chrgText.cpMin;
		returnValue.end = search.chrgText.cpMax;
	}
	return returnValue;
}

SearchResult CEditorCtrl::FindOpenXmlHTMLTag(const std::string& tagName, sptr_t start, sptr_t end)
{
	std::string search("<");
	search.append(tagName);
	SearchResult openTagFound = { 0 };
	openTagFound.success = false;
	SearchResult result{};
	int        nextChar = 0;
	sptr_t     styleAt = 0;
	auto       searchStart = start;
	auto       searchEnd = end;
	bool       forwardSearch = (start < end);
	do
	{
		result = FindTextXmlHTMLResult(search.c_str(), searchStart, searchEnd, 0);
		if (result.success)
		{
			nextChar = static_cast<int>(DoCommand(SCI_GETCHARAT, result.end));
			styleAt = DoCommand(SCI_GETSTYLEAT, result.start);
			if (styleAt != SCE_H_CDATA && styleAt != SCE_H_DOUBLESTRING && styleAt != SCE_H_SINGLESTRING)
			{
				// We've got an open tag for this tag name (i.e. nextChar was space or '>')
				// Now we need to find the end of the start tag.

				// Common case, the tag is an empty tag with no whitespace. e.g. <TAGNAME>
				if (nextChar == '>')
				{
					openTagFound.end = result.end;
					openTagFound.success = true;
				}
				else if (AppUtils::IsXMLWhitespace(nextChar))
				{
					auto closeAnglePosition = FindCloseXmlHTMLAngle(result.end, forwardSearch ? end : start);
					if (-1 != closeAnglePosition && '/' != DoCommand(SCI_GETCHARAT, closeAnglePosition - 1))
					{
						openTagFound.end = closeAnglePosition;
						openTagFound.success = true;
					}
				}
			}
		}

		if (forwardSearch)
		{
			searchStart = result.end + 1;
		}
		else
		{
			searchStart = result.start - 1;
		}

		// Loop while we've found a <TAGNAME, but it's either in a CDATA section,
		// or it's got more none whitespace characters after it. e.g. <TAGNAME2
	} while (result.success && !openTagFound.success);

	openTagFound.start = result.start;

	return openTagFound;
}

sptr_t CEditorCtrl::FindCloseXmlHTMLAngle(sptr_t startPosition, sptr_t endPosition)
{
	// We'll search for the next '>', and check it's not in an attribute using the style
	SearchResult closeAngle{};

	bool   isValidClose = false;
	sptr_t returnPosition = -1;

	// Only search forwards
	if (startPosition > endPosition)
	{
		auto temp = endPosition;
		endPosition = startPosition;
		startPosition = temp;
	}

	do
	{
		isValidClose = false;

		closeAngle = FindTextXmlHTMLResult(">", startPosition, endPosition, 0);
		if (closeAngle.success)
		{
			int style = static_cast<int>(DoCommand(SCI_GETSTYLEAT, closeAngle.start));
			// As int as we're not in an attribute (  <TAGNAME attrib="val>ue"> is VALID XML. )
			if (style != SCE_H_DOUBLESTRING && style != SCE_H_SINGLESTRING)
			{
				returnPosition = closeAngle.start;
				isValidClose = true;
			}
			else
			{
				startPosition = closeAngle.end;
			}
		}

	} while (closeAngle.success && isValidClose == false);

	return returnPosition;
}

SearchResult CEditorCtrl::FindCloseXmlHTMLTag(const std::string& tagName, sptr_t start, sptr_t end)
{
	std::string search("</");
	search.append(tagName);
	SearchResult closeTagFound = { 0 };
	closeTagFound.success = false;
	SearchResult result{};
	int        nextChar = 0;
	sptr_t     styleAt = 0;
	auto       searchStart = start;
	auto       searchEnd = end;
	bool       forwardSearch = (start < end);
	bool       validCloseTag = false;
	do
	{
		validCloseTag = false;
		result = FindTextXmlHTMLResult(search.c_str(), searchStart, searchEnd, 0);
		if (result.success)
		{
			nextChar = static_cast<int>(DoCommand(SCI_GETCHARAT, result.end));
			styleAt = DoCommand(SCI_GETSTYLEAT, result.start);

			// Setup the parameters for the next search, if there is one.
			if (forwardSearch)
			{
				searchStart = result.end + 1;
			}
			else
			{
				searchStart = result.start - 1;
			}

			if (styleAt != SCE_H_CDATA && styleAt != SCE_H_SINGLESTRING && styleAt != SCE_H_DOUBLESTRING) // If what we found was in CDATA section, it's not a valid tag.
			{
				// Common case - '>' follows the tag name directly
				if (nextChar == '>')
				{
					validCloseTag = true;
					closeTagFound.start = result.start;
					closeTagFound.end = result.end;
					closeTagFound.success = true;
				}
				else if (AppUtils::IsXMLWhitespace(nextChar)) // Otherwise, if it's whitespace, then allow whitespace until a '>' - any other character is invalid.
				{
					auto whitespacePoint = result.end;
					do
					{
						++whitespacePoint;
						nextChar = static_cast<int>(DoCommand(SCI_GETCHARAT, whitespacePoint));

					} while (AppUtils::IsXMLWhitespace(nextChar));

					if (nextChar == '>')
					{
						validCloseTag = true;
						closeTagFound.start = result.start;
						closeTagFound.end = whitespacePoint;
						closeTagFound.success = true;
					}
				}
			}
		}

	} while (result.success && !validCloseTag);

	return closeTagFound;
}

std::vector<std::pair<sptr_t, sptr_t>> CEditorCtrl::GetAttributesPos(sptr_t start, sptr_t end)
{
	std::vector<std::pair<sptr_t, sptr_t>> attributes;

	auto          bufLen = end - start + 1;
	auto          bufferText = std::make_unique<char[]>(bufLen + 1);
	Sci_TextRange tr{};
	tr.chrg.cpMin = static_cast<Sci_PositionCR>(start);
	tr.chrg.cpMax = static_cast<Sci_PositionCR>(end);
	tr.lpstrText = bufferText.get();
	DoCommand(SCI_GETTEXTRANGE, 0, reinterpret_cast<LPARAM>(&tr));

	enum class AttrStates
	{
		Attr_Invalid,
		Attr_Key,
		Attr_Pre_Assign,
		Attr_Assign,
		Attr_String,
		Attr_Value,
		Attr_Valid
	} state = AttrStates::Attr_Invalid;

	sptr_t startPos = -1;
	sptr_t oneMoreChar = 1;
	sptr_t i = 0;
	for (; i < bufLen; i++)
	{
		switch (bufferText[i])
		{
		case ' ':
		case '\t':
		case '\n':
		case '\r':
		{
			if (state == AttrStates::Attr_Key)
				state = AttrStates::Attr_Pre_Assign;
			else if (state == AttrStates::Attr_Value)
			{
				state = AttrStates::Attr_Valid;
				oneMoreChar = 0;
			}
		}
		break;

		case '=':
		{
			if (state == AttrStates::Attr_Key || state == AttrStates::Attr_Pre_Assign)
				state = AttrStates::Attr_Assign;
			else if (state == AttrStates::Attr_Assign || state == AttrStates::Attr_Value)
				state = AttrStates::Attr_Invalid;
		}
		break;

		case '"':
		{
			if (state == AttrStates::Attr_String)
			{
				state = AttrStates::Attr_Valid;
				oneMoreChar = 1;
			}
			else if (state == AttrStates::Attr_Key || state == AttrStates::Attr_Pre_Assign || state == AttrStates::Attr_Value)
				state = AttrStates::Attr_Invalid;
			else if (state == AttrStates::Attr_Assign)
				state = AttrStates::Attr_String;
		}
		break;

		default:
		{
			if (state == AttrStates::Attr_Invalid)
			{
				state = AttrStates::Attr_Key;
				startPos = i;
			}
			else if (state == AttrStates::Attr_Pre_Assign)
				state = AttrStates::Attr_Invalid;
			else if (state == AttrStates::Attr_Assign)
				state = AttrStates::Attr_Value;
		}
		}

		if (state == AttrStates::Attr_Valid)
		{
			attributes.push_back(std::pair<sptr_t, sptr_t>(start + startPos, start + i + oneMoreChar));
			state = AttrStates::Attr_Invalid;
		}
	}
	if (state == AttrStates::Attr_Value)
		attributes.push_back(std::pair<sptr_t, sptr_t>(start + startPos, start + i - 1));

	return attributes;
}

bool CEditorCtrl::GetXmlHtmlTagsPosition(XmlHtmlTagsPosition& tagPositions)
{
	bool       tagFound = false;
	auto       caret = DoCommand(SCI_GETCURRENTPOS);
	auto       searchStartPoint = caret;
	sptr_t     styleAt = 0;
	SearchResult openFound{};

	// Search back for the previous open angle bracket.
	// Keep looking whilst the angle bracket found is inside an XML attribute
	do
	{
		openFound = FindTextXmlHTMLResult("<", searchStartPoint, 0, 0);
		styleAt = DoCommand(SCI_GETSTYLEAT, openFound.start);
		searchStartPoint = openFound.start - 1;
	} while (openFound.success && (styleAt == SCE_H_DOUBLESTRING || styleAt == SCE_H_SINGLESTRING) && searchStartPoint > 0);

	if (openFound.success && styleAt != SCE_H_CDATA)
	{
		// Found the "<" before the caret, now check there isn't a > between that position and the caret.
		SearchResult closeFound{};
		searchStartPoint = openFound.start;
		do
		{
			closeFound = FindTextXmlHTMLResult(">", searchStartPoint, caret, 0);
			styleAt = DoCommand(SCI_GETSTYLEAT, closeFound.start);
			searchStartPoint = closeFound.end;
		} while (closeFound.success && (styleAt == SCE_H_DOUBLESTRING || styleAt == SCE_H_SINGLESTRING) && searchStartPoint <= caret);

		if (!closeFound.success)
		{
			// We're in a tag (either a start tag or an end tag)
			auto nextChar = DoCommand(SCI_GETCHARAT, openFound.start + 1);

			/////////////////////////////////////////////////////////////////////////
			// CURSOR IN CLOSE TAG
			/////////////////////////////////////////////////////////////////////////
			if ('/' == nextChar)
			{
				tagPositions.tagCloseStart = openFound.start;
				auto docLength = DoCommand(SCI_GETLENGTH);
				auto endCloseTag = FindTextXmlHTMLResult(">", caret, docLength, 0);
				if (endCloseTag.success)
				{
					tagPositions.tagCloseEnd = endCloseTag.end;
				}
				// Now find the tagName
				auto position = openFound.start + 2;

				// UTF-8 or ASCII tag name
				std::string tagName;
				nextChar = DoCommand(SCI_GETCHARAT, position);
				// Checking for " or ' is actually wrong here, but it means it works better with invalid XML
				while (position < docLength && !AppUtils::IsXMLWhitespace(static_cast<int>(nextChar)) && nextChar != '/' && nextChar != '>' && nextChar != '\"' && nextChar != '\'')
				{
					tagName.push_back(static_cast<char>(nextChar));
					++position;
					nextChar = DoCommand(SCI_GETCHARAT, position);
				}

				// Now we know where the end of the tag is, and we know what the tag is called
				if (!tagName.empty())
				{
					/* Now we need to find the open tag.  The logic here is that we search for "<TAGNAME",
					* then check the next character - if it's one of '>', ' ', '\"' then we know we've found
					* a relevant tag.
					* We then need to check if either
					*    a) this tag is a self-closed tag - e.g. <TAGNAME attrib="value" />
					* or b) this tag has another closing tag after it and before our closing tag
					*       e.g.  <TAGNAME attrib="value">some text</TAGNAME></TAGNA|ME>
					*             (cursor represented by |)
					* If it's either of the above, then we continue searching, but only up to the
					* the point of the last find. (So in the (b) example above, we'd only search backwards
					* from the first "<TAGNAME...", as we know there's a close tag for the opened tag.

					* NOTE::  NEED TO CHECK THE ROTTEN CASE: ***********************************************************
					* <TAGNAME attrib="value"><TAGNAME>something</TAGNAME></TAGNAME></TAGNA|ME>
					* Maybe count all closing tags between start point and start of our end tag.???
					*/
					auto       currentEndPoint = tagPositions.tagCloseStart;
					auto       openTagsRemaining = 1;
					SearchResult nextOpenTag{};
					do
					{
						nextOpenTag = FindOpenXmlHTMLTag(tagName, currentEndPoint, 0);
						if (nextOpenTag.success)
						{
							--openTagsRemaining;
							// Open tag found
							// Now we need to check how many close tags there are between the open tag we just found,
							// and our close tag
							// eg. (Cursor == | )
							// <TAGNAME attrib="value"><TAGNAME>something</TAGNAME></TAGNAME></TAGNA|ME>
							//                         ^^^^^^^^ we've found this guy
							//                                           ^^^^^^^^^^ ^^^^^^^^ Now we need to count these fellas
							SearchResult inBetweenCloseTag{};
							auto       currentStartPosition = nextOpenTag.end;
							auto       closeTagsFound = 0;
							bool       forwardSearch = (currentStartPosition < currentEndPoint);

							do
							{
								inBetweenCloseTag = FindCloseXmlHTMLTag(tagName, currentStartPosition, currentEndPoint);

								if (inBetweenCloseTag.success)
								{
									++closeTagsFound;
									if (forwardSearch)
									{
										currentStartPosition = inBetweenCloseTag.end;
									}
									else
									{
										currentStartPosition = inBetweenCloseTag.start - 1;
									}
								}

							} while (inBetweenCloseTag.success);

							// If we didn't find any close tags between the open and our close,
							// and there's no open tags remaining to find
							// then the open we found was the right one, and we can return it
							if (0 == closeTagsFound && 0 == openTagsRemaining)
							{
								tagPositions.tagOpenStart = nextOpenTag.start;
								tagPositions.tagOpenEnd = nextOpenTag.end + 1;
								tagPositions.tagNameEnd = nextOpenTag.start + static_cast<sptr_t>(tagName.size()) + 1; /* + 1 to account for '<' */
								tagFound = true;
							}
							else
							{
								// Need to find the same number of opening tags, without closing tags etc.
								openTagsRemaining += closeTagsFound;
								currentEndPoint = nextOpenTag.start;
							}
						}
					} while (!tagFound && openTagsRemaining > 0 && nextOpenTag.success);
				}
			}
			else
			{
				/////////////////////////////////////////////////////////////////////////
				// CURSOR IN OPEN TAG
				/////////////////////////////////////////////////////////////////////////
				auto position = openFound.start + 1;
				auto docLength = DoCommand(SCI_GETLENGTH);

				tagPositions.tagOpenStart = openFound.start;

				std::string tagName;
				nextChar = DoCommand(SCI_GETCHARAT, position);
				// Checking for " or ' is actually wrong here, but it means it works better with invalid XML
				while (position < docLength && !AppUtils::IsXMLWhitespace(static_cast<int>(nextChar)) && nextChar != '/' && nextChar != '>' && nextChar != '\"' && nextChar != '\'')
				{
					tagName.push_back(static_cast<char>(nextChar));
					++position;
					nextChar = DoCommand(SCI_GETCHARAT, position);
				}

				// Now we know where the end of the tag is, and we know what the tag is called
				if (!tagName.empty())
				{
					// First we need to check if this is a self-closing tag.
					// If it is, then we can just return this tag to highlight itself.
					tagPositions.tagNameEnd = openFound.start + tagName.size() + 1;
					auto closeAnglePosition = FindCloseXmlHTMLAngle(position, docLength);
					if (-1 != closeAnglePosition)
					{
						tagPositions.tagOpenEnd = closeAnglePosition + 1;
						// If it's a self closing tag
						if (DoCommand(SCI_GETCHARAT, closeAnglePosition - 1) == '/')
						{
							// Set it as found, and mark that there's no close tag
							tagPositions.tagCloseEnd = -1;
							tagPositions.tagCloseStart = -1;
							tagFound = true;
						}
						else
						{
							// It's a normal open tag

							/* Now we need to find the close tag.  The logic here is that we search for "</TAGNAME",
							* then check the next character - if it's '>' or whitespace followed by '>' then we've
							* found a relevant tag.
							* We then need to check if
							* our tag has another opening tag after it and before the closing tag we've found
							*       e.g.  <TA|GNAME><TAGNAME attrib="value">some text</TAGNAME></TAGNAME>
							*             (cursor represented by |)
							*/
							auto       currentStartPosition = tagPositions.tagOpenEnd;
							auto       closeTagsRemaining = 1;
							SearchResult nextCloseTag{};
							do
							{
								nextCloseTag = FindCloseXmlHTMLTag(tagName, currentStartPosition, docLength);
								if (nextCloseTag.success)
								{
									--closeTagsRemaining;
									// Open tag found
									// Now we need to check how many close tags there are between the open tag we just found,
									// and our close tag
									// eg. (Cursor == | )
									// <TAGNAM|E attrib="value"><TAGNAME>something</TAGNAME></TAGNAME></TAGNAME>
									//                                            ^^^^^^^^ we've found this guy
									//                         ^^^^^^^^^ Now we need to find this fella
									SearchResult inBetweenOpenTag{};
									auto       currentEndPosition = nextCloseTag.start;
									sptr_t     openTagsFound = 0;

									do
									{
										inBetweenOpenTag = FindOpenXmlHTMLTag(tagName, currentStartPosition, currentEndPosition);

										if (inBetweenOpenTag.success)
										{
											++openTagsFound;
											currentStartPosition = inBetweenOpenTag.end;
										}

									} while (inBetweenOpenTag.success);

									// If we didn't find any open tags between our open and the close,
									// and there's no close tags remaining to find
									// then the close we found was the right one, and we can return it
									if (0 == openTagsFound && 0 == closeTagsRemaining)
									{
										tagPositions.tagCloseStart = nextCloseTag.start;
										tagPositions.tagCloseEnd = nextCloseTag.end + 1;
										tagFound = true;
									}
									else
									{
										// Need to find the same number of closing tags, without opening tags etc.
										closeTagsRemaining += static_cast<int>(openTagsFound);
										currentStartPosition = nextCloseTag.end;
									}
								}
							} while (!tagFound && closeTagsRemaining > 0 && nextCloseTag.success);
						} // end if (selfclosingtag)... else {
					}     // end if (-1 != closeAngle)  {

				} // end if !tagName.empty()
			}     // end open tag test
		}
	}
	return tagFound;
}

void CEditorCtrl::DoXMLHTMLTagsHightlight()
{
	// basically the same as MatchBraces(), but much more complicated since
	// finding xml tags is harder than just finding braces...

	sptr_t startFilePosition = 0;
	sptr_t endFilePosition = DoCommand(SCI_GETLENGTH);
	DoCommand(SCI_SETINDICATORCURRENT, INDIC_TAGMATCH);
	DoCommand(SCI_INDICATORCLEARRANGE, startFilePosition, endFilePosition - startFilePosition);
	DoCommand(SCI_SETINDICATORCURRENT, INDIC_TAGATTR);
	DoCommand(SCI_INDICATORCLEARRANGE, startFilePosition, endFilePosition - startFilePosition);

	// Get the original targets and search options to restore after tag matching operation
	auto originalStartPos = DoCommand(SCI_GETTARGETSTART);
	auto originalEndPos = DoCommand(SCI_GETTARGETEND);
	auto originalSearchFlags = DoCommand(SCI_GETSEARCHFLAGS);

	XmlHtmlTagsPosition tagPositions = { 0 };

	// Detect if it's a xml/html tag
	if (GetXmlHtmlTagsPosition(tagPositions))
	{
		DoCommand(SCI_SETINDICATORCURRENT, INDIC_TAGMATCH);
		int openTagTailLen = 2;

		// Coloring the close tag first
		if ((tagPositions.tagCloseStart != -1) && (tagPositions.tagCloseEnd != -1))
		{
			DoCommand(SCI_INDICATORFILLRANGE, tagPositions.tagCloseStart, tagPositions.tagCloseEnd - tagPositions.tagCloseStart);
			// tag close is present, so it's not single tag
			openTagTailLen = 1;
		}

		// Coloring the open tag
		DoCommand(SCI_INDICATORFILLRANGE, tagPositions.tagOpenStart, tagPositions.tagNameEnd - tagPositions.tagOpenStart);
		DoCommand(SCI_INDICATORFILLRANGE, tagPositions.tagOpenEnd - openTagTailLen, openTagTailLen);

		// Coloring its attributes
		/*auto attributes = GetAttributesPos(tagPositions.tagNameEnd, tagPositions.tagOpenEnd - openTagTailLen);
		DoCommand(SCI_SETINDICATORCURRENT, INDIC_TAGATTR);
		for (const auto& iter : attributes)
		{
			DoCommand(SCI_INDICATORFILLRANGE, iter.first, iter.second - iter.first);
		}*/

		// Coloring indent guide line position
		if (DoCommand(SCI_GETINDENTATIONGUIDES) != 0)
		{
			auto columnAtCaret = DoCommand(SCI_GETCOLUMN, tagPositions.tagOpenStart);
			auto columnOpposite = DoCommand(SCI_GETCOLUMN, tagPositions.tagCloseStart);

			auto lineAtCaret = DoCommand(SCI_LINEFROMPOSITION, tagPositions.tagOpenStart);
			auto lineOpposite = DoCommand(SCI_LINEFROMPOSITION, tagPositions.tagCloseStart);

			if (tagPositions.tagCloseStart != -1 && lineAtCaret != lineOpposite)
			{
				DoCommand(SCI_BRACEHIGHLIGHT, tagPositions.tagOpenStart, tagPositions.tagCloseEnd - 1);
				DoCommand(SCI_SETHIGHLIGHTGUIDE, (columnAtCaret < columnOpposite) ? columnAtCaret : columnOpposite);
			}
		}
	}

	// restore the original targets and search options to avoid the conflict with search/replace function
	DoCommand(SCI_SETTARGETSTART, originalStartPos);
	DoCommand(SCI_SETTARGETEND, originalEndPos);
	DoCommand(SCI_SETSEARCHFLAGS, originalSearchFlags);
}

int CEditorCtrl::FindNextMatchWordPostion(const CString& strSearhWord, int lStartSearchPos, int nSearchFlag)
{
	CT2A stUTF8(strSearhWord, TF_UTF8);
	LPCTSTR szUTF8 = (LPCTSTR)stUTF8.m_psz;
	int lPos = lStartSearchPos;
	Sci_TextToFind tf;
	tf.lpstrText = (const char*)szUTF8;
	tf.chrg.cpMin = lPos;
	tf.chrg.cpMax = (Sci_PositionCR)DoCommand(SCI_GETLENGTH);
	lPos = (int)DoCommand(SCI_FINDTEXT, nSearchFlag, sptr_t(&tf));
	return lPos;
}

int CEditorCtrl::FindPreviousMatchWordPostion(const CString& strSearhWord, int lStartSearchPos, int lMinSel, int nSearchFlag)
{
	CT2A stUTF8(strSearhWord, TF_UTF8);
	LPCTSTR szUTF8 = (LPCTSTR)stUTF8.m_psz;
	int lPos = lStartSearchPos;
	Sci_TextToFind tf;
	tf.lpstrText = (const char*)szUTF8;
	if (lMinSel >= 0)
		tf.chrg.cpMin = lMinSel;
	else
		tf.chrg.cpMin = lPos - 1;
	tf.chrg.cpMax = 0;
	lPos = (int)DoCommand(SCI_FINDTEXT, nSearchFlag, sptr_t(&tf));
	return lPos;
}

BOOL CEditorCtrl::SearchForward(const CString& strText)
{
	if (strText.IsEmpty())
	{
		return FALSE;
	}

	CT2A stUTF8(strText, TF_UTF8);
	LPCTSTR szUTF8 = (LPCTSTR)stUTF8.m_psz;

	int lPos = GetCurrentPosition();
	Sci_TextToFind tf;
	tf.lpstrText = (const char*)szUTF8;
	tf.chrg.cpMin = lPos;
	tf.chrg.cpMax = (Sci_PositionCR)DoCommand(SCI_GETLENGTH);
	lPos = (int)DoCommand(SCI_FINDTEXT, m_nSearchflags, sptr_t(&tf));
	if (lPos >= 0)
	{
		GotoPosition(lPos);
		SetSelectionTextColor(BasicColors::yellow, 90);
		DoCommand(SCI_SETSEL, tf.chrgText.cpMin, tf.chrgText.cpMax);
		SetLineCenterKeepView(GetCurrentLine());
		return TRUE;
	}
	return FALSE;
}

BOOL CEditorCtrl::SearchBackward(const CString& strText)
{
	if (strText.IsEmpty())
		return FALSE;

	CT2A stUTF8(strText, TF_UTF8);
	LPCTSTR szUTF8 = (LPCTSTR)stUTF8.m_psz;

	int lPos = GetCurrentPosition();
	int lMinSel = GetSelectionStartPosition();
	Sci_TextToFind tf;
	tf.lpstrText = (const char*)szUTF8;
	if (lMinSel >= 0)
		tf.chrg.cpMin = lMinSel;
	else
		tf.chrg.cpMin = lPos - 1;
	tf.chrg.cpMax = 0;
	lPos = static_cast<int>(DoCommand(SCI_FINDTEXT, m_nSearchflags, sptr_t(&tf)));
	if (lPos >= 0)
	{
		GotoPosition(lPos);
		SetSelectionTextColor(BasicColors::yellow, 90);
		DoCommand(SCI_SETSEL, tf.chrgText.cpMin, tf.chrgText.cpMax);
		SetLineCenterBackwardDisplay(GetCurrentLine());
		return TRUE;
	}
	return FALSE;
}

void CEditorCtrl::SetDisplayLinenumbers(BOOL bFlag)
{
	m_bLinenumbers = bFlag;
	if (!bFlag) // if display is turned off we set margin 0 to 0
	{
		DoCommand(SCI_SETMARGINWIDTHN, 0, 0);
	}
	else // if display is turned on we set margin 0 to the calculated width
	{
		int nLineOnScreen = static_cast<int>(DoCommand(SCI_LINESONSCREEN));
		if (nLineOnScreen)
		{
			DoCommand(SCI_SETMARGINWIDTHN, 0, GetLineNumberWidth(nLineOnScreen));
		}
	}
}

void CEditorCtrl::SetDisplaySelection(BOOL bFlag)
{
	m_bSelection = bFlag;
	if (bFlag)
		DoCommand(SCI_SETMARGINWIDTHN, 1, VINATEXT_MARGINWIDTH);
	else
		DoCommand(SCI_SETMARGINWIDTHN, 1, 0);
}

void CEditorCtrl::SetDisplayFolding(BOOL bFlag)
{
	m_bFolding = bFlag;
	if (bFlag)
		DoCommand(SCI_SETMARGINWIDTHN, 2, VINATEXT_MARGINWIDTH);
	else
		DoCommand(SCI_SETMARGINWIDTHN, 2, 0);
}

int CEditorCtrl::GetCurrentStyle()
{
	int lPos = (int)DoCommand(SCI_GETCURRENTPOS, 0, 0);
	return (int)DoCommand(SCI_GETSTYLEAT, lPos, 0);
}

int CEditorCtrl::GetCurrentLineFoldinglevel(int lLine)
{
	int levelFolding = (DoCommand(SCI_GETFOLDLEVEL, lLine, 0)) & SC_FOLDLEVELNUMBERMASK;
	return levelFolding - 1024;
}

BOOL CEditorCtrl::IsLineHasFoldingLevel(int lLine)
{
	if (DoCommand(SCI_GETFOLDLEVEL, lLine) & SC_FOLDLEVELHEADERFLAG)
	{
		return TRUE;
	}
	return FALSE;
}

BOOL CEditorCtrl::IsLineExpanded(int lLine)
{
	return static_cast<BOOL>(DoCommand(SCI_GETFOLDEXPANDED, lLine));
}

void CEditorCtrl::ExpandFoldedLine(int lPosition)
{
	int nLine = (int)DoCommand(SCI_LINEFROMPOSITION, lPosition, 0);
	if (GetLineEndPosition(nLine) == lPosition && !IsLineExpanded(nLine))
	{
		DoCommand(SCI_FOLDLINE, nLine, SC_FOLDACTION_EXPAND);
	}
}

void CEditorCtrl::DoToggleFolding(int lPosition)
{
	int nLine = (int)DoCommand(SCI_LINEFROMPOSITION, lPosition, 0);
	if (!(DoCommand(SCI_GETFOLDLEVEL, nLine) & SC_FOLDLEVELHEADERFLAG)) return;
	DoCommand(SCI_FOLDLINE, nLine, SC_FOLDACTION_TOGGLE);
	KeepCaretVisible();
}

void CEditorCtrl::GotoLine(int lLine)
{
	if (lLine < 0) return;

	EnsureLineVisible(lLine - 1);
	DoCommand(SCI_GOTOLINE, lLine - 1, 0);
	SetLineCenterDisplay(GetCurrentLine());
}

void CEditorCtrl::SetScrollCaret()
{
	DoCommand(SCI_SCROLLCARET);
}

void CEditorCtrl::SetLineCenterDisplay(int lLine)
{
	if (lLine < 0) return;
	int linesOnScreen = GetLineOnScreen();
	linesOnScreen = linesOnScreen - 2;
	int start = lLine - (linesOnScreen / 2);
	if (start < 0)
	{
		start = 0;
	}
	SetFirstVisibleLine(start);
}

void CEditorCtrl::SetLineCenterKeepView(int lLine)
{
	if (lLine < 0) return;
	int linesOnScreen = GetLineOnScreen();
	int nFisrtLinevisible = GetFirstVisibleLine();
	int lastLineVisible = nFisrtLinevisible + linesOnScreen;
	if (lastLineVisible <= lLine || nFisrtLinevisible == 0)
	{
		linesOnScreen = linesOnScreen - 2;
		int start = lLine - (linesOnScreen / 2);
		if (start < 0)
		{
			start = 0;
		}
		SetFirstVisibleLine(start);
	}
}

void CEditorCtrl::UpdateMainSelectionInCurrentView()
{
	int nFisrtLinevisible = GetFirstVisibleLine();
	for (int nsel = 0; nsel < GetSelectionNumber(); ++nsel)
	{
		int nLineSel = GetLineFromSelection(nsel);
		if (nFisrtLinevisible + GetLineOnScreen() / 2 < nLineSel)
		{
			DoCommand(SCI_SETMAINSELECTION, nsel);
			break;
		}
	}
}

int CEditorCtrl::GetLineOnScreen()
{
	return (int)DoCommand(SCI_LINESONSCREEN);
}

void CEditorCtrl::SetLineCenterBackwardDisplay(int lLine)
{
	if (lLine < 0) return;
	int linesOnScreen = GetLineOnScreen();
	int firstLineVisible = GetFirstVisibleLine();
	if (firstLineVisible + 1 >= lLine)
	{
		linesOnScreen = linesOnScreen - 2;
		int start = lLine - (linesOnScreen / 2);
		SetFirstVisibleLine(start);
	}
}

namespace // File IO
{
	wchar_t WideCharSwap(wchar_t nValue)
	{
		return (((nValue >> 8)) | (nValue << 8));
	}

	UINT64 WordSwapBytes(UINT64 nValue)
	{
		return ((nValue & 0xff00ff00ff00ff) << 8) | ((nValue >> 8) & 0xff00ff00ff00ff); // swap BYTESs in WORDs
	}

	UINT32 DwordSwapBytes(UINT32 nValue)
	{
		UINT32 nRet = (nValue << 16) | (nValue >> 16);                     // swap WORDs
		nRet = ((nRet & 0xff00ff) << 8) | ((nRet >> 8) & 0xff00ff); // swap BYTESs in WORDs
		return nRet;
	}

	UINT64 DwordSwapBytes(UINT64 nValue)
	{
		UINT64 nRet = ((nValue & 0xffff0000ffffL) << 16) | ((nValue >> 16) & 0xffff0000ffffL); // swap WORDs in DWORDs
		nRet = ((nRet & 0xff00ff00ff00ff) << 8) | ((nRet >> 8) & 0xff00ff00ff00ff);     // swap BYTESs in WORDs
		return nRet;
	}

	EOLFormat SenseEOLFormat(const char* data, DWORD len)
	{
		for (size_t i = 0; i < len; i++)
		{
			if (data[i] == '\r')
			{
				if (i + 1 < len && data[i + 1] == '\n')
					return EOLFormat::Win_Format;
				else
					return EOLFormat::Mac_Format;
			}
			if (data[i] == '\n')
				return EOLFormat::Unix_Format;
		}
		return EOLFormat::Unknown_Format;
	}

	void CheckForTabs(const char* data, DWORD len, TabSpace& tabSpace)
	{
		if (tabSpace != TabSpace::Tabs)
		{
			for (DWORD i = 0; i < len; ++i)
			{
				if (data[i] == '\t')
				{
					tabSpace = TabSpace::Tabs;
					break;
				}
			}
		}
	}

	int ReadUtf8Buffer(ILoader& loader, bool hasBOM, bool bFirst, DWORD& lenFile, char* data, EOLFormat& eolFormat, TabSpace& tabSpace)
	{
		char* pData = data;
		// Nothing to convert, just pass it to Scintilla
		if (bFirst && hasBOM)
		{
			pData += 3;
			lenFile -= 3;
		}
		if (eolFormat == EOLFormat::Unknown_Format)
			eolFormat = SenseEOLFormat(pData, lenFile);
		if (tabSpace != TabSpace::Tabs)
			CheckForTabs(pData, lenFile, tabSpace);
		const int status = loader.AddData(pData, lenFile);
		if (bFirst && hasBOM)
			lenFile += 3;
		return status;
	}

	int ReadUtf16LeBuffer(ILoader& loader, bool hasBOM, bool bFirst, DWORD& lenFile,
		char* data, char* charBuf, int charBufSize, wchar_t* wideBuf, EOLFormat& eolFormat, TabSpace& tabSpace, bool& bLossy)
	{
		char* pData = data;
		if (bFirst && hasBOM)
		{
			pData += 2;
			lenFile -= 2;
		}
		memcpy(wideBuf, pData, lenFile);
		if (lenFile % 2) bLossy = true; // odd number of bytes: the last byte is not a character
		if (lenFile >= 2 && WideCharToMultiByte(TF_UTF8, WC_ERR_INVALID_CHARS, wideBuf, lenFile / 2, nullptr, 0, nullptr, nullptr) == 0)
			bLossy = true; // unpaired surrogate: shown as U+FFFD
		int charLen = WideCharToMultiByte(TF_UTF8, 0, wideBuf, lenFile / 2, charBuf, charBufSize, nullptr, nullptr);
		if (eolFormat == EOLFormat::Unknown_Format)
			eolFormat = SenseEOLFormat(charBuf, charLen);
		if (tabSpace != TabSpace::Tabs)
			CheckForTabs(charBuf, charLen, tabSpace);
		const int status = loader.AddData(charBuf, charLen);
		if (bFirst && hasBOM)
			lenFile += 2;
		return status;
	}

	int ReadUtf16BeBuffer(ILoader& loader, bool hasBOM, bool bFirst, DWORD& lenFile, char* data, char* charBuf, int charBufSize, wchar_t* wideBuf, EOLFormat& eolFormat, TabSpace& tabSpace, bool& bLossy)
	{
		char* pData = data;
		if (bFirst && hasBOM)
		{
			pData += 2;
			lenFile -= 2;
		}
		memcpy(wideBuf, pData, lenFile);
		// make in place WORD BYTEs swap
		UINT64* pQw = reinterpret_cast<UINT64*>(wideBuf);
		int     nQWords = lenFile / 8;
		for (int nQWord = 0; nQWord < nQWords; nQWord++)
			pQw[nQWord] = WordSwapBytes(pQw[nQWord]);

		wchar_t* pW = reinterpret_cast<wchar_t*>(pQw);
		int      nWords = lenFile / 2;
		for (int nWord = nQWords * 4; nWord < nWords; nWord++)
			pW[nWord] = WideCharSwap(pW[nWord]);

		if (lenFile % 2) bLossy = true; // odd number of bytes: the last byte is not a character
		if (lenFile >= 2 && WideCharToMultiByte(TF_UTF8, WC_ERR_INVALID_CHARS, wideBuf, lenFile / 2, nullptr, 0, nullptr, nullptr) == 0)
			bLossy = true; // unpaired surrogate: shown as U+FFFD
		int charLen = WideCharToMultiByte(TF_UTF8, 0, wideBuf, lenFile / 2, charBuf, charBufSize, nullptr, nullptr);
		if (eolFormat == EOLFormat::Unknown_Format)
			eolFormat = SenseEOLFormat(charBuf, charLen);
		if (tabSpace != TabSpace::Tabs)
			CheckForTabs(charBuf, charLen, tabSpace);
		const int status = loader.AddData(charBuf, charLen);
		if (bFirst && hasBOM)
			lenFile += 2;
		return status;
	}

	void ReadUtf32BeBuffer(DWORD lenFile, char* data)
	{
		UINT64* p64 = reinterpret_cast<UINT64*>(data);
		int     nQWords = lenFile / 8;
		for (int nQWord = 0; nQWord < nQWords; nQWord++)
			p64[nQWord] = DwordSwapBytes(p64[nQWord]);

		UINT32* p32 = reinterpret_cast<UINT32*>(p64);
		int     nDWords = lenFile / 4;
		for (int nDword = nQWords * 2; nDword < nDWords; nDword++)
			p32[nDword] = DwordSwapBytes(p32[nDword]);
	}

	int ReadUtf32LeBuffer(ILoader& loader, bool hasBOM, bool bFirst, DWORD& lenFile, char* data, char* charBuf, int charBufSize, wchar_t* wideBuf, EOLFormat& eolFormat, TabSpace& tabSpace, bool& bLossy)
	{
		char* pData = data;
		if (bFirst && hasBOM)
		{
			pData += 4;
			lenFile -= 4;
		}
		// UTF32 have four bytes per char
		int     nReadChars = lenFile / 4;
		UINT32* p32 = reinterpret_cast<UINT32*>(pData);

		// fill buffer
		wchar_t* pOut = static_cast<wchar_t*>(wideBuf);
		for (int i = 0; i < nReadChars; ++i, ++pOut)
		{
			UINT32 zChar = p32[i];
			if (zChar >= 0x110000 || (zChar >= 0xD800 && zChar <= 0xDFFF))
			{
				*pOut = 0xfffd; // not a Unicode character
				bLossy = true;
			}
			else if (zChar >= 0x10000)
			{
				zChar -= 0x10000;
				pOut[0] = static_cast<wchar_t>(((zChar >> 10) & 0x3ff) | 0xd800); // lead surrogate
				pOut[1] = static_cast<wchar_t>((zChar & 0x3ff) | 0xdc00);         // trail surrogate
				pOut++;
			}
			else
			{
				*pOut = static_cast<wchar_t>(zChar);
			}
		}
		if (lenFile % 4) bLossy = true; // incomplete last character
		// number of UTF-16 units written (supplementary characters take two)
		const int nWide = static_cast<int>(pOut - static_cast<wchar_t*>(wideBuf));
		int charLen = WideCharToMultiByte(TF_UTF8, 0, wideBuf, nWide, charBuf, charBufSize, nullptr, nullptr);
		if (eolFormat == EOLFormat::Unknown_Format)
			eolFormat = SenseEOLFormat(charBuf, charLen);
		if (tabSpace != TabSpace::Tabs)
			CheckForTabs(charBuf, charLen, tabSpace);
		const int status = loader.AddData(charBuf, charLen);
		if (bFirst && hasBOM)
			lenFile += 4;
		return status;
	}

	int ReadEncodingBuffer(ILoader& loader, int encoding, DWORD lenFile, int& incompleteMultiByteChar, char* data, char* charBuf, int charBufSize, wchar_t* wideBuf, EOLFormat& eolFormat, TabSpace& tabSpace, bool& bLossy, bool bLastBlock)
	{
		// For other encodings, ask system if there are any invalid characters; note that it will
		// not correctly know if the last character is cut when there are invalid characters inside the text
		if (lenFile == 0) return SC_STATUS_OK;
		int wideLen = MultiByteToWideChar(encoding, MB_ERR_INVALID_CHARS, data, lenFile, nullptr, 0);
		if (wideLen == 0 && GetLastError() == ERROR_INVALID_FLAGS)
		{
			wideLen = MultiByteToWideChar(encoding, 0, data, lenFile, nullptr, 0); // code page without strict mode
		}
		else if (wideLen == 0 && GetLastError() == ERROR_NO_UNICODE_TRANSLATION)
		{
			// Test without last byte (a character cut by the block boundary)
			if (lenFile > 1 && !bLastBlock)
				wideLen = MultiByteToWideChar(encoding, MB_ERR_INVALID_CHARS, data, lenFile - 1, nullptr, 0);
			if (wideLen == 0)
			{
				// don't have to check that the error is still ERROR_NO_UNICODE_TRANSLATION,
				// since only the length parameter changed

				// TODO: should warn user about incorrect loading due to invalid characters
				// We still load the file, but the system will either strip or replace invalid characters
				// (including the last character, if cut in half)
				wideLen = MultiByteToWideChar(encoding, 0, data, lenFile, nullptr, 0);
				bLossy = true;
			}
			else
			{
				// We found a valid text by removing one byte.
				incompleteMultiByteChar = 1;
			}
		}
		if (wideLen > 0)
		{
			MultiByteToWideChar(encoding, 0, data, lenFile - incompleteMultiByteChar, wideBuf, wideLen);
			int charLen = WideCharToMultiByte(TF_UTF8, 0, wideBuf, wideLen, charBuf, charBufSize, nullptr, nullptr);
			if (eolFormat == EOLFormat::Unknown_Format)
				eolFormat = SenseEOLFormat(charBuf, charLen);
			if (tabSpace != TabSpace::Tabs)
				CheckForTabs(charBuf, charLen, tabSpace);
			return loader.AddData(charBuf, charLen);
		}
		return SC_STATUS_OK;
	}

}  // File IO

void CEditorCtrl::ApplySyntaxLanguage(const Syntax::LanguageDefinition& language, CLanguageDatabase* pDatabase)
{
	m_strLanguageId = Syntax::FromUtf8(language.id);
	SyntaxEngineMgr.ApplyLanguage(*this, language, m_pPreviewLanguage ? m_PreviewContext : SyntaxEngineMgr.CommittedContext());
	if (!pDatabase) return;
	// older features (comment commands, auto complete) read the language database
	const CString strLanguageKey = Syntax::FromUtf8(language.legacyKey.empty() ? language.id : language.legacyKey);
	pDatabase->SetLanguageName(strLanguageKey);
	pDatabase->SetLanguageExtension(language.extensions.empty() ? CString() : Syntax::FromUtf8(language.extensions[0].substr(1)));
	pDatabase->SetLanguageCommentSymbol(Syntax::FromUtf8(language.lineComment));
	pDatabase->SetLanguageCommentStart(Syntax::FromUtf8(language.blockCommentStart));
	pDatabase->SetLanguageCommentEnd(Syntax::FromUtf8(language.blockCommentEnd));
	if (!language.legacyKey.empty())
	{
		LoadExternalSettings(pDatabase);
	}
}

const Syntax::LanguageDefinition* CEditorCtrl::GetSyntaxLanguage() const
{
	return m_strLanguageId.IsEmpty() ? nullptr : SyntaxEngineMgr.FindLanguage(m_strLanguageId);
}

void CEditorCtrl::DetectFileLexer(const CString& strFilePath)
{
	if (!AppSettingMgr.m_bUseLegacySyntaxEngine && SyntaxEngineMgr.IsReady())
	{
		// first line for shebang / <?xml detection (only read when no file name rule decides)
		std::string firstLine;
		std::string reason;
		std::string id = SyntaxEngineMgr.Detect(strFilePath, std::string(), &reason);
		if (id.empty() || id == "plaintext")
		{
			std::string head;
			HANDLE h = ::CreateFile(strFilePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
			if (h != INVALID_HANDLE_VALUE)
			{
				char buffer[512] = {};
				DWORD read = 0;
				if (::ReadFile(h, buffer, sizeof(buffer) - 1, &read, NULL)) head.assign(buffer, read);
				::CloseHandle(h);
			}
			if (head.size() >= 3 && static_cast<unsigned char>(head[0]) == 0xEF && static_cast<unsigned char>(head[1]) == 0xBB) head.erase(0, 3);
			firstLine = head.substr(0, head.find_first_of("\r\n"));
			if (!firstLine.empty()) id = SyntaxEngineMgr.Detect(strFilePath, firstLine, &reason);
		}
		m_strFileExtension = PathUtils::GetFileExtention(strFilePath);
		const Syntax::LanguageDefinition* pLanguage = SyntaxEngineMgr.FindLanguage(id);
		if (pLanguage)
		{
			// keep the legacy key for features that still compare it (auto complete, language-specific indentation)
			m_strLexerName = Syntax::FromUtf8(pLanguage->legacyKey.empty() ? pLanguage->id : pLanguage->legacyKey);
			return;
		}
	}
	CString strFileName = PathUtils::GetFilenameFromPath(strFilePath);
	if (strFileName == _T("CMakeLists.txt"))
	{
		m_strLexerName = _T("cmake");
	}
	else if (strFileName.CompareNoCase(_T("Makefile")) == 0)
	{
		m_strLexerName = _T("makefile");
	}
	else // not special lexers
	{
		m_strFileExtension = PathUtils::GetFileExtention(strFilePath);
		m_strLexerName = GetLexerNameFromExtension(m_strFileExtension);
	}
}

void CEditorCtrl::SetTabSettings(TabSpace ts, int tabWidth)
{
	DoCommand(SCI_SETTABWIDTH, tabWidth < 0 ? SC_DEFAUFT_TAB_WIDTH : tabWidth);
	if (ts == TabSpace::Default)
		DoCommand(SCI_SETUSETABS, 1);
	else
		DoCommand(SCI_SETUSETABS, ts == TabSpace::Tabs ? 1 : 0);
	DoCommand(SCI_SETBACKSPACEUNINDENTS, 1);
	DoCommand(SCI_SETTABINDENTS, 1);
	DoCommand(SCI_SETTABDRAWMODE, 1);
}

namespace
{
	// byte order mark at the start of the data; longer marks first (UTF-32 LE starts like UTF-16 LE)
	int DetectByteOrderMark(const unsigned char* p, DWORD n)
	{
		if (n >= 4 && p[0] == 0xFF && p[1] == 0xFE && p[2] == 0x00 && p[3] == 0x00) return TF_UTF32LE;
		if (n >= 4 && p[0] == 0x00 && p[1] == 0x00 && p[2] == 0xFE && p[3] == 0xFF) return TF_UTF32BE;
		if (n >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF) return TF_UTF8;
		if (n >= 2 && p[0] == 0xFF && p[1] == 0xFE) return TF_UTF16LE;
		if (n >= 2 && p[0] == 0xFE && p[1] == 0xFF) return TF_UTF16BE;
		return TF_INT;
	}

	// true when the bytes are valid in the code page (a character cut at the end of the block is allowed)
	bool DecodesStrictly(UINT codePage, const char* p, DWORD n, bool bLastBlock)
	{
		if (n == 0) return true;
		for (DWORD cut = 0; cut <= 3 && cut < n; ++cut)
		{
			if (cut > 0 && bLastBlock) break;
			::SetLastError(ERROR_SUCCESS);
			if (::MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS, p, static_cast<int>(n - cut), nullptr, 0) > 0) return true;
			if (::GetLastError() == ERROR_INVALID_FLAGS) return true; // no strict mode for this code page: can not verify
		}
		return false;
	}
}

namespace
{
	// a file handle closed when it goes out of scope
	class ScopedFileHandle
	{
	public:
		explicit ScopedFileHandle(HANDLE h) : m_h(h) {}
		~ScopedFileHandle() { if (IsValid()) ::CloseHandle(m_h); }
		ScopedFileHandle(const ScopedFileHandle&) = delete;
		ScopedFileHandle& operator=(const ScopedFileHandle&) = delete;
		bool IsValid() const { return m_h != nullptr && m_h != INVALID_HANDLE_VALUE; }
		operator HANDLE() const { return m_h; }
	private:
		HANDLE m_h;
	};
}

BOOL CEditorCtrl::LoadFile(const CString& strFilePath, int nLoadEncoding, BOOL bCreateIfMissing)
{
	if (!PathFileExists(strFilePath))
	{
		UndoRedoRecordingStart();
		return FALSE;
	}
	auto startMeasureTime = OSUtils::StartBenchmark();

	ScopedFileHandle hFile(CreateFile(strFilePath, GENERIC_READ, FILE_SHARE_DELETE | FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, bCreateIfMissing ? CREATE_NEW : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
	if (!hFile.IsValid())
	{
		m_dwLastLoadError = ::GetLastError();
		return FALSE;
	}
	BY_HANDLE_FILE_INFORMATION fi;
	if (!GetFileInformationByHandle(hFile, &fi))
	{
		m_dwLastLoadError = ::GetLastError();
		return FALSE;
	}
	DetectFileLexer(strFilePath);
	// only the read-only attribute protects a file; hidden and system files can be edited
	m_bIsFileHasROAttribute = (fi.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
	m_strFilePath = strFilePath;
	unsigned __int64 fileSize = static_cast<unsigned __int64>(fi.nFileSizeHigh) << 32 | fi.nFileSizeLow;
	// add more room for Scintilla (usually 1/6 more for editing)
	unsigned __int64 bufferSizeRequested = fileSize + min(1 << 20, fileSize / 6);

	// state of the previous file must not leak into this one (reload uses the same editor)
	m_bHasBOM = false;
	m_bLossyDecode = false;
	m_encodingSaving = TF_INT; // a conversion that was not saved is dropped by loading again
	m_bHasBOMSaving = false;
	m_format = EOLFormat::Unknown_Format;
	m_dwLastLoadError = ERROR_SUCCESS;

	// keep the current document until the new one is complete: a failed load (or reload) restores it
	const uptr_t previousDocument = m_DocumentID;

	DoCommand(SCI_SETSTATUS, SC_STATUS_OK); // reset error status
	DoCommand(SCI_SETDOCPOINTER, 0, 0);
	m_bIsReadOnlyEditor = DoCommand(SCI_GETREADONLY) != 0;
	if (m_bIsReadOnlyEditor)
		DoCommand(SCI_SETREADONLY, false); // we need write access
	DoCommand(SCI_SETUNDOCOLLECTION, 0);
	DoCommand(SCI_CLEARALL);
	DoCommand(SCI_SETCODEPAGE, TF_UTF8); // default codepage is utf-8
	int docOptions = SC_DOCUMENTOPTION_DEFAULT;
	if (AppSettingMgr.m_bCheckFileSizeBeforeOpen && fileSize >= static_cast<unsigned __int64>(AppSettingMgr.m_nLargeFileThresholdMB) * 1024 * 1024)
		m_bLargeFileMode = true;
	if (m_bLargeFileMode)
		docOptions |= SC_DOCUMENTOPTION_STYLES_NONE; // no syntax highlighting: the style bytes are not needed
	if (bufferSizeRequested > INT_MAX)
		docOptions |= SC_DOCUMENTOPTION_TEXT_LARGE | SC_DOCUMENTOPTION_STYLES_NONE;
	m_bStylesDisabled = (docOptions & SC_DOCUMENTOPTION_STYLES_NONE) != 0;
	ILoader* pdocLoad = reinterpret_cast<ILoader*>(DoCommand(SCI_CREATELOADER, static_cast<uptr_t>(bufferSizeRequested), docOptions));
	auto restorePrevious = [&]()
	{
		if (previousDocument) DoCommand(SCI_SETDOCPOINTER, 0, previousDocument);
		DoCommand(SCI_SETUNDOCOLLECTION, 1);
		UndoRedoRecordingStart();
	};
	if (pdocLoad == nullptr)
	{
		m_dwLastLoadError = ERROR_NOT_ENOUGH_MEMORY;
		restorePrevious();
		return FALSE;
	}
	auto& loader = *pdocLoad;

	UndoRedoRecordingStop();

	DWORD lenFile = 0;
	int   incompleteMultiByteChar = 0;
	bool  bFirst = true;
	bool  encodingSet = nLoadEncoding != TF_INT;
	bool  bFailed = false;
	ULONGLONG nTotalRead = 0;
	do
	{
		DWORD nRead = 0;
		if (!ReadFile(hFile, m_data + incompleteMultiByteChar, ReadBlockSize - incompleteMultiByteChar, &nRead, nullptr))
		{
			m_dwLastLoadError = ::GetLastError();
			bFailed = true;
			break;
		}
		nTotalRead += nRead;
		lenFile = nRead + incompleteMultiByteChar;
		incompleteMultiByteChar = 0;
		const bool bLastBlock = lenFile < static_cast<DWORD>(ReadBlockSize);
		const unsigned char* pBytes = reinterpret_cast<const unsigned char*>(m_data);

		if (bFirst)
		{
			const int bomEncoding = DetectByteOrderMark(pBytes, lenFile);
			if (!encodingSet)
			{
				if (bomEncoding != TF_INT)
				{
					// 1. byte order mark
					nLoadEncoding = bomEncoding;
					m_bHasBOM = true;
				}
				else
				{
					nLoadEncoding = TF_INT;
					m_strEncodingName.Empty();
					if (memchr(m_data, 0, lenFile))
					{
						// 2. NUL bytes: UTF-16 without BOM (zero high byte on at least 70 % of the characters), otherwise binary
						size_t nullEven = 0, nullOdd = 0;
						for (DWORD i = 0; i < lenFile; ++i) if (pBytes[i] == 0) ((i & 1) ? nullOdd : nullEven)++;
						const size_t units = lenFile / 2;
						if (lenFile >= 4 && units > 0 && nullOdd * 10 >= units * 7 && nullEven * 20 <= units) nLoadEncoding = TF_UTF16LE;
						else if (lenFile >= 4 && units > 0 && nullEven * 10 >= units * 7 && nullOdd * 20 <= units) nLoadEncoding = TF_UTF16BE;
						else nLoadEncoding = TF_UTF8; // binary content: bytes kept as they are
					}
					else if (DecodesStrictly(CP_UTF8, m_data, lenFile, bLastBlock))
					{
						// 3. valid UTF-8 (ASCII included)
						nLoadEncoding = TF_UTF8;
					}
					else if (AppSettingMgr.m_bEnableAutoDetectCodePage)
					{
						// 4. statistical detection of a legacy encoding, on the first block (the file is not read twice)
						std::unique_ptr<TextFile> pReader = std::make_unique<TextFile>();
						nLoadEncoding = pReader->GuessCodepage(m_data, lenFile, m_strEncodingName);
						if (nLoadEncoding == TF_UTF8 || nLoadEncoding == TF_UTF16LE || nLoadEncoding == TF_UTF16BE || nLoadEncoding == TF_UTF32LE || nLoadEncoding == TF_UTF32BE || nLoadEncoding <= 0)
							nLoadEncoding = CP_ACP; // not UTF-8 (checked above): system code page
					}
					else
					{
						nLoadEncoding = CP_ACP;
					}
					// 5. a legacy code page must decode the data; otherwise keep the bytes unchanged (raw UTF-8 view)
					if (nLoadEncoding != TF_UTF8 && nLoadEncoding != TF_UTF16LE && nLoadEncoding != TF_UTF16BE && nLoadEncoding != TF_UTF32LE && nLoadEncoding != TF_UTF32BE)
					{
						UINT codePage = nLoadEncoding == CP_ACP ? ::GetACP() : static_cast<UINT>(nLoadEncoding);
						if (codePage == CP_UTF8)
						{
							// "ANSI" on a system whose code page is UTF-8: Windows-1252 when it decodes the file exactly
							codePage = 1252;
						}
						if (DecodesStrictly(codePage, m_data, lenFile, bLastBlock))
							nLoadEncoding = static_cast<int>(codePage);
						else
							nLoadEncoding = TF_UTF8;
					}
				}
			}
			else
			{
				// explicit encoding (reload with encoding): skip its byte order mark only
				if (bomEncoding != TF_INT && bomEncoding == nLoadEncoding)
					m_bHasBOM = true;
				nLoadEncoding = EncodingCatalog::ResolveAnsi(nLoadEncoding);
			}
			m_encodingLoading = nLoadEncoding;
		}

		// a UTF-16 surrogate pair cut by the block boundary: keep the lead surrogate for the next block
		DWORD lenUse = lenFile;
		if (!bLastBlock && lenFile >= 2 && (nLoadEncoding == TF_UTF16LE || nLoadEncoding == TF_UTF16BE))
		{
			const unsigned unit = nLoadEncoding == TF_UTF16LE ? (pBytes[lenFile - 2] | (pBytes[lenFile - 1] << 8)) : ((pBytes[lenFile - 2] << 8) | pBytes[lenFile - 1]);
			if (unit >= 0xD800 && unit <= 0xDBFF)
			{
				incompleteMultiByteChar = 2;
				lenUse -= 2;
			}
		}

		int status = SC_STATUS_OK;
		switch (nLoadEncoding)
		{
		case TF_INT:
		case TF_UTF8:
			status = ReadUtf8Buffer(loader, m_bHasBOM, bFirst, lenUse, m_data, m_format, m_tabSpace);
			break;
		case TF_UTF16LE:
			status = ReadUtf16LeBuffer(loader, m_bHasBOM, bFirst, lenUse, m_data, m_charBuf.get(), m_charBufSize, m_wideBuf.get(), m_format, m_tabSpace, m_bLossyDecode);
			break;
		case TF_UTF16BE:
			status = ReadUtf16BeBuffer(loader, m_bHasBOM, bFirst, lenUse, m_data, m_charBuf.get(), m_charBufSize, m_wideBuf.get(), m_format, m_tabSpace, m_bLossyDecode);
			break;
		case TF_UTF32BE:
			ReadUtf32BeBuffer(lenUse, m_data);
			// fall through: the bytes are now little endian
		case TF_UTF32LE:
			status = ReadUtf32LeBuffer(loader, m_bHasBOM, bFirst, lenUse, m_data, m_charBuf.get(), m_charBufSize, m_wideBuf.get(), m_format, m_tabSpace, m_bLossyDecode);
			break;
		default:
			status = ReadEncodingBuffer(loader, nLoadEncoding, lenUse, incompleteMultiByteChar, m_data, m_charBuf.get(), m_charBufSize, m_wideBuf.get(), m_format, m_tabSpace, m_bLossyDecode, bLastBlock);
			break;
		}
		if (status != SC_STATUS_OK)
		{
			m_dwLastLoadError = ERROR_NOT_ENOUGH_MEMORY;
			bFailed = true;
			break;
		}

		if (incompleteMultiByteChar != 0) // copy bytes to next buffer
			memcpy(m_data, m_data + lenFile - incompleteMultiByteChar, incompleteMultiByteChar);

		bFirst = false;
	} while (lenFile == ReadBlockSize);

	if (!bFailed && nTotalRead < fileSize)
	{
		// a read returned less than the file size (file truncated meanwhile, device error): do not show a partial file
		m_dwLastLoadError = ERROR_READ_FAULT;
		bFailed = true;
	}
	if (bFailed)
	{
		pdocLoad->Release();
		restorePrevious();
		Log::Writef(Log::Level::Error, Log::Component::FileIO, _T("%s - %s"), (LPCTSTR)strFilePath, (LPCTSTR)FileIO::ErrorText(m_dwLastLoadError));
		return FALSE;
	}

	if (m_format == EOLFormat::Unknown_Format)
		m_format = EOLFormat::Win_Format;

	uptr_t loadedDoc = reinterpret_cast<sptr_t>(pdocLoad->ConvertToDocument()); // loadedDoc has reference count 1
	DoCommand(SCI_SETDOCPOINTER, 0, loadedDoc); // doc in scratch has reference count 2 (loadedDoc 1, added one)
	if (previousDocument && previousDocument != loadedDoc)
	{
		DoCommand(SCI_RELEASEDOCUMENT, 0, previousDocument); // the reference kept by the previous load (reload)
	}
	DoCommand(SCI_SETUNDOCOLLECTION, 1);
	DoCommand(SCI_EMPTYUNDOBUFFER);
	DoCommand(SCI_SETSAVEPOINT);

	// Now the horizontal scroll bars should only appear if anydisplayed lines exceed the width of the window
	DoCommand(SCI_SETSCROLLWIDTH, 1);

	{
		const LineEndingCounts counts = CountLineEndings();
		if (counts.crlf + counts.lf + counts.cr > 0)
		{
			if (counts.crlf >= counts.lf && counts.crlf >= counts.cr) m_format = EOLFormat::Win_Format;
			else if (counts.lf >= counts.cr) m_format = EOLFormat::Unix_Format;
			else m_format = EOLFormat::Mac_Format;
		}
	}
	switch (m_format)
	{
	case EOLFormat::Win_Format:
		SetEOLFile(SC_EOL_CRLF);
		break;
	case EOLFormat::Unix_Format:
		SetEOLFile(SC_EOL_LF);
		break;
	case EOLFormat::Mac_Format:
		SetEOLFile(SC_EOL_CR);
		break;
	default:
		break;
	}

	if (m_bLossyDecode)
	{
		// some bytes could not be decoded and are shown as U+FFFD: saving would write U+FFFD instead of them
		m_bIsReadOnlyEditor = true;
		Log::Writef(Log::Level::Info, Log::Component::FileIO, _T("%s contains bytes that are not valid in the detected encoding (%d): opened as read-only to protect the file."), (LPCTSTR)strFilePath, m_encodingLoading);
		if (!TemporarySettings.m_bIsReloadByPreviewMode)
		{
			Msg::Show("File.Open.InvalidBytes", { { L"file", strFilePath } });
		}
	}

	if (m_bIsReadOnlyEditor || m_bIsFileHasROAttribute || m_bIsWriteProtected)
	{
		DoCommand(SCI_SETREADONLY, true);
		m_bIsReadOnlyEditor = true;
	}

	m_DocumentID = DoCommand(SCI_GETDOCPOINTER); // save this document ID for release later

	UndoRedoRecordingStart();

	if (!TemporarySettings.m_bIsReloadByPreviewMode && !TemporarySettings.m_bIsReloadDocument)
	{
		CString strMsg = AfxCStringFormat(_T("Opened %s"), (LPCTSTR)strFilePath);
		OSUtils::LogStopBenchmark(Log::Component::FileIO, startMeasureTime, strMsg);
	}
	return TRUE;
}

BOOL CEditorCtrl::CanAddNewLineAtEOF()
{
	int nTextLength = GetTextLength();
	int currentEOL = (int)DoCommand(SCI_GETEOLMODE);
	switch (currentEOL)
	{
		case SC_EOL_CRLF:
		{
			if (nTextLength < 2) return FALSE;
			if (GetCharacterAtPosition(nTextLength - 2) != _T('\r') && GetCharacterAtPosition(nTextLength - 1) != _T('\n'))
				return TRUE;
			break;
		}
		case SC_EOL_CR:
		{
			if (nTextLength < 1) return FALSE;
			if (GetCharacterAtPosition(nTextLength - 1) != _T('\r'))
				return TRUE;
			break;
		}
		case SC_EOL_LF:
		{
			if (nTextLength < 1) return FALSE;
			if (GetCharacterAtPosition(nTextLength - 1) != _T('\n'))
				return TRUE;
			break;
		}
		default:
			break;
	}
	return FALSE;
}

// Encoding actually used for writing: the conversion chosen by the user (Save with encoding) or the encoding the
// file was loaded with. CP_ACP is resolved to the real system code page (UTF-8 when Windows uses UTF-8).
int CEditorCtrl::GetEffectiveSaveEncoding(bool& bBOM) const
{
	int encoding = m_encodingLoading;
	bBOM = m_bHasBOM;
	if (m_encodingSaving != TF_INT)
	{
		encoding = m_encodingSaving;
		bBOM = m_bHasBOMSaving;
	}
	encoding = EncodingCatalog::ResolveAnsi(encoding);
	if (encoding == TF_INT || encoding < 0 || encoding == CP_UTF8) encoding = TF_UTF8;
	return encoding;
}

// Converts the whole document to the bytes of the file. Nothing is written when a character can not be stored:
// the caller gets an explanation instead of a file with '?' or replacement characters.
bool CEditorCtrl::EncodeDocument(std::string& bom, std::string& encoded, const char*& pText, size_t& nText, CString& strError)
{
	bool bBOM = false;
	const int encoding = GetEffectiveSaveEncoding(bBOM);
	const size_t lengthDoc = static_cast<size_t>(DoCommand(SCI_GETLENGTH));
	const char* pDoc = reinterpret_cast<const char*>(DoCommand(SCI_GETCHARACTERPOINTER));
	bom.clear();
	encoded.clear();
	if (encoding == TF_UTF8)
	{
		// the buffer is the file content (invalid bytes loaded from a damaged file are kept as they are)
		if (bBOM) bom = "\xEF\xBB\xBF";
		pText = pDoc;
		nText = lengthDoc;
		return true;
	}
	if (lengthDoc > static_cast<size_t>(INT_MAX))
	{
		strError = _T("The document is too large to be converted to this encoding. Save it as UTF-8.");
		return false;
	}
	std::wstring wide;
	if (lengthDoc > 0)
	{
		const int nWide = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, pDoc, static_cast<int>(lengthDoc), nullptr, 0);
		if (nWide <= 0)
		{
			strError = _T("The document contains bytes that are not valid text (they were kept from the original file). It can only be saved as UTF-8 without losing them.");
			return false;
		}
		wide.resize(nWide);
		::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, pDoc, static_cast<int>(lengthDoc), &wide[0], nWide);
	}
	auto lineOf = [&](size_t nWideIndex) -> int
	{
		// line of a UTF-16 index: count the line breaks before it
		int nLine = 1;
		for (size_t i = 0; i < nWideIndex && i < wide.size(); ++i)
		{
			if (wide[i] == L'\n' || (wide[i] == L'\r' && (i + 1 >= wide.size() || wide[i + 1] != L'\n'))) ++nLine;
		}
		return nLine;
	};
	if (encoding == TF_UTF16LE || encoding == TF_UTF16BE)
	{
		const bool bBigEndian = encoding == TF_UTF16BE;
		if (bBOM) bom = bBigEndian ? std::string("\xFE\xFF", 2) : std::string("\xFF\xFE", 2);
		encoded.resize(wide.size() * 2);
		for (size_t i = 0; i < wide.size(); ++i)
		{
			const unsigned c = wide[i];
			encoded[2 * i] = static_cast<char>(bBigEndian ? (c >> 8) : (c & 0xFF));
			encoded[2 * i + 1] = static_cast<char>(bBigEndian ? (c & 0xFF) : (c >> 8));
		}
	}
	else if (encoding == TF_UTF32LE || encoding == TF_UTF32BE)
	{
		const bool bBigEndian = encoding == TF_UTF32BE;
		if (bBOM) bom = bBigEndian ? std::string("\0\0\xFE\xFF", 4) : std::string("\xFF\xFE\0\0", 4);
		encoded.reserve(wide.size() * 4);
		for (size_t i = 0; i < wide.size(); ++i)
		{
			UINT32 cp = wide[i];
			if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < wide.size() && wide[i + 1] >= 0xDC00 && wide[i + 1] <= 0xDFFF)
			{
				cp = 0x10000 + ((cp - 0xD800) << 10) + (wide[i + 1] - 0xDC00);
				++i;
			}
			const char b[4] = { static_cast<char>(cp & 0xFF), static_cast<char>((cp >> 8) & 0xFF), static_cast<char>((cp >> 16) & 0xFF), static_cast<char>(cp >> 24) };
			if (bBigEndian) { encoded += b[3]; encoded += b[2]; encoded += b[1]; encoded += b[0]; }
			else encoded.append(b, 4);
		}
	}
	else
	{
		// code page: convert, then convert back; any difference is a character the code page can not store
		if (!wide.empty())
		{
			const int nBytes = ::WideCharToMultiByte(encoding, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
			if (nBytes <= 0)
			{
				strError.Format(_T("Windows cannot convert the text to code page %d."), encoding);
				return false;
			}
			encoded.resize(nBytes);
			::WideCharToMultiByte(encoding, 0, wide.data(), static_cast<int>(wide.size()), &encoded[0], nBytes, nullptr, nullptr);
			const int nBack = ::MultiByteToWideChar(encoding, 0, encoded.data(), nBytes, nullptr, 0);
			std::wstring back(nBack > 0 ? nBack : 0, L'\0');
			if (nBack > 0) ::MultiByteToWideChar(encoding, 0, encoded.data(), nBytes, &back[0], nBack);
			if (back != wide)
			{
				size_t i = 0;
				while (i < wide.size() && i < back.size() && wide[i] == back[i]) ++i;
				CString strChar;
				if (i < wide.size()) strChar.Format(_T("U+%04X '%c' on line %d"), static_cast<unsigned>(wide[i]), wide[i], lineOf(i));
				strError.Format(_T("The document contains characters that %s cannot store (first: %s)."), (LPCTSTR)EncodingCatalog::DisplayName(encoding, false), (LPCTSTR)strChar);
				return false;
			}
		}
	}
	pText = encoded.data();
	nText = encoded.size();
	return true;
}

// Writes the document to a file (Save, Save As, Save a Copy, autosave). Does not change the document state.
BOOL CEditorCtrl::WriteDocumentToFile(const CString& strFilePath, CString& strError, DWORD& dwError)
{
	dwError = ERROR_SUCCESS;
	std::string bom, encoded;
	const char* pText = nullptr;
	size_t nText = 0;
	if (!EncodeDocument(bom, encoded, pText, nText, strError))
	{
		strError += _T("\nNothing was written. Use Document > Encoding > Convert to UTF-8, or remove these characters.");
		dwError = ERROR_NO_UNICODE_TRANSLATION;
		return FALSE;
	}
	const FileIO::WriteResult result = FileIO::WriteFileSafely(strFilePath, { { bom.data(), bom.size() }, { pText, nText } });
	if (!result.bOk)
	{
		strError = result.strError;
		dwError = result.dwError;
		return FALSE;
	}
	return TRUE;
}

BOOL CEditorCtrl::SaveFile(const CString& strFilePath)
{
	if (strFilePath.IsEmpty())
		return FALSE;
	auto startMeasureTime = OSUtils::StartBenchmark();
	m_strLastSaveError.Empty();
	m_dwLastSaveError = ERROR_SUCCESS;
	if (!WriteDocumentToFile(strFilePath, m_strLastSaveError, m_dwLastSaveError))
	{
		// the document stays modified and keeps its path; the file on disk is unchanged
		Log::Writef(Log::Level::Error, Log::Component::FileIO, _T("%s - %s"), (LPCTSTR)strFilePath, (LPCTSTR)m_strLastSaveError);
		return FALSE;
	}
	m_strFilePath = strFilePath;
	DetectFileLexer(strFilePath);
	DoCommand(SCI_SETSAVEPOINT);
	if (m_encodingSaving != TF_INT)
	{
		m_encodingLoading = m_encodingSaving;
		m_encodingSaving = TF_INT;
		m_bHasBOM = m_bHasBOMSaving;
		m_bHasBOMSaving = false;
	}
	CString strMsg;
	if (TemporarySettings.m_bIsOpenInAdminMode)
	{
		strMsg = AfxCStringFormat(_T("Saved %s with administrator rights"), (LPCTSTR)strFilePath);
	}
	else
	{
		strMsg = AfxCStringFormat(_T("Saved %s"), (LPCTSTR)strFilePath);
	}
	OSUtils::LogStopBenchmark(Log::Component::FileIO, startMeasureTime, strMsg);
	return TRUE;
}

#if 0
BOOL CEditorCtrl::LoadDataFileToEditor(const CString& szFile, CString& m_strLexerNameNameOut)
{
	if (!PathFileExists(szFile))
	{
		UndoRedoRecordingStart();
		return FALSE;
	}

	auto startMeasureTime = OSUtils::StartBenchmark();
	std::unique_ptr<TextFile> tf_in = std::make_unique<TextFile>();

	m_strFilePath = szFile;

	int nIndex = szFile.ReverseFind('.');
	if (nIndex != -1)
	{
		m_strFileExtension = szFile.Right(szFile.GetLength() - nIndex - 1).Trim();
	}
	else
	{
		m_strFileExtension.Empty();
	}

	m_strLexerName = GetLexerNameFromExtension(m_strFileExtension);
	m_strLexerNameNameOut = m_strLexerName;

	SetEOLFile(SC_EOL_CR);

	CString strEditorText;
	// set user codepage...
	if (AppUtils::GetVinaTextApp()->m_bUseUserCodePage)
	{
		m_encodingLoading = AppUtils::GetVinaTextApp()->m_nUserCodePage;
		m_strEncodingName = AppUtils::GetVinaTextApp()->m_strUserCodePageName;
	}
	else // fake reading, auto detect codepage... 
	{
		long lSize = 0;
		char* bufferFileContent = PathUtils::OpenFileToBuffer(szFile, &lSize);
		m_encodingLoading = tf_in->GuessCodepage(bufferFileContent, lSize, m_strEncodingName);
		if (m_encodingLoading == CP_INVALID)
		{
			m_encodingLoading = CP_ACP; // default to ANSI code page
			m_strEncodingName = _T("ANSI");
		}
		DELETE_POINTER_C(bufferFileContent);
	}
	tf_in->SetCodePage(m_encodingLoading);

	// save original file encoding...
	if (m_encodingLoading != TF_UTF8)
	{
		AppUtils::GetVinaTextApp()->m_UserEncoding = TF_ANSI;
	}
	else if (m_encodingLoading == TF_UTF8)
	{
		AppUtils::GetVinaTextApp()->m_UserEncoding = TF_UTF8;
		m_strEncodingName = _T("UTF-8");
	}
	int result = tf_in->Open(szFile, TF_READ, AppUtils::GetVinaTextApp()->m_UserEncoding);
	if (result < 0)
	{
		TCHAR* errmsg = GetLastErrorString();
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("%s"), errmsg);
		return FALSE;
	}

	// real reading, load file data to editor...
	BOOL bLinuxFileDetectFlag = FALSE;
	TCHAR* lineBuffer = NULL;
	while (1)
	{
		result = tf_in->ReadLine(NULL, &lineBuffer);
		if (result < 0)
		{
			if (result == TF_ERROR) // else TF_EOF
			{
				TCHAR* errmsg = GetLastErrorString();
				Log::Writef(Log::Level::Info, Log::Component::Editor, _T("%s"), errmsg);
			}
			if (bLinuxFileDetectFlag)
			{
				strEditorText = strEditorText.Mid(0, strEditorText.GetLength() - 1);
			}
			break;
		}
		else
		{
			if (sizeof(lineBuffer) > 1 && lineBuffer[_tcslen(lineBuffer) - 1] != '\r')
			{
				bLinuxFileDetectFlag = TRUE;
				strEditorText += lineBuffer;
				strEditorText += EDITOR_NEW_LINE_CR;
			}
			else
			{
				strEditorText += lineBuffer;
			}
		}
	}
	free_block(lineBuffer); lineBuffer = NULL;
	tf_in->Close();

	UndoRedoRecordingStop();
	SetTextToEditor(strEditorText);
	UndoRedoRecordingStart();

	if (!TemporarySettings.m_bIsReloadByPreviewMode)
	{
		CString strMsg = AfxCStringFormat(_T("Opened %s"), szFile);
		OSUtils::LogStopBenchmark(Log::Component::FileIO, startMeasureTime, strMsg);
	}

	DoCommand(SCI_SETSAVEPOINT, 0, 0);

	return TRUE;
}

BOOL CEditorCtrl::SaveEditorDataToFile(const CString& szFile, CString& m_strLexerNameNameOut)
{
	if (szFile.IsEmpty())
	{
		return FALSE;
	}
	m_strFilePath = szFile;

	int nIndex = szFile.ReverseFind('.');
	if (nIndex != -1)
	{
		m_strFileExtension = szFile.Right(szFile.GetLength() - nIndex - 1).Trim();
	}
	else
	{
		m_strFileExtension.Empty();
	}
	m_strLexerName = GetLexerNameFromExtension(m_strFileExtension);
	m_strLexerNameNameOut = m_strLexerName;

	auto startMeasureTime = OSUtils::StartBenchmark();
	std::unique_ptr<TextFile> tf_out = std::make_unique<TextFile>();
	int result = tf_out->Open(szFile, TF_WRITE, AppUtils::GetVinaTextApp()->m_UserEncoding);
	if (result < 0)
	{
		TCHAR* errmsg = GetLastErrorString();
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("%s"), errmsg);
		return FALSE;
	}

	// set codepage...
	if (AppUtils::GetVinaTextApp()->m_bUseUserCodePage)
	{
		m_encodingLoading = AppUtils::GetVinaTextApp()->m_nUserCodePage;
		m_strEncodingName = AppUtils::GetVinaTextApp()->m_strUserCodePageName;
	}
	else
	{
		// use original file encoding...
		if (AppUtils::GetVinaTextApp()->m_UserEncoding == TF_ANSI)
		{
			m_encodingLoading = CP_ACP;
			m_strEncodingName = _T("ANSI");
		}
		else if (AppUtils::GetVinaTextApp()->m_UserEncoding == TF_UTF8)
		{
			m_encodingLoading = TF_UTF8;
			m_strEncodingName = _T("UTF-8");
		}
	}
	tf_out->SetCodePage(m_encodingLoading);

	for (int i = 0; i < GetLineCount(); ++i)
	{
		CString strLine;
		GetTextFromLine(i + 1, strLine);
		result = tf_out->WriteString(NULL, strLine);
		if (result >= 0 && i != GetLineCount() - 1)
		{
			result = tf_out->WriteChar(NULL, '\n');
		}
		if (result < 0)
		{
			if (result == TF_ERROR) // else TF_EOF
			{
				TCHAR* errmsg = GetLastErrorString();
				Log::Writef(Log::Level::Info, Log::Component::Editor, _T("%s"), errmsg);
			}
			break;
		}
	}
	tf_out->Close();

	CString strMsg = AfxCStringFormat(_T("Saved %s"), szFile);
	OSUtils::LogStopBenchmark(Log::Component::FileIO, startMeasureTime, strMsg);

	DoCommand(SCI_SETSAVEPOINT, 0, 0);
	return TRUE;
}
#endif

CString CEditorCtrl::GetLexerNameFromExtension(const CString& szExtension)
{
	int lexerIndex = 0;
	const auto& userArrLangExtensions = AppUtils::GetVinaTextApp()->m_userCustomizeData->GetSyntaxHighlightUserData();
	if (userArrLangExtensions.empty())
	{
		CString extension = EditorLanguageDef::arrLangExtensions[lexerIndex];
		while (!extension.IsEmpty())
		{
			CLexingParser parser(EditorLanguageDef::arrLangExtensions[lexerIndex], _T("|"));
			while (parser.HasMoreTokens())
			{
				if (parser.Next().CompareNoCase(szExtension) == 0)
				{
					return AppUtils::StdToCString(EditorLanguageDef::arrLexerNames[lexerIndex]);
				}
			}
			lexerIndex++;
			extension = EditorLanguageDef::arrLangExtensions[lexerIndex];
		}
	}
	else
	{
		CString extension = userArrLangExtensions[lexerIndex];
		while (!extension.IsEmpty())
		{
			CLexingParser parser(userArrLangExtensions[lexerIndex], _T("|"));
			while (parser.HasMoreTokens())
			{
				if (parser.Next().CompareNoCase(szExtension) == 0)
				{
					return AppUtils::StdToCString(EditorLanguageDef::arrLexerNames[lexerIndex]);
				}
			}
			lexerIndex++;
			extension = userArrLangExtensions[lexerIndex];
		}
	}
	return LEXER_PLAIN_TEXT;
}

void CEditorCtrl::SetFontname(int nStyle, CString szFontname)
{
	char* bufUtf8 = NULL;
	CREATE_BUFFER_FROM_CSTRING(bufUtf8, szFontname);
	if (bufUtf8 != NULL)
	{
		DoCommand(SCI_STYLESETFONT, nStyle, reinterpret_cast<LPARAM>(bufUtf8));
	}
	DELETE_POINTER_CPP_ARRAY(bufUtf8);
}

void CEditorCtrl::SetFontheight(int nStyle, int nHeight)
{
	DoCommand(SCI_STYLESETSIZE, nStyle, (int)nHeight);
}

void CEditorCtrl::SetForeground(int nStyle, COLORREF crForeground)
{
	DoCommand(SCI_STYLESETFORE, nStyle, (int)crForeground);
}

void CEditorCtrl::SetBackground(int nStyle, COLORREF crBackground)
{
	DoCommand(SCI_STYLESETBACK, nStyle, (int)crBackground);
}

void CEditorCtrl::SetBold(int nStyle, BOOL bFlag)
{
	DoCommand(SCI_STYLESETBOLD, nStyle, (int)bFlag);
}

void CEditorCtrl::SetItalic(int nStyle, BOOL bFlag)
{
	DoCommand(SCI_STYLESETITALIC, nStyle, (int)bFlag);
}

void CEditorCtrl::SetUnderline(int nStyle, BOOL bFlag)
{
	DoCommand(SCI_STYLESETUNDERLINE, nStyle, (int)bFlag);
}

BOOL CEditorCtrl::GetOverstrike()
{
	return (BOOL)DoCommand(SCI_GETOVERTYPE, 0, 0);
}

void CEditorCtrl::SetOverstrike(BOOL bOverstrike)
{
	DoCommand(SCI_SETOVERTYPE, bOverstrike, 0);
}

void CEditorCtrl::Refresh()
{
	DoCommand(SCI_COLOURISE, 0, -1);
}

void CEditorCtrl::SetSelectionTextColor(COLORREF color, unsigned int nAlpha)
{
	DoCommand(SCI_SETSELBACK, 1, color);
	DoCommand(SCI_SETSELALPHA, nAlpha);
}

void CEditorCtrl::FindNextBookmark()
{
	int lLine = static_cast<int>(DoCommand(SCI_MARKERNEXT, GetCurrentLine(), 1 << SC_MARKER_BOOKMARK));
	if (lLine >= 0)
	{
		GotoLine(lLine + 1);
	}
}

void CEditorCtrl::FindPreviousBookmark()
{
	int lLine = static_cast<int>(DoCommand(SCI_MARKERPREVIOUS, GetCurrentLine() - 2, 1 << SC_MARKER_BOOKMARK));
	if (lLine >= 0)
	{
		GotoLine(lLine + 1);
	}
}

BOOL CEditorCtrl::AddBookMark(int lLine, const CString& strFileName)
{
	if (lLine < 0 || IsLineHasBookMark(lLine))
	{
		return FALSE;
	}
	DoCommand(SCI_MARKERADD, lLine - 1, SC_MARKER_BOOKMARK);
	Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Added a bookmark at file %s, line %d."), strFileName, lLine);
	return TRUE;
}

BOOL CEditorCtrl::DeleteBookMark(int lLine, const CString& strFileName)
{
	if (lLine < 0)
	{
		return FALSE;
	}
	DoCommand(SCI_MARKERDELETE, lLine - 1, SC_MARKER_BOOKMARK);
	Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Removed a bookmark at file %s, line %d."), strFileName, lLine);
	return TRUE;
}

void CEditorCtrl::DeleteAllBookMark()
{
	DoCommand(SCI_MARKERDELETEALL, SC_MARKER_BOOKMARK);
}

BOOL CEditorCtrl::IsLineHasBookMark(int lLine)
{
	const int nMarker = static_cast<int>(DoCommand(SCI_MARKERGET, lLine - 1));
	if (nMarker & (1 << SC_MARKER_BOOKMARK))
	{
		return TRUE;
	}
	return FALSE;
}

BOOL CEditorCtrl::HasBookmarks()
{
	int lLine = static_cast<int>(DoCommand(SCI_MARKERNEXT, 0, 1 << SC_MARKER_BOOKMARK));
	if (lLine >= 0)
	{
		return TRUE;
	}
	return FALSE;
}

namespace
{
	// Scintilla lengths are UTF-8 byte counts: never pass CString::GetLength() (UTF-16 units) to it.
	std::string SearchTextToUtf8(const CString& strText)
	{
		std::string utf8;
		if (strText.IsEmpty()) return utf8;
		const int nBytes = ::WideCharToMultiByte(CP_UTF8, 0, strText, strText.GetLength(), nullptr, 0, nullptr, nullptr);
		if (nBytes <= 0) return utf8;
		utf8.resize(nBytes);
		::WideCharToMultiByte(CP_UTF8, 0, strText, strText.GetLength(), &utf8[0], nBytes, nullptr, nullptr);
		return utf8;
	}
}

int CEditorCtrl::SearchUtf8InTarget(const std::string& find, int lStart, int lEnd)
{
	DoCommand(SCI_SETTARGETRANGE, lStart, lEnd);
	return static_cast<int>(DoCommand(SCI_SEARCHINTARGET, find.size(), reinterpret_cast<LPARAM>(find.c_str())));
}

int CEditorCtrl::ReplaceTargetUtf8(const std::string& replace)
{
	const UINT nMessage = (m_nSearchflags & SCFIND_REGEXP) ? SCI_REPLACETARGETRE : SCI_REPLACETARGET;
	return static_cast<int>(DoCommand(nMessage, replace.size(), reinterpret_cast<LPARAM>(replace.c_str())));
}

// Replaces every match in [lStart, lEnd]. lEnd is updated to the end of the range after the replacements.
// A zero-length match (regex ^, $, x*) is replaced once and the search goes on one character later, so the
// loop always makes progress through the original text and terminates.
int CEditorCtrl::ReplaceAllInRange(const std::string& find, const std::string& replace, int lStart, int& lEnd, std::vector<int>* pReplacedPositions)
{
	int nCount = 0;
	int lPos = lStart;
	while (lPos <= lEnd)
	{
		const int lFound = SearchUtf8InTarget(find, lPos, lEnd);
		if (lFound < 0 || lFound > lEnd) break; // -1: no more matches, -2: invalid regular expression
		const int lMatchLength = static_cast<int>(DoCommand(SCI_GETTARGETEND)) - lFound;
		const int lReplaced = ReplaceTargetUtf8(replace);
		if (lReplaced < 0) break;
		++nCount;
		if (pReplacedPositions) pReplacedPositions->push_back(lFound);
		lEnd += lReplaced - lMatchLength;
		lPos = lFound + lReplaced;
		if (lMatchLength == 0)
		{
			if (lPos >= lEnd) break;
			lPos = static_cast<int>(DoCommand(SCI_POSITIONAFTER, lPos));
		}
	}
	return nCount;
}

void CEditorCtrl::ReplaceSearchedText(const CString& strText)
{
	if (strText.IsEmpty()) return;
	const std::string replace = SearchTextToUtf8(strText);
	DoCommand(SCI_SETSEARCHFLAGS, m_nSearchflags);
	DoCommand(SCI_TARGETFROMSELECTION, 0, 0);
	ReplaceTargetUtf8(replace);
}

int CEditorCtrl::ReplaceNext(const CString& strSearchWhat, const CString& strReplaceWith)
{
	const std::string find = SearchTextToUtf8(strSearchWhat);
	const std::string replace = SearchTextToUtf8(strReplaceWith);
	if (find.empty()) return -1;
	DoCommand(SCI_SETSEARCHFLAGS, m_nSearchflags);
	int lDocLength = static_cast<int>(DoCommand(SCI_GETTEXTLENGTH));
	// the match at or after the start of the selection, else the first one of the document
	int lFound = SearchUtf8InTarget(find, GetSelectionStartPosition(), lDocLength);
	if (lFound < 0) lFound = SearchUtf8InTarget(find, 0, lDocLength);
	if (lFound < 0) return -1;
	const int lMatchLength = static_cast<int>(DoCommand(SCI_GETTARGETEND)) - lFound;
	const int lReplaced = ReplaceTargetUtf8(replace);
	if (lReplaced < 0) return -1;
	// select the next match (wrapping) so that Replace Next can be repeated
	lDocLength = static_cast<int>(DoCommand(SCI_GETTEXTLENGTH));
	int lNext = lFound + lReplaced;
	if (lMatchLength == 0 && lNext < lDocLength) lNext = static_cast<int>(DoCommand(SCI_POSITIONAFTER, lNext));
	int lNextFound = SearchUtf8InTarget(find, lNext, lDocLength);
	if (lNextFound < 0) lNextFound = SearchUtf8InTarget(find, 0, lDocLength);
	if (lNextFound >= 0)
	{
		const int lNextEnd = static_cast<int>(DoCommand(SCI_GETTARGETEND));
		SetLineCenterKeepView(GetLineFromPosition(lNextFound));
		SetSelectionRange(lNextFound, lNextEnd);
		return lNextFound;
	}
	SetSelectionRange(lFound + lReplaced, lFound + lReplaced);
	return lFound;
}

BOOL CEditorCtrl::ReplaceAllInSelection(const CString& strSearchWhat, const CString& strReplaceWith)
{
	const std::string find = SearchTextToUtf8(strSearchWhat);
	const std::string replace = SearchTextToUtf8(strReplaceWith);
	if (find.empty()) return FALSE;
	DoCommand(SCI_SETSEARCHFLAGS, m_nSearchflags);
	const int lStartSelection = GetSelectionStartPosition();
	int lEndSelection = GetSelectionEndPosition();
	const int nCountReplace = ReplaceAllInRange(find, replace, lStartSelection, lEndSelection, nullptr);
	if (nCountReplace)
	{
		SetSelectionRange(lStartSelection, lEndSelection); // the selection keeps covering the replaced text
		Msg::Show("Editor.Selection.ReplacedCount", { { L"count", static_cast<int>(nCountReplace) } });
		return TRUE;
	}
	return FALSE;
}

BOOL CEditorCtrl::ReplaceAll(const CString& strFilePath, const CString& strSearchWhat, const CString& strReplaceWith, TEXT_RESULT_SEARCH_REPLACE_DATA& ResultSearchData)
{
	const std::string find = SearchTextToUtf8(strSearchWhat);
	const std::string replace = SearchTextToUtf8(strReplaceWith);
	if (find.empty()) return FALSE;
	const int nVisualLine = GetFirstVisibleLine();
	const int nCurrentLine = GetCurrentLine();
	DoCommand(SCI_SETSEARCHFLAGS, m_nSearchflags);
	int lEnd = static_cast<int>(DoCommand(SCI_GETTEXTLENGTH));
	std::vector<int> replacedPositions;
	const int nCountReplace = ReplaceAllInRange(find, replace, 0, lEnd, &replacedPositions);
	// positions stay valid: every later replacement happened after them
	for (const int lPos : replacedPositions)
	{
		SEARCH_DATA_LINE dataLine;
		dataLine._nLineNumber = GetLineFromPosition(lPos) + 1;
		dataLine._nColumnNumber = GetColumnAtPosition(lPos);
		dataLine._nPositionNumber = lPos;
		GetTextFromLine(dataLine._nLineNumber, dataLine._strLine);
		dataLine._strTargetFile = strFilePath;
		ResultSearchData._vecSearchDataLine.push_back(dataLine);
	}
	if (nCountReplace > 0)
	{
		GotoLine(nCurrentLine);
		SetFirstVisibleLine(nVisualLine);
	}
	ResultSearchData._nMatchedWords += nCountReplace;
	ResultSearchData._nLineCounts += GetLineCount();
	return nCountReplace > 0 ? TRUE : FALSE;
}

int CEditorCtrl::SearchTextInRange(const CString& strText, int lStartRange, int lEndRange)
{
	CT2A stUTF8(strText, TF_UTF8);
	LPCTSTR szUTF8 = (LPCTSTR)stUTF8.m_psz;
	DoCommand(SCI_SETTARGETRANGE, lStartRange, lEndRange);
	const char* target = (const char*)(szUTF8);
	int targetLength = static_cast<int>(strlen(target));
	int len = (strText.GetLength() > targetLength) ? strText.GetLength() : targetLength;
	return static_cast<int>(DoCommand(SCI_SEARCHINTARGET, len, reinterpret_cast<LPARAM>(target)));
}

int CEditorCtrl::SearchTextInEditor(const CString& strText)
{
	int startRange = 0;
	int endRange = GetTextLength();
	return SearchTextInRange(strText, startRange, endRange);
}

void CEditorCtrl::GetTextRange(CString& strText, size_t start, size_t end)
{
	auto GetTextFromEditor = [&]() -> char*
	{
		int lLen = (int)DoCommand(SCI_GETLENGTH) + 1;
		if (lLen > 0)
		{
			char* pReturn = new char[lLen + 1];
			if (pReturn != NULL)
			{
				Sci_TextRange tr;
				tr.chrg.cpMin = static_cast<int>(start);
				tr.chrg.cpMax = static_cast<int>(end);
				tr.lpstrText = pReturn;
				DoCommand(SCI_GETTEXTRANGE, 0, reinterpret_cast<LPARAM>(&tr));
				return pReturn;
			}
		}
		return NULL;
	};

	std::unique_ptr<char> szText;
	szText.reset(GetTextFromEditor());
	if (szText != NULL)
	{
		auto uiCodePage = AppUtils::GetCurrentCodePage();
		AppUtils::SetCurrentCodePage(TF_UTF8);
		CString str = AppUtils::ArrayCharToCString(szText.get());
		AppUtils::SetCurrentCodePage(uiCodePage);
		strText = str;
	}
}

void CEditorCtrl::GetTextRange(char* strText, int lStart, int lEnd)
{
	Sci_TextRange tr;
	tr.chrg.cpMin = lStart;
	tr.chrg.cpMax = lEnd;
	tr.lpstrText = strText;
	DoCommand(SCI_GETTEXTRANGE, 0, reinterpret_cast<LPARAM>(&tr));
}

int CEditorCtrl::GetLineCount()
{
	int lineCount = (int)DoCommand(SCI_GETLINECOUNT);
	return lineCount;
}

int CEditorCtrl::GetLineEnd()
{
	int endPos = (int)DoCommand(SCI_GETLENGTH);
	return (int)DoCommand(SCI_LINEFROMPOSITION, endPos);
}

void CEditorCtrl::RemoveIndicatorSpellCheck()
{
	sptr_t startFilePosition = 0;
	sptr_t endFilePosition = DoCommand(SCI_GETLENGTH);
	DoCommand(SCI_SETINDICATORCURRENT, INDIC_SPELL_CHECKER);
	DoCommand(SCI_INDICATORCLEARRANGE, startFilePosition, endFilePosition - startFilePosition);
}

void CEditorCtrl::RemoveIndicatorHightLightRenders()
{
	sptr_t startFilePosition = 0;
	sptr_t endFilePosition = DoCommand(SCI_GETLENGTH);
	DoCommand(SCI_SETINDICATORCURRENT, INDIC_HIGHLIGHT_GENERAL);
	DoCommand(SCI_INDICATORCLEARRANGE, startFilePosition, endFilePosition - startFilePosition);
}

void CEditorCtrl::RemoveEachIndicatorHightLight(sptr_t startPosition, sptr_t endPosition)
{
	DoCommand(SCI_SETINDICATORCURRENT, INDIC_HIGHLIGHT_GENERAL);
	DoCommand(SCI_INDICATORCLEARRANGE, startPosition, endPosition - startPosition);
}

void CEditorCtrl::RemoveAllIndicators()
{
	sptr_t startFilePosition = 0;
	sptr_t endFilePosition = DoCommand(SCI_GETLENGTH);
	DoCommand(SCI_SETINDICATORCURRENT, INDIC_TAGMATCH);
	DoCommand(SCI_INDICATORCLEARRANGE, startFilePosition, endFilePosition - startFilePosition);
	DoCommand(SCI_SETINDICATORCURRENT, INDIC_TAGATTR);
	DoCommand(SCI_INDICATORCLEARRANGE, startFilePosition, endFilePosition - startFilePosition);
	DoCommand(SCI_SETINDICATORCURRENT, INDIC_SPELL_CHECKER);
	DoCommand(SCI_INDICATORCLEARRANGE, startFilePosition, endFilePosition - startFilePosition);
	DoCommand(SCI_SETINDICATORCURRENT, INDIC_HIGHLIGHT_GENERAL);
	DoCommand(SCI_INDICATORCLEARRANGE, startFilePosition, endFilePosition - startFilePosition);
}

void CEditorCtrl::RemoveAnotations()
{
	DoCommand(SCI_ANNOTATIONCLEARALL);
}

void CEditorCtrl::AddIndicators(int startPos, int lengthWord)
{
	DoCommand(SCI_INDICATORFILLRANGE, startPos, lengthWord);
}

int CEditorCtrl::GetTextLength()
{
	int lLength = (int)DoCommand(SCI_GETLENGTH);
	if (lLength > 0)
	{
		return lLength;
	}
	else
	{
		return 0;
	}
}

void CEditorCtrl::EnableTextWrappingMode(BOOL bEnable)
{
	if (bEnable)
		DoCommand(SCI_SETWRAPMODE, SC_WRAP_WORD);
	else
		DoCommand(SCI_SETWRAPMODE, SC_WRAP_NONE);
}

void CEditorCtrl::EnableLongLineChecker(BOOL bEnable)
{
	if (bEnable)
		DoCommand(SCI_SETEDGEMODE, EDGE_LINE);
	else
		DoCommand(SCI_SETEDGEMODE, EDGE_NONE);
}

BOOL CEditorCtrl::IsEditorInWrapMode()
{
	int nMode = (int)DoCommand(SCI_GETWRAPMODE);
	if (nMode > 0)
		return TRUE;
	else
		return FALSE;
}

BOOL CEditorCtrl::IsEditorLongLineCheckerEnable()
{
	int nMode = (int)DoCommand(SCI_GETEDGEMODE);
	if (nMode > 0)
		return TRUE;
	else
		return FALSE;
}

void CEditorCtrl::EnableBidirectionalRightToLeft(BOOL bEnable)
{
	long exStyle = static_cast<long>(::GetWindowLongPtr(this->GetSafeHwnd(), GWL_EXSTYLE));
	exStyle = bEnable ? exStyle | WS_EX_LAYOUTRTL : exStyle & (~WS_EX_LAYOUTRTL);
	::SetWindowLongPtr(this->GetSafeHwnd(), GWL_EXSTYLE, exStyle);
	BOOL bWraped = IsEditorInWrapMode();
	EnableTextWrappingMode(!bWraped);
	EnableTextWrappingMode(bWraped);
}

BOOL CEditorCtrl::GetBidirectionalRightToLeft()
{
	long exStyle = static_cast<long>(::GetWindowLongPtr(this->GetSafeHwnd(), GWL_EXSTYLE));
	return (exStyle & WS_EX_LAYOUTRTL) != 0;
}

int CEditorCtrl::GetLineStartPosition(int lLine)
{
	return (int)DoCommand(SCI_POSITIONFROMLINE, lLine, 0);
}

int CEditorCtrl::GetLineEndPosition(int lLine)
{
	return (int)DoCommand(SCI_GETLINEENDPOSITION, lLine, 0);
}

void CEditorCtrl::SetStartSelection(int lPos)
{
	DoCommand(SCI_SETSELECTIONSTART, lPos, 0);
}

void CEditorCtrl::SetEndSelection(int lPos)
{
	DoCommand(SCI_SETSELECTIONEND, lPos, 0);
}

void CEditorCtrl::SetSelectionRange(int lStartPos, int lEndPos)
{
	DoCommand(SCI_SETSELECTIONSTART, lStartPos, 0);
	DoCommand(SCI_SETSELECTIONEND, lEndPos, 0);
}

void CEditorCtrl::SetModEventMask(int eventMask)
{
	DoCommand(SCI_SETMODEVENTMASK, eventMask, 0);
}

int CEditorCtrl::GetLineLength(int curLine)
{
	return (int)DoCommand(SCI_LINELENGTH, curLine);
}

void CEditorCtrl::EnableDisplayWhiteSpace(BOOL bEnable)
{
	if (bEnable)
		DoCommand(SCI_SETVIEWWS, SCWS_VISIBLEALWAYS);
	else
		DoCommand(SCI_SETVIEWWS, SCWS_INVISIBLE);
}

BOOL CEditorCtrl::GetDisplayWhiteSpace()
{
	int nMode = (int)DoCommand(SCI_GETVIEWWS);
	if (nMode > 0)
		return TRUE;
	else
		return FALSE;
}

void CEditorCtrl::EnableDisplayTabIndentation(BOOL bEnable)
{
	if (bEnable)
		DoCommand(SCI_SETINDENTATIONGUIDES, SC_IV_LOOKBOTH, 0);
	else
		DoCommand(SCI_SETINDENTATIONGUIDES, SC_IV_NONE, 0);
}

BOOL CEditorCtrl::GetDisplayTabIndentation()
{
	int nMode = (int)DoCommand(SCI_GETINDENTATIONGUIDES);
	if (nMode > 0)
		return TRUE;
	else
		return FALSE;
}

void CEditorCtrl::ExpandAllFoldings()
{
	DoCommand(SCI_FOLDALL, SC_FOLDACTION_EXPAND);
}

void CEditorCtrl::CollapseAllFoldings()
{
	DoCommand(SCI_FOLDALL, SC_FOLDACTION_CONTRACT);
	KeepCaretVisible();
}

void CEditorCtrl::ToggleAllFoldings()
{
	DoCommand(SCI_FOLDALL, SC_FOLDACTION_TOGGLE);
	KeepCaretVisible();
}

void CEditorCtrl::EnsureLineVisible(int nLine)
{
	if (nLine >= 0) DoCommand(SCI_ENSUREVISIBLE, nLine);
}

int CEditorCtrl::CaretLine()
{
	return static_cast<int>(DoCommand(SCI_LINEFROMPOSITION, DoCommand(SCI_GETCURRENTPOS)));
}

void CEditorCtrl::KeepCaretVisible()
{
	// a contracted fold can hide the caret line: typing would then change text nobody sees,
	// so the caret moves to the end of the header line of the outermost fold that hides it
	const int nLine = CaretLine();
	if (DoCommand(SCI_GETLINEVISIBLE, nLine)) return;
	int nHeader = nLine;
	for (int nParent = static_cast<int>(DoCommand(SCI_GETFOLDPARENT, nLine)); nParent >= 0;
		nParent = static_cast<int>(DoCommand(SCI_GETFOLDPARENT, nParent)))
	{
		if (!DoCommand(SCI_GETFOLDEXPANDED, nParent)) nHeader = nParent;
	}
	if (nHeader == nLine || !DoCommand(SCI_GETLINEVISIBLE, nHeader)) return; // hidden by Hide Lines, not by a fold
	DoCommand(SCI_GOTOPOS, DoCommand(SCI_GETLINEENDPOSITION, nHeader));
}

void CEditorCtrl::ToggleCurrentFolding()
{
	// the fold of the caret line when it starts one, otherwise the fold the caret is in
	// (Scintilla counts lines from 0: GetCurrentLine() counts from 1 and toggled the line below)
	const int nLine = CaretLine();
	int nHeader = (DoCommand(SCI_GETFOLDLEVEL, nLine) & SC_FOLDLEVELHEADERFLAG)
		? nLine : static_cast<int>(DoCommand(SCI_GETFOLDPARENT, nLine));
	if (nHeader < 0) return; // the caret is outside every fold
	DoCommand(SCI_FOLDLINE, nHeader, SC_FOLDACTION_TOGGLE);
	KeepCaretVisible();
}

BOOL CEditorCtrl::FoldingWithLevel(int nLevel)
{
	// Toggle Level N: when a fold of nesting level N is open, every fold opens and those of level N
	// contract; when all of them are already contracted, every fold opens again
	if (nLevel < 1) return FALSE;
	if (DoCommand(SCI_GETENDSTYLED) < DoCommand(SCI_GETTEXTLENGTH))
	{
		DoCommand(SCI_COLOURISE, 0, -1); // fold levels come from the lexer: the whole text must be styled first
	}
	std::vector<int> headers;
	bool bAnyExpanded = false;
	FoldingLevelStack levelStack;
	const int nLineCount = static_cast<int>(DoCommand(SCI_GETLINECOUNT));
	for (int line = 0; line < nLineCount; ++line)
	{
		const int info = static_cast<int>(DoCommand(SCI_GETFOLDLEVEL, line));
		if (!(info & SC_FOLDLEVELHEADERFLAG)) continue;
		levelStack.push((info & SC_FOLDLEVELNUMBERMASK) - SC_FOLDLEVELBASE);
		if (levelStack.levelCount != nLevel) continue;
		headers.push_back(line);
		if (DoCommand(SCI_GETFOLDEXPANDED, line)) bAnyExpanded = true;
	}
	if (headers.empty())
	{
		Msg::Show("Editor.Folding.NoLevel", { { L"level", nLevel } });
		return FALSE;
	}
	// keep the same text line at the top of the view
	const int nTopLine = static_cast<int>(DoCommand(SCI_DOCLINEFROMVISIBLE, DoCommand(SCI_GETFIRSTVISIBLELINE)));
	ExpandAllFoldings();
	if (bAnyExpanded)
	{
		for (int line : headers) DoCommand(SCI_FOLDLINE, line, SC_FOLDACTION_CONTRACT);
	}
	KeepCaretVisible();
	int nTop = nTopLine;
	for (int nParent = static_cast<int>(DoCommand(SCI_GETFOLDPARENT, nTop)); nParent >= 0 && !DoCommand(SCI_GETLINEVISIBLE, nTop);
		nParent = static_cast<int>(DoCommand(SCI_GETFOLDPARENT, nParent)))
	{
		nTop = nParent;
	}
	DoCommand(SCI_SETFIRSTVISIBLELINE, DoCommand(SCI_VISIBLEFROMDOCLINE, nTop));
	return TRUE;
}

void CEditorCtrl::HideLines(int lLineStart, int lLineEnd)
{
	if (lLineStart < 0 || lLineEnd < 0) return;
	DoCommand(SCI_HIDELINES, lLineStart, lLineEnd);
}

void CEditorCtrl::ShowLines(int lLineStart, int lLineEnd)
{
	if (lLineStart < 0 || lLineEnd < 0) return;
	DoCommand(SCI_SHOWLINES, lLineStart, lLineEnd);
}

void CEditorCtrl::SetReadOnlyEditor(BOOL bEnable)
{
	if (m_bIsFileHasROAttribute && !bEnable)
	{
		if (IDYES == Msg::Show("File.ReadOnly.AllowEditing", { { L"file", m_strFilePath } }))
		{
			// change file system attribute
			SetFileAttributes(m_strFilePath, GetFileAttributes(m_strFilePath) & ~FILE_ATTRIBUTE_READONLY);
			// update editor
			DoCommand(SCI_SETREADONLY, bEnable);
			m_bIsReadOnlyEditor = false;
		}
	}
	else
	{
		DoCommand(SCI_SETREADONLY, bEnable);
		m_bIsReadOnlyEditor = bEnable ? true : false;
	}
}

void CEditorCtrl::SyncReadOnlyWithFile(BOOL bFileReadOnly)
{
	m_bIsFileHasROAttribute = bFileReadOnly ? true : false;
	DoCommand(SCI_SETREADONLY, bFileReadOnly);
	m_bIsReadOnlyEditor = bFileReadOnly ? true : false;
}

BOOL CEditorCtrl::IsReadOnlyEditor()
{
	BOOL bIsROEditor = (BOOL)DoCommand(SCI_GETREADONLY);
	if (bIsROEditor || m_bIsReadOnlyEditor)
	{
		return TRUE;
	}
	return FALSE;
}

CString CEditorCtrl::GetEOLCString()
{
	int currentEOL = (int)DoCommand(SCI_GETEOLMODE);
	switch (currentEOL)
	{
	case SC_EOL_CRLF:
		return _T("\r\n");
	case SC_EOL_CR:
		return _T("\r");
	case SC_EOL_LF:
		return _T("\n");
	default:
		break;
	}
	return _T("\r\n");
}

CString CEditorCtrl::GetEOLName()
{
	int currentEOL = (int)DoCommand(SCI_GETEOLMODE);
	switch (currentEOL)
	{
	case SC_EOL_CRLF:
		return _T("Windows(CRLF)");
	case SC_EOL_CR:
		return _T("MacOS(CR)");
	case SC_EOL_LF:
		return _T("Linux(LF)");
	default:
		break;
	}
	return _T("Window(CRLF)");
}

int CEditorCtrl::GetSelectionNumber()
{
	return (int)DoCommand(SCI_GETSELECTIONS);
}

int CEditorCtrl::GetMainSelection()
{
	return (int)DoCommand(SCI_GETMAINSELECTION);
}

int CEditorCtrl::GetMultiSelectionStart(int nSelectionNumber)
{
	return (int)DoCommand(SCI_GETSELECTIONNSTART, nSelectionNumber);
}

int CEditorCtrl::GetMultiSelectionEnd(int nSelectionNumber)
{
	return (int)DoCommand(SCI_GETSELECTIONNEND, nSelectionNumber);
}

int CEditorCtrl::GetLineFromSelection(int nSelectionNumber)
{
	int nSelStart = (int)DoCommand(SCI_GETSELECTIONNEND, nSelectionNumber);
	int nLineStart = (int)DoCommand(SCI_LINEFROMPOSITION, nSelStart, 0);
	return nLineStart;
}

void CEditorCtrl::SetNextMainSelection()
{
	DoCommand(SCI_ROTATESELECTION);
}

int CEditorCtrl::GetSelectionMode()
{
	return (int)DoCommand(SCI_GETSELECTIONMODE, 0, 0);
}

int CEditorCtrl::GetSelectionNAnchorVirtualSpace(int nSel)
{
	return (int)DoCommand(SCI_GETSELECTIONNANCHORVIRTUALSPACE, nSel);
}

int CEditorCtrl::GetSelectionNCaretVirtualSpace(int nSel)
{
	return (int)DoCommand(SCI_GETSELECTIONNCARETVIRTUALSPACE, nSel);
}

int CEditorCtrl::GetRectangularSelectionAnchor()
{
	return (int)DoCommand(SCI_GETRECTANGULARSELECTIONANCHOR);
}

int CEditorCtrl::GetRectangularSelectionCaret()
{
	return (int)DoCommand(SCI_GETRECTANGULARSELECTIONCARET);
}

int CEditorCtrl::GetRectangularSelectionAnchorVirtualSpace()
{
	return (int)DoCommand(SCI_GETRECTANGULARSELECTIONANCHORVIRTUALSPACE);
}

int CEditorCtrl::GetRectangularSelectionCaretVirtualSpace()
{
	return (int)DoCommand(SCI_GETRECTANGULARSELECTIONCARETVIRTUALSPACE);
}

void CEditorCtrl::SetEOLFile(int eol)
{
	DoCommand(SCI_SETEOLMODE, eol);
}

int CEditorCtrl::GetEditorCodePage()
{
	return (int)DoCommand(SCI_GETCODEPAGE);
}

int CEditorCtrl::GetEncoding()
{
	return m_encodingLoading;
}

void CEditorCtrl::SetSaveEncoding(int encoding, int nBOM)
{
	m_encodingSaving = encoding;
	// UTF-16 / UTF-32 files are written with a byte order mark unless asked otherwise: without it they can not be
	// recognized reliably when they are opened again
	if (nBOM < 0) m_bHasBOMSaving = encoding == TF_UTF16LE || encoding == TF_UTF16BE || encoding == TF_UTF32LE || encoding == TF_UTF32BE;
	else m_bHasBOMSaving = nBOM != 0;
}

void CEditorCtrl::SetEditorCodePage(int codePage)
{
	DoCommand(SCI_SETCODEPAGE, codePage);
}

void CEditorCtrl::SetAnnotationText(const CString& strText, int lLine)
{
	if (strText.IsEmpty())
		return;

	if (lLine < 0) return;

	if (lLine == GetLineCount())
	{
		lLine = lLine - 1;
	}

	CT2A stUTF8(strText, TF_UTF8);
	LPCTSTR szUTF8 = (LPCTSTR)stUTF8.m_psz;

	DoCommand(SCI_ANNOTATIONSETSTYLE, lLine, STYLE_DEFAULT);
	DoCommand(SCI_ANNOTATIONSETTEXT, lLine, reinterpret_cast<LPARAM>(szUTF8));
	DoCommand(SCI_ANNOTATIONSETVISIBLE, ANNOTATION_BOXED, 0);
}

void CEditorCtrl::ClearAllAnnotationText()
{
	DoCommand(SCI_ANNOTATIONCLEARALL);
}

void CEditorCtrl::StartRenderStyleUrl(int lStartStyling, int lLength)
{
	DoCommand(SCI_SETHOTSPOTACTIVEFORE, 1, m_AppThemeColorSet._editorTextColor);
	DoCommand(SCI_SETHOTSPOTACTIVEBACK, 1, AppSettingMgr.m_AppThemeColor);
	DoCommand(SCI_STARTSTYLING, lStartStyling, 2);
	DoCommand(SCI_SETSTYLING, lLength, 2);
}

void CEditorCtrl::EnableShowEOL(BOOL bEnable)
{
	DoCommand(SCI_SETVIEWEOL, bEnable);
}

BOOL CEditorCtrl::GetShowEOL()
{
	return (int)DoCommand(SCI_GETVIEWEOL);
}

// ---------------------------------------------------------------------------------------------------------
// Encoding conversion and line endings (Encoding menu, status bar)

bool CEditorCtrl::CanEncodeAs(int nEncoding, bool bBOM, CString& strError)
{
	const int savedEncoding = m_encodingSaving;
	const bool savedBOM = m_bHasBOMSaving;
	m_encodingSaving = nEncoding;
	m_bHasBOMSaving = bBOM;
	std::string bom, encoded;
	const char* pText = nullptr;
	size_t nText = 0;
	const bool bOk = EncodeDocument(bom, encoded, pText, nText, strError);
	m_encodingSaving = savedEncoding;
	m_bHasBOMSaving = savedBOM;
	return bOk;
}

bool CEditorCtrl::ReplaceUnencodableCharacters(int nEncoding)
{
	const int encoding = EncodingCatalog::ResolveAnsi(nEncoding);
	if (EncodingCatalog::IsUnicode(encoding)) return true;
	const size_t lengthDoc = static_cast<size_t>(DoCommand(SCI_GETLENGTH));
	if (lengthDoc == 0) return true;
	if (lengthDoc > static_cast<size_t>(INT_MAX)) return false;
	const char* pDoc = reinterpret_cast<const char*>(DoCommand(SCI_GETCHARACTERPOINTER));
	const int nWide = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, pDoc, static_cast<int>(lengthDoc), nullptr, 0);
	if (nWide <= 0) return false; // bytes kept from a damaged file: can not be converted
	std::wstring wide(nWide, L'\0');
	::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, pDoc, static_cast<int>(lengthDoc), &wide[0], nWide);
	// no "best fit" (e -> e for é): a character that can not be stored becomes the code page's default character
	DWORD flags = WC_NO_BEST_FIT_CHARS;
	int nBytes = ::WideCharToMultiByte(encoding, flags, wide.data(), nWide, nullptr, 0, nullptr, nullptr);
	if (nBytes <= 0) { flags = 0; nBytes = ::WideCharToMultiByte(encoding, 0, wide.data(), nWide, nullptr, 0, nullptr, nullptr); }
	if (nBytes <= 0) return false;
	std::string bytes(nBytes, '\0');
	::WideCharToMultiByte(encoding, flags, wide.data(), nWide, &bytes[0], nBytes, nullptr, nullptr);
	const int nBack = ::MultiByteToWideChar(encoding, 0, bytes.data(), nBytes, nullptr, 0);
	if (nBack <= 0) return false;
	std::wstring back(nBack, L'\0');
	::MultiByteToWideChar(encoding, 0, bytes.data(), nBytes, &back[0], nBack);
	const int nUtf8 = ::WideCharToMultiByte(CP_UTF8, 0, back.data(), nBack, nullptr, 0, nullptr, nullptr);
	std::string utf8(nUtf8 > 0 ? nUtf8 : 0, '\0');
	if (nUtf8 > 0) ::WideCharToMultiByte(CP_UTF8, 0, back.data(), nBack, &utf8[0], nUtf8, nullptr, nullptr);
	// one undoable edit
	DoCommand(SCI_BEGINUNDOACTION);
	DoCommand(SCI_SETTARGETRANGE, 0, lengthDoc);
	DoCommand(SCI_REPLACETARGET, utf8.size(), reinterpret_cast<LPARAM>(utf8.data()));
	DoCommand(SCI_ENDUNDOACTION);
	return true;
}

void CEditorCtrl::SetPendingEncoding(int nEncoding, bool bBOM)
{
	const int target = EncodingCatalog::ResolveAnsi(nEncoding);
	const int loaded = EncodingCatalog::ResolveAnsi(m_encodingLoading == TF_INT ? TF_UTF8 : m_encodingLoading);
	if (target == loaded && bBOM == m_bHasBOM)
	{
		m_encodingSaving = TF_INT; // back to the encoding of the file: nothing pending
		m_bHasBOMSaving = false;
		return;
	}
	m_encodingSaving = target;
	m_bHasBOMSaving = bBOM;
}

bool CEditorCtrl::HasPendingEncodingChange() const
{
	return m_encodingSaving != TF_INT;
}

int CEditorCtrl::GetLoadedEncoding() const
{
	return m_encodingLoading == TF_INT ? TF_UTF8 : m_encodingLoading;
}

CEditorCtrl::LineEndingCounts CEditorCtrl::CountLineEndings()
{
	LineEndingCounts counts;
	const size_t length = static_cast<size_t>(DoCommand(SCI_GETLENGTH));
	if (length == 0) return counts;
	const char* p = reinterpret_cast<const char*>(DoCommand(SCI_GETCHARACTERPOINTER));
	for (size_t i = 0; i < length; ++i)
	{
		const char c = p[i];
		if (c == '\r')
		{
			if (i + 1 < length && p[i + 1] == '\n') { ++counts.crlf; ++i; }
			else ++counts.cr;
		}
		else if (c == '\n')
		{
			++counts.lf;
		}
	}
	return counts;
}

void CEditorCtrl::ConvertEOL(int nModeEOL)
{
	// one undoable edit; the line-end display setting of the view is not changed
	DoCommand(SCI_BEGINUNDOACTION);
	DoCommand(SCI_CONVERTEOLS, nModeEOL, 0);
	DoCommand(SCI_ENDUNDOACTION);
	DoCommand(SCI_SETEOLMODE, nModeEOL);
}

CString CEditorCtrl::GetEncodingName()
{
	CString strName = EncodingCatalog::DisplayName(GetLoadedEncoding(), m_bHasBOM);
	if (HasPendingEncodingChange())
	{
		// converted, not saved yet: what the next save writes
		strName += _T("  \u2192  ") + EncodingCatalog::DisplayName(m_encodingSaving, m_bHasBOMSaving);
	}
	return strName;
}

void CEditorCtrl::EnableMultiCursorMode(BOOL bEnable)
{
	DoCommand(SCI_SETMULTIPLESELECTION, bEnable);
	DoCommand(SCI_SETADDITIONALSELECTIONTYPING, bEnable);
	DoCommand(SCI_SETMULTIPASTE, SC_MULTIPASTE_EACH);
	DoCommand(SCI_SETVIRTUALSPACEOPTIONS, SCVS_RECTANGULARSELECTION);
	DoCommand(SCI_AUTOCSETMULTI, SC_MULTIAUTOC_EACH);
}

void CEditorCtrl::EnableHotpotStyle(BOOL bEnable)
{
	if (bEnable)
	{
		DoCommand(SCI_STYLESETHOTSPOT, 2, 1);
		DoCommand(SCI_SETHOTSPOTACTIVEUNDERLINE, 1);
	}
	else
	{
		DoCommand(SCI_STYLESETHOTSPOT, 2, 0);
		DoCommand(SCI_SETHOTSPOTACTIVEUNDERLINE, 0);
	}
}

BOOL CEditorCtrl::GetMultiSelectionModeState()
{
	return (int)DoCommand(SCI_GETMULTIPLESELECTION);
}

int CEditorCtrl::GetTabSize()
{
	return (int)DoCommand(SCI_GETTABWIDTH);
}

void CEditorCtrl::SetEditorInitiationState(BOOL bState)
{
	m_bEditorInitiated = bState;
}

void CEditorCtrl::SetLanguageCFontStyle(int iItem, COLORREF rgb)
{
	if (iItem == SCE_C_WORD || iItem == SCE_C_PREPROCESSOR || iItem == SCE_C_OPERATOR)
	{
		SetColorForStyle(iItem, rgb, AppSettingMgr.m_AppThemeColor);
		DoCommand(SCI_STYLESETBOLD, iItem, 1);
	}
	else if (iItem == SCE_C_STRING || iItem == SCE_C_CHARACTER)
	{
		SetColorForStyle(iItem, rgb, AppSettingMgr.m_AppThemeColor);
		DoCommand(SCI_STYLESETITALIC, iItem, 1);
	}
	else
	{
		SetColorForStyle(iItem, rgb, AppSettingMgr.m_AppThemeColor);
	}
}

void CEditorCtrl::SetLanguageBashFontStyle(int iItem, COLORREF rgb)
{
	if (iItem == SCE_C_NUMBER || iItem == SCE_C_COMMENTDOC)
	{
		SetColorForStyle(iItem, rgb, AppSettingMgr.m_AppThemeColor);
		DoCommand(SCI_STYLESETBOLD, iItem, 1);
	}
	else if (iItem == SCE_C_PREPROCESSOR || iItem == SCE_C_STRING || iItem == SCE_C_CHARACTER)
	{
		SetColorForStyle(iItem, rgb, AppSettingMgr.m_AppThemeColor);
		DoCommand(SCI_STYLESETITALIC, iItem, 1);
	}
	else
	{
		SetColorForStyle(iItem, rgb, AppSettingMgr.m_AppThemeColor);
	}
}

void CEditorCtrl::GetFunctionListFromEditor(const TCHAR* pszChars, int lLength, std::vector<CString>& vecFunctionList)
{
	if (lLength == 0) return;

	int nIdentBegin = -1;
	int nPreviousIdent = -1;
	int I = 0;
	for (I = 0;; nPreviousIdent = I, I = static_cast<int>(::CharNext(pszChars + I) - pszChars))
	{
		if (I == nPreviousIdent)
		{
			break;
		}
		if (StringHelper::xisalnum(pszChars[I])
			|| pszChars[I] == '.' && I > 0
			&& (!StringHelper::xisalpha(pszChars[nPreviousIdent])
				&& !StringHelper::xisalpha(pszChars[I + 1])))
		{
			if (nIdentBegin == -1)
			{
				nIdentBegin = I;
			}
		}
		else
		{
			if (nIdentBegin >= 0)
			{
				for (int j = I; j < lLength; j++)
				{
					if (!StringHelper::xisspace(pszChars[j]))
					{
						if (pszChars[j] == '(')
						{
							CString strFunctionString(pszChars);
							CString strFunction = strFunctionString.Mid(nIdentBegin, j - nIdentBegin).Trim();
							if (strFunction != _T("if") &&
								strFunction != _T("for") &&
								strFunction != _T("while") &&
								strFunction != _T("return"))
							{
								vecFunctionList.push_back(strFunction);
							}
						}
						break;
					}
				}
				nIdentBegin = -1;
			}
		}
	}
	if (nIdentBegin >= 0)
	{
		for (int j = I; j < lLength; j++)
		{
			if (!StringHelper::xisspace(pszChars[j]))
			{
				if (pszChars[j] == '(')
				{
					CString strFunctionString(pszChars);
					CString strFunction = strFunctionString.Mid(nIdentBegin, j - nIdentBegin).Trim();
					if (strFunction != _T("if") &&
						strFunction != _T("for") &&
						strFunction != _T("while") &&
						strFunction != _T("return"))
					{
						vecFunctionList.push_back(strFunction);
					}
				}
				break;
			}
		}
	}
}

void CEditorCtrl::RenderSearchResultInLine(int lLine, const CString& strWord, unsigned int uiSearchOptions)
{
	if (strWord.IsEmpty()) return;

	CString strLine;
	GetTextFromLine(lLine + 1, strLine);

	int startRange = GetLineStartPosition(lLine - 1);
	int endRange = GetLineEndPosition(lLine - 1);

	int targetStart = 0;
	int targetEnd = 0;

	RemoveIndicatorHightLightRenders();
	SetIndicatorForHighlightWord();

	// set target search
	DoCommand(SCI_SETSEARCHFLAGS, uiSearchOptions);
	while (targetStart != -1 && targetStart != -2)
	{
		targetStart = SearchTextInRange(strWord, startRange, endRange);

		if (targetStart == -1 || targetStart == -2)
		{
			break;
		}
		targetEnd = int(DoCommand(SCI_GETTARGETEND));

		if (targetEnd > endRange)
		{
			break;
		}

		int indicatorLength = targetEnd - targetStart;

		if (indicatorLength > 0)
		{
			DoCommand(SCI_INDICATORFILLRANGE, targetStart, indicatorLength);
			DoCommand(SCI_SCROLLRANGE, targetStart + indicatorLength, targetStart);
		}
		else
		{
			break;
		}
		if (targetStart + indicatorLength == endRange)
		{
			break;
		}
		startRange = targetStart + indicatorLength;
	}
}

void CEditorCtrl::RenderVisibleUrlLinks()
{
	const int nLineCount = static_cast<int>(DoCommand(SCI_GETLINECOUNT));
	if (nLineCount <= 0) return;
	const int nFirstLine = static_cast<int>(DoCommand(SCI_DOCLINEFROMVISIBLE, DoCommand(SCI_GETFIRSTVISIBLELINE)));
	const int nLinesOnScreen = static_cast<int>(DoCommand(SCI_LINESONSCREEN));
	const int nStartLine = (std::max)(0, nFirstLine - 5);
	const int nEndLine = (std::min)(nLineCount - 1, nFirstLine + nLinesOnScreen + 5);
	const int nStart = static_cast<int>(DoCommand(SCI_POSITIONFROMLINE, nStartLine));
	int nEnd = static_cast<int>(DoCommand(SCI_GETLINEENDPOSITION, nEndLine));
	if (nEnd - nStart > 1024 * 1024) nEnd = nStart + 1024 * 1024; // very long lines: the visible part is at the start
	RenderHotSpotForUrlLinks(nStart, nEnd);
}

void CEditorCtrl::RenderHotSpotForUrlLinks(int startPos, int endPos)
{
	DoCommand(SCI_INDICSETSTYLE, INDIC_URL_HOTSPOT, INDIC_PLAIN);
	DoCommand(SCI_INDICSETHOVERSTYLE, INDIC_URL_HOTSPOT, INDIC_FULLBOX);
	DoCommand(SCI_INDICSETALPHA, INDIC_URL_HOTSPOT, 70);
	DoCommand(SCI_INDICSETFORE, INDIC_URL_HOTSPOT, BasicColors::orange);
	DoCommand(SCI_INDICSETFLAGS, INDIC_URL_HOTSPOT, SC_INDICFLAG_VALUEFORE);
	DoCommand(SCI_SETINDICATORCURRENT, INDIC_URL_HOTSPOT);
	LRESULT indicFore = DoCommand(SCI_STYLEGETFORE, STYLE_DEFAULT);
	DoCommand(SCI_SETINDICATORVALUE, indicFore);

	if (startPos >= endPos) return;
	UINT currentCP = static_cast<UINT>(DoCommand(SCI_GETCODEPAGE));
	std::unique_ptr<char[]> pEncodedText = std::make_unique<char[]>(endPos - startPos + 1);
	GetTextRange(pEncodedText.get(), startPos, endPos);
	std::unique_ptr<TCHAR[]> pWideText = std::make_unique<TCHAR[]>(endPos - startPos + 1);
	int wideTextLen = MultiByteToWideChar(currentCP, 0, pEncodedText.get(), endPos - startPos + 1, (LPWSTR)pWideText.get(), endPos - startPos + 1) - 1;
	if (wideTextLen > 0)
	{
		int startWide = 0;
		int lenWide = 0;
		int startEncoded = 0;
		int lenEncoded = 0;
		while (TRUE)
		{
			BOOL bUrlDetected = AppUtils::IsUrlHyperLink((LPWSTR)pWideText.get(), wideTextLen, startWide, &lenWide);
			if (lenWide <= 0) break;
			ASSERT((startWide + lenWide) <= wideTextLen);
			lenEncoded = WideCharToMultiByte(currentCP, 0, &pWideText.get()[startWide], lenWide, NULL, 0, NULL, NULL);
			if (bUrlDetected)
			{
				DoCommand(SCI_INDICATORFILLRANGE, startEncoded + startPos, lenEncoded);
			}
			else
			{
				DoCommand(SCI_INDICATORCLEARRANGE, startEncoded + startPos, lenEncoded);
			}
			startWide += lenWide;
			startEncoded += lenEncoded;
			if ((startWide >= wideTextLen) || ((startEncoded + startPos) >= endPos)) break;
		}
		//ASSERT((startEncoded + startPos) == endPos);
		//ASSERT(startWide == wideTextLen);
	}
}

void CEditorCtrl::SetIndicatorForHighlightWord()
{
	if (AppSettingMgr.m_IndicatorStyle == EDITOR_INDICATOR_STYLE::FULL_BOX)
	{
		DoCommand(SCI_INDICSETSTYLE, INDIC_HIGHLIGHT_GENERAL, INDIC_FULLBOX);
	}
	else if (AppSettingMgr.m_IndicatorStyle == EDITOR_INDICATOR_STYLE::BOX)
	{
		DoCommand(SCI_INDICSETSTYLE, INDIC_HIGHLIGHT_GENERAL, INDIC_BOX);
	}
	else
	{
		DoCommand(SCI_INDICSETSTYLE, INDIC_HIGHLIGHT_GENERAL, INDIC_BOX);
	}
	DoCommand(SCI_INDICSETALPHA, INDIC_HIGHLIGHT_GENERAL, 100);
	DoCommand(SCI_INDICSETFORE, INDIC_HIGHLIGHT_GENERAL, m_AppThemeColorSet._editorIndicatorColor);
	DoCommand(SCI_SETINDICATORCURRENT, INDIC_HIGHLIGHT_GENERAL);
	LRESULT indicatorForeground = DoCommand(SCI_STYLEGETFORE, STYLE_DEFAULT);
	DoCommand(SCI_SETINDICATORVALUE, indicatorForeground);
}

void CEditorCtrl::UpdateCaretLineVisible()
{
	if (DoCommand(SCI_GETSELECTIONEMPTY, 0, 0) && DoCommand(SCI_GETSELECTIONS) == SINGLE_SELECTION)
	{
		DoCommand(SCI_SETSELBACK, 1, m_AppThemeColorSet._selectionTextColor);
		DoCommand(SCI_SETSELALPHA, 60);
		DoCommand(SCI_SETCARETLINEVISIBLE, 1);
	}
	else
	{
		DoCommand(SCI_SETCARETLINEVISIBLE, 0);
	}
}

void CEditorCtrl::EnableUserLexer(const CString& strLexerName)
{
	m_bUseUserLexer = TRUE;
	m_strUserLexerName = strLexerName;
}

void CEditorCtrl::DisableUserLexer()
{
	m_bUseUserLexer = FALSE;
	m_strLexerName = LEXER_PLAIN_TEXT;
}

void CEditorCtrl::ShowHideFoldingMargin(int nPosMouseX)
{
	if (AppSettingMgr.m_bEnableShowHideFoldingMargin)
	{
		if (m_bIsContextMenuPopup)
		{
			DoCommand(SCI_SETMARGINMASKN, SC_SETMARGINTYPE_FOLDING, ~SC_MASK_FOLDERS);
		}
		else
		{
			int nMask = static_cast<int>(DoCommand(SCI_GETMARGINMASKN, SC_SETMARGINTYPE_FOLDING));
			nMask = nPosMouseX <= 0 || nPosMouseX > VINATEXT_MARGINWIDTH * 2 + GetLineNumberWidth(static_cast<int>(DoCommand(SCI_LINESONSCREEN)) ? (nMask & ~SC_MASK_FOLDERS) : (nMask | SC_MASK_FOLDERS));
			DoCommand(SCI_SETMARGINMASKN, SC_SETMARGINTYPE_FOLDING, nMask);
		}
	}
	else
	{
		DoCommand(SCI_SETMARGINMASKN, SC_SETMARGINTYPE_FOLDING, ~SC_MASK_FOLDERS);
	}
}

void CEditorCtrl::SetContextMenuPopupFlag(BOOL bFlag)
{
	m_bIsContextMenuPopup = bFlag;
}

std::string CEditorCtrl::GetWordChars()
{
	int len = static_cast<int>(DoCommand(SCI_GETWORDCHARS));
	auto lineBuffer = std::make_unique<char[]>(len + 1);
	DoCommand(SCI_GETWORDCHARS, 0, reinterpret_cast<LPARAM>(lineBuffer.get()));
	lineBuffer[len] = '\0';
	return lineBuffer.get();
}

std::string CEditorCtrl::GetWhitespaceChars()
{
	int len = static_cast<int>(DoCommand(SCI_GETWHITESPACECHARS));
	auto lineBuffer = std::make_unique<char[]>(len + 1);
	DoCommand(SCI_GETWHITESPACECHARS, 0, reinterpret_cast<LPARAM>(lineBuffer.get()));
	return lineBuffer.get();
}

TabSpace CEditorCtrl::GetTabSpace()
{
	return m_tabSpace;
}

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// text database transaction, actually trantraction will be processed in external dll, below functions are just pre-processing...

void CEditorCtrl::SetIncreaseSelectionMode(BOOL bFlag, BOOL bIsSearchFromStartFile)
{
	m_bIncreaseSelectionMode = bFlag;
	m_bSearchFromStartFile = bIsSearchFromStartFile;
}

BOOL CEditorCtrl::IsHorizonScrollBarVisible()
{
	BOOL bScroll = (GetStyle() & WS_HSCROLL) > 0 ? TRUE : FALSE;
	return bScroll;
}

void CEditorCtrl::DoMatchSelectedText()
{
	static Sci_PositionCR lastStopPosition = 0;
	int                  firstLine = static_cast<int>(DoCommand(SCI_GETFIRSTVISIBLELINE));
	int                  lastLine = firstLine + static_cast<int>(DoCommand(SCI_LINESONSCREEN));
	int                  startStylePos = static_cast<int>(DoCommand(SCI_POSITIONFROMLINE, firstLine));

	startStylePos = max(startStylePos, 0);
	int endStylePos = static_cast<int>(DoCommand(SCI_POSITIONFROMLINE, lastLine)) + static_cast<int>(DoCommand(SCI_LINELENGTH, lastLine));
	if (endStylePos < 0)
	{
		endStylePos = static_cast<int>(DoCommand(SCI_GETLENGTH));
	}

	int len = endStylePos - startStylePos;
	if (len <= 0)
	{
		RePaintUI();
		return;
	}

	// reset indicators
	RemoveIndicatorHightLightRenders();
	SetIndicatorForHighlightWord();
	DoCommand(SCI_INDICATORCLEARRANGE, startStylePos, len);

	auto selTextLen = DoCommand(SCI_GETSELTEXT);
	if (selTextLen <= 1) // Includes zero terminator so 1 means 0.
	{
		RePaintUI();
		return;
	}

	auto origSelStart = DoCommand(SCI_GETSELECTIONSTART);
	auto origSelEnd = DoCommand(SCI_GETSELECTIONEND);
	auto selStartLine = DoCommand(SCI_LINEFROMPOSITION, origSelStart, 0);
	auto selEndLine = DoCommand(SCI_LINEFROMPOSITION, origSelEnd, 0);
	if (selStartLine != selEndLine)
	{
		RePaintUI();
		return;
	}

	auto selStartPos = DoCommand(SCI_GETSELECTIONSTART);
	auto selTextBuffer = std::make_unique<char[]>(selTextLen + 1);
	DoCommand(SCI_GETSELTEXT, 0, reinterpret_cast<LPARAM>(selTextBuffer.get()));
	if (selTextBuffer[0] == 0)
	{
		RePaintUI();
		return;
	}

	if (GetWordFromPosition(GetCurrentPosition()) != CString(selTextBuffer.get()))
	{
		RePaintUI();
		return;
	}

	std::string sSelText = selTextBuffer.get();
	STDStringHelper::trim(sSelText);
	if (sSelText.empty())
	{
		RePaintUI();
		return;
	}

	auto textBuffer = std::make_unique<char[]>(len + 1LL);
	Sci_TextRange textRange{};
	textRange.lpstrText = textBuffer.get();
	textRange.chrg.cpMin = startStylePos;
	textRange.chrg.cpMax = endStylePos;
	DoCommand(SCI_GETTEXTRANGE, 0, reinterpret_cast<LPARAM>(&textRange));

	const char* startPos = strstr(textBuffer.get(), selTextBuffer.get());
	while (startPos)
	{
		// don't style the selected text itself
		if (selStartPos != static_cast<sptr_t>(startStylePos + (startPos - textBuffer.get())))
		{
			DoCommand(SCI_INDICATORFILLRANGE, startStylePos + (startPos - textBuffer.get()), selTextLen - 1);
		}
		startPos = strstr(startPos + 1, selTextBuffer.get());
	}

	RePaintUI();
}

BOOL CEditorCtrl::IsVerticalScrollBarVisible()
{
	BOOL bScroll = (GetStyle() & WS_VSCROLL) > 0 ? TRUE : FALSE;
	return bScroll;
}

void CEditorCtrl::Undo()
{
	if (GetSelectionNumber() > SINGLE_SELECTION || IsEditorInWrapMode())
	{
		int nVisualLine = GetFirstVisibleLine();
		// Scintilla moves every selection on every change (slow with thousands of cursors) and ends
		// with one caret anyway: collapse first, the view restores the cursors saved for this edit
		DoCommand(SCI_SETEMPTYSELECTION, DoCommand(SCI_GETCURRENTPOS));
		DoCommand(SCI_UNDO);
		SetFirstVisibleLine(nVisualLine);
	}
	else
	{
		int lFisrtVisibleLineBeforeUndo = GetFirstVisibleLine();
		int lEndVisibleLineBeforeUndo = GetEndVisibleLine();
		DoCommand(SCI_UNDO); // undo normal...
		int lCurLineAfterUndo = GetCurrentLine();
		if (lCurLineAfterUndo < lFisrtVisibleLineBeforeUndo || lCurLineAfterUndo > lEndVisibleLineBeforeUndo)
		{
			SetLineCenterDisplay(lCurLineAfterUndo);
		}
	}
}

void CEditorCtrl::Redo()
{
	if (GetSelectionNumber() > SINGLE_SELECTION || IsEditorInWrapMode())
	{
		int nVisualLine = GetFirstVisibleLine();
		// Scintilla moves every selection on every change (slow with thousands of cursors) and ends
		// with one caret anyway: collapse first, the view restores the cursors saved for this edit
		DoCommand(SCI_SETEMPTYSELECTION, DoCommand(SCI_GETCURRENTPOS));
		DoCommand(SCI_REDO);
		SetFirstVisibleLine(nVisualLine);
	}
	else
	{
		int lFisrtVisibleLineBeforeUndo = GetFirstVisibleLine();
		int lEndVisibleLineBeforeUndo = GetEndVisibleLine();
		DoCommand(SCI_REDO); // undo normal...
		int lCurLineAfterRedo = GetCurrentLine();
		if (lCurLineAfterRedo < lFisrtVisibleLineBeforeUndo || lCurLineAfterRedo > lEndVisibleLineBeforeUndo)
		{
			SetLineCenterDisplay(lCurLineAfterRedo);
		}
	}
}

void CEditorCtrl::BeginUndoTransactions()
{
	DoCommand(SCI_BEGINUNDOACTION);
}

void CEditorCtrl::EndUndoTransactions()
{
	DoCommand(SCI_ENDUNDOACTION);
}

void CEditorCtrl::StartRecordMacro()
{
	DoCommand(SCI_ENDUNDOACTION);
}

void CEditorCtrl::StopRecordMacro()
{
	DoCommand(SCI_ENDUNDOACTION);
}

BOOL CEditorCtrl::IsAllowUndo()
{
	return DoCommand(SCI_CANUNDO) != 0;
}

BOOL CEditorCtrl::IsAllowRedo()
{
	return DoCommand(SCI_CANREDO) != 0;
}

BOOL CEditorCtrl::IsRectangleSelection()
{
	return (BOOL)DoCommand(SCI_SELECTIONISRECTANGLE, 0, 0);
}

BOOL CEditorCtrl::IsMultiOrRectangleSelection()
{
	if (GetSelectionNumber() > SINGLE_SELECTION || IsRectangleSelection())
	{
		return TRUE;
	}
	return FALSE;
}

void CEditorCtrl::UndoRedoRecordingStart()
{
	InterlockedExchange(&m_UndoActionToken, UNDOREDO_FREE); // clear
	UndoRedoSelection selEmpty;
	unsigned int utokenMap;
	MultiCaretTransaction(-1, selEmpty, utokenMap);
	DoCommand(SCI_SETUNDOCOLLECTION, true);
}

void CEditorCtrl::UndoRedoRecordingStop()
{
	int const curToken = InterlockedOr(&m_UndoActionToken, 0L);
	if (curToken >= 0)
	{
		EndUndoAction(curToken);
	}
	UndoRedoSelection selEmpty;
	unsigned int utokenMap;
	MultiCaretTransaction(-1, selEmpty, utokenMap);
	DoCommand(SCI_SETUNDOCOLLECTION, false);
	DoCommand(SCI_EMPTYUNDOBUFFER);
}

BOOL CEditorCtrl::InUndoRedoTransaction()
{
	return (InterlockedOr(&m_UndoActionToken, 0L) != UNDOREDO_FREE);
}

void CEditorCtrl::EndUndoAction(int token)
{
	if ((token >= 0) && (token == (int)InterlockedOr(&m_UndoActionToken, 0L)))
	{
		SaveRedoMultiSelection(token);
		DoCommand(SCI_ENDUNDOACTION);
		InterlockedExchange(&m_UndoActionToken, UNDOREDO_FREE);
	}
}

BOOL CEditorCtrl::GetUndoCollection()
{
	return (BOOL)DoCommand(SCI_GETUNDOCOLLECTION, 0, 0);
}

void CEditorCtrl::ResetMapUndoRedoSelection()
{
	m_MapUndoRedoSelection.clear();
}

int CEditorCtrl::MultiCaretTransaction(int token, UndoRedoSelection& selection, unsigned int& utokenMap)
{
	static unsigned int uiTokenCnt = 0U;

	// indexing is unsigned
	unsigned int utoken = (token >= 0) ? (unsigned int)token : 0U;

	if (!GetUndoCollection())
	{
		return -1;
	}

	// get or set map item request ?
	if ((token >= 0) && (utoken < uiTokenCnt))
	{
		if (selection.IsEmpty())
		{
			// this is a get request
			selection = m_MapUndoRedoSelection[utoken];
			utokenMap = utoken;
		}
		else
		{
			// this is a set request (fill redo pos)
			assert(false); // not used yet
		}
		// don't clear map item here (token used in redo/undo again)
	}
	else if (token < 0)
	{
		// set map new item request
		token = (int)uiTokenCnt;
		m_MapUndoRedoSelection[uiTokenCnt] = selection;
		uiTokenCnt = (uiTokenCnt < (unsigned int)INT_MAX) ? (uiTokenCnt + 1U) : 0U;  // round robin next
	}
	return token;
}

BOOL CEditorCtrl::RestoreMultiSelection(int token, BOOL bUndo)
{
	if (InUndoRedoTransaction())
	{
		return FALSE;
	}
	UndoRedoSelection undoRedoSelection;
	unsigned int utokenMap = 0;
	if (MultiCaretTransaction(token, undoRedoSelection, utokenMap) >= 0 && utokenMap > 0U)
	{
		if (!bUndo && undoRedoSelection._curPosRedo.size() > 1) // if redo mode and start multi redo action, we offset min position 1
		{
			Sci_Position minCaretPos = *min_element(undoRedoSelection._curPosRedo.begin(), undoRedoSelection._curPosRedo.end());
			for (size_t i = 0; i < undoRedoSelection._curPosRedo.size(); ++i)
			{
				if (undoRedoSelection._curPosRedo[i] == minCaretPos)
				{
					undoRedoSelection._curPosRedo[i]++;
					undoRedoSelection._anchorPosRedo[i]++;
				}
			}
		}
		// we are inside undo/redo transaction, so do delayed PostMessage() instead of DoCommand()
		Sci_Position PosAnchor = 0;
		Sci_Position PosCur = 0;
		Sci_Position PosAnchorVS = 0;
		Sci_Position PosCurVS = 0;
		PosAnchor = bUndo ? GetFront(undoRedoSelection._anchorPosUndo) : GetFront(undoRedoSelection._anchorPosRedo);
		PosCur = bUndo ? GetFront(undoRedoSelection._CurPosUndo) : GetFront(undoRedoSelection._curPosRedo);
		PosAnchorVS = bUndo ? GetFront(undoRedoSelection._anchorVSUndo) : GetFront(undoRedoSelection._anchorVSRedo);
		PosCurVS = bUndo ? GetFront(undoRedoSelection._curVSUndo) : GetFront(undoRedoSelection._curVSRedo);

		if (PosAnchor > 0 && PosCur > 0)
		{
			// Ensure that the first and last lines of a selection are always unfolded
			// This needs to be done _before_ the SCI_SETSEL message
			Sci_Position const anchorPosLine = GetLineFromPosition(static_cast<int>(PosAnchor));
			Sci_Position const currPosLine = GetLineFromPosition(static_cast<int>(PosCur));
			PostMessage(SCI_ENSUREVISIBLE, anchorPosLine, 0);
			if (anchorPosLine != currPosLine)
			{
				PostMessage(SCI_ENSUREVISIBLE, currPosLine, 0);
			}

			int const selectionMode = (bUndo) ? undoRedoSelection._ModeUndo : undoRedoSelection._ModeRedo;

			PostMessage(SCI_SETSELECTIONMODE, (WPARAM)((selectionMode == SEL_MULTI_MODE) ? SC_SEL_STREAM : selectionMode), 0);

			switch (selectionMode)
			{
			case SEL_MULTI_MODE:
			{
				unsigned int sel = 0;
				Sci_PositionU const selCount = bUndo ? UndoRedoBufferSize(undoRedoSelection._anchorPosUndo) : UndoRedoBufferSize(undoRedoSelection._anchorPosRedo);
				Sci_PositionU const selCountVS = bUndo ? UndoRedoBufferSize(undoRedoSelection._anchorVSUndo) : UndoRedoBufferSize(undoRedoSelection._anchorVSRedo);
				PostMessage(SCI_SETSELECTION, (WPARAM)(PosCur), (LPARAM)(PosAnchor));
				if (PosAnchorVS && PosCurVS)
				{
					PostMessage(SCI_SETSELECTIONNANCHORVIRTUALSPACE, (WPARAM)0, (LPARAM)(PosAnchorVS));
					PostMessage(SCI_SETSELECTIONNCARETVIRTUALSPACE, (WPARAM)0, (LPARAM)(PosCurVS));
				}
				PostMessage(SCI_CANCEL, 0, 0); // (!) else shift-key selection behavior is kept

				++sel;
				while (sel < selCount)
				{
					PosAnchor = bUndo ? GetAt(undoRedoSelection._anchorPosUndo, sel) : GetAt(undoRedoSelection._anchorPosRedo, sel);
					PosCur = bUndo ? GetAt(undoRedoSelection._CurPosUndo, sel) : GetAt(undoRedoSelection._curPosRedo, sel);
					if (PosAnchor && PosCur)
					{
						PostMessage(SCI_ADDSELECTION, (WPARAM)(PosCur), (LPARAM)(PosAnchor));
						if (sel < selCountVS)
						{
							PosAnchorVS = bUndo ? GetAt(undoRedoSelection._anchorVSUndo, sel) : GetAt(undoRedoSelection._anchorVSRedo, sel);
							PosCurVS = bUndo ? GetAt(undoRedoSelection._curVSUndo, sel) : GetAt(undoRedoSelection._curVSRedo, sel);
							if (PosAnchorVS && PosCurVS)
							{
								PostMessage(SCI_SETSELECTIONNANCHORVIRTUALSPACE, (WPARAM)sel, (LPARAM)(PosAnchorVS));
								PostMessage(SCI_SETSELECTIONNCARETVIRTUALSPACE, (WPARAM)sel, (LPARAM)(PosCurVS));
							}
						}
					}
					++sel;
				}
			}
			break;

			case SC_SEL_RECTANGLE:
			case SC_SEL_THIN:
				PostMessage(SCI_SETRECTANGULARSELECTIONANCHOR, (WPARAM)(PosAnchor), 0);
				PostMessage(SCI_SETRECTANGULARSELECTIONCARET, (WPARAM)(PosCur), 0);
				if (PosAnchorVS && PosCurVS)
				{
					PostMessage(SCI_SETRECTANGULARSELECTIONANCHORVIRTUALSPACE, (WPARAM)(PosAnchorVS), 0);
					PostMessage(SCI_SETRECTANGULARSELECTIONCARETVIRTUALSPACE, (WPARAM)(PosCurVS), 0);
				}
				PostMessage(SCI_CANCEL, 0, 0); // (!) else shift-key selection behavior is kept
				break;

			case SC_SEL_LINES:
			case SC_SEL_STREAM:
			default:
				if (PosAnchor && PosCur)
				{
					PostMessage(SCI_SETSELECTION, (WPARAM)(PosCur), (LPARAM)(PosAnchor));
				}
				PostMessage(SCI_CANCEL, 0, 0); // (!) else shift-key selection behavior is kept
				break;
			}
		}
		PostMessage(SCI_CHOOSECARETX, 0, 0);
	}
	return true;
}

void CEditorCtrl::RePaintUI()
{
	DoCommand(WM_NCPAINT, static_cast<WPARAM>(1), 0);
}

int CEditorCtrl::SaveUndoMultiSelection()
{
	static Sci_PositionU _s_iSelection = 0; // index

	UndoRedoSelection sel;

	int const numOfSel = GetSelectionNumber();

	// each single selection of a multi-selection will call thid method
	// we are only interested in the first call
	if (0 == _s_iSelection) {
		_s_iSelection = numOfSel;
	}
	if ((numOfSel - 1) != --_s_iSelection) {
		return -1;
	}

	int const selMode = ((numOfSel > 1) && !IsRectangleSelection()) ? SEL_MULTI_MODE : GetSelectionMode();

	sel._ModeUndo = selMode;

	switch (selMode)
	{
	case SEL_MULTI_MODE:
	{
		for (int i = 0; i < numOfSel; ++i)
		{
			int const anchorPos = GetSelectionNumberAnchor(i);
			AddUndoRedoDataToBuffer(sel._anchorPosUndo, anchorPos);
			int const curPos = GetSelectionNumberCaret(i);
			AddUndoRedoDataToBuffer(sel._CurPosUndo, curPos);

			int const anchorVS = GetSelectionNAnchorVirtualSpace(i);
			AddUndoRedoDataToBuffer(sel._anchorVSUndo, anchorVS);
			int const curVS = GetSelectionNCaretVirtualSpace(i);
			AddUndoRedoDataToBuffer(sel._curVSUndo, curVS);
		}
	}
	break;

	case SC_SEL_RECTANGLE:
	case SC_SEL_THIN:
	{
		Sci_Position const anchorPos = GetRectangularSelectionAnchor();
		AddUndoRedoDataToBuffer(sel._anchorPosUndo, anchorPos);
		Sci_Position const curPos = GetRectangularSelectionCaret();
		AddUndoRedoDataToBuffer(sel._CurPosUndo, curPos);
		Sci_Position const anchorVS = GetRectangularSelectionAnchorVirtualSpace();
		AddUndoRedoDataToBuffer(sel._anchorVSUndo, anchorVS);
		Sci_Position const curVS = GetRectangularSelectionCaretVirtualSpace();
		AddUndoRedoDataToBuffer(sel._curVSUndo, curVS);
	}
	break;

	case SC_SEL_LINES:
	case SC_SEL_STREAM:
	default:
	{
		Sci_Position const anchorPos = GetCurrentAnchor();
		AddUndoRedoDataToBuffer(sel._anchorPosUndo, anchorPos);
		Sci_Position const curPos = GetCurrentPosition();
		AddUndoRedoDataToBuffer(sel._CurPosUndo, curPos);
		Sci_Position const dummy = (Sci_Position)-1;
		AddUndoRedoDataToBuffer(sel._anchorVSUndo, dummy);
		AddUndoRedoDataToBuffer(sel._curVSUndo, dummy);
	}
	break;
	}

	unsigned int utokenMap;
	int const token = MultiCaretTransaction(-1, sel, utokenMap);

	if (token >= 0)
	{
		DoCommand(SCI_ADDUNDOACTION, token, UNDO_NONE);
	}
	_s_iSelection = 0; // reset

	return token;
}

void CEditorCtrl::SaveRedoMultiSelection(int token)
{
	static Sci_PositionU _s_iSelection = 0;  // index
	if (token < 0)
	{
		return;
	}
	UndoRedoSelection undoRedoSelection;
	Sci_PositionU const numOfSel = GetSelectionNumber();

	// each single selection of a multi-selection will call this method
	// we are only interested in the last call
	if (0 == _s_iSelection)
	{
		_s_iSelection = numOfSel;
	}

	if (0 != --_s_iSelection)
	{
		return;
	}

	unsigned int utokenMap;
	if (MultiCaretTransaction(token, undoRedoSelection, utokenMap) >= 0)
	{
		int const selMode = ((numOfSel > 1) && !IsRectangleSelection()) ? SEL_MULTI_MODE : GetSelectionMode();

		m_MapUndoRedoSelection[utokenMap]._ModeRedo = selMode;

		switch (selMode)
		{
		case SEL_MULTI_MODE:
		{
			for (int i = 0; i < numOfSel; ++i)
			{
				int const anchorPos = GetSelectionNumberAnchor(i);
				AddUndoRedoDataToBuffer(m_MapUndoRedoSelection[utokenMap]._anchorPosRedo, anchorPos);
				int const curPos = GetSelectionNumberCaret(i);
				AddUndoRedoDataToBuffer(m_MapUndoRedoSelection[utokenMap]._curPosRedo, curPos);
				int const anchorVS = GetSelectionNAnchorVirtualSpace(i);
				AddUndoRedoDataToBuffer(m_MapUndoRedoSelection[utokenMap]._anchorVSRedo, anchorVS);
				int const curVS = GetSelectionNCaretVirtualSpace(i);
				AddUndoRedoDataToBuffer(m_MapUndoRedoSelection[utokenMap]._curVSRedo, curVS);
			}
		}
		break;

		case SC_SEL_RECTANGLE:
		case SC_SEL_THIN:
		{
			Sci_Position const anchorPos = GetRectangularSelectionAnchor();
			AddUndoRedoDataToBuffer(m_MapUndoRedoSelection[utokenMap]._anchorPosRedo, anchorPos);
			Sci_Position const curPos = GetRectangularSelectionCaret();
			AddUndoRedoDataToBuffer(m_MapUndoRedoSelection[utokenMap]._curPosRedo, curPos);
			Sci_Position const anchorVS = GetRectangularSelectionAnchorVirtualSpace();
			AddUndoRedoDataToBuffer(m_MapUndoRedoSelection[utokenMap]._anchorVSRedo, anchorVS);
			Sci_Position const curVS = GetRectangularSelectionCaretVirtualSpace();
			AddUndoRedoDataToBuffer(m_MapUndoRedoSelection[utokenMap]._curVSRedo, curVS);
		}
		break;

		case SC_SEL_LINES:
		case SC_SEL_STREAM:
		default:
		{
			Sci_Position const anchorPos = GetCurrentAnchor();
			AddUndoRedoDataToBuffer(m_MapUndoRedoSelection[utokenMap]._anchorPosRedo, anchorPos);
			Sci_Position const curPos = GetCurrentPosition();
			AddUndoRedoDataToBuffer(m_MapUndoRedoSelection[utokenMap]._curPosRedo, curPos);
		}
		break;
		}
	}
}

// text database transaction, actually trantraction will be processed in external dll, above functions are just pre-processing...
///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// bookmark margin marker: the "marker.bookmark" icon of the icon theme in the accent color, rendered for the
// marker margin; the classic theme (or a renderer failure) keeps the Scintilla vector bookmark
void CEditorCtrl::UpdateBookmarkMarker()
{
	if (!IconMgr.IsClassic())
	{
		const int margin = static_cast<int>(DoCommand(SCI_GETMARGINWIDTHN, SC_SETMARGINTYPE_MAKER));
		int px = IconMgr.ScaleLogical(14);
		if (margin > 4 && px > margin - 2) px = margin - 2;
		const COLORREF background = static_cast<COLORREF>(DoCommand(SCI_STYLEGETBACK, STYLE_LINENUMBER));
		const Icons::Image* pImage = IconMgr.Get("marker.bookmark", px, background);
		if (pImage)
		{
			std::vector<BYTE> rgba;
			pImage->RGBA(rgba);
			DoCommand(SCI_RGBAIMAGESETWIDTH, px);
			DoCommand(SCI_RGBAIMAGESETHEIGHT, px);
			DoCommand(SCI_RGBAIMAGESETSCALE, 100);
			DoCommand(SCI_MARKERDEFINERGBAIMAGE, SC_MARKER_BOOKMARK, reinterpret_cast<sptr_t>(rgba.data()));
			return;
		}
	}
	DoCommand(SCI_MARKERDEFINE, SC_MARKER_BOOKMARK, SC_MARK_BOOKMARK);
	DoCommand(SCI_MARKERSETFORE, SC_MARKER_BOOKMARK, RGB(255, 0, 0));
	DoCommand(SCI_MARKERSETBACK, SC_MARKER_BOOKMARK, RGB(255, 255, 255));
}
