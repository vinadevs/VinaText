# PDF viewer

Read-only PDF viewer for VinaText: pages, thumbnails and bookmarks, search, text selection and copy, zoom, rotation.
Nothing in the viewer can write a PDF file; there is no editing, annotation, saving, export or conversion code.

## Audit of the previous viewer

| Part | Finding |
|---|---|
| Architecture | `CPdfView` used the **Adobe Acrobat ActiveX** control when Acrobat was installed (with Acrobat's own toolbar: save, annotate, edit), otherwise **UXReader** (50 files, about 15 000 lines, "Copyright 2017-2019 Julius Oklamcak. All rights reserved." with no license text found in the repository) on top of PDFium |
| Confirmed bug (Critical) | Built with the current toolset (VS 2022 17.13) and the MSVCP140.dll shipped in `bin\x64\Release` (14.0.24215, VS 2015), **opening any PDF crashed the application** (access violation in `MSVCP140!mutex::lock`). Reproduced with the unmodified last commit. Fixed for the whole application with `_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR` (stdafx.h) |
| Bug | A PDF that could not be opened (wrong password, damaged) showed a message but left an **empty tab** |
| Bug | No password prompt: protected PDFs could not be opened at all |
| Bug | External change of the PDF detected but ignored (empty branch): no reload |
| Bug | Ctrl+J / Ctrl+K zoom shortcuts (non-standard); keyboard handled for any key of the frame |
| Dependencies | PDFium 115.0.5786 (May 2023) as `pdfium.dll` + import library; UXReader; Acrobat ActiveX |

## Engine

PDFium was kept: it is already shipped, BSD-3-Clause licensed (`src/pdf/PDFium/LICENSE`), and the shipped build exports
every API the viewer uses (verified with `dumpbin /exports`: document loading, page sizes, rendering, text, links,
bookmarks, permissions). Version: `src/pdf/PDFium/VERSION` (115.0.5786). The DLL is 5 MB, a build without V8/XFA:
PDF JavaScript can not run. MuPDF was not considered further (AGPL).

**Security note:** this PDFium build is from 2023 and has not received the security fixes since. PDF parsing runs in the
application process (the engine thread is not a sandbox). Updating `pdfium.dll` (and the headers / import library) to
a current release is recommended; the viewer uses only long-stable APIs.

## Architecture

| File | Role |
|---|---|
| `src/PdfEngine.h/.cpp` | `Pdf::Engine`: one thread that makes **every** PDFium call (PDFium is not thread-safe), priority queue (visible pages > text > search > prefetch > thumbnails). `Pdf::Document`: file opened through a shared handle (read / write / delete share: other programs can still update the PDF), page sizes, rendering into DIB sections, page text with character boxes and links (immutable, shared with the UI), outline. View rotation geometry |
| `src/PdfDoc.h/.cpp` | Loads the document (password prompt) **before** the tab is created; never modified, never asks to save |
| `src/PdfView.h/.cpp` | Toolbar, sidebar (thumbnails, bookmarks), page canvas, search bar; layout and coordinate mapping, bounded caches, selection, search, keyboard |

Results come back through a shared "sink": render results carry a generation number (zoom / rotation / document
changes make older results stale), searches a search generation (a new query stops the old search at its next page).
When a view closes, pending results are dropped and their bitmaps freed; the document is closed on the engine thread
once the last task using it ends. The engine thread is stopped in `ExitInstance`.

Coordinates: page display space in points (the page's own `/Rotate` applied, origin top-left) is the common space:
character boxes, links and destinations are converted into it once on the engine thread; the view applies zoom,
DPI, view rotation and scroll in one place (`DocToPage`, `PageRectToDoc`), used by rendering, selection, search
highlights and links.

## Features

| Area | Behavior |
|---|---|
| Opening | File Open, Explorer, drag and drop, command line, recent files, preview, session (existing entry points). Password prompt (masked, never stored or logged, cleared after use; UTF-8 then Latin-1). Damaged files: message, no tab. Files over 4 GB through PDFium's own loader |
| Layout | Continuous vertical pages, page shadows, spacing (setting), pages of different sizes and orientations |
| Zoom | 10 % to 800 %; presets 25-400 %; Fit Page, Fit Width, Actual Size; Ctrl+wheel around the mouse; Ctrl+Plus / Minus / 0 |
| Rotation | Rotate left / right / reset: view only, the file is not changed |
| Navigation | First / previous / next / last page, page box (Ctrl+G, invalid numbers refused), thumbnails, bookmarks, internal links; PgUp / PgDn / Space, arrows, Home / End, Ctrl+Home / Ctrl+End |
| External links | Only http, https and mailto, after a confirmation; launch / JavaScript / remote actions are ignored |
| Search | Ctrl+F bar: incremental (250 ms pause), Enter / Shift+Enter, F3 / Shift+F3, match case, whole word, "n of N", progress, wraps; all matches highlighted, current one in orange; line breaks match spaces; compatibility characters normalized (CJK radicals, full-width forms, ligatures); "No text layer" for scanned documents |
| Selection | Drag (across lines and pages), double-click word, Select All (Ctrl+A), Copy (Ctrl+C, Unicode); copying respects the document's permission |
| Tools | Select Text / Hand (drag to pan) |
| Sidebar | Pages (thumbnails on demand, current page marked) and Bookmarks (tree); resizable, can be hidden |
| Fullscreen | F11 / toolbar (application full screen) |
| Status bar | "PDF (read only)", "Page n / N", zoom, page size in mm, rotation |
| Read only | Save, Save As, Save a Copy, Cut, Paste, Undo, Redo, Print disabled; never modified; no save question; Save All skips it |
| Reload | External change: reloaded keeping page and zoom; Reload command; deleted file: message and close |
| Rendering | On demand, visible pages first, then the neighbours (prefetch); pages larger than 12 Mpx are rendered for the visible area only; bitmaps never larger than 24 Mpx / 16384 px per side |
| Caches | Page bitmaps: LRU, 128 MB (setting), visible pages kept; thumbnails: 32 MB; page text: 48 pages in the engine, 96 in the view |

Settings (`vinatext-app-settings.json`, validated): `PdfDefaultZoom` (0 fit width, 1 fit page, 2 actual size),
`PdfShowSidebar`, `PdfPageSpacing`, `PdfPageCacheMB`, `PdfThumbnailCacheMB`, `PdfPrefetch`, `PdfSearchMatchCase`, and the
existing `PdfViewerWheelScrollFactor` (Preferences, scroll speed).

## Validation (executed, Release x64, Windows 11, 144 dpi)

Test documents: 12-page text PDF (Edge print: English, Vietnamese, Japanese, a landscape page, internal and external
links, headings), 500-page PDF, 3-page image-only PDF (PIL), hand-written 1-page PDF and its RC4-encrypted copy
(password "secret"), a damaged file, a Unicode file name.

| Suite | Result |
|---|---|
| P1 open, page navigation, go to page, invalid page number | 9/9 |
| P2 zoom steps, 800 % limit, responsive at 800 % on the last page, fit page / fit width, rotations | 10/10 |
| P3 search: 6 matches, jump to the first, next, wrap, match case (5), whole word (4), Vietnamese (12), Japanese (12), no results | 11/11 |
| P4 Select All + Copy: pages 1 and 12, Vietnamese and Japanese text on the clipboard | 4/4 |
| P5 password: dialog, wrong password asked again, right password opens, text searchable, Cancel leaves no tab | 6/6 |
| P6 damaged file (message, no tab, still running), scanned document ("No text layer"), Unicode file name | 6/6 |
| P7 500 pages: open, last page, search of 500 markers, responsive, closing during a search | 6/6 |
| P8 Save does nothing, Save All no prompt, external change reloaded, close without question | 4/4 |
| Read-only integrity: SHA-256 of every test PDF before and after all tests; no temporary files | 2/2 |
| Screenshots inspected: pages and thumbnails, landscape thumbnail, rotated page and thumbnails, search highlights aligned on a rotated page, search bar | ok |
| Same PDF suite on the Debug build (assertions enabled) | 58/58, no assertion |
| Editor regression suites on the final Release build (lifecycle 23, encoding 35, untitled 11, large files 16, editor commands 72, comments 47, search 20, Find in Files 12, Replace in Files 12, round trip 25 files identical) | all passed |

Measurements (single machine, same files, same method: time until the main window exists and answers with the PDF
loaded; 3 runs, median; the legacy build is the last commit with only the runtime switch added, because it crashed
otherwise):

| | Legacy | New |
|---|---|---|
| Open 12-page PDF | 711 ms | 585 ms |
| Open 500-page PDF | 717 ms | 645 ms |
| Working set after opening | 54-56 MB | 68-71 MB (page and thumbnail caches) |
| GDI objects | 506 | 412 |
| Threads | 11 | 13 (engine thread) |
| Go to the last of 500 pages | — | 11-123 ms |
| Search 500 pages | — | about 0.5 s after the 250 ms pause |

Not tested: multiple monitors and DPI changes (the application is system-DPI aware: no WM_DPICHANGED), dark theme
screenshots, internal / external link clicks (code path exists; not automated), bookmark tree clicks (the test PDF's
outline depends on Edge's outline export), drag selection by mouse, Hand tool dragging, fullscreen, very large scanned
documents, stress runs over hours, cold-cache timings.

## Known limitations

- Single page and facing-page layouts are not implemented (continuous vertical only).
- Thumbnails and bookmarks can not be resized independently; the sidebar width is not remembered.
- The last viewed page and zoom are not remembered per file.
- Settings: Settings Center > Viewers and Tools and Performance.
- Whole-word search treats CJK text as word characters (a Japanese word followed by kana is not a whole word).
- Text order is PDFium's extraction order (multi-column layouts may select across columns).
- Rendering uses GDI DIB sections (no Direct2D), which is enough for page bitmaps; no device-loss handling is needed.
