# Editor minimap

A small picture of the whole file next to the text, as in Visual Studio Code. Click it or drag the shaded box to move through the file.

It replaces the old "tracking bar": red marks at the right edge of the editor for the lines with occurrences of the selected word. VinaText never had a minimap before. Matches now show in the minimap itself.

## Using it

- **Show or hide:** View > Minimap > Show Minimap, or the toolbar button.
- **Move through the file:**
  - Click a spot: that line moves to the middle of the editor. Settings can change this to "scroll one page toward it".
  - Drag the shaded box: the editor follows. The drag keeps working if the mouse leaves the minimap.
  - The mouse wheel over the minimap scrolls the editor.
- **Line number:** hovering shows the line number a click would go to.
- **Width:** fixed at 40 pixels at 100 % screen scaling (the smallest size). It can't be resized.
- **Right-click menu:** Hide Minimap, Characters or Blocks, Move to Left or Right, Minimap Settings.
- **Settings:** Settings Center > Text Editor, sections "Minimap", "Minimap: Visible area", "Minimap: Markers", "Minimap: Colors" and "Minimap: Large files". View > Minimap > Minimap Settings opens the page there. All settings are listed in [settings_center.md](settings_center.md).

## What it shows

- The text in its code colors.
  - Tiny characters, or blocks.
  - Wide Asian characters and emoji take two cells. Accents written as separate characters take none.
  - Tabs follow the editor's tab width.
- The **visible area**: a shaded box over the lines the editor shows.
  - Shown always, or only when the mouse is over the minimap.
  - A little stronger under the mouse and while dragged.
  - Never smaller than 8 pixels (at 100 %).
  - Optional border.
- **Markers:**

  | Marker | Comes from | Shown as |
  |---|---|---|
  | Search matches | the editor's highlight indicator (searches and occurrences of the selected word) | the matching characters shaded |
  | Spelling mistakes | the spell checker's indicator | the marked characters shaded |
  | Bookmarks | the editor's bookmark marker | the whole row shaded |
  | Changed lines | invisible editor markers set by the minimap | a bar at the start of the row: one color before saving, another after |

  Each kind can be turned off. Changed lines are counted from when the file was opened. Opening or reloading the file starts the count again.

- **Word wrap and folding:** the minimap shows what the editor shows. A wrapped line is several rows; lines in a folded block are not shown. So the box always matches the editor exactly.

  How the text of a wrapped line splits across its rows is approximate: the minimap splits it into equal parts. Scintilla only knows the real break points for lines on screen.

## How it is built

| Part | File | Job |
|---|---|---|
| Geometry | `src/MinimapLayout.h/.cpp` | Rows to pixels, the box, what a click or drag means, which rows to draw, what an edit makes out of date. No windows: unit tested. |
| Window | `src/MinimapWnd.h/.cpp` | A child window of the editor view, next to the Scintilla control. It reads the editor, draws, handles the mouse. |
| View | `src/EditorView.cpp` | Creates the minimap, makes room for it (`AdjustEditorPosition`), passes on every editor notification. |
| Commands | `src/MainFrm.cpp` | View menu and right-click menu commands. |
| Settings | `src/SettingsSchema.cpp`, `src/AppSettings.cpp` | The settings and moving the old tracking bar setting. |
| Colors | `src/AppTheme.h`, `src/AppThemeCore.cpp` | The minimap's theme colors. |

### Reading the document

The minimap never copies the document.
- Each time it draws, it asks Scintilla for the text and code colors (`SCI_GETSTYLEDTEXT`) of only the rows it shows: at most one row per pixel.
- So the cost of a full redraw depends on the minimap's height, not the file's size.
- A line is read only up to the most columns shown. A wrapped line is read whole, up to 1 MB.

Rows are the editor's display lines: the ones it scrolls by. `SCI_VISIBLEFROMDOCLINE` and `SCI_DOCLINEFROMVISIBLE` translate between file lines and rows. So wrap and folding come for free, and the editor's scroll position (`SCI_GETFIRSTVISIBLELINE`) needs no conversion.

Code colors come from the editor's own lexer; there is no second lexer.
- Scintilla only colors what the editor has shown. So before drawing, the minimap asks it to color the rows the minimap shows (`SCI_COLOURISE`), at most 4 MB at a time.
- The colors of the code styles are read from the editor each time the picture is drawn. A change of language, editor theme or font colors is picked up automatically.

### Drawing

Two memory bitmaps (32-bit DIB sections), the size of the window:
1. **The text.** Drawn row by row.
2. **What is shown.** A copy of the text with the markers, the box, the separator and the hover label on top. It is then copied to the screen in one `BitBlt`, so it never flickers.

Characters are drawn from a small table of glyph shapes: ASCII made once with GDI (Consolas, drawn 8 times larger and scaled down) for the current cell size. Other characters are drawn as a lighter block.

**Why not Direct2D.** Each frame here is a few hundred tiny rows of 1 to 3 pixel characters, copied into memory and blended. That is simple pixel work on the CPU: about 1 ms for a full redraw (measured below). Direct2D would add:
- a device and render target per window;
- handling of lost devices;
- a second way to draw text that would not look like the pixel glyphs;
- for no measurable gain at this size.

GDI is used only to make the glyph table, for the final `BitBlt` and for the hover label.

### Updates

Editor notifications only record what changed:
- the visible part moved;
- text or code colors changed in some lines;
- markers changed;
- everything (settings, theme, size).

One posted message then does the smallest update that covers all of it. So a burst of notifications from one keystroke costs one update.

| Change | Work |
|---|---|
| Scroll | Moves the text picture by whole pixels and draws only the rows that came into view. Then redoes the top layer. |
| Typing in a line | Draws again only the rows of the lines that changed or were re-colored (usually 1 to 3). |
| Lines added or removed | Draws again the rows from that line down. |
| Bookmark, search, spelling | Top layer only. The text picture is kept. |
| Mouse over the minimap | Top layer only, and only when the line under the mouse changes. |
| Settings, theme, size, DPI | Everything. |

The changed-line markers are set after the notification, never inside it: Scintilla must not be changed while it reports a change. Edits that come before then move those pending lines along.

No background thread: the measured costs did not call for one.

### Memory and large files

- **Bitmaps:** two of window size, about 0.55 MB at 60 x 1172 pixels (the 150 % screen used for the tests).
  - Only the 4 minimaps used most recently keep theirs; the others free them and draw again when shown.
  - A hidden minimap frees its bitmaps.
  - A tab behind another tab does not draw at all.
- **Long files:**
  - With more lines than "Long file (lines)" (100,000 by default), blocks are drawn instead of characters.
  - The minimap can also hide itself above a size ("Hide for files larger than", 0 = never).
- **Narrow editors:** if the editor would be narrower than 300 pixels (at 100 %), the minimap hides until there is room again.

### Theme colors

New roles in the application theme files. A theme may set any of them; the defaults are worked out from the theme's other colors.

| Key | Default | Notes |
|---|---|---|
| `minimap.background` | the editor's background | used only when the theme sets it |
| `minimap.foreground` | the editor's text color | used only when the theme sets it |
| `minimap.viewport` | the editor's text color | the shaded box |
| `minimap.viewportHover` | `minimap.viewport` | the box under the mouse or dragged |
| `minimap.viewportBorder` | `accent` | |
| `minimap.separator` | `border` | |
| `minimap.searchMarker` | `#E2A400` | |
| `minimap.bookmarkMarker` | `accent` | |
| `minimap.modifiedMarker` | `#2F81F7` | |
| `minimap.savedMarker` | `notification.success` | |
| `minimap.diagnosticMarker` | `notification.error` | |

The box and the background follow the editor when the theme doesn't set them. A light application theme can have a dark editor, so the application's text color might not show on it. "Use my own colors" in the settings overrides background, box, border and separator.

Earlier versions had a marker strip at the outer edge and could be resized; both were removed on request.

## Tests

| Test | Where | What |
|---|---|---|
| Unit tests (153 checks) | `tests/minimap/run.py` | Geometry in all size modes; files from 0 rows to 1 billion; the box over the editor's first row, including when the editor scrolls past the last line; clicks, drags, clamping; drawn rows never more than pixels; what an edit makes out of date; cell sizes at 100 % to 200 %; wide and combining characters. |
| Settings tests | `tests/settings/run.py` | The 24 settings: present, in Text Editor > Minimap, limits, descriptions; the tracking bar, width and strip settings removed. |
| App tests | in the running app, through the registered message `VinaText.Test.Minimap` | The minimap answers questions (rows, box, render counts, a pixel) and runs a click, drag or hover through the same code as the mouse. No input is simulated. |

The app tests cover:
- position and width;
- following the editor;
- click, drag, past either end, the hover line;
- bookmarks, search matches, spelling marks;
- typing (only changed rows drawn), saving, undo;
- word wrap and folding;
- the menu commands;
- hiding, which frees the bitmaps;
- empty, Unicode and no-final-newline files;
- two tab groups;
- narrow editors.

### Measured (Release, 150 % screen, this machine, with the earlier 110-pixel width)

| | Minimap off | Minimap on |
|---|---|---|
| Type one character (3,000-line C++ file), median / 95th percentile | 0.76 / 9.6 ms | 0.77 / 7.8 ms |
| Scroll 7 lines, median / 95th percentile | 3.8 / 7.4 ms | 4.0 / 9.4 ms |
| Minimap update, average over 1,368 updates | | 0.22 ms |
| Full redraw of the text picture (391 rows) | | about 1 ms |

| Large file | Lines | Mode | Jump far (median) | Type one character (median) | Process memory |
|---|---|---|---|---|---|
| 49 MB | 1,000,001 | blocks (automatic) | 5.8 ms | 0.96 ms | 136 MB |
| 150 MB (large file mode) | 1,416,901 | blocks (automatic) | 6.7 ms | 1.2 ms | 193 MB |

Leaks: 240 show/hide, mode and side changes, 400 scrolls and 40 hovers left GDI and USER object counts unchanged (351 to 350, 333 to 332).

**Not measured:** files of 1 GB (the test machine had 2.6 GB of free memory; Scintilla needs more than twice the file size), and screen scaling other than 150 %. Cell sizes for 100 % to 200 % are covered by the unit tests only.
