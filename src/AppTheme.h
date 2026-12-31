#pragma once
/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Application themes: the colors of every part of the VinaText window (frame, menus, toolbars, document tabs,
// panels, status bar, dialogs, viewers). The editor's code colors are the syntax themes (SyntaxEngine.h); an
// application theme names the syntax theme that goes with it.
//
//   Built-in themes : <Packages>\themes\*.json  (read only)
//   User themes     : <AppData>\themes\*.json
//
// A theme file names only the colors it changes. Every other color comes from the theme it extends, then from
// the rule of its role (Roles()): for example the menu background is the raised surface color unless the theme
// sets "menu.background". So a theme of four colors is complete.
//
// One manager (ThemeMgr) holds the active theme. It is the only place that decides colors: windows ask it while
// they paint and are told when it changes (Manager::ThemeChangedMessage).

#include <map>
#include <string>
#include <vector>
#include <memory>
#include <functional>

namespace AppTheme
{
	// semantic color roles; the order is the order of Roles()
	enum class Role : int
	{
		// global
		Background, Surface, SurfaceRaised, Foreground, ForegroundSecondary, ForegroundDisabled,
		Accent, AccentHover, AccentPressed, AccentForeground, Border, Separator, Focus,
		SelectionBackground, SelectionForeground, Hover,
		// main window
		FrameBackground, TitleBackground, TitleForeground, BorderActive, BorderInactive, MdiBackground,
		// menus
		MenuBarBackground, MenuBackground, MenuForeground, MenuHoverBackground, MenuHoverForeground,
		MenuDisabledForeground, MenuBorder, MenuSeparator,
		// toolbars
		ToolbarBackground, ToolbarHover, ToolbarPressed, ToolbarChecked, ToolbarCheckedBorder, ToolbarSeparator, ToolbarGripper,
		// document tabs
		TabBarBackground, TabActiveBackground, TabActiveForeground, TabInactiveBackground, TabInactiveForeground,
		TabHoverBackground, TabIndicator, TabModified, TabBorder,
		// panels
		PanelBackground, PanelForeground, PanelHeaderBackground, PanelHeaderForeground, PanelHeaderActiveBackground,
		PanelHeaderActiveForeground, PanelBorder, PanelSelection, PanelSelectionForeground, PanelInactiveSelection,
		// controls and dialogs
		DialogBackground, InputBackground, InputForeground, InputBorder, InputFocusBorder,
		ButtonBackground, ButtonForeground, ButtonHover, ButtonPrimaryBackground, ButtonPrimaryForeground,
		// status bar
		StatusBackground, StatusForeground, StatusSeparator,
		// tooltips
		TooltipBackground, TooltipForeground, TooltipBorder,
		// notifications
		Information, Success, Warning, Error,
		// editor minimap
		MinimapBackground, MinimapForeground, MinimapViewport, MinimapViewportHover, MinimapViewportBorder,
		MinimapSeparator, MinimapSearch, MinimapBookmark, MinimapModified, MinimapSaved, MinimapDiagnostic,
		Count
	};

	struct RoleInfo
	{
		Role role;
		const char* key;          // name in theme files, e.g. "menu.background"
		const wchar_t* group;     // Global, Main Window, Menus, Toolbars, Tabs, Panels, Dialogs, Status Bar, Tooltips, Notifications
		const wchar_t* name;      // shown in the Theme Designer
		const wchar_t* description;
		const char* rule;         // the color when the theme does not set it: "=role.key", "mix:a.key,b.key,percent of b",
		                          // "contrast:a.key" (black or white text on a), "#RRGGBB", or "" (required)
	};
	const std::vector<RoleInfo>& Roles();
	const RoleInfo* FindRole(const std::string& key);
	const RoleInfo& Info(Role role);
	// in the current language
	const wchar_t* RoleName(Role role);
	const wchar_t* RoleGroup(Role role);
	const wchar_t* RoleDescription(Role role);

	// a theme as written in its file
	struct Definition
	{
		std::string id, name, version, author, description, extends, syntaxTheme;
		bool dark = false;
		bool highContrast = false;
		bool builtIn = false;     // shipped with VinaText: not changed or deleted
		std::wstring path;        // the file it came from (empty: made by the program)
		std::map<std::string, COLORREF> colors; // only the colors the file sets
	};

	// every role resolved to a color
	struct Palette
	{
		COLORREF colors[static_cast<int>(Role::Count)] = {};
		bool dark = false;
		bool highContrast = false;
		bool given[static_cast<int>(Role::Count)] = {}; // set by the theme file (or an override), not made by a rule
		COLORREF operator[](Role r) const { return colors[static_cast<int>(r)]; }
		COLORREF& operator[](Role r) { return colors[static_cast<int>(r)]; }
	};

	struct Issue { bool error; std::wstring text; }; // a problem found in a theme file

	// theme files: reading and writing (no file access; see Manager for that)
	constexpr int SCHEMA_VERSION = 1;
	constexpr size_t MAX_THEME_FILE_BYTES = 256 * 1024;
	bool ParseDefinition(const std::string& json, Definition& out, std::vector<Issue>& issues); // false: errors
	std::string WriteDefinition(const Definition& def);
	bool IsValidId(const std::string& id);
	bool ParseHexColor(const std::string& text, COLORREF& out);
	std::string HexColor(COLORREF c);

	// resolving: the theme's colors, then those of the themes it extends, then the rules of the roles
	// lookup: finds a theme by id (nullptr: unknown). false when a base is missing or the chain is circular.
	bool Resolve(const Definition& def, const std::function<const Definition*(const std::string&)>& lookup,
		Palette& out, std::wstring& error, const std::map<std::string, COLORREF>& overrides = {});

	// readability
	double RelativeLuminance(COLORREF c);                                // 0 (black) .. 1 (white), WCAG
	double ContrastRatio(COLORREF a, COLORREF b);                       // 1 .. 21 (WCAG)
	struct ContrastCheck { Role text, back; double minimum; };
	const std::vector<ContrastCheck>& ContrastChecks();                  // the pairs the Theme Designer checks
	COLORREF Mix(COLORREF a, COLORREF b, int percentB);

#ifndef APPTHEME_STANDALONE // the rest needs MFC and the application
	// how the active theme is chosen (setting ThemeMode)
	enum class Mode : int { Light = 0, Dark = 1, FollowWindows = 2 };

	struct Choice
	{
		Mode mode = Mode::Light;
		std::string light = "vinatext-light", dark = "vinatext-dark";
		bool customAccent = false;
		COLORREF accent = RGB(0, 120, 212);
	};

	// glue with the settings (AppSettingMgr)
	Choice ChoiceFromSettings();
	bool IsDarkActive();
	void ApplySyntaxTheme(); // the editor's code colors: the theme's own when synced, else the chosen syntax theme

	class Manager
	{
	public:
		static Manager& Instance();

		// startup, before the main window is created: loads the themes and makes the chosen one active
		void Initialize(const CString& strPackagePath, const CString& strAppDataPath, const Choice& choice);
		void Reload(); // reads the theme folders again (after import, save, delete)

		// the themes (built-in first, then the user's, each sorted by name)
		std::vector<const Definition*> Themes() const;
		const Definition* Find(const std::string& id) const;
		// the theme of light (dark = false) or dark mode: id, unless it is an installed theme of the other kind (then
		// VinaText Light or VinaText Dark). A theme that is not installed is left as it is (it falls back when applied).
		std::string ThemeOfKind(const std::string& id, bool dark) const;

		// the active theme
		const Palette& Active() const { return m_Active; }
		COLORREF Color(Role role) const { return m_Active[role]; }
		bool IsDark() const { return m_Active.dark; }
		bool IsHighContrast() const { return m_Active.highContrast; }
		const std::string& ActiveId() const { return m_strActiveId; }
		std::string SyntaxThemeId() const;          // the syntax theme that goes with the active theme ("" none)
		unsigned Generation() const { return m_nGeneration; } // changes with every change of the active theme

		// the theme chosen by the settings (Windows high contrast wins over every choice)
		std::string EffectiveId(const Choice& choice) const;
		static bool WindowsUsesLightApps();
		static bool WindowsHighContrast();

		// makes the chosen theme active and tells the application. false: nothing changed (or an error, see error)
		bool Apply(const Choice& choice, std::wstring* error = nullptr);
		// a theme shown for a moment (Settings Center, Theme Designer); EndPreview goes back to the applied one
		bool Preview(const Definition& def, std::wstring* error = nullptr);
		void EndPreview();
		bool InPreview() const { return m_bPreview; }

		// user themes
		bool SaveUserTheme(const Definition& def, std::wstring& error);   // AppData\themes\<id>.json
		bool DeleteUserTheme(const std::string& id, std::wstring& error);
		bool ImportTheme(const CString& strFile, std::string& importedId, std::wstring& error, bool bReplace = false);
		bool ExportTheme(const std::string& id, const CString& strFile, std::wstring& error) const;
		std::string UniqueId(const std::string& base) const;           // a free id ("my-theme", "my-theme-2", ...)
		bool ResolveDefinition(const Definition& def, Palette& out, std::wstring& error) const;
		CString UserFolder() const { return m_strUserFolder; }

		// diagnostics of the last load (files that were skipped and why)
		const std::vector<std::wstring>& LoadProblems() const { return m_LoadProblems; }

		// message sent to the main window after the active theme changed (wParam 0, lParam 0)
		static UINT ThemeChangedMessage();

	private:
		Manager() = default;
		void LoadFolder(const CString& strFolder, bool bBuiltIn);
		void AddGeneratedThemes();
		bool Activate(const Definition& def, const std::map<std::string, COLORREF>& overrides, std::wstring* error);
		void Notify();
		void SyncSettings();

		std::vector<std::unique_ptr<Definition>> m_Themes;
		std::vector<std::wstring> m_LoadProblems;
		CString m_strBuiltInFolder, m_strUserFolder;
		Choice m_Choice;
		Palette m_Active;
		std::string m_strActiveId, m_strActiveSyntax;
		std::string m_strAppliedId;           // the theme of the last Apply (preview goes back to it)
		std::map<std::string, COLORREF> m_AppliedOverrides;
		bool m_bPreview = false;
		bool m_bNotifying = false;
		unsigned m_nGeneration = 0;
	};
#endif
}

#ifndef APPTHEME_STANDALONE
#define ThemeMgr AppTheme::Manager::Instance()
#define THEME_COLOR(role) ThemeMgr.Color(AppTheme::Role::role)
#endif
