/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include <map>
#include <string>
#include <vector>
#include <memory>
#include <list>
#include <unordered_map>
#include <set>

// Centralized icons of the application.
//
// - Icons are requested by semantic id ("file.save", "edit.undo") or by MFC command id; the icon theme
//   (Packages\icons\themes\*.json) maps both to an asset.
// - Assets are SVG files rendered with Direct2D (ID2D1DeviceContext5, Windows 10 1703+) at the exact pixel
//   size; PNG assets are decoded with WIC. The "classic" theme uses the legacy toolbar bitmaps.
// - Monochrome icons are recolored for the background they are drawn on (toolbar, menu, tab, tree);
//   multicolor file icons keep their colors.
// - Rendered images are cached by (id, theme, size, color); every GDI handle is owned by the cache and
//   released when the cache is invalidated (theme, color or size change) or at exit.
namespace Icons
{
	enum class ColorRole { Default, Secondary, Disabled, Accent, Success, Warning, Error, Original };

	enum class FileIconMode { Material, Monochrome, System, None };

	struct Settings
	{
		CString iconTheme = _T("fluent-regular"); // fluent-regular | fluent-filled | codicons | classic | <custom>
		FileIconMode fileIcons = FileIconMode::Material;
		int toolbarIconSize = 16;                  // logical pixels: 16 small, 20 medium, 24 large
		BOOL showTooltips = TRUE;
		BOOL customColor = FALSE;                  // FALSE: follow the background of the toolbar/menu
		COLORREF color = RGB(36, 36, 36);
		BOOL modernToolbar = TRUE;                 // flat toolbar drawing (visual manager)
	};

	// one rendered icon; straight (not premultiplied) BGRA pixels, top-down
	class Image
	{
	public:
		Image(int size) : m_nSize(size), m_Pixels(static_cast<size_t>(size) * size, 0) {}
		~Image();
		Image(const Image&) = delete;
		Image& operator=(const Image&) = delete;
		int Size() const { return m_nSize; }
		const std::vector<UINT32>& Pixels() const { return m_Pixels; }
		std::vector<UINT32>& Pixels() { return m_Pixels; }
		HBITMAP PremultipliedBitmap() const;   // owned by the image
		HICON Icon() const;                     // owned by the image
		void RGBA(std::vector<BYTE>& out) const; // for Scintilla RGBA markers
	private:
		int m_nSize;
		std::vector<UINT32> m_Pixels;
		mutable HBITMAP m_hBitmap = nullptr;
		mutable HICON m_hIcon = nullptr;
	};

	struct ThemeIcon
	{
		CString source;      // relative to Packages\icons
		ColorRole role = ColorRole::Default;
	};

	struct IconTheme
	{
		CString id;
		CString name;
		CString description;
		CString fallback;
		std::map<std::string, ThemeIcon> icons;
		std::map<std::string, std::string> commands; // command name -> semantic id
		bool builtin = true;
	};

	class CIconManager
	{
	public:
		static CIconManager& Instance();
		~CIconManager();

		void Initialize(const CString& strIconsDir, const CString& strUserDir);
		static Settings SettingsFromApp();             // AppSettingMgr -> Settings
		static void SettingsToApp(const Settings& s);  // Settings -> AppSettingMgr
		void Shutdown();
		void SetSettings(const Settings& settings);
		const Settings& GetSettings() const { return m_Settings; }

		// themes
		std::vector<std::pair<CString, CString>> ApplicationThemes() const; // id, display name
		static std::vector<std::pair<FileIconMode, CString>> FileIconModes();
		bool IsSvgRenderingAvailable();
		const std::vector<CString>& Diagnostics() const { return m_Diagnostics; }

		// lookup
		std::string SemanticForCommand(UINT nCommand) const;
		bool HasCommandIcon(UINT nCommand) const;
		int ScaleLogical(int logical) const;     // logical (96 dpi) -> physical pixels (system dpi)
		int SystemDpi() const { return m_nDpi; }
		COLORREF RoleColor(ColorRole role, COLORREF background) const;

		// rendering (images are owned by the cache)
		const Image* Get(const std::string& id, int px, COLORREF background, const Settings* pSettings = nullptr);
		const Image* GetForCommand(UINT nCommand, int px, COLORREF background, const Settings* pSettings = nullptr);
		HICON GetIcon(const std::string& id, int px, COLORREF background);
		HICON GetPaneIcon(const std::string& id);   // 16 logical px, tab/caption background

		// application integration
		void ApplyToToolBar(CMFCToolBar& toolbar, BOOL bLocked);
		void ApplyToMenu(HMENU hMenu, BOOL bRecursive = TRUE, BOOL bClearOnly = FALSE);
		void ApplyToImageList(CImageList& list, const std::vector<std::string>& ids, int logical, COLORREF background);
		static COLORREF ToolbarBackground();
		static COLORREF MenuBackground();

		// file icons
		FileIconMode FileIcons() const { return m_Settings.fileIcons; }
		CImageList* FileImageList();                                   // 16 logical px, 32 bpp
		int FileIconIndex(const CString& strPath, BOOL bFolder, BOOL bRoot); // -1: use the system icon
		int FileImageListIndexForSystemIcon(int nSystemIndex, HIMAGELIST hSystemList);
		HICON GetFileIcon(const CString& strPath, int px);               // nullptr: no themed icon
		const Image* GetFileIconImage(const CString& strPath, BOOL bFolder, int px, FileIconMode mode, COLORREF background);
		std::string FileIconName(const CString& strPath, BOOL bFolder, BOOL bRoot) const;
		void SetFileTreeBackground(COLORREF background);

		// cache
		void Invalidate();
		BOOL IsClassic() const { return m_Settings.iconTheme == _T("classic"); }
		size_t CacheSize() const { return m_Cache.size(); }
		unsigned RenderedCount() const { return m_nRendered; }
		double RenderMilliseconds() const { return m_dRenderMs; }

	private:
		CIconManager() = default;
		void LoadThemes();
		void LoadFileTheme();
		void LoadUserFileAssociations();
		bool LoadAsset(const CString& relativePath, std::string& data, CString& resolved) const;
		std::unique_ptr<Image> Render(const ThemeIcon& icon, int px, COLORREF color) const;
		std::unique_ptr<Image> RenderClassic(UINT nCommand, int px) const;
		bool RenderSvg(const std::string& svg, int px, std::vector<UINT32>& bgra, bool bPrepared = false) const;
		bool RenderPng(const std::string& data, int px, std::vector<UINT32>& bgra) const;
		const ThemeIcon* FindIcon(const std::string& id, const CString& themeId) const;
		const Image* Store(const std::string& key, std::unique_ptr<Image> image);
		void TrimCache();
		void ResetFileImageList();

		Settings m_Settings;
		CString m_strIconsDir, m_strUserDir;
		int m_nDpi = 96;
		std::map<CString, IconTheme> m_Themes;
		std::map<UINT, std::string> m_CommandToSemantic; // for the active theme (with fallback)
		mutable std::vector<CString> m_Diagnostics;
		struct Asset { std::string data; bool png = false; };
		mutable std::map<CString, Asset> m_Assets;       // validated asset contents, kept for the session

		struct CacheEntry { std::unique_ptr<Image> image; std::list<std::string>::iterator lru; };
		std::unordered_map<std::string, CacheEntry> m_Cache;
		std::list<std::string> m_Lru;
		static const size_t MAX_CACHE = 3000;

		// file icon theme (Material associations)
		std::map<std::string, CString> m_FileIconSources;    // icon name -> relative svg
		std::set<std::string> m_LightVariants;
		std::map<std::string, std::string> m_FileNames, m_FileExtensions, m_LanguageIds, m_FolderNames;
		std::map<std::string, std::string> m_UserFileNames, m_UserFileExtensions;
		std::vector<std::pair<CString, std::string>> m_UserPatterns;
		std::string m_DefaultFile = "document", m_BinaryFile = "hex", m_DefaultFolder = "folder-base", m_RootFolder = "folder-project";
		CImageList m_FileImageList;
		std::map<std::string, int> m_FileImageIndex;  // icon key -> index in m_FileImageList
		std::map<int, int> m_SystemIconIndex;         // system image list index -> index in m_FileImageList
		COLORREF m_clrTreeBackground = RGB(255, 255, 255);

		// rendering resources (created on first use)
		mutable void* m_pD2DFactory = nullptr;   // ID2D1Factory1*
		mutable void* m_pWicFactory = nullptr;   // IWICImagingFactory*
		mutable int m_nSvgSupport = -1;          // -1 unknown, 0 no, 1 yes
		mutable unsigned m_nRendered = 0;        // statistics: rasterized images since start
		mutable double m_dRenderMs = 0;
		bool m_bInitialized = false;
	};
}

#define IconMgr Icons::CIconManager::Instance()
