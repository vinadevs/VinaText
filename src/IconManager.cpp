/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "resource.h"
#include "IconManager.h"
#include "SyntaxEngine.h"
#include "AppSettings.h"
#include "VisualManagerModern.h"
#include "NativeMenuTheme.h"
#include <d2d1_3.h>
#include <d2d1svg.h>
#include <wincodec.h>
#include <shlwapi.h>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "windowscodecs.lib")

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace Icons
{
	namespace
	{
		const size_t MAX_ASSET_BYTES = 256 * 1024;    // untrusted asset size limit
		const size_t MAX_THEME_BYTES = 1024 * 1024;   // theme JSON size limit
		const int MAX_SVG_ELEMENTS = 2000;            // rough complexity limit

		struct CommandName { const char* name; UINT id; };
		const CommandName g_CommandNames[] = {
#include "IconCommandTable.inc"
		};

		// legacy toolbar bitmaps (classic theme): command of every 16 px slice, in bitmap order
		const UINT g_LegacyMain[] = {
			ID_FILE_NEW, ID_FILE_OPEN, ID_FILE_SAVE, ID_FILE_SAVE_ALL, ID_EXPLORER_PRINT_SETUP_DLG, ID_EDIT_CUT, ID_EDIT_COPY,
			ID_EDIT_PASTE, ID_EDIT_UNDO, ID_EDIT_REDO, ID_PANE_FILE_EXPLORER, ID_PANE_OUTPUT_WINDOW,
			ID_QUICK_SEARCH, ID_PANE_SEARCH_AND_REPLACE_WINDOW, ID_VIEW_MINIMAP, ID_HIDE_ALL_DOCKWINDOW,
			ID_OPTIONS_WRAPLINE, ID_EDIT_SHOW_ALL_CHARACTOR, ID_TOGGLE_AUTO_COMPLETE, ID_EDITOR_COMMENT, ID_EDITOR_UNCOMMENT,
			ID_MDI_TAB_MOVE_PREVIOUS_TAB, ID_TB_NEW_TAB_VERTICAL_GROUP, ID_TB_NEW_TAB_HORIZONTAL_GROUP, ID_EDITOR_FULL_SCREEN_MODE,
			ID_CURRENT_WINDOWS, ID_EDIT_SYNC_SCROLL_VIEW, ID_VIEW_ZOOM_IN, ID_VIEW_ZOOM_OUT, ID_TOOLS_PREVIEW_MODE,
			ID_MDI_TAB_OPEN_CONTAINER_FOLDER, ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER, ID_TB_OPEN_NEW_TERMINAL_WINDOWS,
			ID_PATH_VINATEXT_BOOKMARK_TABLE, ID_DOCUMENT_FILE_SUMMARY, ID_MDI_TAB_RELOAD, ID_DOCUMENT_SET_READ_ONLY,
			ID_MDI_TAB_CLOSE_ALL_DOC, ID_MDI_TAB_CLOSE };
		const UINT g_LegacyExplorer[] = {
			ID_EXPLORER_TB_GO_BACK, ID_EXPLORER_TB_GO_FORWARD, ID_EXPLORER_TB_BACK_TO_ROOT, ID_EXPLORER_TB_REFRESH,
			ID_EXPLORER_TB_SEARCH_FILE, ID_EXPLORER_TB_GOTO_PATH, ID_EXPLORER_TB_BOOKMARK_PATH, ID_EXPLORER_TB_SHOW_PROPERTIES,
			ID_EXPLORER_TB_RENAME, ID_EXPLORER_TB_GET_PATH_STRING, ID_EXPLORER_TB_DELETE };

		template <class T> void SafeRelease(T*& p) { if (p) { p->Release(); p = nullptr; } }

		std::string Lower(std::string s) { for (auto& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c))); return s; }

		double Luminance(COLORREF c) { return 0.2126 * GetRValue(c) + 0.7152 * GetGValue(c) + 0.0722 * GetBValue(c); }

		ColorRole RoleFromString(const std::string& s)
		{
			if (s == "secondary") return ColorRole::Secondary;
			if (s == "disabled") return ColorRole::Disabled;
			if (s == "accent") return ColorRole::Accent;
			if (s == "success") return ColorRole::Success;
			if (s == "warning") return ColorRole::Warning;
			if (s == "error") return ColorRole::Error;
			if (s == "original") return ColorRole::Original;
			return ColorRole::Default;
		}

		// relative asset path inside the icon folder: no absolute paths, drive letters, parent directories or streams
		bool SafeRelativePath(const CString& rel)
		{
			if (rel.IsEmpty() || rel.GetLength() > 200) return false;
			if (rel.Find(_T("..")) >= 0 || rel.Find(_T(':')) >= 0 || rel[0] == _T('\\') || rel[0] == _T('/')) return false;
			for (int i = 0; i < rel.GetLength(); ++i)
			{
				const TCHAR c = rel[i];
				if (c < 32 || c == _T('*') || c == _T('?') || c == _T('"') || c == _T('<') || c == _T('>') || c == _T('|')) return false;
			}
			return true;
		}

		bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
		bool IsWordChar(char c) { return isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'; }

		// value of the attribute starting at "pos" (after the name): skips '=' and the quotes; npos when malformed
		size_t AttributeValue(const std::string& s, size_t pos, std::string& value)
		{
			while (pos < s.size() && IsSpace(s[pos])) ++pos;
			if (pos >= s.size() || s[pos] != '=') return std::string::npos;
			++pos;
			while (pos < s.size() && IsSpace(s[pos])) ++pos;
			if (pos >= s.size() || (s[pos] != '"' && s[pos] != '\'')) return std::string::npos;
			const char quote = s[pos];
			const size_t end = s.find(quote, pos + 1);
			if (end == std::string::npos) return std::string::npos;
			value = s.substr(pos + 1, end - pos - 1);
			return end + 1;
		}

		// untrusted SVG: reject active or external content, make the document scale to the requested size
		// (plain string scanning: std::regex is far too slow for icon loading, especially in debug builds)
		bool PrepareSvg(std::string& svg, std::string& error)
		{
			static const char* forbidden[] = { "<script", "<foreignobject", "<image", "javascript:", "<!entity", "<!doctype", "<iframe" };
			const std::string lower = Lower(svg);
			for (const char* f : forbidden)
				if (lower.find(f) != std::string::npos) { error = std::string("forbidden content ") + f; return false; }
			size_t elements = 0;
			for (size_t i = 0; i < lower.size(); ++i)
			{
				const char c = lower[i];
				if (c == '<' && ++elements > static_cast<size_t>(MAX_SVG_ELEMENTS)) { error = "too complex"; return false; }
				// event handler attributes: whitespace + "on" + letters + '='
				if (IsSpace(c) && lower.compare(i + 1, 2, "on") == 0)
				{
					size_t j = i + 3;
					while (j < lower.size() && IsWordChar(lower[j])) ++j;
					while (j < lower.size() && IsSpace(lower[j])) ++j;
					if (j > i + 3 && j < lower.size() && lower[j] == '=') { error = "event handler attribute"; return false; }
				}
				// references must stay inside the document
				if (lower.compare(i, 4, "href") == 0 && (i == 0 || !IsWordChar(lower[i - 1]) || lower.compare(i >= 6 ? i - 6 : 0, 6, "xlink:") == 0))
				{
					std::string value;
					if (AttributeValue(lower, i + 4, value) != std::string::npos && (value.empty() || value[0] != '#')) { error = "external reference"; return false; }
				}
				if (lower.compare(i, 4, "url(") == 0)
				{
					size_t j = i + 4;
					while (j < lower.size() && IsSpace(lower[j])) ++j;
					if (j < lower.size() && lower[j] != '#') { error = "external url()"; return false; }
				}
			}
			// Direct2D has no currentColor: monochrome icons are recolored from the alpha channel anyway
			size_t pos;
			while ((pos = svg.find("currentColor")) != std::string::npos) svg.replace(pos, 12, "#000000");
			// the root size attributes would fix the drawing size: keep only the viewBox
			const size_t root = Lower(svg).find("<svg");
			if (root == std::string::npos) { error = "no svg element"; return false; }
			const size_t rootEnd = svg.find('>', root);
			if (rootEnd == std::string::npos) { error = "malformed svg element"; return false; }
			std::string tag = svg.substr(root, rootEnd - root), width, height, out;
			bool hasViewBox = false;
			for (size_t i = 0; i < tag.size();)
			{
				if (i > 0 && IsSpace(tag[i - 1]) && (tag.compare(i, 5, "width") == 0 || tag.compare(i, 6, "height") == 0))
				{
					const bool isWidth = tag[i] == 'w';
					std::string value;
					const size_t next = AttributeValue(tag, i + (isWidth ? 5 : 6), value);
					if (next != std::string::npos)
					{
						if (value.size() > 2 && value.compare(value.size() - 2, 2, "px") == 0) value.resize(value.size() - 2);
						(isWidth ? width : height) = value;
						i = next;
						continue;
					}
				}
				if (tag.compare(i, 7, "viewBox") == 0) hasViewBox = true;
				out += tag[i++];
			}
			if (!hasViewBox)
			{
				auto numeric = [](const std::string& v) { return !v.empty() && v.find_first_not_of("0123456789.") == std::string::npos; };
				if (!numeric(width) || !numeric(height)) { error = "no viewBox and no size"; return false; }
				out += " viewBox=\"0 0 " + width + " " + height + "\"";
			}
			svg.replace(root, rootEnd - root, out);
			return true;
		}

		CString JoinDir(const CString& dir, const CString& name)
		{
			CString r = dir;
			if (!r.IsEmpty() && r.Right(1) != _T("\\")) r += _T("\\");
			CString n = name;
			n.Replace(_T('/'), _T('\\'));
			return r + n;
		}
	}

	//////////////////////////////////////////////////////////////////////////////////////////
	// Image

	Image::~Image()
	{
		if (m_hBitmap) ::DeleteObject(m_hBitmap);
		if (m_hIcon) ::DestroyIcon(m_hIcon);
	}

	HBITMAP Image::PremultipliedBitmap() const
	{
		if (m_hBitmap) return m_hBitmap;
		BITMAPINFO bi = {};
		bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bi.bmiHeader.biWidth = m_nSize;
		bi.bmiHeader.biHeight = -m_nSize; // top-down
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		bi.bmiHeader.biCompression = BI_RGB;
		void* bits = nullptr;
		m_hBitmap = ::CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
		if (!m_hBitmap || !bits) return m_hBitmap;
		UINT32* dst = static_cast<UINT32*>(bits);
		for (size_t i = 0; i < m_Pixels.size(); ++i)
		{
			const UINT32 p = m_Pixels[i];
			const UINT32 a = p >> 24;
			const UINT32 r = ((p >> 16) & 0xFF) * a / 255, g = ((p >> 8) & 0xFF) * a / 255, b = (p & 0xFF) * a / 255;
			dst[i] = (a << 24) | (r << 16) | (g << 8) | b;
		}
		::GdiFlush();
		return m_hBitmap;
	}

	HICON Image::Icon() const
	{
		if (m_hIcon) return m_hIcon;
		BITMAPV5HEADER bi = {};
		bi.bV5Size = sizeof(bi);
		bi.bV5Width = m_nSize;
		bi.bV5Height = -m_nSize;
		bi.bV5Planes = 1;
		bi.bV5BitCount = 32;
		bi.bV5Compression = BI_BITFIELDS;
		bi.bV5RedMask = 0x00FF0000; bi.bV5GreenMask = 0x0000FF00; bi.bV5BlueMask = 0x000000FF; bi.bV5AlphaMask = 0xFF000000;
		void* bits = nullptr;
		HDC hdc = ::GetDC(nullptr);
		HBITMAP color = ::CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
		::ReleaseDC(nullptr, hdc);
		if (!color || !bits) { if (color) ::DeleteObject(color); return nullptr; }
		memcpy(bits, m_Pixels.data(), m_Pixels.size() * 4); // icons use straight alpha
		HBITMAP mask = ::CreateBitmap(m_nSize, m_nSize, 1, 1, nullptr);
		ICONINFO ii = { TRUE, 0, 0, mask, color };
		m_hIcon = ::CreateIconIndirect(&ii);
		::DeleteObject(color);
		::DeleteObject(mask);
		return m_hIcon;
	}

	void Image::RGBA(std::vector<BYTE>& out) const
	{
		out.resize(m_Pixels.size() * 4);
		for (size_t i = 0; i < m_Pixels.size(); ++i)
		{
			const UINT32 p = m_Pixels[i];
			out[i * 4 + 0] = static_cast<BYTE>((p >> 16) & 0xFF);
			out[i * 4 + 1] = static_cast<BYTE>((p >> 8) & 0xFF);
			out[i * 4 + 2] = static_cast<BYTE>(p & 0xFF);
			out[i * 4 + 3] = static_cast<BYTE>(p >> 24);
		}
	}

	//////////////////////////////////////////////////////////////////////////////////////////
	// manager

	CIconManager& CIconManager::Instance()
	{
		static CIconManager instance;
		return instance;
	}

	CIconManager::~CIconManager()
	{
		Shutdown();
	}

	void CIconManager::Shutdown()
	{
		m_Cache.clear();
		m_Lru.clear();
		if (m_FileImageList.GetSafeHandle()) m_FileImageList.DeleteImageList();
		ID2D1Factory1* d2d = static_cast<ID2D1Factory1*>(m_pD2DFactory);
		IWICImagingFactory* wic = static_cast<IWICImagingFactory*>(m_pWicFactory);
		SafeRelease(d2d);
		SafeRelease(wic);
		m_pD2DFactory = m_pWicFactory = nullptr;
	}

	void CIconManager::Initialize(const CString& strIconsDir, const CString& strUserDir)
	{
		m_strIconsDir = strIconsDir;
		m_strUserDir = strUserDir;
		HDC hdc = ::GetDC(nullptr);
		m_nDpi = hdc ? ::GetDeviceCaps(hdc, LOGPIXELSY) : 96;
		if (hdc) ::ReleaseDC(nullptr, hdc);
		if (m_nDpi <= 0) m_nDpi = 96;
		m_Diagnostics.clear();
		m_Assets.clear();
		LoadThemes();
		LoadFileTheme();
		LoadUserFileAssociations();
		m_bInitialized = true;
		SetSettings(m_Settings);
	}

	Settings CIconManager::SettingsFromApp()
	{
		Settings s;
		s.iconTheme = AppSettingMgr.m_strIconTheme;
		s.fileIcons = static_cast<FileIconMode>((std::min)((std::max)(AppSettingMgr.m_nFileIconMode, 0), 3));
		s.toolbarIconSize = AppSettingMgr.m_nToolbarIconSize;
		s.showTooltips = AppSettingMgr.m_bShowToolbarTooltips;
		s.customColor = AppSettingMgr.m_bCustomIconColor;
		s.color = AppSettingMgr.m_clrIconColor;
		s.modernToolbar = AppSettingMgr.m_ApplicationThemeLook == APPLICATION_THEME_LOOK::THEME_MODERN;
		return s;
	}

	void CIconManager::SettingsToApp(const Settings& s)
	{
		AppSettingMgr.m_strIconTheme = s.iconTheme;
		AppSettingMgr.m_nFileIconMode = static_cast<int>(s.fileIcons);
		AppSettingMgr.m_nToolbarIconSize = s.toolbarIconSize;
		AppSettingMgr.m_bShowToolbarTooltips = s.showTooltips;
		AppSettingMgr.m_bCustomIconColor = s.customColor;
		AppSettingMgr.m_clrIconColor = s.color;
	}

	int CIconManager::ScaleLogical(int logical) const
	{
		return MulDiv(logical, m_nDpi, 96);
	}

	void CIconManager::SetSettings(const Settings& settings)
	{
		Settings s = settings;
		if (s.iconTheme != _T("classic") && !m_Themes.count(s.iconTheme)) s.iconTheme = _T("fluent-regular");
		if (s.toolbarIconSize != 16 && s.toolbarIconSize != 20 && s.toolbarIconSize != 24) s.toolbarIconSize = 16;
		m_Settings = s;
		// command -> semantic id for the active theme, then its fallback theme
		m_CommandToSemantic.clear();
		CString themeId = s.iconTheme == _T("classic") ? CString(_T("fluent-regular")) : s.iconTheme;
		for (int depth = 0; depth < 4 && !themeId.IsEmpty(); ++depth)
		{
			auto it = m_Themes.find(themeId);
			if (it == m_Themes.end()) break;
			for (const auto& kv : it->second.commands)
				for (const CommandName& cn : g_CommandNames)
					if (kv.first == cn.name) m_CommandToSemantic.emplace(cn.id, kv.second);
			themeId = it->second.fallback;
		}
		Invalidate();
	}

	void CIconManager::Invalidate()
	{
		m_Cache.clear();
		m_Lru.clear();
		ResetFileImageList();
	}

	// the explorer tree keeps the image list handle: empty the list instead of destroying it
	void CIconManager::ResetFileImageList()
	{
		m_FileImageIndex.clear();
		m_SystemIconIndex.clear();
		if (m_FileImageList.GetSafeHandle())
		{
			m_FileImageList.Remove(-1);
			Image empty(ScaleLogical(16));
			m_FileImageList.Add(empty.Icon()); // index 0: no icon
		}
	}

	std::vector<std::pair<CString, CString>> CIconManager::ApplicationThemes() const
	{
		std::vector<std::pair<CString, CString>> r;
		for (const char* id : { "fluent-regular", "fluent-filled", "codicons" })
		{
			auto it = m_Themes.find(CString(id));
			if (it != m_Themes.end()) r.push_back({ it->first, it->second.name });
		}
		for (const auto& kv : m_Themes)
			if (!kv.second.builtin) r.push_back({ kv.first, kv.second.name + _T(" (custom)") });
		r.push_back({ _T("classic"), _T("Classic (legacy bitmaps)") });
		return r;
	}

	std::vector<std::pair<FileIconMode, CString>> CIconManager::FileIconModes()
	{
		return { { FileIconMode::Material, _T("Material File Icons") }, { FileIconMode::Monochrome, _T("Monochrome File Icons") },
			{ FileIconMode::System, _T("Windows System Icons") }, { FileIconMode::None, _T("No File Icons") } };
	}

	void CIconManager::LoadThemes()
	{
		m_Themes.clear();
		auto LoadDir = [&](const CString& dir, bool builtin)
		{
			CFileFind finder;
			BOOL more = finder.FindFile(JoinDir(dir, _T("themes\\*.json")));
			while (more)
			{
				more = finder.FindNextFile();
				const CString path = finder.GetFilePath();
				std::string text, error;
				picojson::value v;
				if (!Syntax::ReadTextFile(path, MAX_THEME_BYTES, text) || !Syntax::ParseJson(text, v, error, true) || !v.is<picojson::object>())
				{
					m_Diagnostics.push_back(path + _T(": invalid icon theme ") + Syntax::FromUtf8(error));
					continue;
				}
				const picojson::object& o = v.get<picojson::object>();
				IconTheme t;
				t.builtin = builtin;
				auto Str = [&](const char* k) { auto it = o.find(k); return it != o.end() && it->second.is<std::string>() ? it->second.get<std::string>() : std::string(); };
				t.id = Syntax::FromUtf8(Str("id"));
				t.name = Syntax::FromUtf8(Str("displayName"));
				t.description = Syntax::FromUtf8(Str("description"));
				t.fallback = Syntax::FromUtf8(Str("fallbackTheme"));
				if (t.id.IsEmpty() || t.id == _T("classic") || t.id.SpanIncluding(_T("abcdefghijklmnopqrstuvwxyz0123456789-_.")) != t.id)
				{
					m_Diagnostics.push_back(path + _T(": invalid theme id"));
					continue;
				}
				if (t.name.IsEmpty()) t.name = t.id;
				auto icons = o.find("icons");
				if (icons != o.end() && icons->second.is<picojson::object>())
					for (const auto& kv : icons->second.get<picojson::object>())
					{
						if (!kv.second.is<picojson::object>()) continue;
						const picojson::object& e = kv.second.get<picojson::object>();
						auto src = e.find("source");
						if (src == e.end() || !src->second.is<std::string>()) continue;
						ThemeIcon ti;
						ti.source = (builtin ? CString() : CString(_T("user:"))) + Syntax::FromUtf8(src->second.get<std::string>());
						auto role = e.find("colorRole");
						if (role != e.end() && role->second.is<std::string>()) ti.role = RoleFromString(role->second.get<std::string>());
						t.icons[kv.first] = ti;
					}
				auto cmds = o.find("commands");
				if (cmds != o.end() && cmds->second.is<picojson::object>())
					for (const auto& kv : cmds->second.get<picojson::object>())
						if (kv.second.is<std::string>()) t.commands[kv.first] = kv.second.get<std::string>();
				if (!builtin && m_Themes.count(t.id) && m_Themes[t.id].builtin)
				{
					m_Diagnostics.push_back(path + _T(": a custom theme cannot replace the built-in theme ") + t.id);
					continue;
				}
				m_Themes[t.id] = t;
			}
		};
		LoadDir(m_strIconsDir, true);
		if (!m_strUserDir.IsEmpty()) LoadDir(m_strUserDir, false);
		if (!m_Themes.count(_T("fluent-regular"))) m_Diagnostics.push_back(_T("icon theme fluent-regular is missing: the classic icons are used"));
	}

	void CIconManager::LoadFileTheme()
	{
		const CString path = JoinDir(m_strIconsDir, _T("file-themes\\material.json"));
		std::string text, error;
		picojson::value v;
		if (!Syntax::ReadTextFile(path, MAX_THEME_BYTES, text) || !Syntax::ParseJson(text, v, error, true) || !v.is<picojson::object>())
		{
			m_Diagnostics.push_back(path + _T(": file icon theme missing or invalid ") + Syntax::FromUtf8(error));
			return;
		}
		const picojson::object& o = v.get<picojson::object>();
		auto Map = [&](const char* key, std::map<std::string, std::string>& out)
		{
			auto it = o.find(key);
			if (it == o.end() || !it->second.is<picojson::object>()) return;
			for (const auto& kv : it->second.get<picojson::object>())
				if (kv.second.is<std::string>()) out[Lower(kv.first)] = kv.second.get<std::string>();
		};
		auto icons = o.find("icons");
		if (icons != o.end() && icons->second.is<picojson::object>())
			for (const auto& kv : icons->second.get<picojson::object>())
				if (kv.second.is<std::string>()) m_FileIconSources[kv.first] = Syntax::FromUtf8(kv.second.get<std::string>());
		auto light = o.find("lightVariants");
		if (light != o.end() && light->second.is<picojson::array>())
			for (const auto& e : light->second.get<picojson::array>()) if (e.is<std::string>()) m_LightVariants.insert(e.get<std::string>());
		Map("fileNames", m_FileNames);
		Map("fileExtensions", m_FileExtensions);
		Map("languageIds", m_LanguageIds);
		Map("folderNames", m_FolderNames);
		auto Str = [&](const char* k, std::string& out) { auto it = o.find(k); if (it != o.end() && it->second.is<std::string>()) out = it->second.get<std::string>(); };
		Str("defaultFile", m_DefaultFile);
		Str("binaryFile", m_BinaryFile);
		Str("defaultFolder", m_DefaultFolder);
		Str("rootFolder", m_RootFolder);
	}

	// AppData\icons\file-icons.json: { "fileNames": {"x": "icon"}, "fileExtensions": {"ext": "icon"}, "patterns": {"*.min.js": "icon"} }
	void CIconManager::LoadUserFileAssociations()
	{
		m_UserFileNames.clear();
		m_UserFileExtensions.clear();
		m_UserPatterns.clear();
		if (m_strUserDir.IsEmpty()) return;
		const CString path = JoinDir(m_strUserDir, _T("file-icons.json"));
		if (!PathFileExists(path)) return;
		std::string text, error;
		picojson::value v;
		if (!Syntax::ReadTextFile(path, MAX_THEME_BYTES, text) || !Syntax::ParseJson(text, v, error, true) || !v.is<picojson::object>())
		{
			m_Diagnostics.push_back(path + _T(": invalid user file icon associations ") + Syntax::FromUtf8(error));
			return;
		}
		const picojson::object& o = v.get<picojson::object>();
		auto Map = [&](const char* key, std::map<std::string, std::string>& out)
		{
			auto it = o.find(key);
			if (it == o.end() || !it->second.is<picojson::object>()) return;
			for (const auto& kv : it->second.get<picojson::object>())
				if (kv.second.is<std::string>() && m_FileIconSources.count(kv.second.get<std::string>())) out[Lower(kv.first)] = kv.second.get<std::string>();
		};
		Map("fileNames", m_UserFileNames);
		Map("fileExtensions", m_UserFileExtensions);
		std::map<std::string, std::string> patterns;
		Map("patterns", patterns);
		for (const auto& kv : patterns) m_UserPatterns.push_back({ Syntax::FromUtf8(kv.first), kv.second });
	}

	bool CIconManager::LoadAsset(const CString& relativePath, std::string& data, CString& resolved) const
	{
		CString rel = relativePath, base = m_strIconsDir;
		if (rel.Left(5) == _T("user:")) { rel = rel.Mid(5); base = m_strUserDir; }
		if (!SafeRelativePath(rel) || base.IsEmpty()) return false;
		resolved = JoinDir(base, rel);
		return Syntax::ReadTextFile(resolved, MAX_ASSET_BYTES, data);
	}

	bool CIconManager::IsSvgRenderingAvailable()
	{
		if (m_nSvgSupport < 0)
		{
			std::vector<UINT32> px;
			m_nSvgSupport = RenderSvg("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 4 4\"><rect width=\"4\" height=\"4\"/></svg>", 4, px) ? 1 : 0;
			if (!m_nSvgSupport) const_cast<std::vector<CString>&>(m_Diagnostics).push_back(_T("Direct2D SVG rendering is not available (Windows 10 1703 or later is required): classic icons are used"));
		}
		return m_nSvgSupport == 1;
	}

	bool CIconManager::RenderSvg(const std::string& svgIn, int px, std::vector<UINT32>& bgra, bool bPrepared) const
	{
		std::string svg = svgIn, error;
		if (!bPrepared && !PrepareSvg(svg, error)) return false;
		if (!m_pD2DFactory)
		{
			ID2D1Factory1* d2d = nullptr;
			D2D1_FACTORY_OPTIONS options = {};
			if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &options, reinterpret_cast<void**>(&d2d)))) return false;
			m_pD2DFactory = d2d;
		}
		if (!m_pWicFactory)
		{
			IWICImagingFactory* wic = nullptr;
			if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
			m_pWicFactory = wic;
		}
		ID2D1Factory1* d2d = static_cast<ID2D1Factory1*>(m_pD2DFactory);
		IWICImagingFactory* wic = static_cast<IWICImagingFactory*>(m_pWicFactory);
		IWICBitmap* bitmap = nullptr;
		ID2D1RenderTarget* target = nullptr;
		ID2D1DeviceContext5* dc5 = nullptr;
		IStream* stream = nullptr;
		ID2D1SvgDocument* doc = nullptr;
		bool ok = false;
		do
		{
			if (FAILED(wic->CreateBitmap(px, px, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnDemand, &bitmap))) break;
			const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
				D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.f, 96.f);
			if (FAILED(d2d->CreateWicBitmapRenderTarget(bitmap, props, &target))) break;
			if (FAILED(target->QueryInterface(__uuidof(ID2D1DeviceContext5), reinterpret_cast<void**>(&dc5)))) break;
			stream = SHCreateMemStream(reinterpret_cast<const BYTE*>(svg.data()), static_cast<UINT>(svg.size()));
			if (!stream) break;
			if (FAILED(dc5->CreateSvgDocument(stream, D2D1::SizeF(static_cast<float>(px), static_cast<float>(px)), &doc))) break;
			target->BeginDraw();
			target->Clear(D2D1::ColorF(0, 0.f));
			dc5->DrawSvgDocument(doc);
			if (FAILED(target->EndDraw())) break;
			WICRect rect = { 0, 0, px, px };
			IWICBitmapLock* lock = nullptr;
			if (FAILED(bitmap->Lock(&rect, WICBitmapLockRead, &lock))) break;
			UINT stride = 0, size = 0;
			BYTE* data = nullptr;
			lock->GetStride(&stride);
			lock->GetDataPointer(&size, &data);
			bgra.assign(static_cast<size_t>(px) * px, 0);
			for (int y = 0; y < px && data; ++y)
			{
				const UINT32* row = reinterpret_cast<const UINT32*>(data + static_cast<size_t>(y) * stride);
				for (int x = 0; x < px; ++x)
				{
					const UINT32 p = row[x];
					const UINT32 a = p >> 24;
					if (a == 0) continue;
					// premultiplied -> straight alpha
					const UINT32 r = (((p >> 16) & 0xFF) * 255 + a / 2) / a, g = (((p >> 8) & 0xFF) * 255 + a / 2) / a, b = ((p & 0xFF) * 255 + a / 2) / a;
					bgra[static_cast<size_t>(y) * px + x] = (a << 24) | ((r > 255 ? 255 : r) << 16) | ((g > 255 ? 255 : g) << 8) | (b > 255 ? 255 : b);
				}
			}
			lock->Release();
			ok = data != nullptr;
		} while (false);
		SafeRelease(doc);
		SafeRelease(stream);
		SafeRelease(dc5);
		SafeRelease(target);
		SafeRelease(bitmap);
		return ok;
	}

	bool CIconManager::RenderPng(const std::string& data, int px, std::vector<UINT32>& bgra) const
	{
		if (!m_pWicFactory)
		{
			IWICImagingFactory* wic = nullptr;
			if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
			m_pWicFactory = wic;
		}
		IWICImagingFactory* wic = static_cast<IWICImagingFactory*>(m_pWicFactory);
		IStream* stream = SHCreateMemStream(reinterpret_cast<const BYTE*>(data.data()), static_cast<UINT>(data.size()));
		IWICBitmapDecoder* decoder = nullptr;
		IWICBitmapFrameDecode* frame = nullptr;
		IWICBitmapScaler* scaler = nullptr;
		IWICFormatConverter* converter = nullptr;
		bool ok = false;
		if (stream && SUCCEEDED(wic->CreateDecoderFromStream(stream, &GUID_ContainerFormatPng, WICDecodeMetadataCacheOnDemand, &decoder))
			&& SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(wic->CreateBitmapScaler(&scaler))
			&& SUCCEEDED(scaler->Initialize(frame, px, px, WICBitmapInterpolationModeFant)) && SUCCEEDED(wic->CreateFormatConverter(&converter))
			&& SUCCEEDED(converter->Initialize(scaler, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
		{
			bgra.assign(static_cast<size_t>(px) * px, 0);
			ok = SUCCEEDED(converter->CopyPixels(nullptr, px * 4, px * px * 4, reinterpret_cast<BYTE*>(bgra.data())));
		}
		SafeRelease(converter);
		SafeRelease(scaler);
		SafeRelease(frame);
		SafeRelease(decoder);
		SafeRelease(stream);
		return ok;
	}

	COLORREF CIconManager::RoleColor(ColorRole role, COLORREF background) const
	{
		const bool dark = Luminance(background) < 128;
		switch (role)
		{
		case ColorRole::Secondary: return dark ? RGB(170, 170, 170) : RGB(97, 97, 97);
		case ColorRole::Disabled: return dark ? RGB(110, 110, 110) : RGB(160, 160, 160);
		case ColorRole::Accent: return dark ? RGB(71, 158, 245) : RGB(15, 108, 189);
		case ColorRole::Success: return dark ? RGB(84, 176, 84) : RGB(16, 124, 16);
		case ColorRole::Warning: return dark ? RGB(252, 185, 0) : RGB(188, 75, 9);
		case ColorRole::Error: return dark ? RGB(255, 153, 164) : RGB(196, 43, 28);
		default:
			if (m_Settings.customColor) return m_Settings.color;
			return dark ? RGB(222, 222, 222) : RGB(36, 36, 36);
		}
	}

	std::unique_ptr<Image> CIconManager::Render(const ThemeIcon& icon, int px, COLORREF color) const
	{
		LARGE_INTEGER t0, t1, freq;
		QueryPerformanceCounter(&t0);
		struct Timer
		{
			const CIconManager* self; LARGE_INTEGER& start;
			~Timer()
			{
				LARGE_INTEGER end, f;
				QueryPerformanceCounter(&end);
				QueryPerformanceFrequency(&f);
				self->m_nRendered++;
				self->m_dRenderMs += (end.QuadPart - start.QuadPart) * 1000.0 / f.QuadPart;
			}
		} timer{ this, t0 };
		UNREFERENCED_PARAMETER(t1);
		UNREFERENCED_PARAMETER(freq);
		// assets are read and validated once (prepared SVG text or PNG bytes; an empty entry marks a rejected asset)
		auto cached = m_Assets.find(icon.source);
		if (cached == m_Assets.end())
		{
			std::string data, error;
			CString resolved;
			Asset asset;
			if (LoadAsset(icon.source, data, resolved))
			{
				asset.png = resolved.Right(4).CompareNoCase(_T(".png")) == 0;
				if (asset.png || PrepareSvg(data, error)) asset.data = std::move(data);
				else m_Diagnostics.push_back(resolved + _T(": rejected (") + Syntax::FromUtf8(error) + _T(")"));
			}
			cached = m_Assets.emplace(icon.source, std::move(asset)).first;
		}
		if (cached->second.data.empty()) return nullptr;
		auto image = std::make_unique<Image>(px);
		if (cached->second.png ? !RenderPng(cached->second.data, px, image->Pixels()) : !RenderSvg(cached->second.data, px, image->Pixels(), true)) return nullptr;
		if (icon.role != ColorRole::Original)
		{
			const UINT32 rgb = (GetRValue(color) << 16) | (GetGValue(color) << 8) | GetBValue(color);
			for (UINT32& p : image->Pixels()) p = (p & 0xFF000000) | rgb;
		}
		return image;
	}

	std::unique_ptr<Image> CIconManager::RenderClassic(UINT nCommand, int px) const
	{
		struct Strip { UINT res; const UINT* cmds; size_t n; int w, h; };
		const Strip strips[] = { { IDR_MAINFRAME_24, g_LegacyMain, _countof(g_LegacyMain), 16, 16 },
			{ IDR_EXPLORER_TOOLBAR_24, g_LegacyExplorer, _countof(g_LegacyExplorer), 16, 15 } };
		for (const Strip& s : strips)
		{
			for (size_t i = 0; i < s.n; ++i)
			{
				if (s.cmds[i] != nCommand) continue;
				HBITMAP hbm = static_cast<HBITMAP>(::LoadImage(AfxGetResourceHandle(), MAKEINTRESOURCE(s.res), IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION));
				if (!hbm) return nullptr;
				// slice -> 32 bpp with the legacy transparent color, then smooth scaling to px
				BITMAPINFO bi = {};
				bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
				bi.bmiHeader.biWidth = s.w;
				bi.bmiHeader.biHeight = -s.h;
				bi.bmiHeader.biPlanes = 1;
				bi.bmiHeader.biBitCount = 32;
				std::vector<UINT32> slice(static_cast<size_t>(s.w) * s.h);
				HDC hdc = ::CreateCompatibleDC(nullptr);
				HGDIOBJ old = ::SelectObject(hdc, hbm);
				HDC hdcSlice = ::CreateCompatibleDC(nullptr);
				void* bits = nullptr;
				HBITMAP hSlice = ::CreateDIBSection(hdcSlice, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
				HGDIOBJ oldSlice = ::SelectObject(hdcSlice, hSlice);
				::BitBlt(hdcSlice, 0, 0, s.w, s.h, hdc, static_cast<int>(i) * s.w, 0, SRCCOPY);
				::GdiFlush();
				memcpy(slice.data(), bits, slice.size() * 4);
				::SelectObject(hdcSlice, oldSlice);
				::SelectObject(hdc, old);
				::DeleteObject(hSlice);
				::DeleteDC(hdcSlice);
				::DeleteDC(hdc);
				::DeleteObject(hbm);
				for (UINT32& p : slice) p = ((p & 0xFFFFFF) == 0xC0C0C0) ? 0 : (p | 0xFF000000);
				auto image = std::make_unique<Image>(px);
				// box filter scaling (keeps the legacy look, no new artwork)
				for (int y = 0; y < px; ++y)
					for (int x = 0; x < px; ++x)
					{
						const int sx = x * s.w / px, sy = (y * s.h / px) < s.h ? y * s.h / px : s.h - 1;
						image->Pixels()[static_cast<size_t>(y) * px + x] = slice[static_cast<size_t>(sy) * s.w + sx];
					}
				return image;
			}
		}
		return nullptr;
	}

	const ThemeIcon* CIconManager::FindIcon(const std::string& id, const CString& themeId) const
	{
		CString t = themeId;
		for (int depth = 0; depth < 4 && !t.IsEmpty(); ++depth)
		{
			auto it = m_Themes.find(t);
			if (it == m_Themes.end()) return nullptr;
			auto icon = it->second.icons.find(id);
			if (icon != it->second.icons.end()) return &icon->second;
			t = it->second.fallback;
		}
		return nullptr;
	}

	const Image* CIconManager::Store(const std::string& key, std::unique_ptr<Image> image)
	{
		if (!image) return nullptr;
		m_Lru.push_front(key);
		Image* raw = image.get();
		m_Cache[key] = { std::move(image), m_Lru.begin() };
		TrimCache();
		return raw;
	}

	void CIconManager::TrimCache()
	{
		// images handed to menus/toolbars must outlive them: trimming only drops the least recently used entries
		// beyond the limit, which is far above what the UI keeps alive at the same time
		while (m_Cache.size() > MAX_CACHE && !m_Lru.empty())
		{
			m_Cache.erase(m_Lru.back());
			m_Lru.pop_back();
		}
	}

	std::string CIconManager::SemanticForCommand(UINT nCommand) const
	{
		auto it = m_CommandToSemantic.find(nCommand);
		return it == m_CommandToSemantic.end() ? std::string() : it->second;
	}

	bool CIconManager::HasCommandIcon(UINT nCommand) const
	{
		return m_CommandToSemantic.count(nCommand) > 0;
	}

	const Image* CIconManager::Get(const std::string& id, int px, COLORREF background, const Settings* pSettings)
	{
		const Settings& s = pSettings ? *pSettings : m_Settings;
		CString themeId = s.iconTheme == _T("classic") ? CString(_T("fluent-regular")) : s.iconTheme;
		if (!IsSvgRenderingAvailable()) return nullptr;
		const ThemeIcon* icon = FindIcon(id, themeId);
		if (!icon) icon = FindIcon("fallback.missing", _T("fluent-regular"));
		if (!icon) return nullptr;
		const bool custom = s.customColor && icon->role == ColorRole::Default;
		COLORREF color = custom ? s.color : RoleColor(icon->role, background);
		char key[256];
		sprintf_s(key, "%s|%s|%d|%06X|%d", id.c_str(), Syntax::ToUtf8(themeId).c_str(), px, static_cast<unsigned>(color), static_cast<int>(icon->role));
		auto hit = m_Cache.find(key);
		if (hit != m_Cache.end())
		{
			m_Lru.splice(m_Lru.begin(), m_Lru, hit->second.lru);
			return hit->second.image.get();
		}
		auto image = Render(*icon, px, color);
		if (!image)
		{
			// reported once: the fallback image is cached under the key of the failing icon
			m_Diagnostics.push_back(_T("icon ") + Syntax::FromUtf8(id) + _T(": cannot render ") + icon->source + _T(", fallback icon used"));
			const ThemeIcon* fallback = id != "fallback.missing" ? FindIcon("fallback.missing", _T("fluent-regular")) : nullptr;
			if (fallback) image = Render(*fallback, px, RoleColor(fallback->role, background));
			if (!image) return nullptr;
		}
		return Store(key, std::move(image));
	}

	const Image* CIconManager::GetForCommand(UINT nCommand, int px, COLORREF background, const Settings* pSettings)
	{
		const Settings& s = pSettings ? *pSettings : m_Settings;
		if (s.iconTheme == _T("classic") || !IsSvgRenderingAvailable())
		{
			char key[64];
			sprintf_s(key, "classic|%u|%d", nCommand, px);
			auto hit = m_Cache.find(key);
			if (hit != m_Cache.end()) return hit->second.image.get();
			auto image = RenderClassic(nCommand, px);
			if (image) return Store(key, std::move(image));
			if (!IsSvgRenderingAvailable()) return nullptr;
		}
		const std::string id = SemanticForCommand(nCommand);
		if (id.empty()) return nullptr;
		return Get(id, px, background, pSettings);
	}

	HICON CIconManager::GetIcon(const std::string& id, int px, COLORREF background)
	{
		const Image* image = Get(id, px, background);
		return image ? image->Icon() : nullptr;
	}

	HICON CIconManager::GetPaneIcon(const std::string& id)
	{
		if (IsClassic()) return nullptr;
		return GetIcon(id, ScaleLogical(16), ToolbarBackground());
	}

	COLORREF CIconManager::ToolbarBackground()
	{
		// the Office 2007 "Obsidian Black" visual manager is the only one that paints dark bars
		CMFCVisualManager* vm = CMFCVisualManager::GetInstance();
		// the Modern look paints the toolbar in the theme color (MFC's shared colors can be reset by Windows messages)
		if (vm && vm->IsKindOf(RUNTIME_CLASS(CVisualManagerModern))) return CVisualManagerModern::ToolbarFace();
		if (vm && vm->IsKindOf(RUNTIME_CLASS(CMFCVisualManagerOffice2007))
			&& CMFCVisualManagerOffice2007::GetStyle() == CMFCVisualManagerOffice2007::Office2007_ObsidianBlack)
		{
			return RGB(83, 83, 83);
		}
		return GetGlobalData()->clrBarFace;
	}

	COLORREF CIconManager::MenuBackground()
	{
		// in dark themes Windows draws the menus dark: icons colored for the light system menu color were dark on dark
		if (NativeMenuTheme::MenusDark()) return NativeMenuTheme::DARK_MENU_BACKGROUND;
		return ::GetSysColor(COLOR_MENU);
	}

	void CIconManager::ApplyToToolBar(CMFCToolBar& toolbar, BOOL bLocked)
	{
		const int px = ScaleLogical(m_Settings.toolbarIconSize);
		const COLORREF background = ToolbarBackground();
		CMFCToolBarImages* pImages = bLocked ? toolbar.GetLockedImages() : CMFCToolBar::GetImages();
		if (!pImages) return;
		// only the buttons of the toolbar are rendered (startup cost); menus render their icons when they open
		std::vector<UINT> commands;
		for (int i = 0; i < toolbar.GetCount(); ++i)
		{
			CMFCToolBarButton* pButton = toolbar.GetButton(i);
			if (pButton && pButton->m_nID != 0 && !(pButton->m_nStyle & TBBS_SEPARATOR)
				&& std::find(commands.begin(), commands.end(), pButton->m_nID) == commands.end())
				commands.push_back(pButton->m_nID);
		}
		pImages->Clear();
		pImages->SetImageSize(CSize(px, px));
		std::map<UINT, int> indexOf;
		for (UINT cmd : commands)
		{
			const Image* image = GetForCommand(cmd, px, background);
			if (!image) continue;
			// AddImage copies the bitmap
			HBITMAP hbm = static_cast<HBITMAP>(::CopyImage(image->PremultipliedBitmap(), IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION));
			if (!hbm) continue;
			const int index = pImages->AddImage(hbm, TRUE);
			::DeleteObject(hbm);
			if (index >= 0)
			{
				indexOf[cmd] = index;
				if (!bLocked) GetCmdMgr()->SetCmdImage(cmd, index, FALSE);
			}
		}
		for (int i = 0; i < toolbar.GetCount(); ++i)
		{
			CMFCToolBarButton* pButton = toolbar.GetButton(i);
			if (!pButton || (pButton->m_nStyle & TBBS_SEPARATOR)) continue;
			auto it = indexOf.find(pButton->m_nID);
			pButton->SetImage(it == indexOf.end() ? -1 : it->second);
		}
		const int pad = m_Settings.modernToolbar ? ScaleLogical(8) : ScaleLogical(7);
		const CSize sizeButton(px + pad, px + pad), sizeImage(px, px);
		if (bLocked) toolbar.SetLockedSizes(sizeButton, sizeImage, TRUE);
		else CMFCToolBar::SetSizes(sizeButton, sizeImage);
		toolbar.EnableToolTips(m_Settings.showTooltips);
		toolbar.AdjustLayout();
		toolbar.Invalidate();
	}

	// bRecursive: also the submenus (context menus); the main menu applies each popup when it opens
	// bClearOnly: remove the bitmaps (before the cache that owns them is cleared)
	void CIconManager::ApplyToMenu(HMENU hMenu, BOOL bRecursive, BOOL bClearOnly)
	{
		if (!hMenu) return;
		const int px = ScaleLogical(16);
		const COLORREF background = MenuBackground();
		const int count = ::GetMenuItemCount(hMenu);
		for (int i = 0; i < count; ++i)
		{
			MENUITEMINFO mii = { sizeof(mii) };
			mii.fMask = MIIM_ID | MIIM_SUBMENU | MIIM_FTYPE;
			if (!::GetMenuItemInfo(hMenu, i, TRUE, &mii)) continue;
			if (mii.hSubMenu)
			{
				if (bRecursive) ApplyToMenu(mii.hSubMenu, TRUE, bClearOnly);
				continue;
			}
			if (mii.fType & MFT_SEPARATOR) continue;
			MENUITEMINFO set = { sizeof(set) };
			set.fMask = MIIM_BITMAP;
			const Image* image = (!bClearOnly && mii.wID) ? GetForCommand(mii.wID, px, background) : nullptr;
			set.hbmpItem = image ? image->PremultipliedBitmap() : nullptr;
			::SetMenuItemInfo(hMenu, i, TRUE, &set);
		}
	}

	void CIconManager::ApplyToImageList(CImageList& list, const std::vector<std::string>& ids, int logical, COLORREF background)
	{
		const int px = ScaleLogical(logical);
		if (list.GetSafeHandle()) list.DeleteImageList();
		list.Create(px, px, ILC_COLOR32, static_cast<int>(ids.size()), 4);
		for (const std::string& id : ids)
		{
			HICON icon = GetIcon(id, px, background);
			if (icon) list.Add(icon);
			else
			{
				std::vector<UINT32> blank(static_cast<size_t>(px) * px, 0);
				Image empty(px);
				list.Add(empty.Icon());
			}
		}
	}

	//////////////////////////////////////////////////////////////////////////////////////////
	// file icons

	std::string CIconManager::FileIconName(const CString& strPath, BOOL bFolder, BOOL bRoot) const
	{
		CString name = strPath;
		name.TrimRight(_T("\\/"));
		const int slash = (std::max)(name.ReverseFind(_T('\\')), name.ReverseFind(_T('/')));
		if (slash >= 0) name = name.Mid(slash + 1);
		const std::string lowerName = Lower(Syntax::ToUtf8(name));
		if (bFolder)
		{
			if (bRoot) return m_RootFolder;
			auto it = m_FolderNames.find(lowerName);
			return it != m_FolderNames.end() ? it->second : m_DefaultFolder;
		}
		// 1. user association: exact name, pattern, extension
		auto user = m_UserFileNames.find(lowerName);
		if (user != m_UserFileNames.end()) return user->second;
		for (const auto& p : m_UserPatterns)
			if (PathMatchSpec(name, p.first)) return p.second;
		// 2. exact file name
		auto exact = m_FileNames.find(lowerName);
		if (exact != m_FileNames.end()) return exact->second;
		// 3/4. extension (longest compound extension first: "d.ts" before "ts")
		for (size_t dot = lowerName.find('.'); dot != std::string::npos; dot = lowerName.find('.', dot + 1))
		{
			const std::string ext = lowerName.substr(dot + 1);
			auto u = m_UserFileExtensions.find(ext);
			if (u != m_UserFileExtensions.end()) return u->second;
			auto e = m_FileExtensions.find(ext);
			if (e != m_FileExtensions.end()) return e->second;
		}
		// 5. detected language (file name rules of the syntax engine, no file access)
		if (SyntaxEngineMgr.IsReady())
		{
			const std::string language = SyntaxEngineMgr.Detect(strPath, std::string());
			auto l = m_LanguageIds.find(language);
			if (l != m_LanguageIds.end()) return l->second;
		}
		return m_DefaultFile;
	}

	void CIconManager::SetFileTreeBackground(COLORREF background)
	{
		if (background != m_clrTreeBackground)
		{
			m_clrTreeBackground = background;
			ResetFileImageList();
		}
	}

	CImageList* CIconManager::FileImageList()
	{
		if (!m_FileImageList.GetSafeHandle())
		{
			const int px = ScaleLogical(16);
			m_FileImageList.Create(px, px, ILC_COLOR32, 64, 64);
			Image empty(px);
			m_FileImageList.Add(empty.Icon()); // index 0: no icon
			m_FileImageIndex.clear();
			m_SystemIconIndex.clear();
		}
		return &m_FileImageList;
	}

	const Image* CIconManager::GetFileIconImage(const CString& strPath, BOOL bFolder, int px, FileIconMode mode, COLORREF background)
	{
		if (mode == FileIconMode::System || mode == FileIconMode::None || !IsSvgRenderingAvailable()) return nullptr;
		std::string name = FileIconName(strPath, bFolder, FALSE);
		if (Luminance(background) >= 128 && m_LightVariants.count(name) && m_FileIconSources.count(name + "_light")) name += "_light";
		auto src = m_FileIconSources.find(name);
		if (src == m_FileIconSources.end()) return nullptr;
		const bool mono = mode == FileIconMode::Monochrome;
		const COLORREF color = mono ? RoleColor(ColorRole::Default, background) : 0;
		char key[256];
		sprintf_s(key, "file|%s|%d|%d|%06X", name.c_str(), px, mono ? 1 : 0, static_cast<unsigned>(color));
		auto hit = m_Cache.find(key);
		if (hit != m_Cache.end()) return hit->second.image.get();
		ThemeIcon icon;
		icon.source = src->second;
		icon.role = mono ? ColorRole::Default : ColorRole::Original;
		return Store(key, Render(icon, px, color));
	}

	HICON CIconManager::GetFileIcon(const CString& strPath, int px)
	{
		const Image* image = GetFileIconImage(strPath, FALSE, px, m_Settings.fileIcons, m_clrTreeBackground);
		return image ? image->Icon() : nullptr;
	}

	int CIconManager::FileIconIndex(const CString& strPath, BOOL bFolder, BOOL bRoot)
	{
		if (m_Settings.fileIcons == FileIconMode::System || !IsSvgRenderingAvailable()) return -1;
		CImageList* list = FileImageList();
		if (m_Settings.fileIcons == FileIconMode::None) return 0;
		std::string name = FileIconName(strPath, bFolder, bRoot);
		const bool light = Luminance(m_clrTreeBackground) >= 128;
		if (light && m_LightVariants.count(name) && m_FileIconSources.count(name + "_light")) name += "_light";
		auto known = m_FileImageIndex.find(name);
		if (known != m_FileImageIndex.end()) return known->second;
		auto src = m_FileIconSources.find(name);
		if (src == m_FileIconSources.end()) return -1;
		const int px = ScaleLogical(16);
		const bool mono = m_Settings.fileIcons == FileIconMode::Monochrome;
		ThemeIcon icon;
		icon.source = src->second;
		icon.role = mono ? ColorRole::Default : ColorRole::Original;
		auto image = Render(icon, px, mono ? RoleColor(ColorRole::Default, m_clrTreeBackground) : 0);
		if (!image) { m_FileImageIndex[name] = -1; return -1; }
		const int index = list->Add(image->Icon());
		m_FileImageIndex[name] = index;
		return index;
	}

	int CIconManager::FileImageListIndexForSystemIcon(int nSystemIndex, HIMAGELIST hSystemList)
	{
		if (nSystemIndex < 0 || !hSystemList) return 0;
		CImageList* list = FileImageList();
		auto it = m_SystemIconIndex.find(nSystemIndex);
		if (it != m_SystemIconIndex.end()) return it->second;
		HICON icon = ImageList_GetIcon(hSystemList, nSystemIndex, ILD_TRANSPARENT);
		int index = 0;
		if (icon)
		{
			index = list->Add(icon);
			::DestroyIcon(icon);
		}
		m_SystemIconIndex[nSystemIndex] = index;
		return index;
	}
}
