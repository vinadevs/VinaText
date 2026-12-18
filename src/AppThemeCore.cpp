/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// The parts of the application themes that need no window and no MFC: the color roles and their rules, theme
// files (reading, checking, writing), inheritance and contrast. Unit tests build this file alone
// (tests/themes, with APPTHEME_STANDALONE defined).

#include "stdafx.h" // the unit tests build with a small stdafx.h of their own (tests/themes)
#include "AppTheme.h"
#include "Localization.h"
#include "json\picojson.h"
#include <set>
#include <algorithm>
#include <cmath>

namespace AppTheme
{
	using R = Role;

	// role, key, group, name, description, rule
	const std::vector<RoleInfo>& Roles()
	{
		static const std::vector<RoleInfo> roles = {
			{ R::Background, "background", L"Global", L"Background", L"The main background: editor area, lists, fields.", "" },
			{ R::Surface, "surface", L"Global", L"Surface", L"Toolbars, tab strip, panel headers, status bar, dialogs.", "mix:background,foreground,5" },
			{ R::SurfaceRaised, "surface.raised", L"Global", L"Raised surface", L"Menus and tooltips.", "mix:background,foreground,3" },
			{ R::Foreground, "foreground", L"Global", L"Text", L"The main text color.", "" },
			{ R::ForegroundSecondary, "foreground.secondary", L"Global", L"Secondary text", L"Hints, inactive tabs, descriptions.", "mix:foreground,background,32" },
			{ R::ForegroundDisabled, "foreground.disabled", L"Global", L"Disabled text", L"Commands that cannot be used now.", "mix:foreground,background,58" },
			{ R::Accent, "accent", L"Global", L"Accent", L"Selected items, default buttons, focus.", "" },
			{ R::AccentHover, "accent.hover", L"Global", L"Accent (hover)", L"", "mix:accent,foreground,15" },
			{ R::AccentPressed, "accent.pressed", L"Global", L"Accent (pressed)", L"", "mix:accent,foreground,30" },
			{ R::AccentForeground, "accent.foreground", L"Global", L"Text on accent", L"", "contrast:accent" },
			{ R::Border, "border", L"Global", L"Border", L"Frames of fields, menus and panels.", "mix:background,foreground,20" },
			{ R::Separator, "separator", L"Global", L"Separator", L"Lines between groups.", "mix:background,foreground,13" },
			{ R::Focus, "focus", L"Global", L"Focus ring", L"", "=accent" },
			{ R::SelectionBackground, "selection.background", L"Global", L"Selection", L"Selected rows in lists and trees.", "mix:background,accent,30" },
			{ R::SelectionForeground, "selection.foreground", L"Global", L"Selected text", L"", "=foreground" },
			{ R::Hover, "hover", L"Global", L"Hover", L"Items under the mouse.", "mix:background,foreground,9" },

			{ R::FrameBackground, "frame.background", L"Main Window", L"Frame", L"Around the panels and the toolbars.", "=surface" },
			{ R::TitleBackground, "title.background", L"Main Window", L"Title bar", L"Used on Windows 11.", "=surface" },
			{ R::TitleForeground, "title.foreground", L"Main Window", L"Title text", L"Used on Windows 11.", "=foreground" },
			{ R::BorderActive, "frame.borderActive", L"Main Window", L"Window border", L"Used on Windows 11.", "=border" },
			{ R::BorderInactive, "frame.borderInactive", L"Main Window", L"Window border (inactive)", L"", "=border" },
			{ R::MdiBackground, "mdi.background", L"Main Window", L"Empty document area", L"Shown when no file is open.", "=background" },

			{ R::MenuBarBackground, "menubar.background", L"Menus", L"Menu bar", L"", "=surface" },
			{ R::MenuBackground, "menu.background", L"Menus", L"Menu", L"Drop-down and shortcut menus.", "=surface.raised" },
			{ R::MenuForeground, "menu.foreground", L"Menus", L"Menu text", L"", "=foreground" },
			{ R::MenuHoverBackground, "menu.hoverBackground", L"Menus", L"Highlighted item", L"", "mix:menu.background,accent,24" },
			{ R::MenuHoverForeground, "menu.hoverForeground", L"Menus", L"Highlighted item text", L"", "=menu.foreground" },
			{ R::MenuDisabledForeground, "menu.disabledForeground", L"Menus", L"Disabled item text", L"", "=foreground.disabled" },
			{ R::MenuBorder, "menu.border", L"Menus", L"Menu border", L"", "=border" },
			{ R::MenuSeparator, "menu.separator", L"Menus", L"Menu separator", L"", "=separator" },

			{ R::ToolbarBackground, "toolbar.background", L"Toolbars", L"Toolbar", L"", "=surface" },
			{ R::ToolbarHover, "toolbar.hover", L"Toolbars", L"Button (hover)", L"", "mix:toolbar.background,foreground,11" },
			{ R::ToolbarPressed, "toolbar.pressed", L"Toolbars", L"Button (pressed)", L"", "mix:toolbar.background,foreground,19" },
			{ R::ToolbarChecked, "toolbar.checked", L"Toolbars", L"Button (on)", L"A command that is switched on.", "mix:toolbar.background,accent,22" },
			{ R::ToolbarCheckedBorder, "toolbar.checkedBorder", L"Toolbars", L"Button (on) border", L"", "=accent" },
			{ R::ToolbarSeparator, "toolbar.separator", L"Toolbars", L"Toolbar separator", L"", "=separator" },
			{ R::ToolbarGripper, "toolbar.gripper", L"Toolbars", L"Gripper", L"The handle to move a toolbar.", "=foreground.disabled" },

			{ R::TabBarBackground, "tabs.background", L"Document Tabs", L"Tab strip", L"", "=surface" },
			{ R::TabActiveBackground, "tab.activeBackground", L"Document Tabs", L"Active tab", L"", "=background" },
			{ R::TabActiveForeground, "tab.activeForeground", L"Document Tabs", L"Active tab text", L"", "=foreground" },
			{ R::TabInactiveBackground, "tab.inactiveBackground", L"Document Tabs", L"Other tabs", L"", "=surface" },
			{ R::TabInactiveForeground, "tab.inactiveForeground", L"Document Tabs", L"Other tabs text", L"", "=foreground.secondary" },
			{ R::TabHoverBackground, "tab.hoverBackground", L"Document Tabs", L"Tab (hover)", L"", "=hover" },
			{ R::TabIndicator, "tab.indicator", L"Document Tabs", L"Active tab line", L"The line above the active tab.", "=accent" },
			{ R::TabModified, "tab.modified", L"Document Tabs", L"Unsaved marker", L"", "=notification.warning" },
			{ R::TabBorder, "tab.border", L"Document Tabs", L"Tab border", L"", "=separator" },

			{ R::PanelBackground, "panel.background", L"Panels", L"Panel", L"Explorer, search results, messages, bookmarks.", "=background" },
			{ R::PanelForeground, "panel.foreground", L"Panels", L"Panel text", L"", "=foreground" },
			{ R::PanelHeaderBackground, "panel.headerBackground", L"Panels", L"Panel title", L"", "=surface" },
			{ R::PanelHeaderForeground, "panel.headerForeground", L"Panels", L"Panel title text", L"", "=foreground.secondary" },
			{ R::PanelHeaderActiveBackground, "panel.headerActiveBackground", L"Panels", L"Active panel title", L"", "=surface" },
			{ R::PanelHeaderActiveForeground, "panel.headerActiveForeground", L"Panels", L"Active panel title text", L"", "=foreground" },
			{ R::PanelBorder, "panel.border", L"Panels", L"Panel border", L"", "=border" },
			{ R::PanelSelection, "panel.selection", L"Panels", L"Selected row", L"", "=selection.background" },
			{ R::PanelSelectionForeground, "panel.selectionForeground", L"Panels", L"Selected row text", L"", "=selection.foreground" },
			{ R::PanelInactiveSelection, "panel.inactiveSelection", L"Panels", L"Selected row (no focus)", L"", "mix:background,foreground,12" },

			{ R::DialogBackground, "dialog.background", L"Dialogs", L"Dialog", L"", "=surface" },
			{ R::InputBackground, "input.background", L"Dialogs", L"Field", L"Text boxes and lists.", "=background" },
			{ R::InputForeground, "input.foreground", L"Dialogs", L"Field text", L"", "=foreground" },
			{ R::InputBorder, "input.border", L"Dialogs", L"Field border", L"", "=border" },
			{ R::InputFocusBorder, "input.focusBorder", L"Dialogs", L"Field border (focus)", L"", "=accent" },
			{ R::ButtonBackground, "button.background", L"Dialogs", L"Button", L"", "mix:surface,foreground,8" },
			{ R::ButtonForeground, "button.foreground", L"Dialogs", L"Button text", L"", "=foreground" },
			{ R::ButtonHover, "button.hover", L"Dialogs", L"Button (hover)", L"", "mix:surface,foreground,15" },
			{ R::ButtonPrimaryBackground, "button.primaryBackground", L"Dialogs", L"Default button", L"", "=accent" },
			{ R::ButtonPrimaryForeground, "button.primaryForeground", L"Dialogs", L"Default button text", L"", "=accent.foreground" },

			{ R::StatusBackground, "status.background", L"Status Bar", L"Status bar", L"", "=surface" },
			{ R::StatusForeground, "status.foreground", L"Status Bar", L"Status bar text", L"", "=foreground" },
			{ R::StatusSeparator, "status.separator", L"Status Bar", L"Status bar separator", L"", "=separator" },

			{ R::TooltipBackground, "tooltip.background", L"Tooltips", L"Tooltip", L"", "=surface.raised" },
			{ R::TooltipForeground, "tooltip.foreground", L"Tooltips", L"Tooltip text", L"", "=foreground" },
			{ R::TooltipBorder, "tooltip.border", L"Tooltips", L"Tooltip border", L"", "=border" },

			{ R::Information, "notification.information", L"Notifications", L"Information", L"", "=accent" },
			{ R::Success, "notification.success", L"Notifications", L"Success", L"", "#2E9E4F" },
			{ R::Warning, "notification.warning", L"Notifications", L"Warning", L"", "#D7A100" },
			{ R::Error, "notification.error", L"Notifications", L"Error", L"", "#E5484D" },
			// the minimap follows the editor: background and text are the editor's unless the theme sets them
			{ R::MinimapBackground, "minimap.background", L"Minimap", L"Minimap background", L"Used only when the theme sets it; otherwise the minimap has the editor's background.", "=background" },
			{ R::MinimapForeground, "minimap.foreground", L"Minimap", L"Minimap text", L"Text without a code color. Used only when the theme sets it; otherwise the editor's text color.", "=foreground" },
			{ R::MinimapViewport, "minimap.viewport", L"Minimap", L"Visible area", L"The shade over the part of the file shown in the editor (drawn see-through).", "=foreground" },
			{ R::MinimapViewportHover, "minimap.viewportHover", L"Minimap", L"Visible area (mouse over, dragging)", L"", "=minimap.viewport" },
			{ R::MinimapViewportBorder, "minimap.viewportBorder", L"Minimap", L"Visible area border", L"", "=accent" },
			{ R::MinimapSeparator, "minimap.separator", L"Minimap", L"Minimap separator", L"The line between the editor and the minimap.", "=border" },
			{ R::MinimapSearch, "minimap.searchMarker", L"Minimap", L"Search matches", L"Matches of a search and occurrences of the selected word.", "#E2A400" },
			{ R::MinimapBookmark, "minimap.bookmarkMarker", L"Minimap", L"Bookmarks", L"", "=accent" },
			{ R::MinimapModified, "minimap.modifiedMarker", L"Minimap", L"Unsaved changes", L"Lines changed since the file was last saved.", "#2F81F7" },
			{ R::MinimapSaved, "minimap.savedMarker", L"Minimap", L"Saved changes", L"Lines changed and saved since the file was opened.", "=notification.success" },
			{ R::MinimapDiagnostic, "minimap.diagnosticMarker", L"Minimap", L"Problems", L"Spelling mistakes found by the spell checker.", "=notification.error" },
		};
		return roles;
	}

	const RoleInfo* FindRole(const std::string& key)
	{
		static std::map<std::string, const RoleInfo*> index;
		if (index.empty()) for (const RoleInfo& r : Roles()) index[r.key] = &r;
		auto it = index.find(key);
		return it == index.end() ? nullptr : it->second;
	}

	static const wchar_t* RoleText(Role role, const char* part, const wchar_t* english)
	{
		return *english ? Loc::T((std::string("theme.role.") + Info(role).key + "." + part).c_str(), english) : english;
	}
	const wchar_t* RoleName(Role role) { return RoleText(role, "name", Info(role).name); }
	const wchar_t* RoleDescription(Role role) { return RoleText(role, "description", Info(role).description); }
	const wchar_t* RoleGroup(Role role) { return Loc::T(("theme.group." + Loc::Slug(Info(role).group)).c_str(), Info(role).group); }

	const RoleInfo& Info(Role role)
	{
		return Roles()[static_cast<size_t>(role)];
	}

	// colors -------------------------------------------------------------------------------------------------

	COLORREF Mix(COLORREF a, COLORREF b, int p)
	{
		p = (std::max)(0, (std::min)(100, p));
		auto m = [p](int x, int y) { return (x * (100 - p) + y * p + 50) / 100; };
		return RGB(m(GetRValue(a), GetRValue(b)), m(GetGValue(a), GetGValue(b)), m(GetBValue(a), GetBValue(b)));
	}

	double RelativeLuminance(COLORREF c)
	{
		auto ch = [](int v) { const double s = v / 255.0; return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4); };
		return 0.2126 * ch(GetRValue(c)) + 0.7152 * ch(GetGValue(c)) + 0.0722 * ch(GetBValue(c));
	}

	double ContrastRatio(COLORREF a, COLORREF b)
	{
		double la = RelativeLuminance(a), lb = RelativeLuminance(b);
		if (la < lb) std::swap(la, lb);
		return (la + 0.05) / (lb + 0.05);
	}

	const std::vector<ContrastCheck>& ContrastChecks()
	{
		static const std::vector<ContrastCheck> checks = {
			{ R::Foreground, R::Background, 4.5 },
			{ R::ForegroundSecondary, R::Background, 3.0 },
			{ R::MenuForeground, R::MenuBackground, 4.5 },
			{ R::MenuHoverForeground, R::MenuHoverBackground, 4.5 },
			{ R::MenuDisabledForeground, R::MenuBackground, 2.0 },
			{ R::TabActiveForeground, R::TabActiveBackground, 4.5 },
			{ R::TabInactiveForeground, R::TabInactiveBackground, 3.0 },
			{ R::PanelForeground, R::PanelBackground, 4.5 },
			{ R::PanelHeaderForeground, R::PanelHeaderBackground, 3.0 },
			{ R::PanelSelectionForeground, R::PanelSelection, 4.5 },
			{ R::SelectionForeground, R::SelectionBackground, 4.5 },
			{ R::InputForeground, R::InputBackground, 4.5 },
			{ R::ButtonForeground, R::ButtonBackground, 4.5 },
			{ R::ButtonPrimaryForeground, R::ButtonPrimaryBackground, 4.5 },
			{ R::StatusForeground, R::StatusBackground, 4.5 },
			{ R::TooltipForeground, R::TooltipBackground, 4.5 },
			{ R::TitleForeground, R::TitleBackground, 4.5 },
		};
		return checks;
	}

	bool ParseHexColor(const std::string& text, COLORREF& out)
	{
		if (text.size() != 7 || text[0] != '#') return false;
		for (size_t i = 1; i < 7; ++i) if (!isxdigit(static_cast<unsigned char>(text[i]))) return false;
		const unsigned long v = strtoul(text.c_str() + 1, nullptr, 16);
		out = RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
		return true;
	}

	std::string HexColor(COLORREF c)
	{
		char buf[8];
		sprintf_s(buf, "#%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c));
		return buf;
	}

	bool IsValidId(const std::string& id)
	{
		if (id.empty() || id.size() > 64) return false;
		for (char ch : id) if (!(isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_' || ch == '.')) return false;
		return id.front() != '.' && id.front() != '-';
	}

	// theme files ----------------------------------------------------------------------------------------------

	static std::wstring W(const std::string& s)
	{
		if (s.empty()) return std::wstring();
		const int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
		std::wstring out(static_cast<size_t>(n), L'\0');
		::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n);
		return out;
	}

	// JSON with // and /* */ comments (people edit theme files by hand): the comments become spaces
	static std::string StripComments(const std::string& in)
	{
		std::string out = in;
		bool str = false;
		for (size_t i = 0; i < out.size(); ++i)
		{
			const char c = out[i];
			if (str)
			{
				if (c == '\\') ++i;
				else if (c == '"') str = false;
			}
			else if (c == '"') str = true;
			else if (c == '/' && i + 1 < out.size() && out[i + 1] == '/')
			{
				for (; i < out.size() && out[i] != '\n'; ++i) out[i] = ' ';
			}
			else if (c == '/' && i + 1 < out.size() && out[i + 1] == '*')
			{
				size_t j = i;
				for (; j < out.size() && !(out[j] == '*' && j + 1 < out.size() && out[j + 1] == '/'); ++j) if (out[j] != '\n') out[j] = ' ';
				if (j < out.size()) { out[j] = ' '; out[j + 1] = ' '; }
				i = j + 1;
			}
		}
		return out;
	}

	static std::string JsonString(const std::string& s)
	{
		return picojson::value(s).serialize();
	}

	bool ParseDefinition(const std::string& json, Definition& out, std::vector<Issue>& issues)
	{
		auto error = [&](const std::wstring& t) { issues.push_back({ true, t }); };
		auto warn = [&](const std::wstring& t) { issues.push_back({ false, t }); };
		if (json.size() > MAX_THEME_FILE_BYTES) { error(Loc::T("theme.the_file_is_too_large_for_a_theme_more", L"The file is too large for a theme (more than 256 KB).")); return false; }
		picojson::value v;
		std::string parseError;
		std::string source = json;
		if (source.size() >= 3 && static_cast<unsigned char>(source[0]) == 0xEF && static_cast<unsigned char>(source[1]) == 0xBB && static_cast<unsigned char>(source[2]) == 0xBF) source.erase(0, 3);
		parseError = picojson::parse(v, StripComments(source));
		if (!parseError.empty()) { error(Loc::W("theme.this_is_not_valid_json", L"This is not valid JSON: {1}", W(parseError))); return false; }
		if (!v.is<picojson::object>()) { error(Loc::T("theme.a_theme_file_must_contain_one_json_object", L"A theme file must contain one JSON object.")); return false; }
		const picojson::object& o = v.get<picojson::object>();
		auto text = [&](const char* key) -> std::string
		{
			auto it = o.find(key);
			if (it == o.end() || it->second.is<picojson::null>()) return std::string();
			if (!it->second.is<std::string>()) { warn(Loc::W("theme.should_be_text_it_was_ignored", L"\"{1}\" should be text; it was ignored.", W(key))); return std::string(); }
			return it->second.get<std::string>().substr(0, 500);
		};

		auto sv = o.find("schemaVersion");
		if (sv == o.end() || !sv->second.is<double>()) error(Loc::T("theme.schemaversion_is_missing_this_does_not_look", L"\"schemaVersion\" is missing. This does not look like a VinaText theme."));
		else if (sv->second.get<double>() > SCHEMA_VERSION) error(Loc::T("theme.this_theme_was_made_for_a_newer_version_of", L"This theme was made for a newer version of VinaText."));
		else if (sv->second.get<double>() < 1) error(Loc::T("theme.schemaversion_is_not_valid", L"\"schemaVersion\" is not valid."));

		out.id = text("id");
		out.name = text("name");
		out.version = text("version");
		out.author = text("author");
		out.description = text("description");
		out.extends = text("extends");
		out.syntaxTheme = text("syntaxTheme");
		if (!IsValidId(out.id)) error(Loc::T("theme.id_is_missing_or_not_valid_use_letters_digits", L"\"id\" is missing or not valid. Use letters, digits, '-', '_' or '.' (at most 64)."));
		if (out.name.empty()) error(Loc::T("theme.name_is_missing", L"\"name\" is missing."));
		if (!out.extends.empty() && !IsValidId(out.extends)) error(Loc::T("theme.extends_is_not_a_valid_theme_id", L"\"extends\" is not a valid theme id."));
		if (!out.extends.empty() && out.extends == out.id) error(Loc::T("theme.a_theme_cannot_extend_itself", L"A theme cannot extend itself."));

		const std::string type = text("type");
		if (type == "dark") out.dark = true;
		else if (type == "light") out.dark = false;
		else if (!type.empty()) error(Loc::T("theme.type_must_be_light_or_dark", L"\"type\" must be \"light\" or \"dark\"."));
		auto hc = o.find("highContrast");
		out.highContrast = hc != o.end() && hc->second.is<bool>() && hc->second.get<bool>();

		auto colors = o.find("colors");
		if (colors != o.end())
		{
			if (!colors->second.is<picojson::object>()) error(Loc::T("theme.colors_must_be_an_object", L"\"colors\" must be an object."));
			else for (const auto& c : colors->second.get<picojson::object>())
			{
				if (!FindRole(c.first)) { warn(Loc::W("theme.unknown_color_was_ignored", L"Unknown color \"{1}\" was ignored.", W(c.first))); continue; }
				COLORREF clr = 0;
				if (!c.second.is<std::string>() || !ParseHexColor(c.second.get<std::string>(), clr))
					error(Loc::W("theme.the_color_is_not_valid_use_rrggbb", L"The color \"{1}\" is not valid. Use #RRGGBB.", W(c.first)));
				else out.colors[c.first] = clr;
			}
		}
		if (type.empty()) // guess from the background
		{
			auto bg = out.colors.find("background");
			if (bg != out.colors.end()) out.dark = RelativeLuminance(bg->second) < 0.18;
			else if (out.extends.empty()) error(Loc::T("theme.type_is_missing_light_or_dark", L"\"type\" is missing (\"light\" or \"dark\")."));
		}
		for (const auto& i : issues) if (i.error) return false;
		return true;
	}

	std::string WriteDefinition(const Definition& def)
	{
		// written by hand so the keys keep a readable order (picojson sorts them)
		std::string out = "{\n";
		auto field = [&](const char* key, const std::string& value) { out += std::string("  \"") + key + "\": " + value + ",\n"; };
		field("schemaVersion", std::to_string(SCHEMA_VERSION));
		field("id", JsonString(def.id));
		field("name", JsonString(def.name));
		field("type", def.dark ? "\"dark\"" : "\"light\"");
		if (def.highContrast) field("highContrast", "true");
		if (!def.version.empty()) field("version", JsonString(def.version));
		if (!def.author.empty()) field("author", JsonString(def.author));
		if (!def.description.empty()) field("description", JsonString(def.description));
		if (!def.extends.empty()) field("extends", JsonString(def.extends));
		if (!def.syntaxTheme.empty()) field("syntaxTheme", JsonString(def.syntaxTheme));
		out += "  \"colors\": {";
		bool first = true;
		for (const RoleInfo& r : Roles()) // in the order of the roles
		{
			auto it = def.colors.find(r.key);
			if (it == def.colors.end()) continue;
			out += first ? "\n" : ",\n";
			out += std::string("    \"") + r.key + "\": \"" + HexColor(it->second) + "\"";
			first = false;
		}
		out += first ? "}\n}\n" : "\n  }\n}\n";
		return out;
	}

	// resolving ------------------------------------------------------------------------------------------------

	bool Resolve(const Definition& def, const std::function<const Definition*(const std::string&)>& lookup,
		Palette& out, std::wstring& error, const std::map<std::string, COLORREF>& overrides)
	{
		// the colors set by the theme and its bases (the theme wins over its bases)
		std::map<std::string, COLORREF> set;
		std::set<std::string> seen;
		const Definition* d = &def;
		for (int depth = 0; d; ++depth)
		{
			if (depth > 16 || !seen.insert(d->id).second) { error = Loc::W("theme.the_theme_extends_itself_through_other_themes", L"The theme \"{1}\" extends itself through other themes.", W(def.name)); return false; }
			for (const auto& c : d->colors) set.insert(c); // insert keeps the color of the theme nearer to def
			if (d->extends.empty()) break;
			const Definition* base = lookup(d->extends);
			if (!base) { error = Loc::W("theme.the_theme_extends_which_is_not_installed", L"The theme \"{1}\" extends \"{2}\", which is not installed.", W(d->name), W(d->extends)); return false; }
			d = base;
		}
		for (const auto& c : overrides) set[c.first] = c.second;

		const auto& roles = Roles();
		const int n = static_cast<int>(Role::Count);
		std::vector<int> state(n, 0); // 0 not yet, 1 in progress, 2 done
		std::function<bool(int)> resolve = [&](int i) -> bool
		{
			if (state[i] == 2) return true;
			if (state[i] == 1) { error = Loc::T("theme.the_color_rules_are_circular", L"The color rules are circular."); return false; }
			state[i] = 1;
			const RoleInfo& r = roles[i];
			COLORREF& c = out.colors[i];
			auto it = set.find(r.key);
			auto ref = [&](const std::string& key, COLORREF& value) -> bool
			{
				const RoleInfo* other = FindRole(key);
				if (!other) { error = Loc::W("theme.internal_unknown_role", L"Internal: unknown role {1}", W(key)); return false; }
				const int j = static_cast<int>(other->role);
				if (!resolve(j)) return false;
				value = out.colors[j];
				return true;
			};
			const std::string rule = r.rule;
			out.given[i] = it != set.end();
			if (it != set.end()) c = it->second;
			else if (rule.empty()) { error = Loc::W("theme.the_theme_has_no_color", L"The theme \"{1}\" has no \"{2}\" color.", W(def.name), W(r.key)); return false; }
			else if (rule[0] == '#') ParseHexColor(rule, c);
			else if (rule[0] == '=') { if (!ref(rule.substr(1), c)) return false; }
			else if (rule.compare(0, 9, "contrast:") == 0)
			{
				COLORREF b = 0;
				if (!ref(rule.substr(9), b)) return false;
				c = ContrastRatio(b, RGB(255, 255, 255)) >= ContrastRatio(b, RGB(0, 0, 0)) ? RGB(255, 255, 255) : RGB(0, 0, 0);
			}
			else if (rule.compare(0, 4, "mix:") == 0)
			{
				const std::string args = rule.substr(4);
				const size_t c1 = args.find(','), c2 = args.find(',', c1 + 1);
				COLORREF a = 0, b = 0;
				if (!ref(args.substr(0, c1), a) || !ref(args.substr(c1 + 1, c2 - c1 - 1), b)) return false;
				c = Mix(a, b, atoi(args.c_str() + c2 + 1));
			}
			state[i] = 2;
			return true;
		};
		for (int i = 0; i < n; ++i) if (!resolve(i)) return false;
		out.dark = def.dark;
		out.highContrast = def.highContrast;
		return true;
	}

}
