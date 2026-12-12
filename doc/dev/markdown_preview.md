# Markdown Preview

A read-only preview tab for Markdown documents: **README.md — Preview**. The Markdown file itself always stays an
ordinary, editable text document; the preview is a second tab tied to it.

## Using it

| Action | How |
|---|---|
| Open the preview | **Ctrl+F12** in a Markdown document, *Markdown > Open Preview*, or *Open Markdown Preview* in the editor context menu or the tab context menu |
| Back to the source | **Ctrl+F12** in the preview, toolbar *Open Source*, tab context menu *Open Markdown Source*, context menu *Show in Source* (the block under the mouse) |
| Refresh | **F5** or **Ctrl+R** (also picks up changed settings and syntax colors) |
| Find | **Ctrl+F**, **Enter / F3 / Ctrl+G** next, **Shift+Enter / Shift+F3 / Ctrl+Shift+G** previous, *Aa* match case, **Esc** closes |
| Zoom | **Ctrl+mouse wheel**, **Ctrl+Plus / Ctrl+Minus / Ctrl+0** (also on the numeric keypad), toolbar, context menu (50 % – 300 %) |
| Outline | toolbar *Outline*: the headings H1–H6; choosing one scrolls the preview and moves the source caret |
| Print / Export | **Ctrl+P**, *Export as HTML*, *Export as PDF* |
| In the page | **Ctrl+C** copy, **Ctrl+A** select all, arrows / Page Up / Page Down / Space / Ctrl+Home / Ctrl+End scroll. The application's shortcuts (Ctrl+W, Ctrl+Tab, Ctrl+N, Alt for the menu ...) work as in other tabs |

Markdown files: `.md .markdown .mdown .mkd .mkdn .mdwn .mdtxt .mdtext .rmd`, and any document whose language mode is
Markdown (also unsaved ones).

Behaviour of the tab:

* Opening the preview again reuses the existing one.
* Closing the preview leaves the source open.
* Closing the source keeps the preview, which then shows the saved file. *Open Source* opens the file again and
  reconnects. The preview of a never-saved document closes with it.
* Save As and renames update the preview title, and the folder used for relative images and links.
* Live preview re-renders about 250 ms after the last change (setting). On a parser worker thread, older renders are
  dropped. The scroll position is kept; very slow renders stretch the delay automatically.
* Synchronized scrolling (toolbar toggle, setting): the preview follows the first visible source line, using the
  source line of each rendered block.

## Supported syntax

| Feature | Status |
|---|---|
| CommonMark 0.31 | supported. Spec suite: 534/534 examples without raw HTML match |
| GFM tables, alignment | supported (12/12 GFM examples) |
| GFM task lists | supported, read-only check boxes (5/5) |
| GFM strikethrough | supported (5/5) |
| GFM autolinks (www., http(s), email) | supported. `ftp:` autolinks are deliberately not links (policy) |
| Heading anchors | GitHub-style ids (`#section-2`), duplicates numbered |
| GitHub alerts `> [!NOTE]` etc. | supported (NOTE, TIP, IMPORTANT, WARNING, CAUTION) |
| Code block highlighting | VinaText syntax engine (the editor's colors); common aliases such as `js`, `py`, `sh`, `c++` |
| Raw HTML | off by default (shown as text). When on: safe subset only; scripts, styles, forms, frames, event attributes and unsafe URLs are always removed |
| Footnotes | **not supported** (MD4C has no footnote extension); shown as plain text |
| Math (`$…$`, `$$…$$`) | **not supported**: would need a JavaScript or font renderer; shown as text |
| Mermaid diagrams | **not supported**: shown as an ordinary code block; nothing is executed |
| Front matter (YAML) | not interpreted |

## Settings (Settings Center > Markdown)

| Section | Setting | Default |
|---|---|---|
| General | Update the preview while typing | on |
| | Update delay (ms) | 250 |
| | Synchronize scrolling | on |
| Appearance | Text font / size | Segoe UI, 16 px |
| | Code font / size | Cascadia Mono, 14 px |
| | Line height | 160 % |
| | Maximum text width | 980 px (0 = full width) |
| Rendering | Tables, Strikethrough, Task lists, Link web and email addresses, Alerts, Highlight code blocks | on |
| Security | Show HTML written in the document | **off** |
| | Load images from the internet | **off** |
| | Local images | the document's folder and its subfolders (alternatives: any local folder, none) |

Colors come from the active editor theme (light and dark). Print and PDF use a light, print-readable palette.

## Security model

* **No page script.** The WebView2 setting `IsScriptEnabled` is off, and the CSP contains `script-src 'none'`. The
  host updates the page only with its own fixed scripts and JSON-encoded data (`ExecuteScript`). There is no web
  messaging and there are no host objects.
* **One origin.** The page is served from `https://vinatext.md/preview/<n>/` by the application itself, from
  memory. *Every* request passes through a request filter: only the preview's own addresses are answered, and web
  images only when the setting allows them. Everything else gets 403. The CSP
  (`default-src 'none'; img-src … ; style-src 'unsafe-inline'`) is the first barrier, the filter the second.
* **Local images** go through `Markdown::ResolveLocalPath`:
  * The document-folder policy applies, also after resolving junctions and links.
  * Images only, by extension allowlist; 32 MB maximum.
  * No UNC or network paths, device paths, alternate data streams or wildcards.
  * Files are read on a pool thread.
  * SVG gets its own `default-src 'none'` CSP.
* **Navigation** away from the page is always cancelled. The decision happens afterwards, and only when the user
  started it:
  * `http`, `https` and `mailto` open in the default program.
  * Local Markdown documents open in VinaText with their preview, at the linked heading. Other local text files open
    in VinaText.
  * Programs, shortcuts and folders are refused, and so is every other scheme (`javascript:`, `file:`, `data:` …).
  * Navigations without a user gesture are dropped. New windows, downloads, permission requests and frames are
    refused.
* **No telemetry or networking of WebView2's own:** background networking, component updates, sync, pings, crash
  upload and SmartScreen reputation checks are disabled for the preview's environment. The user data folder is
  `AppData\WebView2`.
* Browser accelerators, DevTools, autofill, password saving, pinch zoom and swipe navigation are off. The context menu
  is VinaText's own.
* Document content is never written to the log.

## Architecture

| File | Role |
|---|---|
| `include/md4c/*` | MD4C 0.5.2 parser (MIT) |
| `MarkdownRenderer.*` | Markdown to HTML: GFM options, sanitizer, URL policy, heading ids, outline, `data-line` source mapping, code highlighting from a snapshot, CSS, CSP, page. No MFC, no UI; unit tested |
| `MarkdownResource.*` | local path resolution and image loading under the local policy. No MFC; unit tested |
| `MarkdownPreview.*` | render worker thread (latest job wins), the source-to-preview association and notifications, settings, theme and highlight snapshots, the shared WebView2 environment |
| `MarkdownDoc.*` | the preview document (never modified, never saved), linked to its `CEditorDoc` |
| `MarkdownView.*` | toolbar, find bar, WebView2 host, request serving, links, commands, export and print |

Hooks in existing code: `CEditorDoc` (path change, save, close), `CEditorView` (text changes, vertical scrolling,
the command), `AppUtils::UpdatePanesForSettings` and `RefreshAllEditorSyntax` (settings and colors), `CChildFrame`
(tab icon of the source file), `CVinaTextApp` (template, shutdown).

## Dependencies and licences

| Component | Version | Licence | Use |
|---|---|---|---|
| MD4C | 0.5.2 | MIT (`include/md4c/LICENSE.md`) | compiled in |
| Microsoft WebView2 SDK | 1.0.1774.30 | BSD-3-Clause (`include/webview2/LICENSE.txt`) | headers and the static loader; no `WebView2Loader.dll` to ship |
| Microsoft Edge WebView2 Runtime | Evergreen, installed separately | Microsoft software licence | rendering. Part of Windows 11 and most Windows 10 systems |
| CommonMark / GFM spec examples | 0.31.2 / 0.29-gfm | CC BY-SA 4.0 (`tests/markdown/fixtures/LICENSE.md`) | tests only, not shipped |

The minimum Windows version of the executable does not change (subsystem 6.00, no new DLL imports). When the
runtime is missing or fails to start, the preview tab explains it and offers *Get the WebView2 Runtime* (opens
Microsoft's page only on that click) and *Try Again*. The Markdown file stays open as text. Nothing is downloaded
automatically.

## Tests

* `python tests/markdown/run.py [--release]`: parser and renderer unit tests, the CommonMark and GFM spec suites,
  sanitizer and URL policy, the local resource resolver (junction escapes included) and timings.
* `python tests/markdown/app_test.py [--keep-shots DIR]`: needs the Debug build. Runs 55 integration, security,
  stress and leak checks in a running VinaText:
  * It drives the application through window messages only.
  * AppData is backed up and restored.
  * Links are checked in dry-run mode, so nothing is opened.
* `python tests/settings/run.py` covers the settings schema, and `tools/messages/check_messages.py` the message
  catalog.

## Known limitations

* Footnotes, math and Mermaid are not rendered (see above).
* Exported HTML keeps relative image addresses. It shows the images when saved next to the document; local absolute
  image paths are left out on purpose.
* A leading `/` in a link or image means the document's folder (there is no repository root).
* The find bar's controls use standard Windows colors in dark mode.
* Remote images, when allowed, load directly from their server (no proxy).
