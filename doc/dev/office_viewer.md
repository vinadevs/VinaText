# Office document viewer

Read-only viewer for Word (`.docx`, `.dotx`), Excel (`.xlsx`, `.xltx`) and PowerPoint (`.pptx`, `.potx`, `.ppsx`)
files, shown as ordinary VinaText document tabs. It is a **viewer for reading and copying**, not an Office
replacement: it shows the common content of these files faithfully enough to read them, and reports what it does not
show. It does not edit, save, print, calculate formulas, run macros or fetch anything from the network.

| Word | Excel | PowerPoint |
|---|---|---|
| ![Word document](../images/screenshots/office-word.png) | ![Excel workbook](../images/screenshots/office-excel.png) | ![PowerPoint slide](../images/screenshots/office-powerpoint.png) |
| ![Word document, dark theme](../images/screenshots/office-word-dark.png) | ![Excel workbook, dark theme](../images/screenshots/office-excel-dark.png) | ![PowerPoint table and chart placeholder, dark theme](../images/screenshots/office-powerpoint-table-dark.png) |

The screenshots show the synthetic test documents (`tests/office/make_fixtures.py`). In the Word view the page is
larger than 100 % because the Windows "Text size" setting (122 % on that computer) is applied by WebView2, as in Edge.

## Formats

| Format | Support |
|---|---|
| `.docx` `.dotx` (and `.docm` `.dotm`: macros are never run) | Word view (continuous page, WebView2) |
| `.xlsx` `.xltx` (and `.xlsm` `.xltm`: macros are never run) | Excel view (own grid) |
| `.pptx` `.potx` `.ppsx` (and `.pptm` `.potm` `.ppsm`: macros are never run) | PowerPoint view (Direct2D) |
| `.doc` `.xls` `.ppt` (binary formats, Office 97-2003) | **not supported**: a message says so, no tab is left |
| `.xlsb`, OpenDocument, Outlook, Access, OneNote, Publisher | out of scope |

**Legacy binary formats (evaluation).** `.doc`/`.xls`/`.ppt` are OLE compound files whose content streams are
documented ([MS-DOC], [MS-XLS], [MS-PPT]) but large: a reader of usable quality is tens of thousands of lines. The
candidates were reviewed: LibreOffice / Apache POI (large conversion engines, Java or a 300 MB runtime: not allowed by
the spec without approval), libmso/wvWare/catdoc (GPL, unmaintained, text only), commercial SDKs (paid: not allowed).
None is reliable, lightweight and compatibly licensed, so the viewer detects the compound file container and says that
the format is not supported and that the file can be saved as `.docx`/`.xlsx`/`.pptx` in Office. Password-protected
OOXML files are compound files too (an `EncryptedPackage` stream): they get their own message.

## Architecture

| Part | Files | What it does |
|---|---|---|
| Core | `src/OfficeCore.*`, `src/OfficeMiniz.c`, `include/miniz` | file checks, ZIP package (miniz 3.0.2, reading only), content types, relationships, XML (XmlLite, DTDs prohibited) |
| Word | `src/OfficeWord.*` | WordprocessingML → sanitized HTML (no script, no external URL), media list |
| Excel | `src/OfficeExcel.*` | SpreadsheetML → sparse cell model, styles, number formats (own formatter), merges, panes |
| PowerPoint | `src/OfficeSlides.*` | PresentationML → slide model: master, layout and slide inherited, theme colours and fonts |
| Renderer | `src/OfficeRender.*` | slide model → bitmap (Direct2D on a WIC bitmap, DirectWrite, WIC for pictures) |
| Document | `src/OfficeDoc.*` | `COfficeDoc`: never modified, never saved, routing of file types |
| View | `src/OfficeView*.cpp`, `src/OfficeView.h`, `src/OfficeViewCommon.h` | `COfficeView`: toolbar, find bar, message bar, the three views, worker thread |

The engine (Core, Word, Excel, PowerPoint, Renderer) has no MFC and no window: `tests/office/run.py` compiles it alone.

**Threads.** One worker thread (COM multithreaded) runs every conversion, sheet load, slide render, thumbnail and
search. Results are posted to the view (`WM_OFFICE_RESULTS`) through a shared sink with a generation number: a closed
tab or a reloaded document drops late results. Every job checks a cancel flag (closing the tab or Reload sets it).
Urgent jobs (the visible slide, the visible sheet) go before others (thumbnails, search).

**Caches (bounded).** Sheets: at most 6 loaded sheets or 8 million cells, least recently used dropped. Slide
thumbnails: `OfficeCacheMB` (default 128 MB), least recently used dropped; the current slide's bitmap is one picture of
at most 4096 px wide. Word pictures are converted on request by WebView2 and not kept.

**Word.** The HTML page is served by the view itself from `https://vinatext.office/` (WebView2
`WebResourceRequested`): the page, its pictures (`media/<n>`, EMF/WMF/TIFF converted to PNG, at most 8192 px) and
nothing else. Every other request is refused with 403 and counted. Scripts are disabled, a Content Security Policy is
sent with the page, and a link opens only after a click and a confirmation (web and mail links only).

**Excel.** The grid is drawn by the view (GDI), only the visible cells; row offsets use a sparse table of the rows
whose height is not the default, so a sheet of a million rows scrolls without per-row work. Values are the cached
values stored in the file. Formulas are shown in the formula bar, never calculated: a formula without a stored result
says so. Copy writes the selection as tab-separated text (at most 1,000,000 cells and 32 MB, a message when cut).

**PowerPoint.** The current slide is rendered on the worker at the size it is shown (Fit, or the zoom), the window
shows the previous picture meanwhile. Thumbnails are rendered when they become visible (one page ahead).

## Read-only enforcement

* `COfficeDoc::IsModified()` is always false, `SaveModified()` returns true without asking, `OnSaveDocument()`
  refuses, `DoSave()` does nothing; there is no code path that opens the file for writing.
* The view disables Save, Save As, Save a Copy, Save All (no modified document), Print, Print Preview, Cut, Paste,
  Paste Special, Delete, Clear All, Replace, Undo and Redo (`ON_UPDATE_COMMAND_UI`); a command sent anyway is ignored.
  Copy and Select All are enabled. Nothing can be dropped into a document: the Word page refuses drops
  (`AllowExternalDrop` off), the grid and the slide canvas do not accept them; files dropped on the VinaText window
  are opened in new tabs, as everywhere in VinaText.
* The file is read once into memory with sharing for read, write and delete: it is not locked while open (another
  program can save or rename it), and VinaText reads it again when it changes.
* Tests: `tests/office/app_test.py` checks SHA-256, size and modified time of every opened file after open, reload and
  close, and that no file was created next to them.

## Security

| Threat | Protection | Test |
|---|---|---|
| ZIP bomb | ratio limit (1000:1 above 1 MB), per-part and per-document uncompressed limits, streaming check while inflating | `bomb.docx` (300 MB), engine test |
| Too many entries | 50,000 entries | engine test |
| Path traversal, absolute names, device names | entries with `..`, `:`, a leading `/` or `\` are ignored and reported | `traversal.docx` (engine and app) |
| XXE, entity expansion | XmlLite with `DtdProcessing_Prohibit`: a DTD is an error | `xxe.docx` (engine and app) |
| Deep nesting | 256 levels, 6 million elements per part | `deep.docx` (engine and app) |
| Oversized pictures | 100 megapixels, 32768 px a side, checked from the header before decoding | engine test |
| Integer overflow | sizes are 64-bit and checked before multiplication (cells, pixels, offsets) | engine tests (bad indexes, huge rows) |
| External content | never fetched: external pictures are dropped, links open only after a click and a confirmation | `external_image.docx` (no request) |
| Macros, OLE, ActiveX | never run or loaded: `vbaProject.bin` is reported, OLE objects are placeholders | `macros.xlsx` |
| Privacy | log records name the kind of document, sizes and times, never the path or the author | app test checks the log |

## Settings (Settings Center > Office Viewer)

`OfficeOpenInViewer` (open supported files in VinaText; off: they open in their Windows program), `OfficeMaxFileSizeMB`
(256), `OfficeLargeFileMB` (notice above 50 MB), `OfficeCacheMB` (128), `OfficeWordZoom` and `OfficeExcelZoom` (100),
`OfficeShowFormulaBar`, `OfficeShowGridLines`, `OfficeShowThumbnails`, `OfficeShowNotes`. The full table is in
`settings_center.md`. File associations of Windows are not changed: VinaText opens Office files when they are opened
from VinaText (File > Open, the File Explorer pane, drag and drop, the command line).

## Tests

| Test | Command | What |
|---|---|---|
| Engine | `python tests/office/run.py` | 328 checks: every format feature of the fixtures, errors, security, limits, number formats, performance |
| App | `python tests/office/app_test.py` | 137 checks in a running Release VinaText: the three views, find, Go To, copy text, zoom, reload, read-only regression, error dialogs, external change, leaks, privacy of the log |
| Release suite | `tests/release/run_all.py` | both tests above, in the Unit and Integration categories (a failure fails the run) |
| UAT | `tests/release/UAT_checklist.md` | UAT-OFFICE-001 to 006: a person, real documents |

The fixtures are synthetic (`tests/office/make_fixtures.py`): no real document is stored in the repository. The app
test uses the release harness (isolated application data, window messages to VinaText's own windows only, no
simulated input, no clipboard: the text Copy would place is checked through the `VinaText.Test.Office` query).

### Measured (Release x64, Windows 11, this computer)

| Measure | Result |
|---|---|
| Word document opened and shown, including the start of VinaText | 0.8-1.5 s |
| Workbook of 1,000,000 cells (100,000 rows) opened and shown | 0.8-1.4 s |
| 40 jumps across those 100,000 rows | 0.3-0.7 s in all |
| 32 slide changes in a 200-slide deck | 0.2-0.4 s in all |
| Thumbnail memory for that deck after visiting it | 1.7 MB (limit 128 MB) |
| GDI / USER objects after 12 more open/close cycles | +0 / +0 |
| Private memory after the test (all tabs closed) | 34-36 MB |

## Size

Measured: `VinaText.exe` 5,263,872 bytes (2.0 package) → 5,985,280 bytes, **+705 KB (+13.7 %)**; the linker map gives
695 KB to the Office objects (Slides 124 KB, Word 123 KB, view 223 KB, Excel 94 KB, core 60 KB, renderer 32 KB,
miniz 16 KB). Compressed (the portable zip and the installer) about **+315 KB**. No new DLL and no new runtime: XmlLite,
Direct2D, DirectWrite, WIC and the WebView2 Runtime come with Windows. New licence file: `license/License-miniz.txt`
(MIT, listed in `THIRD-PARTY-NOTICES.md`).

## Known limitations

* Word: one continuous page (no pagination, page breaks are shown as rules); text boxes in line with the text;
  equations, comments, ink and SmartArt not shown; charts as placeholders; tracked changes shown accepted; fields show
  their last stored result.
* Excel: no recalculation (cached values only); conditional formatting, charts, pivot tables' interactivity, data
  validation and sparklines not shown; `.xlsb` not supported; number formats cover the usual codes (dates, times,
  fractions, scientific, text sections, colours, conditions), not every locale code.
* PowerPoint: animations, transitions, video and audio not played; charts and SmartArt as placeholders; uncommon preset
  shapes drawn as rectangles; effects (shadow, glow, 3-D) not drawn; fonts the computer does not have are replaced.
* Word view needs the Microsoft Edge WebView2 Runtime (part of Windows 11); without it the tab says so.
* Legacy `.doc`/`.xls`/`.ppt` and password-protected files are not opened.
