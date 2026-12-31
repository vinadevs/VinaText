/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "ResourceText.h"
#include "VinaTextApp.h"
#include "SettingsCenterDlg.h"
#include "AppSettings.h"
#include "AppUtil.h"
#include "PathUtil.h"
#include "Messages.h"
#include "Log.h"
#include "CrashReporting.h"
#include "VirtualFile.h"
#include "IconManager.h"
#include "LanguageUI.h"
#include "SyntaxEngine.h"
#include "SyntaxConfigDlg.h"
#include "ThemeManagerDlg.h"
#include "AppTheme.h"
#include "VisualManagerModern.h"
#include "EditorView.h"
#include "MainFrm.h"
#include <uxtheme.h>
#include "ReleaseChecker.h"
#include <dwmapi.h>
#include <oleacc.h>
#include <initguid.h>

#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "oleacc.lib")

namespace
{
	using DialogTheme::Blend;
	using DialogTheme::FillRound;
	inline void ThemeControl(CWnd& wnd, bool dark, LPCWSTR darkTheme) { DialogTheme::ThemeControl(wnd.GetSafeHwnd(), dark, darkTheme); }
	const CLSID CLSID_AccProps = { 0xb5f8350b, 0x0548, 0x48b1, { 0xa6, 0xee, 0x88, 0xbd, 0x00, 0xb4, 0xa5, 0xe7 } };
	const MSAAPROPID PROP_ACC_NAME = { 0x608d3df8, 0x8128, 0x4aa7, { 0xa4, 0x28, 0xf5, 0x5e, 0x49, 0x26, 0x72, 0x91 } };
	enum { IDC_NAV = 2001, IDC_SEARCH, IDC_CLEAR, IDC_RESTORE, IDC_APPLY_NOW, IDC_PAGE, TIMER_SEARCH = 1 };

	// name for screen readers of a control without a label control
	void SetAccessibleName(HWND hWnd, const std::wstring& name)
	{
		CComPtr<IAccPropServices> services;
		if (SUCCEEDED(::CoCreateInstance(CLSID_AccProps, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IAccPropServices), reinterpret_cast<void**>(&services))) && services)
			services->SetHwndPropStr(hWnd, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF, PROP_ACC_NAME, name.c_str());
	}



	void DrawImage(CDC& dc, const Icons::Image* pImage, int x, int y)
	{
		if (!pImage) return;
		CDC mem;
		mem.CreateCompatibleDC(&dc);
		HGDIOBJ old = mem.SelectObject(pImage->PremultipliedBitmap());
		BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
		::AlphaBlend(dc.GetSafeHdc(), x, y, pImage->Size(), pImage->Size(), mem.GetSafeHdc(), 0, 0, pImage->Size(), pImage->Size(), bf);
		mem.SelectObject(old);
	}

	// push buttons, toggles and color buttons of the window; false: the system draws it (high contrast)
	bool DrawThemedButton(const SettingsPalette& pal, NMCUSTOMDRAW* p, COLORREF behind, bool bPrimary, bool bLink, bool bColor, COLORREF color, int dpi)
	{
		if (pal.highContrast) return false;
		CDC& dc = *CDC::FromHandle(p->hdc);
		CWnd* pWnd = CWnd::FromHandle(p->hdr.hwndFrom);
		const DWORD style = pWnd->GetStyle() & BS_TYPEMASK;
		CRect rc(p->rc);
		auto s = [&](int n) { return ::MulDiv(n, dpi, 96); };
		const bool disabled = !pWnd->IsWindowEnabled();
		const bool hot = (p->uItemState & CDIS_HOT) != 0, pressed = (p->uItemState & CDIS_SELECTED) != 0;
		dc.FillSolidRect(rc, behind);
		dc.SetBkMode(TRANSPARENT);
		if (style == BS_AUTOCHECKBOX)
		{
			const bool on = static_cast<CButton*>(pWnd)->GetCheck() == BST_CHECKED;
			CRect track(rc.right - s(42), rc.top + (rc.Height() - s(20)) / 2, rc.right - s(2), 0);
			track.bottom = track.top + s(20);
			const COLORREF back = disabled ? pal.hover : on ? pal.accent : hot ? pal.hover : pal.field;
			FillRound(dc, track, s(20), back, on && !disabled ? pal.accent : pal.secondary);
			const int d = s(12);
			const int x = on ? track.right - d - s(4) : track.left + s(4);
			const COLORREF knob = disabled ? pal.border : on ? pal.accentText : pal.secondary;
			CRect k(x, track.top + (track.Height() - d) / 2, x + d, 0);
			k.bottom = k.top + d;
			FillRound(dc, k, d, knob, knob);
			CRect label(rc.left, rc.top, track.left - s(8), rc.bottom);
			CFont* pOld = dc.SelectObject(pWnd->GetFont());
			dc.SetTextColor(disabled ? pal.border : pal.secondary);
			dc.DrawText(on ? Loc::T("settings.on", L"On") : Loc::T("settings.off", L"Off"), -1, &label, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
			dc.SelectObject(pOld);
		}
		else
		{
			if (bLink)
			{
				if (hot) dc.FillSolidRect(rc, pal.hover);
			}
			else
			{
				COLORREF fill = bColor ? color : bPrimary && !disabled ? pal.accent : pressed ? pal.selection : hot ? pal.hover : pal.field;
				if (bPrimary && !disabled && hot) fill = Blend(pal.accent, pal.text, 15);
				FillRound(dc, rc, s(6), fill, bPrimary && !disabled ? pal.accent : pal.border);
			}
			if (!bColor)
			{
				CString text;
				pWnd->GetWindowText(text);
				CFont* pOld = dc.SelectObject(pWnd->GetFont());
				dc.SetTextColor(disabled ? Blend(pal.secondary, behind, 40) : bLink ? pal.accent : bPrimary ? pal.accentText : pal.text);
				const BOOL bPrefix = bLink ? DT_NOPREFIX : 0;
				dc.DrawText(text, &rc, (bLink && text.GetLength() > 1 ? DT_LEFT : DT_CENTER) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | bPrefix);
				dc.SelectObject(pOld);
			}
		}
		if (p->uItemState & CDIS_FOCUS)
		{
			CRect focus(rc);
			CBrush brush(pal.text);
			dc.FrameRect(focus, &brush);
		}
		return true;
	}


	// hint of an empty edit: the system color cannot be read on a dark background
	LRESULT CALLBACK HintProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
	{
		if (msg == WM_NCDESTROY) ::RemoveWindowSubclass(hWnd, HintProc, id);
		const LRESULT result = ::DefSubclassProc(hWnd, msg, wParam, lParam);
		const SettingsPalette& pal = *reinterpret_cast<const SettingsPalette*>(data);
		if (msg == WM_PAINT && pal.dark && ::GetWindowTextLength(hWnd) == 0)
		{
			TCHAR hint[100] = {};
			Edit_GetCueBannerText(hWnd, hint, 100);
			CClientDC dc(CWnd::FromHandle(hWnd));
			CRect rc;
			::SendMessage(hWnd, EM_GETRECT, 0, reinterpret_cast<LPARAM>(&rc));
			dc.FillSolidRect(rc, pal.field);
			HGDIOBJ hOld = dc.SelectObject(reinterpret_cast<HFONT>(::SendMessage(hWnd, WM_GETFONT, 0, 0)));
			dc.SetTextColor(pal.secondary);
			dc.DrawText(hint, -1, &rc, DT_SINGLELINE | DT_TOP | DT_LEFT | DT_NOPREFIX);
			dc.SelectObject(hOld);
		}
		return result;
	}

	int CALLBACK CollectFont(const LOGFONT* plf, const TEXTMETRIC*, DWORD, LPARAM lParam)
	{
		if (plf->lfFaceName[0] != _T('@')) reinterpret_cast<std::set<std::wstring>*>(lParam)->insert(plf->lfFaceName);
		return 1;
	}

	const std::set<std::wstring>& InstalledFonts()
	{
		static std::set<std::wstring> fonts;
		if (fonts.empty())
		{
			CClientDC dc(nullptr);
			LOGFONT lf = {};
			lf.lfCharSet = DEFAULT_CHARSET;
			::EnumFontFamiliesEx(dc, &lf, CollectFont, reinterpret_cast<LPARAM>(&fonts), 0);
		}
		return fonts;
	}

	std::wstring NoMnemonic(CString s)
	{
		s.Replace(_T("&&"), _T("\x01"));
		s.Remove(_T('&'));
		s.Replace(_T("\x01"), _T("&"));
		return std::wstring(s);
	}
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////// page

BEGIN_MESSAGE_MAP(CSettingsPage, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_VSCROLL()
	ON_WM_HSCROLL()
	ON_WM_MOUSEWHEEL()
	ON_WM_CTLCOLOR()
END_MESSAGE_MAP()

const std::vector<CSettingsPage::ActionDef>& CSettingsPage::Actions()
{
	static const std::vector<ActionDef> actions = {
		{ L"Appearance", L"Theme", L"Theme manager", L"See every theme with a preview, make your own from a copy, change its colors, import and export.", L"Open...", L"themes designer custom colors import export create", ActThemes },
		{ L"Languages and Syntax", L"Languages", L"Language and syntax configuration", L"Colors, keywords, file types, comments and indentation of each language, with a preview.", L"Open...", L"lexer theme extension highlighting", ActSyntax },
		{ L"Workspace", L"File Explorer", L"Allowed actions and hidden items", L"Use the menu Settings > File Explorer. These choices last until VinaText closes.", L"", L"tree filter drives", ActNone },
		{ L"Advanced", L"Settings storage", L"Settings folder", L"", L"Open Folder", L"location path configuration", ActOpenFolder },
		{ L"Advanced", L"Settings storage", L"Export settings", L"Saves your settings to a file that you can use on another computer.", L"Export...", L"backup configuration", ActExport },
		{ L"Advanced", L"Settings storage", L"Import settings", L"Reads settings from a file. You see the changes before they are used.", L"Import...", L"restore configuration", ActImport },
		{ L"Advanced", L"Settings storage", L"Reset everything", L"Resets all settings and the window layout, closes all documents and restarts VinaText.", L"Reset...", L"default layout restart", ActResetLayout },
		{ L"Advanced", L"Diagnostic log", L"Log files", L"", L"Open Folder", L"diagnostics", ActOpenLogs },
		{ L"Advanced", L"Diagnostic log", L"Delete log files", L"Removes the log files of VinaText from this computer.", L"Delete...", L"clear diagnostics", ActDeleteLogs },
		{ L"Crash Reporting", L"Crash reports", L"Manage crash reports", L"See the reports saved on this computer, review them, report a crash on GitHub, export or delete reports.", L"Open...", L"view list review github export", ActManageCrashReports },
		{ L"Crash Reporting", L"Crash reports", L"Crash report folder", L"", L"Open Folder", L"location path dumps", ActOpenCrashFolder },
		{ L"Crash Reporting", L"Crash reports", L"Delete all crash reports", L"Removes every crash report and crash dump of VinaText from this computer.", L"Delete...", L"clear remove", ActDeleteCrashReports },
		{ L"General", L"Software updates", L"Check for updates", L"", L"Check Now", L"update upgrade release new version github latest", ActCheckUpdates },
		{ L"General", L"Software updates", L"Skipped version", L"", L"Offer Again", L"update skip ignore release version", ActShowSkippedVersion },
		{ L"Archive Viewer", L"Temporary data", L"Clear recently opened entries", L"Frees the memory and the temporary files of entries that no tab shows.", L"Clear", L"cache delete temporary", ActClearArchiveCache },
	};
	return actions;
}

int CSettingsPage::S(int n) const { return m_Owner.S(n); }

BOOL CSettingsPage::CreatePage(CWnd* pParent, UINT nID)
{
	const CString strClass = AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(nullptr, IDC_ARROW));
	if (!CreateEx(WS_EX_CONTROLPARENT, strClass, Loc::T("settings.settings", L"Settings"), WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN, CRect(0, 0, 10, 10), pParent, nID)) return FALSE;
	m_Tips.Create(this, TTS_ALWAYSTIP | TTS_NOPREFIX);
	return TRUE;
}

void CSettingsPage::Clear()
{
	m_bFilling = true;
	// leave no focus on a control that is about to be destroyed
	CWnd* pFocus = GetFocus();
	if (pFocus && IsChild(pFocus)) SetFocus();
	for (auto& row : m_Rows)
		for (auto& part : row->part)
			if (part)
			{
				if (m_Tips.GetSafeHwnd()) m_Tips.DelTool(part.get());
				part->DestroyWindow();
			}
	m_Rows.clear();
	if (m_Shortcuts.GetSafeHwnd()) { m_Shortcuts.ShowWindow(SW_HIDE); m_Filter.ShowWindow(SW_HIDE); }
	m_bShortcuts = false;
	m_nScroll = 0;
	m_bFilling = false;
}

void CSettingsPage::AddRow(Kind kind, const std::wstring& title, const std::wstring& text)
{
	auto row = std::make_unique<Row>();
	row->kind = kind;
	row->title = title;
	row->text = text;
	m_Rows.push_back(std::move(row));
}

void CSettingsPage::AddSetting(const Settings::Def& def, bool bShowPath)
{
	AddRow(KIND_SETTING, def.Name(), def.Description());
	Row& row = *m_Rows.back();
	row.def = &def;
	if (bShowPath) row.path = std::wstring(def.CategoryName()) + L" > " + def.Section();
	CreateControls(m_Rows.size() - 1);
}

void CSettingsPage::AddAction(const ActionDef& action, bool bShowPath)
{
	AddRow(KIND_ACTION, action.Text("name"), action.Text("description"));
	Row& row = *m_Rows.back();
	row.action = &action;
	if (action.action == ActOpenFolder) row.text = PathUtils::GetVinaTextAppDataPath();
	if (action.action == ActOpenLogs) row.text = Log::Directory();
	if (action.action == ActOpenCrashFolder) row.text = std::wstring(CrashReporting::DatabaseDirectory());
	if (bShowPath) row.path = std::wstring(Settings::CategoryText(action.category)) + L" > " + Settings::SectionText(action.section);
	CreateControls(m_Rows.size() - 1);
}

const wchar_t* CSettingsPage::ActionDef::Text(const char* part) const
{
	const wchar_t* english = !strcmp(part, "name") ? name : !strcmp(part, "button") ? button : description;
	return *english ? Loc::T(("settings.action." + Loc::Slug(name) + "." + part).c_str(), english) : english;
}

void CSettingsPage::ShowCategory(const std::wstring& category, const std::string& focusId)
{
	SetRedraw(FALSE);
	Clear();
	m_Category = category;
	m_Query.clear();
	std::wstring description;
	for (const auto& c : Settings::Categories()) if (category == c.name) description = c.Description();
	AddRow(KIND_TITLE, Settings::CategoryText(category), description);
	if (category == L"Keyboard Shortcuts")
	{
		ShowShortcuts();
	}
	else
	{
		std::vector<std::wstring> sections;
		auto note = [&](const std::wstring& s) { if (std::find(sections.begin(), sections.end(), s) == sections.end()) sections.push_back(s); };
		for (const auto& d : Settings::Schema()) if (d.Visible() && category == d.category) note(d.section);
		for (const auto& a : Actions()) if (category == a.category) note(a.section);
		for (const auto& section : sections)
		{
			AddRow(KIND_SECTION, Settings::SectionText(section.c_str()));
			for (const auto& d : Settings::Schema())
				if (d.Visible() && category == d.category && section == d.section) AddSetting(d, false);
			for (const auto& a : Actions())
				if (category == a.category && section == a.section) AddAction(a, false);
			if (section == L"Font") AddRow(KIND_PREVIEW_FONT, Loc::T("settings.preview", L"Preview"));
			if (section == L"Theme" && category == L"Appearance") AddRow(KIND_PREVIEW_THEME, Loc::T("settings.preview", L"Preview"));
			if (section == L"Icons and toolbars") AddRow(KIND_PREVIEW_ICONS, Loc::T("settings.preview", L"Preview"));
		}
	}
	Finish();
	if (!focusId.empty()) FocusSetting(focusId);
}

void CSettingsPage::ShowSearch(const std::wstring& query)
{
	SetRedraw(FALSE);
	Clear();
	m_Query = query;
	m_nResults = 0;
	const int LIMIT = 60;
	AddRow(KIND_TITLE, Loc::T("settings.search_results", L"Search results"));
	for (const auto& d : Settings::Schema())
		if (d.Visible() && Settings::Matches(query, Settings::SearchText(d)))
			if (++m_nResults <= LIMIT) AddSetting(d, true);
	for (const auto& a : Actions())
		if (Settings::Matches(query, std::wstring(a.name) + L"\n" + a.description + L"\n" + a.Text("name") + L"\n" + a.Text("description") + L"\n" + a.category + L"\n" + a.section + L"\n" + a.keywords))
			if (++m_nResults <= LIMIT) AddAction(a, true);
	Row& title = *m_Rows.front();
	if (m_nResults == 0)
	{
		title.text = Loc::W("settings.no_settings_match", L"No settings match \"{1}\".", query);
		AddRow(KIND_MESSAGE, Loc::T("settings.check_the_spelling_or_try_another_word_for", L"Check the spelling or try another word, for example font, theme, tab or save."));
	}
	else
	{
		title.text = Loc::W("settings.found", L"{1} {1|setting|settings} found.", m_nResults);
		if (m_nResults > LIMIT) title.text += L" " + Loc::W("settings.the_first_are_shown_type_more_to_narrow_the", L"The first {1} are shown. Type more to narrow the search.", std::to_wstring(LIMIT));
	}
	Finish();
}

void CSettingsPage::Finish()
{
	for (auto& row : m_Rows) if (row->def) FillControl(*row);
	ApplyTheme();
	Layout();
	RefreshState();
	SetRedraw(TRUE);
	RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

void CSettingsPage::CreateControls(size_t index)
{
	Row& row = *m_Rows[index];
	auto id = [&](int part) { return ID_FIRST + static_cast<UINT>(index) * PART_COUNT + part; };
	const CRect rc(0, 0, 10, 10);
	auto button = [&](int part, const std::wstring& text, DWORD style)
	{
		auto p = std::make_unique<CButton>();
		p->Create(text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_NOTIFY | style, rc, this, id(part));
		row.part[part] = std::move(p);
	};
	auto edit = [&](DWORD style)
	{
		auto p = std::make_unique<CEdit>();
		p->CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), _T(""), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | style, rc, this, id(PART_MAIN));
		row.part[PART_MAIN] = std::move(p);
	};
	if (!row.path.empty()) button(PART_GOTO, row.path, BS_PUSHBUTTON);
	if (row.action)
	{
		if (row.action->action != ActNone) button(PART_MAIN, row.action->Text("button"), BS_PUSHBUTTON);
	}
	else if (row.def)
	{
		const Settings::Def& d = *row.def;
		switch (d.type)
		{
		case Settings::Type::Bool:
			button(PART_MAIN, d.Name(), BS_AUTOCHECKBOX);
			break;
		case Settings::Type::Enum:
		case Settings::Type::Font:
		{
			auto p = std::make_unique<CComboBox>();
			p->Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | (d.type == Settings::Type::Font ? CBS_SORT : 0), CRect(0, 0, 10, S(300)), this, id(PART_MAIN));
			row.part[PART_MAIN] = std::move(p);
			if (d.type == Settings::Type::Font)
			{
				// under the list: a sample text in the selected font, which can be typed over to try it (not saved)
				auto sample = std::make_unique<CEdit>();
				sample->CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), Loc::T("settings.font_sample_text", L"The quick brown fox jumps over the lazy dog 0123456789"),
					WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, rc, this, id(PART_SAMPLE));
				SetAccessibleName(sample->GetSafeHwnd(), Loc::F("settings.font_sample", L"Sample text: {1}", d.Name()));
				row.part[PART_SAMPLE] = std::move(sample);
			}
			break;
		}
		case Settings::Type::Int:
		{
			if (d.Is(Settings::Slider))
			{
				auto s = std::make_unique<CSliderCtrl>();
				s->Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS, rc, this, id(PART_SLIDER));
				s->SetRange(static_cast<int>(d.min), static_cast<int>(d.max));
				row.part[PART_SLIDER] = std::move(s);
			}
			edit(d.min < 0 ? 0 : ES_NUMBER);
			auto p = std::make_unique<CSpinButtonCtrl>();
			p->Create(WS_CHILD | WS_VISIBLE | UDS_ARROWKEYS | UDS_SETBUDDYINT | UDS_NOTHOUSANDS, rc, this, id(PART_SPIN));
			p->SetRange32(static_cast<int>(d.min), static_cast<int>(d.max));
			p->SetBuddy(row.part[PART_MAIN].get());
			row.part[PART_SPIN] = std::move(p);
			break;
		}
		case Settings::Type::Folder:
		case Settings::Type::File:
			edit(0);
			button(PART_BROWSE, L"...", BS_PUSHBUTTON);
			SetAccessibleName(row.part[PART_BROWSE]->GetSafeHwnd(), Loc::F("settings.browse", L"Browse: {1}", d.Name()));
			::SHAutoComplete(row.part[PART_MAIN]->GetSafeHwnd(), d.type == Settings::Type::Folder ? SHACF_FILESYS_DIRS : SHACF_FILESYSTEM);
			break;
		case Settings::Type::Color:
		case Settings::Type::ColorInt:
			button(PART_MAIN, Loc::T("settings.choose_color", L"Choose color"), BS_PUSHBUTTON);
			break;
		default:
			edit(0);
			break;
		}
		button(PART_RESET, L"\x21BA", BS_PUSHBUTTON);
		SetAccessibleName(row.part[PART_RESET]->GetSafeHwnd(), Loc::F("settings.reset_to_default", L"Reset to default: {1}", d.Name()));
		m_Tips.AddTool(row.part[PART_RESET].get(), (Loc::F("settings.reset_to_default", L"Reset to default: {1}", Settings::DisplayValue(d, d.def))).c_str());
		const std::wstring spoken = std::wstring(d.Name()) + (*d.description ? std::wstring(L". ") + d.Description() : std::wstring());
		if (row.part[PART_MAIN]) SetAccessibleName(row.part[PART_MAIN]->GetSafeHwnd(), spoken);
		if (row.part[PART_SLIDER]) SetAccessibleName(row.part[PART_SLIDER]->GetSafeHwnd(), spoken);
	}
	for (auto& part : row.part) if (part) part->SetFont(&m_Owner.m_Font, FALSE);
	if (row.part[PART_GOTO]) row.part[PART_GOTO]->SetFont(&m_Owner.m_Font, FALSE);
}

// the sample text box of a font setting shows its text in the selected font, larger than the dialog text
void CSettingsPage::UpdateSample(Row& row)
{
	CWnd* pSample = row.part[PART_SAMPLE].get();
	if (!pSample || !row.def) return;
	LOGFONT lf = {};
	m_Owner.m_Font.GetLogFont(&lf);
	lf.lfHeight = ::MulDiv(lf.lfHeight, 3, 2);
	lf.lfWeight = FW_NORMAL;
	lf.lfCharSet = DEFAULT_CHARSET;
	lf.lfQuality = CLEARTYPE_QUALITY;
	_tcsncpy_s(lf.lfFaceName, m_Owner.Value(row.def->id).c_str(), _TRUNCATE);
	auto font = std::make_unique<CFont>();
	if (!font->CreateFontIndirect(&lf)) return;
	pSample->SetFont(font.get(), TRUE);
	// the same margins whatever the font (an edit box sets them from each new font, differently after another one)
	pSample->SendMessage(EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELONG(S(6), S(6)));
	row.sampleFont = std::move(font);   // after SetFont: the box no longer uses the font it replaces
}

int CSettingsPage::SampleHeight() const
{
	LOGFONT lf = {};
	const_cast<CFont&>(m_Owner.m_Font).GetLogFont(&lf);
	return ::MulDiv(std::abs(lf.lfHeight), 3, 2) * 3 / 2 + S(12);
}

void CSettingsPage::FillControl(Row& row)
{
	const Settings::Def& d = *row.def;
	const std::wstring& value = m_Owner.Value(d.id);
	CWnd* pMain = row.part[PART_MAIN].get();
	if (!pMain) return;
	m_bFilling = true;
	switch (d.type)
	{
	case Settings::Type::Bool:
		static_cast<CButton*>(pMain)->SetCheck(value == L"1" ? BST_CHECKED : BST_UNCHECKED);
		break;
	case Settings::Type::Enum:
	{
		CComboBox& combo = static_cast<CComboBox&>(*pMain);
		if (combo.GetCount() == 0)
		{
			row.choiceValues.clear();
			for (const auto& c : m_Owner.ChoicesOf(d))
			{
				combo.AddString(c.label.c_str());
				row.choiceValues.push_back(c.value);
			}
			// the list is as wide as its longest text
			CClientDC dc(&combo);
			CFont* pOld = dc.SelectObject(&m_Owner.m_Font);
			int width = 0;
			for (const auto& c : m_Owner.ChoicesOf(d)) width = (std::max)(width, static_cast<int>(dc.GetTextExtent(c.label.c_str()).cx));
			dc.SelectObject(pOld);
			combo.SetDroppedWidth(width + ::GetSystemMetrics(SM_CXVSCROLL) + S(12));
		}
		const auto it = std::find(row.choiceValues.begin(), row.choiceValues.end(), value);
		combo.SetCurSel(it == row.choiceValues.end() ? -1 : static_cast<int>(it - row.choiceValues.begin()));
		break;
	}
	case Settings::Type::Font:
	{
		CComboBox& combo = static_cast<CComboBox&>(*pMain);
		if (combo.GetCount() == 0) for (const auto& f : InstalledFonts()) combo.AddString(f.c_str());
		combo.SetCurSel(combo.FindStringExact(-1, value.c_str()));
		UpdateSample(row);
		break;
	}
	case Settings::Type::Color:
	case Settings::Type::ColorInt:
		pMain->Invalidate();
		break;
	default:
	{
		CString old;
		pMain->GetWindowText(old);
		const std::wstring shown = Settings::ToShown(d, value);
		if (std::wstring(old) != shown) pMain->SetWindowText(shown.c_str());
		if (row.part[PART_SLIDER]) static_cast<CSliderCtrl*>(row.part[PART_SLIDER].get())->SetPos(_wtoi(value.c_str()));
		break;
	}
	}
	m_bFilling = false;
}

void CSettingsPage::UpdateRows()
{
	for (auto& row : m_Rows) if (row->def) FillControl(*row);
	Layout();
	RefreshState();
	Invalidate();
}

bool CSettingsPage::IsEnabled(const Row& row) const
{
	if (!row.def || !*row.def->parent) return true;
	return m_Owner.Value(row.def->parent) == L"1";
}

void CSettingsPage::RefreshState()
{
	for (auto& row : m_Rows)
	{
		if (!row->def) continue;
		const bool bDefault = m_Owner.Value(row->def->id) == m_Owner.m_Defaults.at(row->def->id);
		CWnd* pReset = row->part[PART_RESET].get();
		if (pReset && bDefault && GetFocus() == pReset && row->part[PART_MAIN]) row->part[PART_MAIN]->SetFocus();
		if (pReset) pReset->ShowWindow(bDefault ? SW_HIDE : SW_SHOWNA);
		const BOOL bEnabled = IsEnabled(*row);
		for (int i : { PART_MAIN, PART_BROWSE, PART_SPIN, PART_SLIDER, PART_SAMPLE })
			if (row->part[i] && row->part[i]->IsWindowEnabled() != bEnabled) row->part[i]->EnableWindow(bEnabled);
	}
	Invalidate(FALSE);
}

void CSettingsPage::ApplyTheme()
{
	const bool dark = m_Owner.m_Palette.dark;
	ThemeControl(*this, dark, L"DarkMode_Explorer");
	for (auto& row : m_Rows)
	{
		if (row->part[PART_MAIN]) { TCHAR c[16] = {}; ::GetClassName(row->part[PART_MAIN]->GetSafeHwnd(), c, 16); if (_tcsicmp(c, _T("Edit")) == 0) ThemeControl(*row->part[PART_MAIN], dark, L"DarkMode_CFD"); }
		if (row->part[PART_SPIN]) ThemeControl(*row->part[PART_SPIN], dark, L"DarkMode_Explorer");
		if (row->part[PART_SAMPLE]) ThemeControl(*row->part[PART_SAMPLE], dark, L"DarkMode_CFD");
		if (row->def && row->part[PART_MAIN] && (row->def->type == Settings::Type::Enum || row->def->type == Settings::Type::Font))
			ThemeControl(*row->part[PART_MAIN], dark, L"DarkMode_CFD");
	}
	if (m_Shortcuts.GetSafeHwnd())
	{
		ThemeControl(m_Filter, dark, L"DarkMode_CFD");
		const SettingsPalette& pal = m_Owner.m_Palette;
		ThemeControl(m_Shortcuts, dark, L"DarkMode_Explorer");
		m_Shortcuts.SetBkColor(pal.card);
		m_Shortcuts.SetTextBkColor(pal.card);
		m_Shortcuts.SetTextColor(pal.text);
	}
}

int CSettingsPage::TextHeight(CDC& dc, const std::wstring& text, int width, CFont* pFont) const
{
	if (text.empty()) return 0;
	CFont* pOld = dc.SelectObject(pFont);
	CRect rc(0, 0, (std::max)(width, 10), 0);
	dc.DrawText(text.c_str(), -1, &rc, DT_CALCRECT | DT_WORDBREAK | ResourceText::WrapFlag(text.c_str()) | DT_NOPREFIX);
	dc.SelectObject(pOld);
	return rc.Height();
}

std::wstring CSettingsPage::Description(const Row& row) const
{
	std::wstring text = row.text;
	// the state of the release check, as it is now (the window is told when it changes)
	if (row.action && row.action->action == ActCheckUpdates) return std::wstring(ReleaseChecker::Summary().GetString());
	if (row.action && row.action->action == ActShowSkippedVersion)
	{
		const CString skipped = ReleaseChecker::SkippedVersion();
		return skipped.IsEmpty() ? std::wstring(Loc::T("update.no_version_is_skipped", L"No version is skipped."))
			: Loc::W("update.version_is_skipped", L"Version {1} is skipped: automatic checks do not offer it. Checking for updates yourself still shows it.", std::wstring(skipped.GetString()));
	}
	if (row.def)
	{
		auto add = [&](const std::wstring& s) { if (!text.empty()) text += L" "; text += s; };
		if (row.def->Is(Settings::Restart)) add(Loc::T("settings.takes_effect_after_a_restart", L"Takes effect after a restart."));
		if (!IsEnabled(row))
			if (const Settings::Def* p = Settings::Find(row.def->parent)) add(Loc::F("settings.turn_on_to_use_this", L"Turn on \"{1}\" to use this.", p->Name()));
	}
	return text;
}

void CSettingsPage::Layout()
{
	if (!GetSafeHwnd()) return;
	CRect client;
	GetClientRect(&client);
	CClientDC dc(this);
	const int margin = S(24), pad = S(14), gap = S(4);
	const int width = (std::min)(static_cast<int>(client.Width()) - 2 * margin, S(900));
	if (width < S(80)) return;
	const int line = S(26);
	const int controlW = S(240);
	const bool narrow = width < S(520);
	const int resetW = S(28);
	int switchW = S(96);   // the switch and its word ("Desactivado" is longer than "Off")
	{
		CFont* pOld = dc.SelectObject(&m_Owner.m_Font);
		for (LPCTSTR word : { Loc::T("settings.on", L"On"), Loc::T("settings.off", L"Off") })
		{
			CRect r(0, 0, 0, 0);
			dc.DrawText(word, &r, DT_CALCRECT | DT_SINGLELINE);
			switchW = (std::max)(switchW, r.Width() + S(54));
		}
		dc.SelectObject(pOld);
	}
	int y = S(18);
	for (auto& p : m_Rows)
	{
		Row& row = *p;
		const int x = margin;
		row.rcError.SetRectEmpty();
		switch (row.kind)
		{
		case KIND_TITLE:
		{
			const int h1 = TextHeight(dc, row.title, width, &m_Owner.m_FontTitle), h2 = TextHeight(dc, row.text, width, &m_Owner.m_Font);
			row.rcTitle.SetRect(x, y, x + width, y + h1);
			row.rcText.SetRect(x, y + h1 + S(4), x + width, y + h1 + S(4) + h2);
			row.card.SetRect(x, y, x + width, row.rcText.bottom);
			y = row.card.bottom + S(12);
			break;
		}
		case KIND_SECTION:
		{
			const int h = TextHeight(dc, row.title, width, &m_Owner.m_FontBold);
			y += S(8);
			row.rcTitle.SetRect(x, y, x + width, y + h);
			row.card = row.rcTitle;
			y += h + S(8);
			break;
		}
		case KIND_MESSAGE:
		{
			const int h = TextHeight(dc, row.title, width, &m_Owner.m_Font);
			row.rcTitle.SetRect(x, y, x + width, y + h);
			row.card = row.rcTitle;
			y += h + S(8);
			break;
		}
		case KIND_PREVIEW_FONT:
		case KIND_PREVIEW_ICONS:
		case KIND_PREVIEW_THEME:
			row.card.SetRect(x, y, x + width, y + (row.kind == KIND_PREVIEW_FONT ? S(150) : row.kind == KIND_PREVIEW_THEME ? S(200) : S(170)));
			y = row.card.bottom + gap;
			break;
		default:
		{
			const int textW = narrow ? width - 2 * pad - resetW : width - 2 * pad - controlW - resetW - S(16);
			int top = y + pad;
			if (row.part[PART_GOTO])
			{
				CFont* pOld = dc.SelectObject(&m_Owner.m_Font);
				const int w = (std::min)(static_cast<int>(dc.GetTextExtent(row.path.c_str()).cx) + S(8), textW);
				dc.SelectObject(pOld);
				row.part[PART_GOTO]->MoveWindow(x + pad, top - m_nScroll, w, S(20), FALSE);
				top += S(22);
			}
			const std::wstring description = Description(row);
			const int h1 = TextHeight(dc, row.title, textW, &m_Owner.m_FontBold), h2 = TextHeight(dc, description, textW, &m_Owner.m_Font);
			row.rcTitle.SetRect(x + pad, top, x + pad + textW, top + h1);
			row.rcText.SetRect(x + pad, row.rcTitle.bottom + S(2), x + pad + textW, row.rcTitle.bottom + S(2) + h2);
			int bottom = h2 ? row.rcText.bottom : row.rcTitle.bottom;
			const bool hasControl = row.part[PART_MAIN] != nullptr;
			const int right = x + width - pad;
			int cy = y + pad;
			int cx = right - resetW - controlW;
			int cw = controlW;
			if (narrow)
			{
				cx = x + pad;
				cy = bottom + S(8);
				cw = (std::min)(controlW, width - 2 * pad - resetW);
				if (hasControl) bottom = cy + line;
			}
			else bottom = (std::max)(bottom, cy + line);
			const int sampleY = cy + line + S(6), sampleH = SampleHeight();
			if (row.part[PART_SAMPLE]) bottom = (std::max)(bottom, sampleY + sampleH);
			const std::wstring error = row.def ? m_Owner.ErrorOf(row.def->id) : std::wstring();
			if (!error.empty())
			{
				const int h = TextHeight(dc, error, width - 2 * pad, &m_Owner.m_Font);
				row.rcError.SetRect(x + pad, bottom + S(4), x + width - pad, bottom + S(4) + h);
				bottom = row.rcError.bottom;
			}
			row.card.SetRect(x, y, x + width, bottom + pad);
			y = row.card.bottom + gap;

			auto move = [&](int part, int px, int py, int w, int h) { if (row.part[part]) row.part[part]->MoveWindow(px, py - m_nScroll, w, h, FALSE); };
			move(PART_RESET, right - S(24), cy, S(24), line);
			const int cr = cx + cw;
			if (row.action) { if (hasControl) move(PART_MAIN, cr - S(120), cy, S(120), line); }
			else if (row.def)
			{
				switch (row.def->type)
				{
				case Settings::Type::Bool: move(PART_MAIN, cr - switchW, cy, switchW, line); break;
				case Settings::Type::Int:
				{
					const int spin = S(18), ew = S(80);
					move(PART_SPIN, cr - spin, cy, spin, line);
					move(PART_MAIN, cr - spin - ew, cy, ew, line);
					move(PART_SLIDER, cx, cy, cw - spin - ew - S(6), line);
					break;
				}
				case Settings::Type::Folder:
				case Settings::Type::File:
					move(PART_BROWSE, cr - S(32), cy, S(32), line);
					move(PART_MAIN, cx, cy, cw - S(38), line);
					break;
				case Settings::Type::Color:
				case Settings::Type::ColorInt: move(PART_MAIN, cr - S(72), cy, S(72), line); break;
				case Settings::Type::Double: move(PART_MAIN, cr - S(98), cy, S(98), line); break;
				case Settings::Type::Enum:
				case Settings::Type::Font:
					move(PART_MAIN, cx, cy, cw, S(300));
					move(PART_SAMPLE, cx, sampleY, cw, sampleH);
					break;
				default: move(PART_MAIN, cx, cy, cw, line); break;
				}
			}
			break;
		}
		}
	}
	m_nHeight = y + S(16);
	if (m_bShortcuts) { m_nHeight = 0; LayoutShortcuts(); }
	SCROLLINFO si = { sizeof(si), SIF_RANGE | SIF_PAGE };
	si.nMax = (std::max)(0, m_nHeight - 1);
	si.nPage = client.Height();
	SetScrollInfo(SB_VERT, &si);
	const int maxScroll = (std::max)(0, m_nHeight - static_cast<int>(client.Height()));
	if (m_nScroll > maxScroll) ScrollTo(maxScroll);
	Invalidate(FALSE);
}

void CSettingsPage::ScrollTo(int y)
{
	CRect client;
	GetClientRect(&client);
	y = (std::max)(0, (std::min)(y, m_nHeight - static_cast<int>(client.Height())));
	if (y == m_nScroll) return;
	const int dy = m_nScroll - y;
	m_nScroll = y;
	SetScrollPos(SB_VERT, y);
	ScrollWindowEx(0, dy, nullptr, nullptr, nullptr, nullptr, SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
	UpdateWindow();
}

void CSettingsPage::EnsureVisible(const Row& row)
{
	CRect client;
	GetClientRect(&client);
	if (row.card.top < m_nScroll) ScrollTo(row.card.top - S(8));
	else if (row.card.bottom > m_nScroll + client.Height()) ScrollTo(row.card.bottom - client.Height() + S(8));
}

bool CSettingsPage::FocusSetting(const std::string& id, bool bAtTop)
{
	for (auto& row : m_Rows)
		if (row->def && id == row->def->id)
		{
			if (bAtTop) ScrollTo(row->card.top - S(48)); // its section heading at the top of the page
			else EnsureVisible(*row);
			if (row->part[PART_MAIN] && row->part[PART_MAIN]->IsWindowEnabled()) row->part[PART_MAIN]->SetFocus();
			return true;
		}
	return false;
}

void CSettingsPage::FocusFirst()
{
	if (m_bShortcuts) { m_Filter.SetFocus(); return; }
	for (auto& row : m_Rows)
		if (row->part[PART_MAIN] && row->part[PART_MAIN]->IsWindowEnabled()) { row->part[PART_MAIN]->SetFocus(); return; }
}

void CSettingsPage::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (!m_Rows.empty()) { Layout(); RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN); }
}

void CSettingsPage::OnVScroll(UINT nSBCode, UINT nPos, CScrollBar*)
{
	CRect client;
	GetClientRect(&client);
	int y = m_nScroll;
	switch (nSBCode)
	{
	case SB_LINEUP: y -= S(40); break;
	case SB_LINEDOWN: y += S(40); break;
	case SB_PAGEUP: y -= client.Height(); break;
	case SB_PAGEDOWN: y += client.Height(); break;
	case SB_TOP: y = 0; break;
	case SB_BOTTOM: y = m_nHeight; break;
	case SB_THUMBTRACK:
	case SB_THUMBPOSITION:
	{
		SCROLLINFO si = { sizeof(si), SIF_TRACKPOS };
		GetScrollInfo(SB_VERT, &si, SIF_TRACKPOS);
		y = si.nTrackPos;
		break;
	}
	}
	ScrollTo(y);
}

void CSettingsPage::ScrollByWheel(short zDelta)
{
	ScrollTo(m_nScroll - ::MulDiv(zDelta, S(90), WHEEL_DELTA));
}

BOOL CSettingsPage::OnMouseWheel(UINT, short zDelta, CPoint)
{
	ScrollByWheel(zDelta);
	return TRUE;
}

void CSettingsPage::OnHScroll(UINT, UINT, CScrollBar* pScrollBar)
{
	int part = 0;
	Row* row = pScrollBar ? FromControl(pScrollBar->GetDlgCtrlID(), part) : nullptr;
	if (row && part == PART_SLIDER && !m_bFilling)
	{
		const std::wstring value = std::to_wstring(static_cast<CSliderCtrl*>(row->part[PART_SLIDER].get())->GetPos());
		if (value != m_Owner.Value(row->def->id))
		{
			SetFromControl(*row, value);
			FillControl(*row);
		}
	}
}

CSettingsPage::Row* CSettingsPage::FromControl(UINT nID, int& part)
{
	if (nID < ID_FIRST) return nullptr;
	const size_t index = (nID - ID_FIRST) / PART_COUNT;
	part = (nID - ID_FIRST) % PART_COUNT;
	return index < m_Rows.size() ? m_Rows[index].get() : nullptr;
}

void CSettingsPage::SetFromControl(Row& row, const std::wstring& value)
{
	const std::wstring before = m_Owner.ErrorOf(row.def->id);
	m_Owner.SetValue(row.def->id, value);
	if (before != m_Owner.ErrorOf(row.def->id) || row.def->type == Settings::Type::Bool) Layout(); // an error line or a dependent row changed
	RefreshState();
}

BOOL CSettingsPage::OnCommand(WPARAM wParam, LPARAM lParam)
{
	const UINT id = LOWORD(wParam), code = HIWORD(wParam);
	if (id == ID_FILTER && code == EN_CHANGE) { FillShortcuts(); return TRUE; }
	int part = 0;
	Row* row = FromControl(id, part);
	if (!row || m_bFilling) return CWnd::OnCommand(wParam, lParam);
	CWnd* pCtrl = row->part[part].get();
	if (part == PART_GOTO || part == PART_RESET || part == PART_BROWSE || row->action)
	{
		if (code == BN_SETFOCUS) { EnsureVisible(*row); return TRUE; }
		if (code != BN_CLICKED) return TRUE;
		if (part == PART_GOTO)
		{
			if (row->def) m_Owner.GoTo(row->def->id);
			else m_Owner.SelectCategory(row->action->category);
		}
		else if (row->action) m_Owner.RunAction(row->action->action);
		else if (part == PART_RESET)
		{
			SetFromControl(*row, m_Owner.m_Defaults.at(row->def->id));
			FillControl(*row);
		}
		else if (part == PART_BROWSE)
		{
			CString path;
			row->part[PART_MAIN]->GetWindowText(path);
			if (row->def->type == Settings::Type::Folder)
			{
				CFolderPickerDialog dlg(path, 0, this);
				if (dlg.DoModal() != IDOK) return TRUE;
				path = dlg.GetPathName();
			}
			else
			{
				CFileDialog dlg(TRUE, nullptr, path, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY, Loc::T("settings.programs_exe_exe_all_files", L"Programs (*.exe)|*.exe|All Files (*.*)|*.*||"), this);
				if (dlg.DoModal() != IDOK) return TRUE;
				path = dlg.GetPathName();
			}
			SetFromControl(*row, std::wstring(path));
			FillControl(*row);
		}
		return TRUE; // the row may be gone
	}
	if (part == PART_SAMPLE)
	{
		if (code == EN_SETFOCUS) EnsureVisible(*row);
		return TRUE;   // the sample text is for trying the font: it is not a value
	}
	if (part != PART_MAIN || !row->def) return CWnd::OnCommand(wParam, lParam);
	switch (row->def->type)
	{
	case Settings::Type::Bool:
		if (code == BN_SETFOCUS) EnsureVisible(*row);
		if (code == BN_CLICKED) SetFromControl(*row, static_cast<CButton*>(pCtrl)->GetCheck() == BST_CHECKED ? L"1" : L"0");
		break;
	case Settings::Type::Enum:
		if (code == CBN_SETFOCUS) EnsureVisible(*row);
		if (code == CBN_SELCHANGE)
		{
			const int sel = static_cast<CComboBox*>(pCtrl)->GetCurSel();
			if (sel >= 0 && sel < static_cast<int>(row->choiceValues.size())) SetFromControl(*row, row->choiceValues[sel]);
		}
		break;
	case Settings::Type::Font:
		if (code == CBN_SETFOCUS) EnsureVisible(*row);
		if (code == CBN_SELCHANGE)
		{
			CString name;
			const int sel = static_cast<CComboBox*>(pCtrl)->GetCurSel();
			if (sel >= 0) { static_cast<CComboBox*>(pCtrl)->GetLBText(sel, name); SetFromControl(*row, std::wstring(name)); UpdateSample(*row); }
		}
		break;
	case Settings::Type::Color:
	case Settings::Type::ColorInt:
		if (code == BN_SETFOCUS) EnsureVisible(*row);
		if (code == BN_CLICKED)
		{
			unsigned long color = 0;
			Settings::ParseColor(m_Owner.Value(row->def->id), color);
			CColorDialog dlg(color, CC_FULLOPEN, this);
			if (dlg.DoModal() == IDOK)
			{
				SetFromControl(*row, Settings::FormatColor(row->def->type, dlg.GetColor()));
				pCtrl->Invalidate();
			}
		}
		break;
	default:
		if (code == EN_SETFOCUS) EnsureVisible(*row);
		if (code == EN_CHANGE)
		{
			CString text;
			pCtrl->GetWindowText(text);
			SetFromControl(*row, Settings::FromShown(*row->def, std::wstring(text)));
			if (row->part[PART_SLIDER]) static_cast<CSliderCtrl*>(row->part[PART_SLIDER].get())->SetPos(_ttoi(text));
		}
		break;
	}
	return TRUE;
}

BOOL CSettingsPage::OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult)
{
	NMHDR* hdr = reinterpret_cast<NMHDR*>(lParam);
	int part = 0;
	Row* row = FromControl(static_cast<UINT>(hdr->idFrom), part);
	if (hdr->code == NM_CUSTOMDRAW && row && (part == PART_MAIN || part == PART_BROWSE || part == PART_RESET || part == PART_GOTO))
	{
		NMCUSTOMDRAW* p = reinterpret_cast<NMCUSTOMDRAW*>(lParam);
		const bool bColor = part == PART_MAIN && row->def && (row->def->type == Settings::Type::Color || row->def->type == Settings::Type::ColorInt);
		unsigned long color = 0;
		if (bColor) Settings::ParseColor(m_Owner.Value(row->def->id), color);
		*pResult = CDRF_DODEFAULT;
		if (p->dwDrawStage == CDDS_PREERASE || p->dwDrawStage == CDDS_PREPAINT)
			if (DrawThemedButton(m_Owner.m_Palette, p, m_Owner.m_Palette.card, false, part == PART_GOTO || part == PART_RESET, bColor, color, IconMgr.SystemDpi()))
				*pResult = CDRF_SKIPDEFAULT;
		return TRUE;
	}
	if (hdr->code == NM_SETFOCUS && row && part == PART_SLIDER) EnsureVisible(*row);
	return CWnd::OnNotify(wParam, lParam, pResult);
}

HBRUSH CSettingsPage::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	const SettingsPalette& pal = m_Owner.m_Palette;
	pDC->SetTextColor(pal.text);
	if (nCtlColor == CTLCOLOR_EDIT || nCtlColor == CTLCOLOR_LISTBOX)
	{
		pDC->SetBkColor(pal.field);
		return m_Owner.m_brField;
	}
	pDC->SetBkColor(pal.card); // sliders, disabled edits
	if (!pWnd->IsWindowEnabled()) pDC->SetTextColor(pal.secondary);
	return m_Owner.m_brCard;
}

// text with the words of the search marked (single line; longer texts are drawn without marks)
void CSettingsPage::DrawMarked(CDC& dc, const std::wstring& text, const CRect& rc, COLORREF color, CFont* pFont)
{
	CFont* pOld = dc.SelectObject(pFont);
	dc.SetTextColor(color);
	if (!m_Query.empty() && dc.GetTextExtent(text.c_str()).cx <= rc.Width())
	{
		CString lower(text.c_str()), query(m_Query.c_str());
		lower.MakeLower();
		query.MakeLower();
		int pos = 0;
		for (CString word = query.Tokenize(_T(" \t"), pos); !word.IsEmpty(); word = query.Tokenize(_T(" \t"), pos))
		{
			for (int at = lower.Find(word); at >= 0; at = lower.Find(word, at + 1))
			{
				const int x = dc.GetTextExtent(text.c_str(), at).cx, w = dc.GetTextExtent(text.c_str() + at, word.GetLength()).cx;
				dc.FillSolidRect(rc.left + x, rc.top, w, rc.Height(), m_Owner.m_Palette.mark);
			}
		}
	}
	dc.SetBkMode(TRANSPARENT);
	CRect r(rc);
	dc.DrawText(text.c_str(), -1, &r, DT_WORDBREAK | ResourceText::WrapFlag(text.c_str()) | DT_NOPREFIX);
	dc.SelectObject(pOld);
}

void CSettingsPage::PaintRow(CDC& dc, Row& row)
{
	const SettingsPalette& pal = m_Owner.m_Palette;
	auto off = [&](CRect rc) { rc.OffsetRect(0, -m_nScroll); return rc; };
	switch (row.kind)
	{
	case KIND_TITLE:
		DrawMarked(dc, row.title, off(row.rcTitle), pal.text, &m_Owner.m_FontTitle);
		DrawMarked(dc, row.text, off(row.rcText), pal.secondary, &m_Owner.m_Font);
		return;
	case KIND_SECTION:
		DrawMarked(dc, row.title, off(row.rcTitle), pal.text, &m_Owner.m_FontBold);
		return;
	case KIND_MESSAGE:
		DrawMarked(dc, row.title, off(row.rcTitle), pal.secondary, &m_Owner.m_Font);
		return;
	case KIND_PREVIEW_FONT: DrawFontPreview(dc, off(row.card)); return;
	case KIND_PREVIEW_ICONS: DrawIconPreview(dc, off(row.card)); return;
	case KIND_PREVIEW_THEME: DrawThemePreview(dc, off(row.card)); return;
	default: break;
	}
	const bool error = !row.rcError.IsRectEmpty();
	FillRound(dc, off(row.card), S(8), pal.card, error ? pal.error : pal.border);
	if (row.def && m_Owner.Value(row.def->id) != m_Owner.m_Baseline.at(row.def->id))
	{
		CRect bar(row.card.left, row.card.top + S(6), row.card.left + S(3), row.card.bottom - S(6)); // not applied yet
		dc.FillSolidRect(off(bar), pal.accent);
	}
	const bool enabled = IsEnabled(row);
	DrawMarked(dc, row.title, off(row.rcTitle), enabled ? pal.text : pal.secondary, &m_Owner.m_FontBold);
	DrawMarked(dc, Description(row), off(row.rcText), pal.secondary, &m_Owner.m_Font);
	if (error) DrawMarked(dc, m_Owner.ErrorOf(row.def->id), off(row.rcError), pal.error, &m_Owner.m_Font);
}

void CSettingsPage::OnPaint()
{
	CPaintDC paint(this);
	CRect client;
	GetClientRect(&client);
	CMemDC mem(paint, this);
	CDC& dc = mem.GetDC();
	dc.FillSolidRect(client, m_Owner.m_Palette.back);
	for (auto& row : m_Rows)
	{
		CRect card(row->card);
		card.OffsetRect(0, -m_nScroll);
		if (card.bottom >= 0 && card.top <= client.bottom) PaintRow(dc, *row);
	}
}

void CSettingsPage::DrawFontPreview(CDC& dc, const CRect& rc)
{
	const SettingsPalette& pal = m_Owner.m_Palette;
	const COLORREF back = ThemeMgr.Color(AppTheme::Role::Background);
	const bool dark = ThemeMgr.IsDark();
	FillRound(dc, rc, S(8), back, pal.border);
	LOGFONT lf = {};
	int points = _wtoi(m_Owner.Value("EditorFontPointSize").c_str());
	points = (std::max)(4, (std::min)(points, 72));
	lf.lfHeight = -::MulDiv(points, IconMgr.SystemDpi(), 72);
	lf.lfWeight = m_Owner.Value("EditorFontIsBold") == L"1" ? FW_BOLD : FW_NORMAL;
	lf.lfItalic = m_Owner.Value("EditorFontIsStalic") == L"1";
	lf.lfUnderline = m_Owner.Value("EditorFontIsUnderline") == L"1";
	lf.lfCharSet = DEFAULT_CHARSET;
	lf.lfQuality = CLEARTYPE_QUALITY;
	_tcsncpy_s(lf.lfFaceName, m_Owner.Value("EditorFontName").c_str(), _TRUNCATE);
	CFont font;
	font.CreateFontIndirect(&lf);
	const int saved = dc.SaveDC();
	dc.IntersectClipRect(rc.left + 2, rc.top + 2, rc.right - 2, rc.bottom - 2);
	dc.SelectObject(&font);
	dc.SetBkMode(TRANSPARENT);
	TEXTMETRIC tm;
	dc.GetTextMetrics(&tm);
	const int above = _wtoi(m_Owner.Value("LineSpaceAbove").c_str()), below = _wtoi(m_Owner.Value("LineSpaceBelow").c_str());
	const int step = tm.tmHeight + (std::max)(0, (std::min)(above, 50)) + (std::max)(0, (std::min)(below, 50));
	const COLORREF text = dark ? RGB(230, 230, 230) : RGB(20, 20, 20), comment = dark ? RGB(130, 170, 110) : RGB(0, 128, 0), key = dark ? RGB(110, 180, 250) : RGB(0, 0, 200);
	struct Line { const wchar_t* text; COLORREF color; };
	const Line lines[] = { { L"// Preview: 0123456789 {}[]() il1 O0", comment }, { L"int main()", key }, { L"{", text }, { L"    return Sum(40, 2);", text }, { L"}", text } };
	int y = rc.top + S(10);
	for (const Line& l : lines)
	{
		dc.SetTextColor(l.color);
		dc.TextOut(rc.left + S(14), y + (std::max)(0, above), l.text, static_cast<int>(wcslen(l.text)));
		y += step;
	}
	dc.RestoreDC(saved);
}

// the theme the settings on this page choose (not applied yet)
void CSettingsPage::DrawThemePreview(CDC& dc, const CRect& rc)
{
	AppTheme::Choice c;
	const std::wstring mode = m_Owner.Value("ThemeMode");
	c.mode = mode == L"1" ? AppTheme::Mode::Dark : mode == L"2" ? AppTheme::Mode::FollowWindows : AppTheme::Mode::Light;
	c.light = Syntax::ToUtf8(m_Owner.Value("LightTheme").c_str());
	c.dark = Syntax::ToUtf8(m_Owner.Value("DarkTheme").c_str());
	std::map<std::string, COLORREF> overrides;
	unsigned long accent = 0;
	if (m_Owner.Value("CustomAccentColor") == L"1" && Settings::ParseColor(m_Owner.Value("AccentColor"), accent)) overrides["accent"] = accent;
	const AppTheme::Definition* def = ThemeMgr.Find(ThemeMgr.EffectiveId(c));
	AppTheme::Palette p;
	std::wstring error;
	if (!def || !AppTheme::Resolve(*def, [](const std::string& id) { return ThemeMgr.Find(id); }, p, error, overrides))
	{
		FillRound(dc, rc, S(8), m_Owner.m_Palette.card, m_Owner.m_Palette.border);
		dc.SetTextColor(m_Owner.m_Palette.error);
		CRect r = rc;
		r.DeflateRect(S(14), S(10));
		dc.DrawText(def ? CString(error.c_str()) : CString(Loc::T("settings.this_theme_is_not_installed", L"This theme is not installed.")), r, DT_WORDBREAK | ResourceText::WrapFlag(def ? error.c_str() : Loc::T("settings.this_theme_is_not_installed", L"This theme is not installed.")) | DT_NOPREFIX);
		return;
	}
	CRect r = rc;
	r.DeflateRect(1, 1);
	const int saved = dc.SaveDC();
	CRgn rgn;
	rgn.CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, S(12), S(12));
	dc.SelectClipRgn(&rgn);
	CThemeManagerDlg::DrawPreview(dc, r, p, Syntax::FromUtf8(def->name));
	dc.RestoreDC(saved);
}

void CSettingsPage::DrawIconPreview(CDC& dc, const CRect& rc)
{
	const SettingsPalette& pal = m_Owner.m_Palette;
	FillRound(dc, rc, S(8), pal.card, pal.border);
	Icons::Settings s = IconMgr.GetSettings();
	s.iconTheme = m_Owner.Value("IconTheme").c_str();
	s.fileIcons = static_cast<Icons::FileIconMode>((std::max)(0, (std::min)(3, _wtoi(m_Owner.Value("FileIconMode").c_str()))));
	s.toolbarIconSize = _wtoi(m_Owner.Value("ToolbarIconSize").c_str());
	s.customColor = m_Owner.Value("CustomIconColor") == L"1";
	unsigned long color = 0;
	if (Settings::ParseColor(m_Owner.Value("IconColor"), color)) s.color = color;
	static const UINT commands[] = { ID_FILE_NEW, ID_FILE_OPEN, ID_FILE_SAVE, ID_EDIT_UNDO, ID_EDIT_REDO, ID_EDIT_CUT, ID_EDIT_COPY,
		ID_QUICK_SEARCH, ID_EDITOR_COMMENT, ID_OPTIONS_WRAPLINE, ID_VIEW_ZOOM_IN, ID_TB_OPEN_NEW_TERMINAL_WINDOWS, ID_EXPLORER_TB_DELETE };
	const int px = IconMgr.ScaleLogical(s.toolbarIconSize), cell = px + S(10), margin = S(12);
	int y = rc.top + margin;
	for (COLORREF bar : { CVisualManagerModern::ToolbarFace(), RGB(45, 45, 48) })
	{
		CRect row(rc.left + margin, y, rc.right - margin, y + cell);
		dc.FillSolidRect(row, bar);
		int x = row.left + (cell - px) / 2;
		for (UINT cmd : commands)
		{
			if (x + px > row.right) break;
			DrawImage(dc, IconMgr.GetForCommand(cmd, px, bar, &s), x, row.top + (cell - px) / 2);
			x += cell;
		}
		y += cell + S(4);
	}
	y += S(4);
	if (s.fileIcons == Icons::FileIconMode::System || s.fileIcons == Icons::FileIconMode::None)
	{
		dc.SetBkMode(TRANSPARENT);
		dc.SetTextColor(pal.secondary);
		CFont* pOld = dc.SelectObject(&m_Owner.m_Font);
		dc.TextOut(rc.left + margin, y, s.fileIcons == Icons::FileIconMode::System ? Loc::T("settings.file_icons_windows_system_icons", L"File icons: Windows system icons") : Loc::T("settings.file_icons_none", L"File icons: none"));
		dc.SelectObject(pOld);
		return;
	}
	static const TCHAR* files[] = { _T("main.cpp"), _T("util.h"), _T("app.py"), _T("index.ts"), _T("package.json"), _T("README.md"), _T("photo.png"), _T("notes.txt") };
	static const TCHAR* folders[] = { _T("src"), _T("include"), _T("build"), _T("test"), _T("docs"), _T("other") };
	const int fpx = IconMgr.ScaleLogical(16), fcell = fpx + S(8);
	int x = rc.left + margin;
	for (const TCHAR* f : files) { DrawImage(dc, IconMgr.GetFileIconImage(f, FALSE, fpx, s.fileIcons, pal.card), x, y); x += fcell; }
	for (const TCHAR* f : folders) { DrawImage(dc, IconMgr.GetFileIconImage(f, TRUE, fpx, s.fileIcons, pal.card), x, y); x += fcell; }
}

// keyboard shortcuts -------------------------------------------------------------------------------------------

void CSettingsPage::ShowShortcuts()
{
	m_bShortcuts = true;
	if (!m_Shortcuts.GetSafeHwnd())
	{
		m_Filter.CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), _T(""), WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL, CRect(0, 0, 10, 10), this, ID_FILTER);
		m_Filter.SetFont(&m_Owner.m_Font);
		m_Filter.SetCueBanner(Loc::T("settings.filter_commands_or_shortcuts", L"Filter commands or shortcuts"), TRUE);
		::SetWindowSubclass(m_Filter, HintProc, 1, reinterpret_cast<DWORD_PTR>(&m_Owner.m_Palette));
		SetAccessibleName(m_Filter, Loc::T("settings.filter_commands_or_shortcuts", L"Filter commands or shortcuts"));
		m_Shortcuts.Create(WS_CHILD | WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL, CRect(0, 0, 10, 10), this, ID_SHORTCUTS);
		m_Shortcuts.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
		m_Shortcuts.SetFont(&m_Owner.m_Font);
		SetAccessibleName(m_Shortcuts, Loc::T("settings.keyboard_shortcuts", L"Keyboard shortcuts"));
		m_Shortcuts.InsertColumn(0, Loc::T("settings.command", L"Command"), LVCFMT_LEFT, S(230));
		m_Shortcuts.InsertColumn(1, Loc::T("settings.menu", L"Menu"), LVCFMT_LEFT, S(170));
		m_Shortcuts.InsertColumn(2, Loc::T("settings.shortcut", L"Shortcut"), LVCFMT_LEFT, S(130));
		m_Shortcuts.InsertColumn(3, Loc::T("settings.also_used_by", L"Also used by"), LVCFMT_LEFT, S(190));
		// the commands come from the main menu
		std::function<void(HMENU, const CString&)> collect = [&](HMENU hMenu, const CString& path)
		{
			const int count = ::GetMenuItemCount(hMenu);
			for (int i = 0; i < count; ++i)
			{
				CString text;
				CMenu::FromHandle(hMenu)->GetMenuString(i, text, MF_BYPOSITION);
				if (text.IsEmpty()) continue;
				const int tab = text.Find(_T('\t'));
				const CString name = NoMnemonic(tab < 0 ? text : text.Left(tab)).c_str();
				if (HMENU hSub = ::GetSubMenu(hMenu, i))
				{
					collect(hSub, path.IsEmpty() ? name : path + _T(" > ") + name);
				}
				else if (const UINT id = ::GetMenuItemID(hMenu, i))
				{
					auto in = [&path](const wchar_t* menu) { return path.Find(NoMnemonic(menu).c_str()) >= 0; };
					if (in(Loc::T("menu.main.popup_open_recent", L"O&pen Recent")) || in(Loc::T("menu.main.popup_reload_with_character_set", L"Reload w&ith Character Set"))
						|| in(Loc::T("menu.main.popup_convert_to_character_set", L"C&onvert to Character Set"))) continue; // lists filled while the application runs
					m_ShortcutData.push_back({ name, path, tab < 0 ? CString() : text.Mid(tab + 1), CString() });
				}
			}
		};
		if (CWnd* pMain = AfxGetMainWnd()) if (HMENU hMenu = ::GetMenu(pMain->GetSafeHwnd())) collect(hMenu, CString());
		for (auto& a : m_ShortcutData)
		{
			if (a.key.IsEmpty()) continue;
			for (const auto& b : m_ShortcutData)
				if (&a != &b && a.key == b.key && (a.command != b.command || a.category != b.category))
					a.note += (a.note.IsEmpty() ? CString() : CString(_T(", "))) + b.command;
		}
		ApplyTheme();
	}
	FillShortcuts();
	m_Filter.ShowWindow(SW_SHOW);
	m_Shortcuts.ShowWindow(SW_SHOW);
}

void CSettingsPage::FillShortcuts()
{
	CString filter;
	m_Filter.GetWindowText(filter);
	m_Shortcuts.SetRedraw(FALSE);
	m_Shortcuts.DeleteAllItems();
	int n = 0;
	for (const auto& s : m_ShortcutData)
	{
		const CString all = s.command + _T("\n") + s.category + _T("\n") + s.key;
		if (!filter.IsEmpty() && !Settings::Matches(std::wstring(filter), std::wstring(all))) continue;
		m_Shortcuts.InsertItem(n, s.command);
		m_Shortcuts.SetItemText(n, 1, s.category);
		m_Shortcuts.SetItemText(n, 2, s.key);
		m_Shortcuts.SetItemText(n, 3, s.note);
		++n;
	}
	m_Shortcuts.SetRedraw(TRUE);
	m_Shortcuts.Invalidate();
}

void CSettingsPage::LayoutShortcuts()
{
	if (!m_Shortcuts.GetSafeHwnd() || m_Rows.empty()) return;
	CRect client;
	GetClientRect(&client);
	const int x = S(24), top = m_Rows.front()->card.bottom + S(12), w = client.Width() - 2 * x;
	m_Filter.MoveWindow(x, top, (std::min)(w, S(320)), S(25));
	m_Shortcuts.MoveWindow(x, top + S(34), w, (std::max)(S(60), static_cast<int>(client.Height()) - top - S(34) - S(16)));
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////// dialog

namespace
{
	const UINT WM_SETTINGS_DIALOG_THEME_CHANGED = DialogTheme::ThemeChangedMessage();
	const UINT WM_RELEASE_CHECK_CHANGED = ReleaseChecker::ChangedMessage();
}

BEGIN_MESSAGE_MAP(CSettingsCenterDlg, CDialogEx)
	ON_REGISTERED_MESSAGE(WM_SETTINGS_DIALOG_THEME_CHANGED, &CSettingsCenterDlg::OnApplicationThemeChanged)
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CSettingsCenterDlg::OnLanguageChanged)
	ON_REGISTERED_MESSAGE(WM_RELEASE_CHECK_CHANGED, &CSettingsCenterDlg::OnReleaseCheckChanged)
	ON_WM_CLOSE()
	ON_WM_DESTROY()
	ON_WM_SIZE()
	ON_WM_GETMINMAXINFO()
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_CTLCOLOR()
	ON_WM_MEASUREITEM()
	ON_WM_DRAWITEM()
	ON_WM_TIMER()
	ON_WM_SYSCOLORCHANGE()
	ON_LBN_SELCHANGE(IDC_NAV, &CSettingsCenterDlg::OnNavChanged)
	ON_EN_CHANGE(IDC_SEARCH, &CSettingsCenterDlg::OnSearchChanged)
	ON_BN_CLICKED(IDC_CLEAR, &CSettingsCenterDlg::OnClearSearch)
	ON_BN_CLICKED(IDC_APPLY_NOW, &CSettingsCenterDlg::OnApply)
	ON_BN_CLICKED(IDC_RESTORE, &CSettingsCenterDlg::OnRestoreDefaults)
END_MESSAGE_MAP()

CSettingsCenterDlg::CSettingsCenterDlg(const std::wstring& category, CWnd* pParent, const std::string& settingId)
	: CDialogEx(IDD_SETTINGS_CENTER, pParent), m_StartCategory(category), m_StartSetting(settingId), m_Page(*this)
{
}

int CSettingsCenterDlg::S(int n) const { return ::MulDiv(n, IconMgr.SystemDpi(), 96); }

BOOL CSettingsCenterDlg::OnInitDialog()
{
	CDialogEx::OnInitDialog();
	DialogTheme::Register(m_hWnd); // told when the application theme changes
	ReleaseChecker::SetListener(m_hWnd); // told when a release check starts or ends (Software updates)
	SetIcon(AfxGetApp()->LoadIcon(IDR_MAINFRAME), FALSE);
	SetIcon(AfxGetApp()->LoadIcon(IDR_MAINFRAME), TRUE);

	m_Baseline = m_Pending = AppSettingMgr.GetValues();
	// a theme of the other kind (settings of older versions): shown as the theme VinaText uses instead
	for (const char* id : { "LightTheme", "DarkTheme" })
		m_Baseline[id] = m_Pending[id] = std::wstring(Syntax::FromUtf8(ThemeMgr.ThemeOfKind(Syntax::ToUtf8(m_Baseline[id].c_str()), std::string(id) == "DarkTheme")));
	// older files keep the spelling language in lower case ("en-us"): use the spelling of Windows ("en-US")
	for (const auto& l : CSpellChecker::InstalledLanguages())
		if (_wcsicmp(l.first.c_str(), m_Baseline["LanguageSpellCheck"].c_str()) == 0) m_Baseline["LanguageSpellCheck"] = m_Pending["LanguageSpellCheck"] = l.first;
	m_Defaults = Settings::Defaults();

	NONCLIENTMETRICS ncm = { sizeof(ncm) };
	::SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
	LOGFONT lf = ncm.lfMessageFont;
	m_Font.CreateFontIndirect(&lf);
	lf.lfWeight = FW_SEMIBOLD;
	m_FontBold.CreateFontIndirect(&lf);
	lf.lfHeight = ::MulDiv(lf.lfHeight, 3, 2);
	m_FontTitle.CreateFontIndirect(&lf);

	const CRect rc(0, 0, 10, 10);
	m_Search.CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), _T(""), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, rc, this, IDC_SEARCH);
	m_Search.SetCueBanner(Loc::T("settings.search_settings_ctrl_f", L"Search settings (Ctrl+F)"), TRUE);
	::SetWindowSubclass(m_Search, HintProc, 1, reinterpret_cast<DWORD_PTR>(&m_Palette));
	SetAccessibleName(m_Search, Loc::T("settings.search_settings", L"Search settings"));
	m_ClearSearch.Create(_T("\x2715"), WS_CHILD | WS_TABSTOP, rc, this, IDC_CLEAR);
	SetAccessibleName(m_ClearSearch, Loc::T("settings.clear_search", L"Clear search"));
	m_Nav.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, rc, this, IDC_NAV);
	SetAccessibleName(m_Nav, Loc::T("settings.categories", L"Categories"));
	m_Page.CreatePage(this, IDC_PAGE);
	m_Restore.Create(Loc::T("settings.restore_defaults", L"&Restore Defaults..."), WS_CHILD | WS_VISIBLE | WS_TABSTOP, rc, this, IDC_RESTORE);
	m_Ok.Create(Loc::T("common.ok", L"OK"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, rc, this, IDOK);
	m_Cancel.Create(Loc::T("common.cancel", L"Cancel"), WS_CHILD | WS_VISIBLE | WS_TABSTOP, rc, this, IDCANCEL);
	m_Apply.Create(Loc::T("settings.apply", L"&Apply"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_DISABLED, rc, this, IDC_APPLY_NOW);
	for (CWnd* p : { static_cast<CWnd*>(&m_Search), static_cast<CWnd*>(&m_ClearSearch), static_cast<CWnd*>(&m_Nav), static_cast<CWnd*>(&m_Restore),
		static_cast<CWnd*>(&m_Ok), static_cast<CWnd*>(&m_Cancel), static_cast<CWnd*>(&m_Apply) }) p->SetFont(&m_Font, FALSE);
	m_Nav.SetItemHeight(0, S(36));
	for (const auto& c : Settings::Categories()) m_Nav.AddString(c.Name());

	SetWindowText(Loc::T("settings.settings_center", L"Settings Center"));

	m_bReady = true;
	ApplyTheme();
	RestorePlacement();
	Layout();
	SelectCategory(m_StartCategory.empty() ? Settings::Categories().front().name : m_StartCategory);
	if (!m_StartSetting.empty() && m_Page.FocusSetting(m_StartSetting, true)) return FALSE; // opened for one setting (View > Minimap > Settings)
	m_Search.SetFocus();
	return FALSE;
}

void CSettingsCenterDlg::RestorePlacement()
{
	CWinApp* pApp = AfxGetApp();
	const int w = pApp->GetProfileInt(_T("Settings"), _T("SettingsCenterWidth"), S(980)), h = pApp->GetProfileInt(_T("Settings"), _T("SettingsCenterHeight"), S(700));
	const int x = pApp->GetProfileInt(_T("Settings"), _T("SettingsCenterX"), INT_MIN), y = pApp->GetProfileInt(_T("Settings"), _T("SettingsCenterY"), INT_MIN);
	CRect rc(0, 0, (std::max)(w, S(640)), (std::max)(h, S(440)));
	if (x != INT_MIN) rc.OffsetRect(x, y);
	else
	{
		CRect parent;
		CWnd* pParent = GetParent() ? GetParent() : AfxGetMainWnd();
		if (pParent && pParent->GetSafeHwnd()) pParent->GetWindowRect(&parent);
		else GetDesktopWindow()->GetWindowRect(&parent);
		rc.OffsetRect(parent.CenterPoint().x - rc.Width() / 2, parent.CenterPoint().y - rc.Height() / 2);
	}
	// always fully on a monitor that exists
	MONITORINFO mi = { sizeof(mi) };
	::GetMonitorInfo(::MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST), &mi);
	CRect work(mi.rcWork);
	rc.right = rc.left + (std::min)(static_cast<int>(rc.Width()), static_cast<int>(work.Width()));
	rc.bottom = rc.top + (std::min)(static_cast<int>(rc.Height()), static_cast<int>(work.Height()));
	rc.OffsetRect((std::max)(0L, work.left - rc.left) - (std::max)(0L, rc.right - work.right), (std::max)(0L, work.top - rc.top) - (std::max)(0L, rc.bottom - work.bottom));
	MoveWindow(rc);
	if (pApp->GetProfileInt(_T("Settings"), _T("SettingsCenterMaximized"), 0)) ShowWindow(SW_MAXIMIZE);
}

void CSettingsCenterDlg::OnDestroy()
{
	ReleaseChecker::SetListener(nullptr);
	WINDOWPLACEMENT wp = { sizeof(wp) };
	if (m_bReady && GetWindowPlacement(&wp))
	{
		// normal position in screen coordinates (the work area may not start at 0,0)
		CRect rc;
		if (wp.showCmd == SW_SHOWMAXIMIZED || IsIconic()) rc = wp.rcNormalPosition;
		else GetWindowRect(&rc);
		CWinApp* pApp = AfxGetApp();
		pApp->WriteProfileInt(_T("Settings"), _T("SettingsCenterX"), rc.left);
		pApp->WriteProfileInt(_T("Settings"), _T("SettingsCenterY"), rc.top);
		pApp->WriteProfileInt(_T("Settings"), _T("SettingsCenterWidth"), rc.Width());
		pApp->WriteProfileInt(_T("Settings"), _T("SettingsCenterHeight"), rc.Height());
		pApp->WriteProfileInt(_T("Settings"), _T("SettingsCenterMaximized"), wp.showCmd == SW_SHOWMAXIMIZED);
	}
	m_bReady = false;
	KillTimer(TIMER_SEARCH);
	DialogTheme::Unregister(m_hWnd);
	CDialogEx::OnDestroy();
}

void CSettingsCenterDlg::ApplyTheme()
{
	m_Palette = SettingsPalette::Current();
	for (auto& b : { std::make_pair(&m_brBack, m_Palette.back), std::make_pair(&m_brSide, m_Palette.side), std::make_pair(&m_brCard, m_Palette.card), std::make_pair(&m_brField, m_Palette.field) })
	{
		b.first->DeleteObject();
		b.first->CreateSolidBrush(b.second);
	}
	const BOOL dark = m_Palette.dark;
	::DwmSetWindowAttribute(m_hWnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
	ThemeControl(m_Nav, m_Palette.dark, L"DarkMode_Explorer");
	ThemeControl(m_Search, m_Palette.dark, L"DarkMode_CFD");
	m_Page.ApplyTheme();
	RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

// this window itself: the list and the page are made again, the values that are not applied yet stay
LRESULT CSettingsCenterDlg::OnReleaseCheckChanged(WPARAM, LPARAM)
{
	// the Software updates rows describe the state of the check: drawn again with it
	if (m_Page.GetSafeHwnd()) m_Page.UpdateRows();
	return 0;
}

LRESULT CSettingsCenterDlg::OnLanguageChanged(WPARAM, LPARAM)
{
	SetWindowText(Loc::T("settings.settings_center", L"Settings Center"));
	SetAccessibleName(m_ClearSearch, Loc::T("settings.clear_search", L"Clear search"));
	SetAccessibleName(m_Nav, Loc::T("settings.categories", L"Categories"));
	const CString search = [this] { CString s; m_Search.GetWindowText(s); return s; }();
	m_Nav.ResetContent();
	for (const auto& c : Settings::Categories()) m_Nav.AddString(c.Name());
	Layout();
	if (search.IsEmpty()) SelectCategory(m_CurrentCategory);
	else m_Page.ShowSearch(std::wstring(search));
	return 0;
}

LRESULT CSettingsCenterDlg::OnApplicationThemeChanged(WPARAM, LPARAM)
{
	if (m_bReady) ApplyTheme();
	return 0;
}

void CSettingsCenterDlg::OnSysColorChange()
{
	CDialogEx::OnSysColorChange();
	if (m_bReady) ApplyTheme();
}

void CSettingsCenterDlg::Layout()
{
	if (!m_bReady) return;
	CRect rc;
	GetClientRect(&rc);
	const int header = S(60), footer = S(56), least = rc.Width() < S(760) ? S(180) : S(220);
	// texts of other languages can be longer: the list and the buttons are as wide as their texts
	CClientDC dc(this);
	CFont* pOldFont = dc.SelectObject(&m_Font);
	auto width = [&dc](LPCTSTR text) { CRect r(0, 0, 0, 0); dc.DrawText(text, &r, DT_CALCRECT | DT_SINGLELINE); return static_cast<int>(r.Width()); };
	auto buttonWidth = [&](const CButton& button, int atLeast) { CString s; button.GetWindowText(s); return (std::max)(atLeast, width(s) + S(28)); };
	int nav = least;
	for (const auto& c : Settings::Categories()) nav = (std::max)(nav, width(c.Name()) + S(58) + ::GetSystemMetrics(SM_CXVSCROLL));
	nav = (std::min)(nav, rc.Width() * 2 / 5);
	m_rcHeader.SetRect(0, 0, rc.right, header);
	m_rcFooter.SetRect(0, rc.bottom - footer, rc.right, rc.bottom);
	const int searchW = (std::min)(S(340), rc.Width() - S(300)), sh = S(25), sy = (header - sh) / 2;
	m_Search.MoveWindow(rc.right - S(24) - searchW, sy, searchW - S(30), sh);
	m_ClearSearch.MoveWindow(rc.right - S(24) - S(28), sy, S(28), sh);
	m_Nav.MoveWindow(0, header + 1, nav, rc.Height() - header - footer - 2);
	m_Page.MoveWindow(nav, header + 1, rc.Width() - nav, rc.Height() - header - footer - 2);
	const int bh = S(30), bw = (std::max)({ buttonWidth(m_Ok, S(88)), buttonWidth(m_Cancel, S(88)), buttonWidth(m_Apply, S(88)) }), restoreW = buttonWidth(m_Restore, S(150)), by = rc.bottom - footer + (footer - bh) / 2;
	dc.SelectObject(pOldFont);
	m_Restore.MoveWindow(S(16), by, restoreW, bh);
	int x = rc.right - S(24) - bw;
	m_Apply.MoveWindow(x, by, bw, bh); x -= bw + S(8);
	m_Cancel.MoveWindow(x, by, bw, bh); x -= bw + S(8);
	m_Ok.MoveWindow(x, by, bw, bh);
	m_rcStatus.SetRect(S(28) + restoreW, by, x - S(12), by + bh);
	Invalidate(FALSE);
}

void CSettingsCenterDlg::OnSize(UINT nType, int cx, int cy)
{
	CDialogEx::OnSize(nType, cx, cy);
	if (nType != SIZE_MINIMIZED) Layout();
}

void CSettingsCenterDlg::OnGetMinMaxInfo(MINMAXINFO* pInfo)
{
	CDialogEx::OnGetMinMaxInfo(pInfo);
	pInfo->ptMinTrackSize = CPoint(S(640), S(440));
}

void CSettingsCenterDlg::OnPaint()
{
	CPaintDC paint(this);
	CRect rc;
	GetClientRect(&rc);
	CMemDC mem(paint, this);
	CDC& dc = mem.GetDC();
	dc.FillSolidRect(rc, m_Palette.side);
	dc.FillSolidRect(m_rcHeader.left, m_rcHeader.bottom, rc.Width(), 1, m_Palette.border);
	dc.FillSolidRect(m_rcFooter.left, m_rcFooter.top - 1, rc.Width(), 1, m_Palette.border);
	const int px = S(24);
	DrawImage(dc, IconMgr.Get("app.settings", px, m_Palette.side), S(18), (m_rcHeader.Height() - px) / 2);
	dc.SetBkMode(TRANSPARENT);
	dc.SetTextColor(m_Palette.text);
	CFont* pOld = dc.SelectObject(&m_FontTitle);
	CRect title(S(54), 0, m_rcHeader.right, m_rcHeader.bottom);
	dc.DrawText(Loc::T("settings.settings_center", L"Settings Center"), &title, DT_VCENTER | DT_SINGLELINE);
	dc.SelectObject(&m_Font);
	const size_t changes = Settings::Changed(m_Baseline, m_Pending).size();
	if (changes)
	{
		CString text;
		text = m_Errors.empty() ? Loc::F("settings.changes_not_applied", L"{1} {1|change|changes} not applied", static_cast<int>(changes))
			: Loc::F("settings.changes_with_errors", L"{1} {1|change|changes} not applied, with errors", static_cast<int>(changes));
		dc.SetTextColor(m_Errors.empty() ? m_Palette.secondary : m_Palette.error);
		dc.DrawText(text, &m_rcStatus, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
	}
	dc.SelectObject(pOld);
}

HBRUSH CSettingsCenterDlg::OnCtlColor(CDC* pDC, CWnd*, UINT nCtlColor)
{
	pDC->SetTextColor(m_Palette.text);
	if (nCtlColor == CTLCOLOR_EDIT) { pDC->SetBkColor(m_Palette.field); return m_brField; }
	pDC->SetBkColor(m_Palette.side);
	return m_brSide;
}

void CSettingsCenterDlg::OnMeasureItem(int, LPMEASUREITEMSTRUCT p)
{
	p->itemHeight = S(36);
}

void CSettingsCenterDlg::OnDrawItem(int nID, LPDRAWITEMSTRUCT p)
{
	if (nID != IDC_NAV || p->itemID == static_cast<UINT>(-1)) return;
	CDC& dc = *CDC::FromHandle(p->hDC);
	CRect rc(p->rcItem);
	const bool selected = (p->itemState & ODS_SELECTED) != 0;
	dc.FillSolidRect(rc, m_Palette.side);
	CRect item(rc);
	item.DeflateRect(S(6), S(2));
	const COLORREF back = selected ? m_Palette.selection : m_Palette.side;
	if (selected)
	{
		FillRound(dc, item, S(8), back, back);
		dc.FillSolidRect(item.left, item.top + S(8), S(3), item.Height() - S(16), m_Palette.highContrast ? m_Palette.accentText : m_Palette.accent);
	}
	const int px = S(18);
	const auto& c = Settings::Categories()[p->itemID];
	DrawImage(dc, IconMgr.Get(c.icon, px, back), item.left + S(12), item.top + (item.Height() - px) / 2);
	dc.SetBkMode(TRANSPARENT);
	dc.SetTextColor(selected && m_Palette.highContrast ? m_Palette.accentText : m_Palette.text);
	CFont* pOld = dc.SelectObject(&m_Font);
	CRect text(item.left + S(40), item.top, item.right - S(4), item.bottom);
	dc.DrawText(c.Name(), -1, &text, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
	dc.SelectObject(pOld);
	if ((p->itemState & ODS_FOCUS) && !(p->itemState & ODS_NOFOCUSRECT))
	{
		CBrush brush(m_Palette.text);
		dc.FrameRect(item, &brush);
	}
}

BOOL CSettingsCenterDlg::OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult)
{
	NMHDR* hdr = reinterpret_cast<NMHDR*>(lParam);
	const UINT id = static_cast<UINT>(hdr->idFrom);
	if (hdr->code == NM_CUSTOMDRAW && (id == IDC_RESTORE || id == IDC_CLEAR || id == IDC_APPLY_NOW || id == IDOK || id == IDCANCEL))
	{
		NMCUSTOMDRAW* p = reinterpret_cast<NMCUSTOMDRAW*>(lParam);
		*pResult = CDRF_DODEFAULT;
		if (p->dwDrawStage == CDDS_PREERASE || p->dwDrawStage == CDDS_PREPAINT)
			if (DrawThemedButton(m_Palette, p, m_Palette.side, id == IDOK, false, false, 0, IconMgr.SystemDpi())) *pResult = CDRF_SKIPDEFAULT;
		return TRUE;
	}
	return CDialogEx::OnNotify(wParam, lParam, pResult);
}

BOOL CSettingsCenterDlg::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message == WM_KEYDOWN)
	{
		if (pMsg->wParam == _T('F') && ::GetKeyState(VK_CONTROL) < 0 && ::GetKeyState(VK_MENU) >= 0)
		{
			m_Search.SetFocus();
			m_Search.SetSel(0, -1);
			return TRUE;
		}
		if (pMsg->hwnd == m_Search.GetSafeHwnd())
		{
			if (pMsg->wParam == VK_ESCAPE && m_Search.GetWindowTextLength()) { OnClearSearch(); return TRUE; }
			if (pMsg->wParam == VK_RETURN || pMsg->wParam == VK_DOWN) { if (KillTimer(TIMER_SEARCH)) OnTimer(TIMER_SEARCH); m_Page.FocusFirst(); return TRUE; }
		}
		if (pMsg->wParam == VK_ESCAPE)
		{
			CWnd* pFocus = GetFocus();
			TCHAR szClass[32] = {};
			if (pFocus) ::GetClassName(pFocus->GetSafeHwnd(), szClass, 32);
			if (pFocus && _tcsicmp(szClass, _T("ComboBox")) == 0 && static_cast<CComboBox*>(pFocus)->GetDroppedState()) return CDialogEx::PreTranslateMessage(pMsg);
			OnClose();
			return TRUE;
		}
	}
	if (pMsg->message == WM_MOUSEWHEEL && m_Page.GetSafeHwnd())
	{
		// the wheel scrolls the page; it never changes a value by accident
		CPoint pt(GET_X_LPARAM(pMsg->lParam), GET_Y_LPARAM(pMsg->lParam));
		CRect rc;
		m_Page.GetWindowRect(&rc);
		TCHAR szClass[32] = {};
		::GetClassName(pMsg->hwnd, szClass, 32);
		const bool bList = _tcsicmp(szClass, _T("ComboLBox")) == 0 || _tcsicmp(szClass, WC_LISTVIEW) == 0
			|| (_tcsicmp(szClass, _T("ComboBox")) == 0 && ::SendMessage(pMsg->hwnd, CB_GETDROPPEDSTATE, 0, 0));
		if (rc.PtInRect(pt) && !bList)
		{
			m_Page.ScrollByWheel(GET_WHEEL_DELTA_WPARAM(pMsg->wParam));
			return TRUE;
		}
	}
	return CDialogEx::PreTranslateMessage(pMsg);
}

// navigation and search ---------------------------------------------------------------------------------------

void CSettingsCenterDlg::SelectCategory(const std::wstring& category, const std::string& id)
{
	KillTimer(TIMER_SEARCH);
	m_CurrentCategory = category;
	if (m_Search.GetWindowTextLength())
	{
		m_Search.SetWindowText(_T("")); // (the change is ignored: the category is shown below)
		KillTimer(TIMER_SEARCH);
	}
	m_ClearSearch.ShowWindow(SW_HIDE);
	m_Nav.SetCurSel(m_Nav.FindStringExact(-1, Settings::CategoryText(category)));
	m_Page.ShowCategory(category, id);
}

void CSettingsCenterDlg::GoTo(const std::string& id)
{
	if (const Settings::Def* pDef = Settings::Find(id)) SelectCategory(pDef->category, id);
}

void CSettingsCenterDlg::OnNavChanged()
{
	const int sel = m_Nav.GetCurSel();
	if (sel < 0) return;
	if (sel < static_cast<int>(Settings::Categories().size())) SelectCategory(Settings::Categories()[sel].name); // the list shows translated names
}

void CSettingsCenterDlg::OnSearchChanged()
{
	if (m_bReady) SetTimer(TIMER_SEARCH, 120, nullptr); // one rebuild after a burst of typing
}

void CSettingsCenterDlg::OnTimer(UINT_PTR nID)
{
	if (nID != TIMER_SEARCH) { CDialogEx::OnTimer(nID); return; }
	KillTimer(TIMER_SEARCH);
	CString text;
	m_Search.GetWindowText(text);
	text.Trim();
	if (text.IsEmpty())
	{
		m_ClearSearch.ShowWindow(SW_HIDE);
		m_Nav.SetCurSel(m_Nav.FindStringExact(-1, m_CurrentCategory.c_str()));
		m_Page.ShowCategory(m_CurrentCategory);
		return;
	}
	m_ClearSearch.ShowWindow(SW_SHOWNA);
	m_Nav.SetCurSel(-1);
	m_Page.ShowSearch(std::wstring(text));
}

void CSettingsCenterDlg::OnClearSearch()
{
	SelectCategory(m_CurrentCategory);
	m_Search.SetFocus();
}

// values ------------------------------------------------------------------------------------------------------

const std::wstring& CSettingsCenterDlg::Value(const std::string& id) const
{
	static const std::wstring empty;
	const auto it = m_Pending.find(id);
	return it == m_Pending.end() ? empty : it->second;
}

const std::wstring& CSettingsCenterDlg::ErrorOf(const std::string& id) const
{
	static const std::wstring empty;
	const auto it = m_Errors.find(id);
	return it == m_Errors.end() ? empty : it->second;
}

void CSettingsCenterDlg::SetValue(const std::string& id, const std::wstring& value)
{
	const Settings::Def* pDef = Settings::Find(id);
	if (!pDef) return;
	std::wstring canonical, error;
	if (Settings::Validate(*pDef, value, canonical, error))
	{
		m_Pending[id] = canonical;
		m_Errors.erase(id);
	}
	else
	{
		m_Pending[id] = value;
		m_Errors[id] = error;
	}
	Changed();
}

void CSettingsCenterDlg::Changed()
{
	m_Apply.EnableWindow(!Settings::Changed(m_Baseline, m_Pending).empty());
	InvalidateRect(m_rcStatus, FALSE);
}

std::vector<Settings::Choice> CSettingsCenterDlg::ChoicesOf(const Settings::Def& def) const
{
	const std::string id = def.id;
	std::vector<Settings::Choice> out;
	if (id == "IconTheme")
	{
		for (const auto& t : IconMgr.ApplicationThemes()) out.push_back({ std::wstring(t.first), std::wstring(t.second) });
	}
	else if (id == "DisplayLanguage")
	{
		for (const Loc::Language& l : Loc::Languages()) out.push_back({ std::wstring(CA2W(l.tag)), l.nativeName }); // each in its own language
	}
	else if (id == "LightTheme" || id == "DarkTheme")
	{
		// only the themes of that mode: light themes for light mode, dark themes for dark mode
		const bool dark = id == "DarkTheme";
		for (const AppTheme::Definition* t : ThemeMgr.Themes())
		{
			if (t->dark != dark) continue;
			std::wstring label = Syntax::FromUtf8(t->name).GetString();
			if (t->highContrast) label += Loc::W("theme.suffix_high_contrast", L" (high contrast)");
			out.push_back({ std::wstring(Syntax::FromUtf8(t->id)), label });
		}
	}
	else if (id == "SyntaxThemeId")
	{
		out.push_back({ L"", Loc::T("settings.automatic_follows_the_background", L"Automatic (follows the background)") });
		for (const Syntax::Theme* t : SyntaxEngineMgr.Themes())
			out.push_back({ std::wstring(Syntax::FromUtf8(t->id)), std::wstring(Syntax::FromUtf8(t->name)) });
	}
	else if (id == "LanguageSpellCheck")
	{
		for (const auto& l : CSpellChecker::InstalledLanguages()) out.push_back({ l.first, l.second });
	}
	else return def.Choices();
	return out;
}

// checks that need this computer (only for settings the user changed)
bool CSettingsCenterDlg::CheckSystem(const Settings::Def& def, const std::wstring& value, std::wstring& error) const
{
	if (*def.parent && Value(def.parent) != L"1") return true; // not in use
	if (def.type == Settings::Type::Font && !InstalledFonts().count(value)) error = Loc::T("settings.this_font_is_not_installed", L"This font is not installed.");
	else if (def.type == Settings::Type::Folder && std::string(def.id) == "LogDirectory") return true; // created when needed
	else if (def.type == Settings::Type::Folder && (value.empty() || !::PathIsDirectory(value.c_str()))) error = Loc::T("settings.this_folder_does_not_exist", L"This folder does not exist.");
	else if (def.type == Settings::Type::File && !value.empty() && (!::PathFileExists(value.c_str()) || ::PathIsDirectory(value.c_str()))) error = Loc::T("settings.this_file_does_not_exist", L"This file does not exist.");
	else if (def.Is(Settings::Dynamic))
	{
		bool found = false;
		for (const auto& c : ChoicesOf(def)) found = found || c.value == value;
		if (!found) error = std::string(def.id) == "LanguageSpellCheck" ? Loc::T("settings.this_language_is_not_installed_in_windows", L"This language is not installed in Windows.") : Loc::T("settings.this_theme_is_not_installed", L"This theme is not installed.");
	}
	return error.empty();
}

bool CSettingsCenterDlg::ValidateAll(Settings::Values& canonical)
{
	m_Errors.clear();
	canonical = m_Pending;
	for (const std::string& id : Settings::Changed(m_Baseline, m_Pending))
	{
		const Settings::Def& def = *Settings::Find(id);
		std::wstring text, error;
		if (Settings::Validate(def, m_Pending[id], text, error) && CheckSystem(def, text, error)) canonical[id] = text;
		else m_Errors[id] = error;
	}
	return m_Errors.empty();
}

CString CSettingsCenterDlg::ChangeList(const std::vector<std::string>& ids, const Settings::Values& from, const Settings::Values& to) const
{
	CString list;
	int n = 0;
	for (const std::string& id : ids)
	{
		if (n++ == 12) { list += Loc::F("common.and_more", L"... and {1} more", static_cast<int>(ids.size()) - 12); break; }
		const Settings::Def& def = *Settings::Find(id);
		list += CString(def.Name()) + _T(": ") + Settings::DisplayValue(def, from.at(id)).substr(0, 40).c_str() + _T(" \x2192 ") + Settings::DisplayValue(def, to.at(id)).substr(0, 40).c_str() + _T("\n");
	}
	list.TrimRight();
	return list;
}

// apply, save, cancel -----------------------------------------------------------------------------------------

bool CSettingsCenterDlg::Apply(bool bQuiet)
{
	Settings::Values canonical;
	if (!ValidateAll(canonical))
	{
		CString list;
		for (const auto& e : m_Errors) list += CString(Settings::Find(e.first)->Name()) + _T(": ") + e.second.c_str() + _T("\n");
		list.TrimRight();
		const std::string first = m_Errors.begin()->first;
		Msg::Show("Settings.Invalid", { { L"count", static_cast<int>(m_Errors.size()) }, { L"list", list } });
		GoTo(first);
		Changed();
		return false;
	}
	// state the application writes itself (Runtime: the times of the release check) can change while this window is
	// open: it is kept as it is now, never put back to what it was when the window opened
	const Settings::Values current = AppSettingMgr.GetValues();
	for (const auto& d : Settings::Schema())
		if (d.Is(Settings::Runtime) && current.count(d.id)) canonical[d.id] = m_Baseline[d.id] = current.at(d.id);
	const std::vector<std::string> ids = Settings::Changed(m_Baseline, canonical);
	m_Pending = canonical;
	if (ids.empty()) { Changed(); return true; }

	CWaitCursor wait;
	DWORD dwError = 0;
	if (!AppSettingMgr.SaveValues(canonical, dwError)) // saved first: a failure changes nothing
	{
		Msg::Show("Settings.Save.Failed", { { L"reason", Msg::SystemErrorText(dwError) } });
		return false;
	}
	AppSettingMgr.SetValues(canonical);
	m_Baseline = canonical;
	ApplyToApplication(ids);
	Log::Writef(Log::Level::Info, Log::Component::Settings, _T("%d settings were changed."), static_cast<int>(ids.size()));

	// this window takes the colors of the new theme when the main window tells it (OnApplicationThemeChanged)
	Changed();
	m_Page.UpdateRows();
	CString restart;
	for (const std::string& id : ids) if (Settings::Find(id)->Is(Settings::Restart)) restart += CString(_T("\n")) + Settings::Find(id)->Name();
	if (!restart.IsEmpty()) Msg::Show("Settings.Restart.Needed", { { L"list", restart } });
	else if (!bQuiet) Msg::Notify("Settings.Applied");
	return true;
}

void CSettingsCenterDlg::ApplyToApplication(const std::vector<std::string>& ids)
{
	bool bIndentation = false, bLook = false, bEditors = false, bLog = false, bPanes = false, bTheme = false, bSyntax = false, bLanguage = false;
	static const std::set<std::string> theme = { "ThemeMode", "LightTheme", "DarkTheme", "CustomAccentColor", "AccentColor" };
	static const std::set<std::string> look = { "ActiveTabColor", "IconTheme", "FileIconMode",
		"ToolbarIconSize", "ShowToolbarTooltips", "CustomIconColor", "IconColor" };
	static const std::set<std::string> editorElsewhere = { "UseLegacySyntaxEngine" };
	for (const std::string& id : ids)
	{
		const Settings::Def& def = *Settings::Find(id);
		const std::wstring category = def.category;
		if (look.count(id)) bLook = true;
		if (id == "UseCustomEditorTabSettings" || id == "EditorTabSpace" || id == "EditorTabWidth") bIndentation = true;
		if (category == L"Text Editor" || category == L"Appearance" || editorElsewhere.count(id)) bEditors = true;
		if (id.compare(0, 3, "Log") == 0) bLog = true;
		if (id.compare(0, 6, "Output") == 0 || category == L"Workspace" || category == L"Search and Navigation" || category == L"Markdown" || category == L"Text Compare") bPanes = true;
		if (theme.count(id)) bTheme = true;
		if (id == "DisplayLanguage") bLanguage = true;
		if (id == "SyntaxThemeId" || id == "SyncSyntaxTheme") bSyntax = true;
		if (id == "CheckForUpdates") ReleaseChecker::SettingsChanged();
	}
	if (bSyntax) AppTheme::ApplySyntaxTheme();
	if (bTheme)
	{
		// the whole window takes the new colors; nothing else is changed (see CMainFrame::OnApplicationThemeChanged)
		std::wstring error;
		ThemeMgr.Apply(AppTheme::ChoiceFromSettings(), &error);
		if (!error.empty()) Msg::Show("Theme.Fallback", { { L"reason", error } });
	}
	if (bLook)
		if (CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd())) pFrame->ApplyApplicationLook();
	if (bEditors) AppUtils::UpdateSettingsForVinatext(!bIndentation);
	else if (bPanes || bLog) AppUtils::UpdatePanesForSettings();
	if (bLog) Msg::ApplyLogSettings(false);
	if (bLanguage)
	{
		CString problem;
		if (!LanguageUI::Apply(&problem)) Msg::Show("Settings.Language.Failed", { { L"reason", problem } });
	}
}

void CSettingsCenterDlg::OnApply()
{
	Apply(false);
}

void CSettingsCenterDlg::OnOK()
{
	const bool bChanged = !Settings::Changed(m_Baseline, m_Pending).empty();
	if (bChanged && !Apply(false)) return;
	CDialogEx::OnOK();
}

void CSettingsCenterDlg::OnCancel()
{
	CDialogEx::OnCancel(); // the application was never changed by the pending values
}

bool CSettingsCenterDlg::CanClose()
{
	const size_t n = Settings::Changed(m_Baseline, m_Pending).size();
	if (n == 0) return true;
	switch (Msg::Show("Settings.Unsaved", { { L"count", static_cast<int>(n) } }))
	{
	case IDYES: return Apply(false);
	case IDNO: return true;
	default: return false;
	}
}

void CSettingsCenterDlg::OnClose()
{
	if (CanClose()) EndDialog(IDCANCEL);
}

// defaults, import, export, actions ---------------------------------------------------------------------------

void CSettingsCenterDlg::OnRestoreDefaults()
{
	CMenu menu;
	menu.CreatePopupMenu();
	CString category;
	category = Loc::F("settings.reset", L"Reset \"{1}\"...", CString(Settings::CategoryText(m_CurrentCategory)).GetString());
	menu.AppendMenu(MF_STRING | (m_CurrentCategory == L"Keyboard Shortcuts" ? MF_GRAYED : 0), 1, category);
	menu.AppendMenu(MF_STRING, 2, Loc::T("settings.reset_all_settings", L"Reset &All Settings..."));
	CRect rc;
	m_Restore.GetWindowRect(&rc);
	const int cmd = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_BOTTOMALIGN | TPM_LEFTALIGN, rc.left, rc.top, this);
	if (cmd == 1) ResetValues(m_CurrentCategory);
	else if (cmd == 2) ResetValues(std::wstring());
}

void CSettingsCenterDlg::ResetValues(const std::wstring& category)
{
	std::vector<std::string> ids;
	for (const auto& d : Settings::Schema())
		if (d.Visible() && (category.empty() || category == d.category) && Value(d.id) != m_Defaults.at(d.id)) ids.push_back(d.id);
	if (ids.empty()) { Msg::Show("Settings.Reset.Nothing"); return; }
	const CString list = ChangeList(ids, m_Pending, m_Defaults);
	const int answer = category.empty() ? Msg::Show("Settings.Reset.All", { { L"count", static_cast<int>(ids.size()) }, { L"list", list } })
		: Msg::Show("Settings.Reset.Category", { { L"count", static_cast<int>(ids.size()) }, { L"category", Settings::CategoryText(category) }, { L"list", list } });
	if (answer != IDYES) return;
	for (const std::string& id : ids) SetValue(id, m_Defaults.at(id));
	m_Page.UpdateRows();
}

void CSettingsCenterDlg::Export()
{
	CFileDialog dlg(FALSE, _T("json"), _T("vinatext-settings.json"), OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, Loc::T("settings.settings_files_json_json_all_files", L"Settings Files (*.json)|*.json|All Files (*.*)|*.*||"), this);
	if (dlg.DoModal() != IDOK) return;
	const CString path = dlg.GetPathName();
	DWORD dwError = 0;
	if (!Settings::WriteTextFile(std::wstring(path), Settings::SerializeExport(m_Baseline), false, dwError))
	{
		Msg::Show("Settings.Export.Failed", { { L"file", path }, { L"reason", Msg::SystemErrorText(dwError) } });
		return;
	}
	Msg::Show("Settings.Export.Done", { { L"file", path }, { L"notes", Settings::Changed(m_Baseline, m_Pending).empty() ? L"" : CString(L" ") + Loc::T("settings.export_not_applied", L"Changes that are not applied yet are not included either.") } });
}

void CSettingsCenterDlg::Import()
{
	CFileDialog dlg(TRUE, _T("json"), nullptr, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY, Loc::T("settings.settings_files_json_json_all_files", L"Settings Files (*.json)|*.json|All Files (*.*)|*.*||"), this);
	if (dlg.DoModal() != IDOK) return;
	const CString path = dlg.GetPathName();
	std::string text;
	std::wstring error;
	DWORD dwError = 0;
	Settings::Document doc;
	if (!Settings::ReadTextFile(std::wstring(path), text, dwError)) error = Msg::SystemErrorText(dwError);
	else Settings::Parse(text, doc, error, true);
	if (!error.empty())
	{
		Msg::Show("Settings.Import.Failed", { { L"file", path }, { L"reason", error } });
		return;
	}
	Settings::Values after = m_Pending;
	for (const auto& v : doc.values) after[v.first] = v.second;
	CString notes;
	if (!doc.unknown.empty()) { CString s; s = Loc::F("settings.unknown_settings_are_ignored", L"{1} unknown settings are ignored.\n", static_cast<int>(doc.unknown.size())); notes += s; }
	for (size_t i = 0; i < doc.issues.size() && i < 5; ++i) notes += Loc::F("settings.ignored", L"Ignored: {1}\n", doc.issues[i].text.c_str());
	const std::vector<std::string> ids = Settings::Changed(m_Pending, after);
	if (ids.empty()) { Msg::Show("Settings.Import.Nothing", { { L"notes", notes } }); return; }
	if (!notes.IsEmpty()) notes += _T("\n");
	if (Msg::Show("Settings.Import.Confirm", { { L"count", static_cast<int>(ids.size()) }, { L"list", ChangeList(ids, m_Pending, after) }, { L"notes", notes } }) != IDYES) return;
	for (const std::string& id : ids) SetValue(id, after[id]);
	m_Page.UpdateRows();
}

void CSettingsCenterDlg::RunAction(CSettingsPage::Action action)
{
	switch (action)
	{
	case CSettingsPage::ActSyntax:
	{
		CSyntaxConfigDlg dlg(CString(), this);
		dlg.DoModal();
		// that window saves its own settings (the color scheme): take over what it changed
		const Settings::Values now = AppSettingMgr.GetValues();
		for (const std::string& id : Settings::Changed(m_Baseline, now)) m_Baseline[id] = m_Pending[id] = now.at(id);
		Changed();
		m_Page.UpdateRows();
		break;
	}
	case CSettingsPage::ActThemes:
	{
		CThemeManagerDlg dlg(this);
		dlg.DoModal();
		// "Use This Theme" saves the theme settings: take over what it changed
		const Settings::Values now = AppSettingMgr.GetValues();
		for (const std::string& id : Settings::Changed(m_Baseline, now)) m_Baseline[id] = m_Pending[id] = now.at(id);
		Changed();
		m_Page.UpdateRows();
		break;
	}
	case CSettingsPage::ActOpenFolder:
		::ShellExecute(m_hWnd, _T("open"), PathUtils::GetVinaTextAppDataPath(), nullptr, nullptr, SW_SHOWNORMAL);
		break;
	case CSettingsPage::ActExport: Export(); break;
	case CSettingsPage::ActImport: Import(); break;
	case CSettingsPage::ActResetLayout:
		if (Msg::Show("Settings.Reset.Layout") == IDYES) EndDialog(RESULT_RESET_LAYOUT); // done by the main window
		break;
	case CSettingsPage::ActOpenLogs:
	{
		const std::wstring folder = Log::Directory();
		::CreateDirectoryW(folder.c_str(), nullptr);
		::ShellExecuteW(m_hWnd, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
		break;
	}
	case CSettingsPage::ActDeleteLogs:
		if (Msg::Show("Output.Logs.DeleteConfirm", { { L"folder", Log::Directory() } }) == IDYES) Log::DeleteFiles();
		break;
	case CSettingsPage::ActOpenCrashFolder: CrashReporting::OpenFolder(); break;
	case CSettingsPage::ActManageCrashReports: CrashReporting::OpenManager(false); break;
	case CSettingsPage::ActDeleteCrashReports:
		if (Msg::Show("Crash.DeleteAll.Confirm") == IDYES)
		{
			const int n = CrashReporting::DeleteAllReports();
			Msg::Notify("Crash.DeleteAll.Done", { { L"count", n } });
		}
		break;
	case CSettingsPage::ActClearArchiveCache:
		VirtualFile::Cache::Instance().Clear();
		Msg::Notify("Archive.Cache.Cleared");
		break;
	case CSettingsPage::ActCheckUpdates: ReleaseChecker::CheckNow(); break;   // the result comes later (OnReleaseCheckChanged)
	case CSettingsPage::ActShowSkippedVersion: ReleaseChecker::ShowSkippedVersionAgain(); break;
	default: break;
	}
}
