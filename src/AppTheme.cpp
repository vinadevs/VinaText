/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "AppTheme.h"
#include "SyntaxEngine.h"
#include "AppSettings.h"
#include <set>
#include <algorithm>
#include <cmath>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace AppTheme
{
	using R = Role;
	static std::wstring W(const std::string& s) { return std::wstring(Syntax::FromUtf8(s)); }

	// glue with the settings ----------------------------------------------------------------------------------

	Choice ChoiceFromSettings()
	{
		Choice c;
		const int mode = AppSettingMgr.m_nThemeMode;
		c.mode = mode == 1 ? Mode::Dark : mode == 2 ? Mode::FollowWindows : Mode::Light;
		c.light = Syntax::ToUtf8(AppSettingMgr.m_strLightTheme);
		c.dark = Syntax::ToUtf8(AppSettingMgr.m_strDarkTheme);
		c.customAccent = AppSettingMgr.m_bCustomAccentColor != FALSE;
		c.accent = AppSettingMgr.m_clrAccentColor;
		return c;
	}

	bool IsDarkActive()
	{
		return ThemeMgr.IsDark();
	}

	void ApplySyntaxTheme()
	{
		std::string id = AppSettingMgr.m_bSyncSyntaxTheme ? ThemeMgr.SyntaxThemeId() : std::string();
		if (!id.empty() && !SyntaxEngineMgr.FindTheme(id)) id.clear(); // the theme names a syntax theme that is not installed
		if (id.empty()) id = Syntax::ToUtf8(AppSettingMgr.m_strSyntaxThemeId);
		SyntaxEngineMgr.SetActiveThemeId(id);
	}

	// older code reads the background color and IS_LIGHT_THEME; the syntax engine reads its active theme
	void Manager::SyncSettings()
	{
		AppSettingMgr.m_AppThemeColor = static_cast<EDITOR_THEME_BACKGROUND_COLOR>(m_Active[Role::Background]);
		ApplySyntaxTheme();
	}

	// manager --------------------------------------------------------------------------------------------------

	Manager& Manager::Instance()
	{
		static Manager mgr;
		return mgr;
	}

	UINT Manager::ThemeChangedMessage()
	{
		static const UINT msg = ::RegisterWindowMessage(_T("VinaText.ApplicationThemeChanged"));
		return msg;
	}

	static CString WithSlash(CString s)
	{
		if (!s.IsEmpty() && s.Right(1) != _T("\\") && s.Right(1) != _T("/")) s += _T("\\");
		return s;
	}

	void Manager::Initialize(const CString& strPackagePath, const CString& strAppDataPath, const Choice& choice)
	{
		m_strBuiltInFolder = WithSlash(strPackagePath) + _T("themes\\");
		m_strUserFolder = WithSlash(strAppDataPath) + _T("themes\\");
		Reload();
		m_Choice = choice;
		std::wstring error;
		const std::string id = EffectiveId(choice);
		const Definition* def = Find(id);
		if (!def) def = Find(choice.mode == Mode::Dark ? "vinatext-dark" : "vinatext-light");
		std::map<std::string, COLORREF> overrides;
		if (choice.customAccent) overrides["accent"] = choice.accent;
		if (def && Activate(*def, overrides, &error))
		{
			m_strAppliedId = def->id;
			m_AppliedOverrides = overrides;
		}
	}

	void Manager::LoadFolder(const CString& strFolder, bool bBuiltIn)
	{
		WIN32_FIND_DATA fd;
		HANDLE h = ::FindFirstFile(strFolder + _T("*.json"), &fd);
		if (h == INVALID_HANDLE_VALUE) return;
		std::vector<CString> files;
		do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) files.push_back(fd.cFileName); } while (::FindNextFile(h, &fd));
		::FindClose(h);
		std::sort(files.begin(), files.end());
		for (const CString& name : files)
		{
			const CString path = strFolder + name;
			std::string text;
			std::vector<Issue> issues;
			auto def = std::make_unique<Definition>();
			if (!Syntax::ReadTextFile(path, MAX_THEME_FILE_BYTES + 1, text)) issues.push_back({ true, Loc::T("theme.the_file_cannot_be_read", L"The file cannot be read.") });
			else ParseDefinition(text, *def, issues);
			bool bad = false;
			for (const Issue& i : issues) bad = bad || i.error;
			if (!bad && Find(def->id))
			{
				if (bBuiltIn || Find(def->id)->builtIn) issues.push_back({ true, Loc::W("theme.a_theme_with_the_id_is_already_installed", L"A theme with the id \"{1}\" is already installed.", W(def->id)) }), bad = true;
			}
			if (bad)
			{
				std::wstring msg = std::wstring(path) + L": ";
				for (const Issue& i : issues) if (i.error) { msg += i.text; break; }
				m_LoadProblems.push_back(msg);
				continue;
			}
			def->builtIn = bBuiltIn;
			def->path = path;
			m_Themes.push_back(std::move(def));
		}
	}

	// "Windows System": the colors of the Windows settings (and of the Windows high contrast themes)
	void Manager::AddGeneratedThemes()
	{
		if (Find("windows-system")) return;
		auto def = std::make_unique<Definition>();
		def->id = "windows-system";
		def->name = "Windows System";
		def->description = "The colors of your Windows settings. Used automatically when Windows high contrast is on.";
		def->builtIn = true;
		def->highContrast = WindowsHighContrast();
		const COLORREF window = ::GetSysColor(COLOR_WINDOW), text = ::GetSysColor(COLOR_WINDOWTEXT), face = ::GetSysColor(COLOR_BTNFACE);
		def->dark = RelativeLuminance(window) < 0.18;
		def->syntaxTheme = def->highContrast ? (def->dark ? "high-contrast-dark" : "high-contrast-light") : "";
		auto& c = def->colors;
		c["background"] = window;
		c["foreground"] = text;
		c["accent"] = ::GetSysColor(COLOR_HIGHLIGHT);
		c["accent.foreground"] = ::GetSysColor(COLOR_HIGHLIGHTTEXT);
		c["surface"] = face;
		c["surface.raised"] = ::GetSysColor(COLOR_MENU);
		c["foreground.disabled"] = ::GetSysColor(COLOR_GRAYTEXT);
		c["selection.background"] = ::GetSysColor(COLOR_HIGHLIGHT);
		c["selection.foreground"] = ::GetSysColor(COLOR_HIGHLIGHTTEXT);
		c["menu.foreground"] = ::GetSysColor(COLOR_MENUTEXT);
		c["menu.hoverBackground"] = ::GetSysColor(COLOR_HIGHLIGHT);
		c["menu.hoverForeground"] = ::GetSysColor(COLOR_HIGHLIGHTTEXT);
		c["tooltip.background"] = ::GetSysColor(COLOR_INFOBK);
		c["tooltip.foreground"] = ::GetSysColor(COLOR_INFOTEXT);
		c["button.foreground"] = ::GetSysColor(COLOR_BTNTEXT);
		c["title.background"] = ::GetSysColor(COLOR_ACTIVECAPTION);
		c["title.foreground"] = ::GetSysColor(COLOR_CAPTIONTEXT);
		if (def->highContrast)
		{
			// high contrast: every text on its own system background, borders in the text color
			c["foreground.secondary"] = text;
			c["border"] = text;
			c["separator"] = text;
			c["hover"] = ::GetSysColor(COLOR_HIGHLIGHT);
			c["tab.inactiveForeground"] = text;
			c["panel.headerForeground"] = text;
			c["panel.selectionForeground"] = ::GetSysColor(COLOR_HIGHLIGHTTEXT);
			c["panel.inactiveSelection"] = ::GetSysColor(COLOR_HIGHLIGHT);
			c["button.background"] = face;
			c["toolbar.checked"] = ::GetSysColor(COLOR_HIGHLIGHT);
		}
		m_Themes.insert(m_Themes.begin(), std::move(def));
	}

	void Manager::Reload()
	{
		m_Themes.clear();
		m_LoadProblems.clear();
		LoadFolder(m_strBuiltInFolder, true);
		AddGeneratedThemes();
		LoadFolder(m_strUserFolder, false);
		// a user theme that extends a missing or circular base cannot be used
		for (size_t i = 0; i < m_Themes.size();)
		{
			Palette p;
			std::wstring error;
			if (!m_Themes[i]->builtIn && !ResolveDefinition(*m_Themes[i], p, error))
			{
				m_LoadProblems.push_back(m_Themes[i]->path + L": " + error);
				m_Themes.erase(m_Themes.begin() + i);
			}
			else ++i;
		}
	}

	std::vector<const Definition*> Manager::Themes() const
	{
		std::vector<const Definition*> out;
		for (const auto& t : m_Themes) out.push_back(t.get());
		std::stable_sort(out.begin(), out.end(), [](const Definition* a, const Definition* b)
		{
			if (a->builtIn != b->builtIn) return a->builtIn;
			return _stricmp(a->name.c_str(), b->name.c_str()) < 0;
		});
		return out;
	}

	const Definition* Manager::Find(const std::string& id) const
	{
		for (const auto& t : m_Themes) if (t->id == id) return t.get();
		return nullptr;
	}

	bool Manager::ResolveDefinition(const Definition& def, Palette& out, std::wstring& error) const
	{
		return Resolve(def, [this](const std::string& id) { return Find(id); }, out, error);
	}

	std::string Manager::SyntaxThemeId() const
	{
		return m_strActiveSyntax;
	}

	bool Manager::WindowsUsesLightApps()
	{
		DWORD value = 1, size = sizeof(value);
		if (::RegGetValue(HKEY_CURRENT_USER, _T("Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
			_T("AppsUseLightTheme"), RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS) return true;
		return value != 0;
	}

	bool Manager::WindowsHighContrast()
	{
		HIGHCONTRAST hc = { sizeof(hc) };
		return ::SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
	}

	std::string Manager::ThemeOfKind(const std::string& id, bool dark) const
	{
		const char* fallback = dark ? "vinatext-dark" : "vinatext-light";
		if (id.empty()) return fallback;
		const Definition* def = Find(id);
		return def && def->dark != dark ? fallback : id;
	}

	std::string Manager::EffectiveId(const Choice& choice) const
	{
		if (WindowsHighContrast()) return "windows-system";
		// light mode shows a light theme and dark mode a dark one (settings of older versions could pair them otherwise)
		switch (choice.mode)
		{
		case Mode::Dark: return ThemeOfKind(choice.dark, true);
		case Mode::FollowWindows: return WindowsUsesLightApps() ? ThemeOfKind(choice.light, false) : ThemeOfKind(choice.dark, true);
		case Mode::Light:
		default: return ThemeOfKind(choice.light, false);
		}
	}

	bool Manager::Activate(const Definition& def, const std::map<std::string, COLORREF>& overrides, std::wstring* error)
	{
		Palette p;
		std::wstring err;
		if (!Resolve(def, [this](const std::string& id) { return Find(id); }, p, err, overrides))
		{
			if (error) *error = err;
			return false;
		}
		if (memcmp(p.colors, m_Active.colors, sizeof(p.colors)) == 0 && p.dark == m_Active.dark
			&& p.highContrast == m_Active.highContrast && def.id == m_strActiveId && def.syntaxTheme == m_strActiveSyntax) return false;

		// the change: on any failure while the windows take the new colors, the old theme comes back
		const Palette old = m_Active;
		const std::string oldId = m_strActiveId, oldSyntax = m_strActiveSyntax;
		m_Active = p;
		m_strActiveId = def.id;
		m_strActiveSyntax = def.syntaxTheme;
		++m_nGeneration;
		SyncSettings();
		try
		{
			Notify();
		}
		catch (...)
		{
			m_Active = old;
			m_strActiveId = oldId;
			m_strActiveSyntax = oldSyntax;
			++m_nGeneration;
			SyncSettings();
			try { Notify(); } catch (...) {}
			if (error) *error = Loc::T("theme.the_theme_could_not_be_applied_the_previous", L"The theme could not be applied. The previous theme was restored.");
			return false;
		}
		return true;
	}

	void Manager::Notify()
	{
		if (m_bNotifying) return; // a window that reacts by changing the theme again
		CWnd* pMain = AfxGetMainWnd();
		if (!pMain || !::IsWindow(pMain->GetSafeHwnd())) return; // startup: windows read the colors when they are created
		m_bNotifying = true;
		struct Reset { bool& b; ~Reset() { b = false; } } reset{ m_bNotifying };
		pMain->SendMessage(ThemeChangedMessage());
	}

	bool Manager::Apply(const Choice& choice, std::wstring* error)
	{
		m_Choice = choice;
		const std::string id = EffectiveId(choice);
		const Definition* def = Find(id);
		std::wstring missing;
		if (!def)
		{
			missing = Loc::W("theme.the_theme_is_not_installed_the_default_theme", L"The theme \"{1}\" is not installed. The default theme is used.", W(id));
			def = Find(choice.mode == Mode::Dark ? "vinatext-dark" : "vinatext-light");
			if (!def) { if (error) *error = missing; return false; }
		}
		std::map<std::string, COLORREF> overrides;
		if (choice.customAccent) overrides["accent"] = choice.accent;
		m_bPreview = false;
		m_strAppliedId = def->id;
		m_AppliedOverrides = overrides;
		const bool changed = Activate(*def, overrides, error);
		if (error && !missing.empty() && error->empty()) *error = missing;
		return changed;
	}

	bool Manager::Preview(const Definition& def, std::wstring* error)
	{
		std::map<std::string, COLORREF> overrides;
		if (m_Choice.customAccent && def.colors.find("accent") == def.colors.end()) overrides["accent"] = m_Choice.accent;
		std::wstring err;
		const bool changed = Activate(def, overrides, &err);
		if (!err.empty()) { if (error) *error = err; return false; }
		m_bPreview = m_bPreview || changed;
		return true;
	}

	void Manager::EndPreview()
	{
		if (!m_bPreview) return;
		m_bPreview = false;
		if (const Definition* def = Find(m_strAppliedId))
		{
			const Definition copy = *def;
			Activate(copy, m_AppliedOverrides, nullptr);
		}
	}

	std::string Manager::UniqueId(const std::string& base) const
	{
		std::string root;
		for (char ch : base)
		{
			const unsigned char u = static_cast<unsigned char>(ch);
			if (isalnum(u)) root += static_cast<char>(tolower(u));
			else if (!root.empty() && root.back() != '-') root += '-';
		}
		while (!root.empty() && root.back() == '-') root.pop_back();
		if (root.empty()) root = "theme";
		if (root.size() > 56) root.resize(56);
		std::string id = root;
		for (int n = 2; Find(id); ++n) id = root + "-" + std::to_string(n);
		return id;
	}

	bool Manager::SaveUserTheme(const Definition& def, std::wstring& error)
	{
		if (!IsValidId(def.id)) { error = Loc::T("theme.the_theme_id_is_not_valid", L"The theme id is not valid."); return false; }
		const Definition* existing = Find(def.id);
		if (existing && existing->builtIn) { error = Loc::T("theme.built_in_themes_cannot_be_changed_duplicate", L"Built-in themes cannot be changed. Duplicate the theme to change it."); return false; }
		if (def.name.empty()) { error = Loc::T("theme.the_theme_needs_a_name", L"The theme needs a name."); return false; }
		Palette p;
		std::wstring resolveError;
		Definition copy = def;
		copy.builtIn = false;
		if (!ResolveDefinition(copy, p, resolveError)) { error = resolveError; return false; }
		::SHCreateDirectoryEx(nullptr, m_strUserFolder, nullptr);
		const CString path = m_strUserFolder + Syntax::FromUtf8(def.id) + _T(".json");
		if (!Syntax::WriteTextFileAtomic(path, WriteDefinition(copy))) { error = Loc::W("theme.the_theme_file_could_not_be_written", L"The theme file could not be written: {1}", std::wstring(path)); return false; }
		Reload();
		return true;
	}

	bool Manager::DeleteUserTheme(const std::string& id, std::wstring& error)
	{
		const Definition* def = Find(id);
		if (!def) { error = Loc::T("theme.this_theme_is_not_installed", L"This theme is not installed."); return false; }
		if (def->builtIn) { error = Loc::T("theme.built_in_themes_cannot_be_deleted", L"Built-in themes cannot be deleted."); return false; }
		for (const auto& t : m_Themes)
			if (t->extends == id) { error = Loc::W("theme.the_theme_is_based_on_this_theme_delete_or", L"The theme \"{1}\" is based on this theme. Delete or change it first.", W(t->name)); return false; }
		if (!::DeleteFile(def->path.c_str()) && ::GetLastError() != ERROR_FILE_NOT_FOUND)
		{
			error = Loc::W("theme.the_theme_file_could_not_be_deleted", L"The theme file could not be deleted: {1}", def->path);
			return false;
		}
		Reload();
		return true;
	}

	bool Manager::ImportTheme(const CString& strFile, std::string& importedId, std::wstring& error, bool bReplace)
	{
		WIN32_FILE_ATTRIBUTE_DATA fa;
		if (!::GetFileAttributesEx(strFile, GetFileExInfoStandard, &fa)) { error = Loc::T("theme.the_file_cannot_be_opened", L"The file cannot be opened."); return false; }
		if (fa.nFileSizeHigh || fa.nFileSizeLow > MAX_THEME_FILE_BYTES) { error = Loc::T("theme.the_file_is_too_large_for_a_theme_more", L"The file is too large for a theme (more than 256 KB)."); return false; }
		std::string text;
		if (!Syntax::ReadTextFile(strFile, MAX_THEME_FILE_BYTES + 1, text)) { error = Loc::T("theme.the_file_cannot_be_read", L"The file cannot be read."); return false; }
		Definition def;
		std::vector<Issue> issues;
		if (!ParseDefinition(text, def, issues))
		{
			for (const Issue& i : issues) if (i.error) { error = i.text; break; }
			return false;
		}
		const Definition* existing = Find(def.id);
		if (existing && (existing->builtIn || !bReplace))
		{
			def.id = UniqueId(def.id);
			if (existing->name == def.name) def.name += " (imported)";
		}
		if (!SaveUserTheme(def, error)) return false;
		importedId = def.id;
		return true;
	}

	bool Manager::ExportTheme(const std::string& id, const CString& strFile, std::wstring& error) const
	{
		const Definition* def = Find(id);
		if (!def) { error = Loc::T("theme.this_theme_is_not_installed", L"This theme is not installed."); return false; }
		// the file has every color, so it works where its base theme is not installed
		Palette p;
		if (!ResolveDefinition(*def, p, error)) return false;
		Definition out = *def;
		out.extends.clear();
		out.colors.clear();
		for (const RoleInfo& r : Roles()) out.colors[r.key] = p[r.role];
		if (!Syntax::WriteTextFileAtomic(strFile, WriteDefinition(out))) { error = Loc::T("theme.the_file_could_not_be_written", L"The file could not be written."); return false; }
		return true;
	}
}
