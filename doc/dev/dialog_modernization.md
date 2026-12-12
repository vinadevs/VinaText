# Dialog modernization

Scope: the **older** dialogs of VinaText. Dialogs written recently are out of scope and unchanged:
File Information, the image dialogs (input, resize, save options), Language Mode, PDF Password,
Settings Center, Syntax Configuration and Replace Misspelled Word.

## 1. Inventory of the old dialogs

| Dialog (template) | Class | Opened by | Kind |
|---|---|---|---|
| IDD_ABOUTBOX | CAppAboutDlg | Help > About | modal |
| IDD_DIALOG_GOTO_LINE | QuickGotoLine | Go to Line | modal |
| IDD_DIALOG_QUICK_SEARCH_AND_REPLACE (+ IDD_DLG_QUICK_SEARCH, IDD_DIALOG_QUICK_REPLACE pages) | CQuickSearchDialog, CQuickSearch, CQuickReplace | Quick Search / Quick Replace | modeless, floats over the editor |
| IDD_FIND / IDD_REPLACE (pages of IDD_SEARCH_AND_REPLACE_DIALOG_PANE) | CFindDlg, CFindAndReplaceDlg, CSearchAndReplaceWindowDlg | Search Text window | docked pane |
| IDD_EDIT_WITH_X | CEditWithXDlg | many Edit commands (insert at start/end of lines, line numbers, split/join, delete lines containing...) | modal |
| IDD_EDIT_REMOVE_FROM_X_TO_Y | CRemoveFromXToYDlg | Delete Position / Character Range in Lines | modal |
| IDD_DIALOG_REMOVE_AFTER_BEFORE_WORD | CRemoveAfterBeforeWordDlg | Delete Before / After Word in Lines | modal |
| IDD_EDIT_INSERT_AT_POSITION_X | CInsertFromPositionXDlg | Insert at Position in Lines | modal |
| IDD_EDIT_INSERT_AFTER_WORD_IN_LINE | CInsertAfterWordInLineDlg | Insert Before / After Word in Lines | modal |
| IDD_EDIT_INSERT_BETWEEN_LINES | CInsertBetweenLines | Insert Text Between Lines | modal |
| IDD_CODEPAGEMFC_DIALOG | CCodePageMFCDlg | Reopen / Convert with Encoding | modal |
| IDD_DIALOG_OPEN_DOCUMENTS | COpenTabWindows | Open Documents list | modal |
| IDD_BOOKMARK_PATH_DLG | CBookMarkPathDlg | Path Bookmarks | modeless |
| IDD_ROOTFOLDER | CSetPathDlg | Bookmark Path, Add Bookmark | modal |
| IDD_FILENAME_MASK | CFileExtensionFilterDlg | Explorer: filter by extension | modal |
| IDD_SELECTEDPATH | CSelectedPathDlg | Explorer: go to path | modal |
| IDD_DIALOG_SEARCH_FILE | CSearchNavigatePathDlg | Explorer: search files and folders | modal |

Messages and questions already use Task Dialogs (`Msg::Show`), and file and folder pickers already
use the Vista-style common dialogs. Both were already modern and are unchanged.

## 2. Problems found

- **No dark theme.** In the dark theme every old dialog stayed light: white fields, gray buttons
  and a light title bar.
- **GDI leak.** The Find and Replace panes created a new brush on every `WM_CTLCOLOR` message and never
  freed it. Their controls were also forced to the classic Windows 95 look (`SetWindowTheme(..., L"wstr")`).
- **Window leak.** Each Quick Search / Quick Replace opening leaked 6 windows and 12 GDI objects:
  the multi-line combo box and its drop-down list each created a tooltip window with no owner and never
  destroyed it.
- **GDI leak in MFC.** MFC's `CMFCEditBrowseCtrl::EnableFileBrowseButton` / `EnableFolderBrowseButton` load
  the browse-button bitmap and never free it: one GDI object per dialog opening, in four dialogs.
- **Wrong title.** Insert *Before* Word in Lines opened titled "Insert After Word In Line": the dialog
  overwrote the title its caller set. Four other dialogs had the same pattern.
- **Duplicated columns.** Open Documents added its two columns again each time the list was refreshed
  (after Save or Close).
- **No file matched.** "Move files to Recycle Bin by extension" ran its loop even when no file
  matched, reading invalid data. "Create paths" treated a failed `CreateFile` as a success
  (it compared against NULL instead of `INVALID_HANDLE_VALUE`).
- **Remove All without asking.** In Path Bookmarks, Remove All deleted the bookmark file without confirmation.
- **Inconsistent look.** Old dialogs used MS Shell Dlg 8 while the new ones use Segoe UI 9. Titles were
  wordy ("Please enter the path to go...", "Send File In Folder To Recycle Bin..."). Labels were
  abbreviated ("S. Next", "S. Previous"). Button positions varied (centered, left, right), and the
  Bookmarks dialog had many default buttons. The Quick Search tabs were clipped (fixed pixel offsets,
  Tahoma font). The About box had no title bar.
- **List dialogs could not be resized.** Path Bookmarks, Open Documents and the code page list were fixed size.
- **Keyboard access.** Most controls had no access keys, and some dialogs reused the same access key twice.

## 3. Design specification (what every old dialog follows now)

- **Font:** Segoe UI 9, the same as the recent dialogs.
- **Layout (dialog units):**
  - 10 margin.
  - Each label above its field; fields use the full width.
  - Check boxes below the fields.
  - Buttons 16 high, at least 54 wide (wider for long labels), 6 apart, at the bottom right.
  - The primary button comes first and is the default button. Cancel/Close is last.
- **List dialogs:**
  - The list on the left, with a column of buttons on the right in groups 10 apart.
  - Close at the bottom right.
  - Resizable: the list grows, buttons stay at the right edge, and one list column takes the free width.
  - The size and position are remembered, but only while a monitor still shows them, and never larger
    than its work area. They are stored in the registry under `...\VinaText\DialogState`.
- **Titles:** short Title Case names of the action ("Go to Line", "Path Bookmarks", "Open Documents",
  "Search Files and Folders").
- **Access keys:** every label and button has one, unique within its dialog.
- **Colors:**
  - One palette shared with Settings Center (`DialogPalette`), for light, dark and high contrast.
  - Docked panes use the pane background.
  - When the theme changes in Settings, open dialogs update immediately.
  - Windows high contrast turns the custom drawing off, so the system colors apply.
- **Controls:**
  - Buttons, check boxes and radio buttons are drawn by the theme: rounded corners, accent fill on
    the default button, and a focus ring.
  - Group boxes have a rounded frame and a themed title.
  - Edit, combo, list, tree, scroll bar and date controls use the Windows dark-mode styles when dark.

## 4. Implementation

- **`src/DialogTheme.h/.cpp` (new):**
  - `DialogPalette`, the brush cache, and color answers for `WM_CTLCOLOR*`.
  - Drawing of buttons, check boxes and radio buttons, and group box painting.
  - Theming of child controls and the dark title bar.
  - The registry of open dialogs and the "theme changed" message.
- **`CDlgBase` (`src/DialogBase.h/.cpp`):**
  - Every old dialog derives from it now. It applies the theme on open and on every theme,
    high-contrast or system color change.
  - `EnableResize()` adds anchors, a minimum size and saved placement.
  - `SetFillColumn()` makes one list column take the free width.
  - `SetPaneDialog()` uses the pane background.
  - The caption is set only when the caller gave one; the icon only for top-level windows.
- **`CBrowseEdit`:** a browse edit box without MFC's bitmap leak.
- **Settings Center:** uses the shared palette and helpers (`SettingsPalette` is now an alias of
  `DialogPalette`), so there is one set of colors.
- **`AppUtils::UpdatePanesForSettings()`:** now tells open dialogs that the theme changed.

## 5. Tests that were run

All results below are from real runs on this machine (Windows 11, system DPI), on Debug and Release.

- **Before/after screenshots:** all 22 dialogs and panes, light and dark (44 each), taken with
  `PrintWindow` from a separate test instance.
- **Stress test:**
  - Each dialog opened and closed 25 times (after 3 warm-up rounds), with 3 theme-change messages
    while open. The Find/Replace panes were switched 25 times.
  - GDI and USER object counts of the test process were the same before and after for every dialog
    (within ±1, also seen with no dialog activity).
  - Before the fixes: Quick Search +12 GDI / +6 USER per opening; four browse dialogs +1 GDI per opening.
- **Edit/Document runtime test:** 214 of 214 passed (Debug and Release).
- **Spell check / File Information / search runtime test:** 26 of 27 (Debug and Release). The one
  failure is the known screenshot check of the collapsed search pane from the previous task; it is not
  related to the dialogs.
- **Settings Center runtime test:** 46 of 46 (Debug and Release).
- **Settings unit tests:** 5825 checks, 0 failed.
- **Menu audit:** OK.
- **Message catalog check:** 0 errors, 0 warnings.

## 6. Known limitations

- **Tab strips stay light.** Windows has no dark style for the standard tab control, so the tab strips
  of Quick Search and the Search Text pane stay light in the dark theme. Drawing them would need an
  owner-drawn tab control. Not done.
- **Date pickers.** Windows has no dark style for the date picker's field, so in the dark theme
  `DialogTheme` paints it itself: the control draws into a bitmap and the light grays are mapped to
  the palette (field and text colors), with grayscale font smoothing so no colored edges remain.
  Typing, selecting a date part and the drop-down calendar stay native; the calendar uses the
  palette colors.
- **Access-key underlines.** These follow the Windows rule: hidden until Alt is pressed, when the
  dialog was opened with the mouse.
