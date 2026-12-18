# Icon system

VinaText draws its toolbar, menu, tab, pane, dialog-tab, explorer and margin icons from vector icon themes
instead of fixed bitmaps. Icons are requested by semantic id (`file.save`) or by MFC command id, rendered from SVG
with Direct2D at the exact pixel size of the screen, recolored for the background they are drawn on and cached.

The per-resource mapping is in [icon_inventory.md](icon_inventory.md).

## Components

| Part | File | Role |
|---|---|---|
| Icon manager | `src/IconManager.h/.cpp` (`IconMgr`) | Theme loading, command and semantic lookup, SVG/PNG rendering, recoloring, cache, toolbar / menu / image-list integration, file icon provider |
| Command table | `src/IconCommandTable.inc` (generated) | Command name to command id, compile-checked (themes refer to commands by name) |
| Modern visual manager | `src/VisualManagerModern.h/.cpp` | "Modern Flat GUI": flat toolbar background, rounded hover / pressed / checked highlights, thin separators, no 3D borders |
| Settings page | `src/SettingsCenterDlg.h/.cpp` | Settings Center > Appearance, with live preview |
| Integration | `MainFrm.cpp`, `ChildFrm.cpp`, `FileExplorerCtrl.cpp`, `FileExplorerDlg.cpp`, `Editor.cpp`, `HostView.cpp`, dialogs | Toolbars, menus, tabs, panes, explorer tree, bookmark marker, dialog tabs |
| Asset tools | `tools/icons/*.py` | Download/validate/deploy assets, audit, inventory, branding proposal |

## Assets

Deployed next to the executable (`Packages\icons`, Release and Debug):

```
themes\fluent-regular.json   Fluent Modern (default)
themes\fluent-filled.json    Fluent Filled (regular where no filled variant exists)
themes\codicons.json         Codicons (Fluent regular where no Codicon fits)
file-themes\material.json    file/folder icons and their associations
fluent\*.svg  codicons\*.svg  material\*.svg
licenses\                    license files and NOTICE.txt
```

The classic theme is built in: it slices the legacy toolbar bitmaps (`res\Toolbar24.bmp`, `res\Explorertoolbar24.bmp`)
by command and keeps the legacy ICO resources for tabs, panes and dialogs. It is also used automatically when
Direct2D SVG rendering is not available (Windows older than 10 1703).

> `bin/x64` is in `.gitignore`: add `bin/x64/*/Packages/icons` with `git add -f`, like the other Packages files.

Regenerate the assets (downloads only the referenced files, validates them, writes the theme JSON, the licenses and
`src/IconCommandTable.inc`):

```
python -I tools/icons/build_icon_assets.py . <cache dir> bin/x64/Release/Packages/icons bin/x64/Debug/Packages/icons
python tools/icons/audit_icons.py . <audit.json>
python tools/icons/build_inventory.py . <audit.json> bin/x64/Release/Packages/icons doc/dev/icon_inventory.md
```

The mapping itself (semantic id, Fluent name, Codicon name, commands, color role) is `tools/icons/icon_map.py`.

## Icon themes

```jsonc
{
  "schemaVersion": 1,
  "id": "my-icons",                    // letters, digits, - _ . ; cannot replace a built-in theme
  "displayName": "My Icons",
  "fallbackTheme": "fluent-regular",   // icons the theme does not define (at most 4 levels)
  "commands": { "ID_FILE_SAVE": "file.save" },   // optional: built-in themes already map every command
  "icons": {
    "file.save": { "source": "save.svg", "colorRole": "default" },
    "debug.marker": { "source": "marker.png", "colorRole": "original" }
  }
}
```

Custom themes go in `AppData\icons\themes\*.json`; their `source` paths are relative to `AppData\icons`.
Color roles: `default`, `secondary`, `disabled`, `accent`, `success`, `warning`, `error` (monochrome: the
shape is recolored from its alpha channel) and `original` (keep the colors of the file).

### Colors

Monochrome icons are recolored for the background they are drawn on: the toolbar face of the active visual manager
(the Office 2007 "Obsidian Black" look is dark), the menu color, the tab or the dialog. Light backgrounds get
`#242424`, dark backgrounds `#DEDEDE`; accent / success / warning / error have light and dark variants.
"Custom monochrome icon color" replaces the default color. Material file icons keep their colors and use their
`_light` variant on light backgrounds when one exists.

## File and folder icons

`file-themes\material.json` contains the Material Icon Theme associations limited to the languages VinaText knows,
general file types and special file names. Resolution order:

1. user association in `AppData\icons\file-icons.json` (`fileNames`, `patterns`, `fileExtensions`)
2. exact file name (`CMakeLists.txt`, `Dockerfile`, `package.json`, `.gitignore`, ...)
3. extension, longest first (`d.ts` before `ts`)
4. language detected by the syntax engine from the file name (no file access)
5. default file icon

Folders: folder name (`src`, `include`, `build`, `test`, `docs`, `.git`, `node_modules`, ...), explorer root, default.
Modes: Material, Monochrome (Material shapes in the icon color), Windows system icons, none.

```json
{ "fileNames": { "todo.txt": "todo" }, "fileExtensions": { "tpl": "html" }, "patterns": { "*.min.js": "javascript" } }
```

The values are Material icon names present in `material.json`.

## Where icons are used

| Area | Behavior |
|---|---|
| Main toolbar | Every button's icon is rendered for its command at 16, 20 or 24 logical px and added to the MFC image list; button images are assigned by command id |
| Explorer toolbar | Same, on its locked image list |
| Main menu | Icons of a popup are set (32 bpp `hbmpItem`) when the popup opens; detached before the cache is cleared |
| Context menus | Editor, tabs, explorer, image viewer, bookmark, message, search results, path results, folding map |
| Document tabs | Language / file type icon (editor, image, pdf, media), lock icon for read-only documents, terminal / explorer / web icons |
| Docking panes | Explorer, message, search, search results, bookmarks, path results |
| Explorer tree | Themed file and folder icons; drives, network items and special folders keep their Windows icon (copied once into the themed image list) |
| Dialog tabs | Quick search, search & replace |
| Editor margin | Bookmark marker drawn as an RGBA image (accent color) |
| Tooltips | Toolbar tooltips end with the shortcut taken from the menu (`Save File (Ctrl+S)`); can be switched off |

Not changed: Windows message box icons, the auto-complete list image, the
folding-map image, the fold margin symbols (Scintilla vector markers), drag & drop cursors.

## Settings Center > Appearance > Icons and toolbars

Application icon theme (Fluent Modern, Fluent Filled, Codicons, custom themes, Classic), file icon theme,
toolbar icon size (small 16 / medium 20 / large 24), toolbar tooltips, custom monochrome color, restore defaults.
The preview draws the toolbar on a light and on a dark bar and the file and folder icons with the unsaved choices.
Apply/OK store the settings and refresh every icon at once; Cancel keeps the current icons. The page also shows
the renderer, the screen DPI, the cache size, rendering statistics and configuration problems.

Settings (`vinatext-app-settings.json`): `IconTheme`, `FileIconMode`, `ToolbarIconSize`, `ShowToolbarTooltips`,
`CustomIconColor`, `IconColor`, `IconSettingsVersion`. The application look is always "Modern Flat (Fluent)":
the `ApplicationThemeLook` setting was removed in 2.0, and a saved value of it is dropped once (noted in the log).

## Rendering, DPI and cache

- SVG: `ID2D1DeviceContext5::CreateSvgDocument` on a WIC bitmap render target (software), premultiplied BGRA, at
  the physical size (`logical x dpi / 96`). PNG: WIC decoder and Fant scaler.
- VinaText is system-DPI aware (manifest `dpiAware=true`): icons are rendered for the DPI the process started
  with. Windows does not send `WM_DPICHANGED` to system-aware applications; on a monitor with a different scale
  Windows scales the window bitmap. Per-monitor DPI awareness would change the layout of every dialog of the
  application and is not part of this work.
- Cache key: semantic id, theme, pixel size, color, role. Bounded (3000 images, least recently used dropped).
  Validated asset text is kept for the session. Each image owns its HBITMAP / HICON; toolbars copy the bitmaps,
  menus, tabs and panes reference cache handles and are refreshed (or detached) whenever the cache is cleared.
  The explorer image list keeps its handle and is emptied, never destroyed, because the tree holds it.

## Security

Theme files and assets are untrusted input:

- theme JSON up to 1 MB, assets up to 256 KB; theme ids restricted to `[a-z0-9-_.]`; custom themes cannot replace built-in ones
- asset paths must be relative: no `..`, drive letters, absolute paths, wildcards or control characters
- SVG is rejected when it contains `<script`, `<foreignObject`, `<image`, `<iframe`, `<!DOCTYPE`, `<!ENTITY`,
  `javascript:`, event handler attributes, external `href` or external `url(...)`, or more than 2000 elements
- a rejected or missing asset is reported once in the diagnostics and drawn with the fallback icon; nothing crashes
- nothing is downloaded at run time; no script of an icon package is executed

## Validation (executed)

Release x64 at 150 % scaling (144 dpi) unless noted; results of scripted runs against the running application.

| Check | Result |
|---|---|
| Main and explorer toolbars, File menu (incl. a dimmed disabled item), tabs, panes, explorer tree, settings page: captured and inspected | correct icons, crisp at 24 px |
| Theme switching through the settings page: Codicons large, Classic small, Fluent Filled medium + monochrome files, back to Fluent Modern | all applied without restart |
| Stress: 40 applies (theme, size and file icon mode changes) | apply median 211 ms (min 182, max 279); working set stable (75 MB) |
| GDI objects during the stress test | +6 per apply; the same +6 with the icon refresh disabled, i.e. an existing leak of the preferences apply path, not of the icon system |
| Hostile custom theme (path traversal, absolute path, script, external href, event handler, 300 KB file, missing file, non-SVG, invalid JSON, invalid id, built-in id, invalid user associations) | no crash; every bad icon drawn with the fallback, the valid custom icon rendered; problems listed in the settings page |
| Startup (main window ready, 3 runs each) | Fluent Modern 508 ms, Classic 466 ms (+42 ms, includes Direct2D/WIC initialization) |
| Icon rendering | 0.28 ms per icon (115 icons in 32 ms) |
| Debug build: start, settings page, two applies | no assertion; apply 262-341 ms |
| Regression suites: comment commands (47 checks), Ctrl+Shift+J / auto complete, bookmark navigation, syntax configuration dialog (13 checks) | all passed |

Not tested: toolbar tooltips with shortcuts (hovering could not be simulated in the test session), high contrast
themes, other DPI settings than 150 %, multiple monitors, moving the window between monitors, an installer
(VinaText has none in the repository), explorer folders with thousands of files.

## Limitations

- **System DPI only.** Icons are sharp at the DPI the application started with; see *Rendering, DPI and cache*.
- **Toolbar customization is reset at every start.** `CMainFrame::LoadFrame` calls `RestoreOriginalState()` (existing
  behavior), so Alt+drag customizations do not survive a restart; group show/hide, reorder, icons-with-text and a
  custom overflow are not implemented. Toolbar layout and command groups are unchanged.
- **Menus** use native Win32 menus: icon spacing, accelerators and the disabled (dimmed) look are drawn by Windows.
- **Dark mode** follows the visual manager; there is no dark Modern visual manager, and native menus stay light.
- **Material folder icons** have no "open" variant in the upstream repository (it is generated by the Material
  build); the closed icon is used for both states.
- Codicons has no icon for some commands (print, cut, paste, ...); the Codicons theme uses the Fluent icon there.
- **Branding:** the application icon (`res/app.ico`, also `webpage/img/app.ico`) is the design from `doc/branding`
  (SVG source, ICO 16-256 px, preview sheet).

## Third-party icons

| Library | License | Used for |
|---|---|---|
| [Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons) | MIT | application icons (regular and filled, 20 px artwork) |
| [Codicons](https://github.com/microsoft/vscode-codicons) | CC BY 4.0 (icons), MIT (code) | Codicons theme |
| [Material Icon Theme](https://github.com/material-extensions/vscode-material-icon-theme) | MIT | file and folder icons and their associations |

Lucide was not needed. License texts and the attribution notice are deployed in `Packages\icons\licenses`.
