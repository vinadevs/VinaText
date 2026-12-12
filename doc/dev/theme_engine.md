# Application themes

This page explains how VinaText colors its whole window: the frame, menus, toolbars, document tabs, side panels,
status bar, dialogs, viewers and tooltips. It covers why the old theme only colored some windows, how the new
engine works, the theme file format, and how it was tested.

Two kinds of theme work together:

- An **application theme** colors the window around the text. It is described on this page.
- A **syntax theme** colors the code inside the editor. See [syntax_engine.md](syntax_engine.md).

An application theme can name the syntax theme that goes with it. The setting *Use the theme's code colors* (on by
default) switches the code colors whenever the application theme changes.

## Why the old theme only colored some windows

The old "theme" was one color, `ApplicationThemeColor`, with three allowed values. Only some windows read it:

| Part of the window | Before | Why |
|---|---|---|
| Editor, side panels, some dialogs | Themed | They read `m_AppThemeColor` and chose black or white text |
| Toolbars, document tabs, pane captions, status bar | Always light | `CVisualManagerModern` had its colors written into the code |
| Menu bar and drop-down menus | Always light | They are standard Windows menus, which Windows draws itself |
| Title bar | Always light | Nothing asked Windows for a dark title bar |
| MFC's shared colors (`GetGlobalData()`) | System colors | MFC resets them from Windows on every settings change |
| Toolbar icons | Wrong on dark bars | The icon code guessed the bar color instead of asking the visual manager |

So the theme was a *child window* color, not an application theme. Each window decided its own colors, and the
parts drawn by MFC or Windows never heard about the theme at all.

## What colors what now

| Part | Drawn by | Colored by |
|---|---|---|
| Title bar and window border | Windows (DWM) | `ApplyTitleBarTheme`: dark mode, caption color, caption text and border color (Windows 11; Windows 10 gets only the dark mode) |
| Menu bar | Windows | `NativeMenuTheme`: paints the bar and its items through the undocumented `WM_UAHDRAWMENU` messages |
| Drop-down and shortcut menus | Windows | `NativeMenuTheme::SetMenusDark`: Windows' own dark menus (undocumented uxtheme functions, Windows 10 1903+) |
| Scroll bars of the editor, panels and viewers | Windows | `NativeMenuTheme::SetScrollBarsDark`: Windows' own dark scroll bars (the `DarkMode_Explorer` style) in dark themes. A hook gives new windows (a newly opened file) the same style. Dialogs do this themselves through `DialogTheme`. |
| Toolbars, tabs, pane captions, status bar, splitters, tooltips | MFC | `CVisualManagerModern`, which reads every color from the theme |
| MFC's shared colors and brushes | MFC | `CVisualManagerModern::OnUpdateSystemColors`, and again after every Windows settings change |
| Toolbar and menu icons | VinaText | `IconManager`, using the real toolbar color from the visual manager |
| Editor margins and line numbers | Scintilla | Made from the syntax theme's background and text colors |
| Side panels (Explorer, Bookmarks, Messages, Search Results, Path Results) | VinaText | `THEME_COLOR(PanelBackground)` and `THEME_COLOR(PanelForeground)` |
| Dialogs | VinaText | `DialogTheme`, which takes its palette from the theme roles |
| Image and PDF viewers | VinaText | Light or dark, following the theme's type |

If Windows is in high contrast mode, VinaText uses the built-in *Windows System* theme. That theme is made from the
Windows system colors, and Windows draws the menu bar itself.

## How it works

```
 settings (ThemeMode, LightTheme, DarkTheme, accent)
        │
        ▼
 AppTheme::Manager  (ThemeMgr) ──── built-in themes: <exe>\Packages\themes\*.json
        │   resolves every color role      user themes:     <AppData>\themes\*.json
        │   (one Palette)
        │
        ├─► SendMessage "VinaText.ApplicationThemeChanged" to the main window
        │        CMainFrame::OnApplicationThemeChanged
        │          ├─ visual manager colors, title bar, menus   (ApplyApplicationLook)
        │          ├─ toolbar and menu icons                     (RefreshApplicationIcons)
        │          ├─ editors and panels                         (UpdateSettingsForVinatext)
        │          └─ open dialogs                               (DialogTheme::NotifyThemeChanged)
        │
        └─► windows ask THEME_COLOR(Role) while they paint
```

### Files

| File | What it does |
|---|---|
| `src/AppThemeCore.cpp` | The parts that need no window: the color roles and their rules, reading and checking theme files, writing them, inheritance, contrast. Unit tests build this file alone. |
| `src/AppTheme.h/.cpp` | The manager: loading themes, choosing the active one, preview, saving, deleting, importing and exporting, and the link to the settings |
| `src/VisualManagerModern.h/.cpp` | Draws MFC's bars, tabs, captions and so on in the theme colors |
| `src/NativeMenuTheme.h/.cpp` | The Windows menu bar and menus in the theme colors |
| `src/MainFrm.cpp` | Applies a theme change to the main window; follows Windows settings changes |
| `src/ThemeManagerDlg.h/.cpp` | The Theme Designer (Settings Center > Appearance > Theme > *Theme manager*) |
| `src/DialogTheme.cpp` | Dialog colors, from the theme roles |
| `bin/x64/<cfg>/Packages/themes/*.json` | The built-in themes |
| `tests/themes/` | Unit tests |

### Color roles

A theme does not color windows directly. It sets **roles** such as `menu.background` or `tab.activeForeground`
(76 roles in 10 groups: Global, Main Window, Menus, Toolbars, Tabs, Panels, Dialogs, Status Bar, Tooltips and
Notifications). Every window asks for a role, so one change reaches every window that uses it.

Only three roles are required: `background`, `foreground` and `accent`. Every other role has a rule that makes it
from the others when the theme does not set it:

| Rule | Meaning | Example |
|---|---|---|
| `=key` | The same as another role | `menu.foreground` is `=foreground` |
| `mix:a,b,N` | Role *a* mixed with N % of role *b* | `menu.hoverBackground` is `mix:menu.background,accent,24` |
| `contrast:key` | Black or white, whichever is easier to read on that role | `accent.foreground` is `contrast:accent` |
| `#RRGGBB` | A fixed color | — |

So a new theme can be three colors long and still color everything. The full list, with each role's rule, is
`Roles()` in `src/AppThemeCore.cpp`.

### Choosing the active theme

| Setting | Meaning |
|---|---|
| `ThemeMode` | 0 Light, 1 Dark, 2 Same as Windows (follows *Choose your app mode* and changes with it) |
| `LightTheme`, `DarkTheme` | The theme used in each mode. Any theme may go in either slot. |
| `CustomAccentColor`, `AccentColor` | Replaces the theme's accent color |
| `SyncSyntaxTheme` | Use the code colors the theme names (if that syntax theme is installed) |
| `SyntaxThemeId` | The code colors when the above is off, or the theme names none |

If the chosen theme is missing or broken, VinaText uses *VinaText Light* or *VinaText Dark* instead and says so.

### Changing the theme safely

`Manager::Apply` changes the theme in one step that can be undone:

1. The new theme is resolved into a complete palette. If that fails (missing base theme, a loop, a bad color),
   nothing changes and the error is returned.
2. If the palette is the same as the current one, nothing is done.
3. The new palette goes live and the windows are told about it.
4. If anything throws while the windows update, the old palette is put back and the windows are told again.

A theme change only repaints. It never touches open documents. The live test checks this after every switch:
the text length, the unsaved state, the selection, the scroll position, and the file on disk are unchanged.

### Preview

The Theme Designer can preview a theme in the whole application while you choose (`Manager::Preview`).
*Close* or *Cancel* goes back to the theme in the settings (`EndPreview`), and nothing is saved.

## Built-in themes

| Id | Name | Type | Code colors |
|---|---|---|---|
| `vinatext-light` | VinaText Light | light | (the user's choice) |
| `vinatext-dark` | VinaText Dark | dark | (the user's choice) |
| `windows-system` | Windows System | from Windows | made at run time from the Windows system colors |
| `midnight-blue` | Midnight Blue | dark | |
| `one-dark` | One Dark | dark | one-dark |
| `dracula` | Dracula | dark | dracula |
| `nord` | Nord | dark | nord |
| `monokai` | Monokai | dark | monokai |
| `solarized-light` | Solarized Light | light | solarized-light |
| `solarized-dark` | Solarized Dark | dark | solarized-dark |
| `github-light` | GitHub Light | light | github-light |
| `github-dark` | GitHub Dark | dark | github-dark |
| `tokyo-night` | Tokyo Night | dark | tokyo-night (new) |
| `gruvbox-dark` | Gruvbox Dark | dark | gruvbox-dark (new) |
| `high-contrast-dark` | High Contrast Dark | dark, high contrast | high-contrast-dark |
| `high-contrast-light` | High Contrast Light | light, high contrast | high-contrast-light |
| `vinatext-sierra-blue` | VinaText Sierra Blue | dark | — (kept for users of the old Sierra Blue color) |

Built-in themes cannot be changed or deleted. *Duplicate* makes an editable copy in the user's themes folder.

## Theme file format

```jsonc
{
  "schemaVersion": 1,                 // required; files from a newer VinaText are refused
  "id": "my-theme",                   // required; letters, digits, - _ . (at most 64); also the file name
  "name": "My Theme",                 // required
  "type": "dark",                     // "light" or "dark"; guessed from the background if missing
  "highContrast": false,
  "version": "1.0",
  "author": "Me",
  "description": "…",
  "extends": "vinatext-dark",         // optional: start from another theme's colors
  "syntaxTheme": "monokai",           // optional: the code colors that go with it
  "colors": {
    "background": "#1E1E1E",
    "foreground": "#D4D4D4",
    "accent": "#0E639C",
    "menu.background": "#252526"
  }
}
```

Reading a file checks:

- The file is at most 256 KB, and is valid JSON. `//` and `/* */` comments and a byte order mark are allowed.
- `schemaVersion`, `id` and `name` are present and valid, and `type` is light or dark.
- Every color is `#RRGGBB`.
- A theme does not extend itself. Inheritance chains have no loops and are at most 16 deep.
- Unknown color names are a **warning**, not an error, so themes made for a newer version still load.

A file with errors is skipped and listed in the log. It never stops VinaText from starting.

**Export** writes every resolved color and no `extends`, so the file works on its own on another computer.
**Import** checks the file the same way. If a theme with that id already exists, the import gets a new id
instead of replacing it.

## Settings migration

Settings files older than `ThemeSettingsVersion` 1 are moved over once, when VinaText starts:

| Old `ApplicationThemeColor` | New settings |
|---|---|
| RGB(39,40,34) (the old dark) | Dark mode, *VinaText Dark* |
| RGB(39,50,50) (the old Sierra Blue) | Dark mode, *VinaText Sierra Blue* |
| anything else | Light mode, *VinaText Light* |

A copy of the old settings file is kept first, as `vinatext-app-settings.json.v<old version>.bak`.
`ApplicationThemeColor` is still written, so older code that reads it gets the active theme's background.

## Tests

| Test | What it checks | Result |
|---|---|---|
| `tests/themes/run.py` | Roles (unique keys, every rule resolves), hex colors, mixing, WCAG contrast, reading (schema, bad colors, unknown keys, comments, size limit), writing (round trip), inheritance (bases, overrides, missing base, loops, depth), and every built-in file: parses with no issue, matches its type, passes every contrast check | 478 checks, 0 failed (Debug and Release theme folders) |
| `tests/settings/run.py` | The settings schema, including the new theme settings | 6073 checks, 0 failed |
| Live switching (scratchpad `themetest.py`) | Through Settings Center, in a running VinaText: Light → Dark, all 17 themes, Same as Windows. After each switch: toolbar and Settings Center colors, saved settings, document unchanged. Then 20 more switches for leaks. | 77/77 on Debug and on Release |
| Screenshots (scratchpad `themeshot.py`) | Starts VinaText once in each theme and takes a picture | 17/17 start and close cleanly |
| `tools/messages/check_messages.py` | Spelling and style of every message, including the new theme messages | 0 errors, 0 warnings |

Measured on this computer:

| | Debug | Release |
|---|---|---|
| One theme switch (Apply in Settings Center until done) | 363–598 ms, mean 418 ms | 285–547 ms, mean 325 ms |
| GDI / USER objects after 20 more switches | −9 / −1 | 0 / 0 |

The first leak test found a real leak: every settings or theme change lost 6 GDI objects and 1 USER object. The
editor loaded its autocomplete icon again each time and never freed it, and `GuiUtils::HIconToImageByte` did not
delete the bitmaps from `GetIconInfo` or its memory DC. Both are fixed.

## Limitations

- The menu bar and dark drop-down menus use undocumented Windows functions. If a future Windows removes them,
  VinaText falls back to Windows' normal light menus. Nothing else breaks.
- Drop-down menus and scroll bars use Windows' own dark or light style, not the exact theme colors.
- Colored title bars need Windows 11. Windows 10 gets a dark or light title bar only.
- The image and PDF viewers follow the theme's type (light or dark), not its individual colors.
