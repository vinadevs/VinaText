# Image viewer

Image viewer of VinaText: Windows Imaging Component (WIC) for decoding, encoding and metadata, Direct2D for display,
DirectWrite for overlays, MFC for the document, the chrome and the dialogs. No new third-party dependency.

## Audit of the previous viewer (replaced)

`CImageView` / `CImageDoc` drew a GDI+ `Bitmap` through an owner-drawn static control; animated GIFs used `CGifHandler`
(2002 code); effects were applied in place with GDI+ color matrices; `CGammaDlg` asked for a gamma value.

Confirmed by running the previous build on the same test images (screenshots and file checks, `img_shots/legacy`):

| Problem | Evidence |
|---|---|
| JPEG saved with quality 0 | rotate + Save: every quantization value 255 (worst quality) |
| `.jpeg`, `.tif`, ... saved in the wrong format | `photo.jpeg` written as PNG (`89 50 4E 47`): only `jpg/png/bmp/gif/tiff` were mapped, everything else became PNG |
| EXIF orientation ignored | `orient6.jpg` shown rotated (arrow pointing left) |
| Images shown at 50 %, not fitted | zoom factor 0.5 drawn inside a "fit" canvas; small images tiny and off-center |
| Static GIF blank | the GIF path only draws from the animation thread, which is not started for one frame |
| WebP, AVIF, ICO (PNG entries) blank tabs; AVIF opened as text | extension list (`jpg ... webp ico` plus `ttf`!) unrelated to what GDI+ can decode |
| 16-bit images black | GDI+ |
| Damaged / non-image / oversized files: empty tab, no message | `corrupt.jpg`, `notimage.png`, `bomb.png` |
| Truncated file shown partly black, no warning | `truncated.png` |
| Multi-page TIFF: page 1 only | `multi.tif` |
| External change of the file detected and ignored | empty branch in `WatchFileSystemState` |
| GIF animation drawn on the window DC from a worker thread; frame delay index off by one; no frame disposal | `CGifHandler::DrawFrameGIF` |
| `Graphics::FromImage` objects never deleted (each effect) | code; too small to show in memory counters over 30 effects |
| Save wrote over the file directly (no temporary file, no verification) | `Bitmap::Save(path)` |
| Zoom in the keyboard handler on Up/Down arrows, Ctrl+R "return original", wheel always zooms | `PreTranslateMessage` |

Not confirmed: grayscale on an indexed image did not crash (GDI+ fails quietly); clipboard copy worked.

## Engine (`src/ImageEngine.h/.cpp`)

| Part | Implementation |
|---|---|
| Codecs | enumerated at run time (`IWICImagingFactory::CreateComponentEnumerator`): only installed formats are opened, offered in Open/Save filters and treated as images by the application (`PathUtils::IsImageFile`). On the test machine: JPEG, PNG, GIF, BMP, TIFF, ICO, JPEG XR, DDS, WebP, HEIF/AVIF, RAW, JPEG XL decoders; JPEG, PNG, GIF, BMP, TIFF, JPEG XR, DDS, HEIF encoders (no WebP encoder in Windows) |
| Opening | own file handle (read/write/delete share: the file can be renamed or deleted while open), format detected from the content (a PNG named `.jpg` opens), `\\?\` for long paths |
| Probe | header only (format, size, frames, metadata) before a tab is created |
| Decode | 32 bpp premultiplied BGRA, top-down; embedded ICC profile converted to sRGB (invalid profiles ignored); EXIF orientation applied once (not for HEIF, whose decoder rotates itself); icon: largest frame; frames of TIFF/ICO selectable |
| Limits | sides <= 65535, images over 1500 megapixels refused before allocation (decompression bombs); images larger than the decoding memory setting (1 GB) are decoded smaller through the WIC scaler and opened read-only ("reduced preview") |
| Animation | GIF composed on a canvas (offsets, transparency, disposal 2/3, loop count, browser delay rule); WebP frames are complete canvases; composed frames cached up to 96 MB, otherwise composed again; one request at a time, results dropped when the view moved on |
| Metadata | `System.Photo.*` policies plus EXIF GPS tags: camera maker/model, lens, ISO, aperture, shutter, focal length, exposure compensation, date taken, orientation, GPS; only values present in the file are shown |
| Encoding | in memory, then decoded again (size and last row) before anything is written; quality for lossy formats; camera metadata copied by whitelist with orientation set to 1; transparency flattened on white (with a warning) for JPEG/BMP |
| Pixel operations | rotate/mirror, crop, resize (WIC Fant / high-quality cubic / linear / nearest), color adjustments (one 5x4 matrix shared with the Direct2D preview: exposure, saturation, contrast, brightness, grayscale), markup rendered with Direct2D on a WIC bitmap |
| Workers | 2-3 threads in the COM multithreaded apartment, prioritized queue (current image > animation > folder > prefetch > thumbnails); nothing touches a window; results reach the view through a shared sink and one posted message |

## Document (`src/ImageDoc.h/.cpp`)

- `OnOpenDocument` probes the file: a file that is not a readable image shows a message and no tab is created.
- Edit history: snapshots of the image (shared, never copied), memory bounded by a setting (512 MB): the oldest
  snapshots go first. The document is modified when the current snapshot is not the saved one (undo back to the
  saved state makes it clean again).
- Saving (Save, Save As, Save a Copy As, Save All, autosave): image validated (no reduced preview), encoder for the
  destination, check of external modification, warnings (pages/frames lost, animation, transparency), encode +
  verify, optional `.bak`, `FileIO::WriteFileSafely` (temporary file + replace: the original stays when anything
  fails), state updated. Read-only files are not replaced silently (Save asks for another name).
- Edits that are not applied yet are asked about when the tab closes.

## View (`src/ImageView.h/.cpp`, `src/ImageViewParts.cpp`)

| Area | Behavior |
|---|---|
| Toolbar | Open, previous / position / next, zoom out / zoom menu / zoom in, fit, 100 %, rotate left/right (view), edit, crop, resize, slideshow, full screen, information, filmstrip, delete, more (slideshow options, sort order, background, pages, view flips, adjust colors, markup, save a copy, copy path/name/information, open location, open with default app, rename, reload, system menu); icon theme icons; light and dark themes |
| Rendering | Direct2D (hardware, or WARP), high-quality cubic scaling, nearest neighbor from 400 % (setting), images larger than the largest texture drawn as tiles, checkerboard behind transparency, background setting, device loss handled (resources created again) |
| Zoom | 1 % to 3200 %, presets 10-800 %, fit window (small images stay at 100 %, setting), fit width/height, mouse-centered wheel zoom, double click fit <-> 100 %, drag to pan |
| Loading | decoded in the background; the filmstrip thumbnail stretched as a placeholder; "Loading..." after 250 ms; errors drawn in the view; obsolete results dropped (generation numbers); next/previous images decoded ahead into a bounded cache (256 MB, LRU, the current image kept, entries invalid when the file time or size changes) |
| Folder | listed in the background, natural sort order (`image2` before `image10`), by date/size/type, ascending/descending; files added/removed/renamed are seen within 2 s; hidden files skipped |
| Filmstrip | thumbnails for the visible items only (and a few ahead), embedded EXIF thumbnails when large enough, bounded cache (48 MB), current image marked, scrolls to the current image |
| Information panel | file, image and camera groups; Copy button |
| Viewing transformations | rotate left/right/180, flip horizontal/vertical, reset: never saved |
| Edit mode | Crop (aspect ratios Freeform, Original, 1:1, 4:3, 3:2, 16:9, 9:16, 4:5; handles, move, rule of thirds, dimmed outside, size shown), rotate and flip (crop and markup follow), adjustments (brightness, contrast, saturation, exposure, grayscale) with live preview (Direct2D color matrix effect), markup (pen, line, arrow, rectangle, ellipse, text; color, width, opacity, text size; select, move, delete); undo/redo of the edit state (no pixel copies) until Apply, which processes the full-resolution image once; Cancel leaves the image as it was |
| Resize | pixels or percentage (25-200 % presets), aspect ratio, resampling quality, size and memory shown, enlargement confirmed, memory limit checked |
| Full screen | own window on the monitor of the application, toolbar hidden while the mouse rests, Esc / F11 |
| Slideshow | 2/3/5/10/15/30 s, random, loop, full screen (settings); Space pauses, Esc stops; unreadable files do not stop it |
| Files | rename (F2, name selected without the extension, existing names refused), delete (Recycle Bin when the volume has one, otherwise a permanent-delete confirmation; FOF_WANTNUKEWARNING), reload (F5), open file location, open with the default app, external change: reloaded when unmodified, asked when edited, deleted file: next image (or the edited version stays open) |
| Clipboard | image as CF_DIBV5 (alpha) and PNG (up to 64 MP), 512 MB limit; path, name, information as text |
| Keys | Left/Right, Home/End, Ctrl+Plus/Minus/0/9, Ctrl+L/R, Ctrl+E, Ctrl+I, Alt+Enter, Ctrl+C, Ctrl+Z/Y, F2, F5, F11, Delete, Space, Page Up/Down (pages), Esc, Enter (apply edits); handled only when the key is for the viewer (other documents keep their shortcuts) |
| Status bar | format and modified state, position in the folder, size, zoom, file size |
| Settings | Settings Center > Viewers and Tools (30 settings, out-of-range values are refused) |
| Printing | kept (the printer takes the current image) |

## Validation (executed: Release x64 and Debug x64, Windows 11, 144 dpi)

Test images: `scratchpad/makeimages.py` (JPEG with EXIF and GPS, EXIF orientation 6, RGBA/gray/indexed/16-bit PNG,
BMP, static and animated GIF, 3-page TIFF, ICO, WebP, animated WebP, AVIF, damaged/truncated/non-image files, a PNG
named `.jpg`, a 50000 x 50000 header bomb, Unicode name, natural-order names, 3840x2160 to 12000x8000 JPEG,
24000x1200 panorama, 8000x8000 transparent PNG, a folder of 2000 JPEG files).

| Suite (`scratchpad/imgtests.ps1`) | Result |
|---|---|
| I1 17 formats open with the right size (orientation applied), largest icon frame, 12 GIF frames, 3 TIFF pages | 19/19 |
| I2 damaged, non-image, oversized (bomb) and ICO rejected by the Windows codec: message, no tab, alive; truncated file: no crash | 10/10 |
| I3 large images (96 MP, 24000 px panorama, 8000x8000 RGBA, 8K) shown, responsive at 100 % | 5/5 |
| I4 read-only file opens; Save asks instead of replacing it; file unchanged | 3/3 |
| I5 navigation: natural order, Left key, first/last, position, an unreadable file in the folder (error in the view, no box), rapid switching | 10/10 |
| I6 zoom steps, presets, 3200 % limit, fit, small image at 100 %, view rotation/mirror/reset (not modified) | 11/11 |
| I7 crop by mouse, apply, title marked, undo to clean, redo, permanent rotation, cancel, Save: JPEG size, camera model kept, orientation 1, quality 90, no temporary files | 13/13 |
| I8 adjust (preview only until Apply, brighter after save), markup (undo in edit mode), resize dialog 50 %, undo back to the saved state | 10/10 |
| I9 Save a Copy As JPEG: options dialog, transparency warning, copy written with white background, document keeps its name | 6/6 |
| I10 rename, delete to the Recycle Bin (checked in the bin), next image shown, external change reloaded, edited + changed: asked, edits kept | 9/9 |
| I11 clipboard image + PNG format, information text (dimensions, camera, GPS), no camera section without EXIF, transparency | 7/7 |
| I12 GIF and WebP animation play, pause, editing disabled for animations, TIFF pages | 6/6 |
| I13 full screen (F11/Esc, zoom), slideshow (full screen, advances, Space pauses, Esc stops and leaves full screen) | 8/8 |
| I14 image + text tabs, closing during the decoding of a 96 MP image, 10 open/close | 5/5 |
| Test images unchanged (SHA-256) | 1/1 |
| Preferences page: values shown, out-of-range value clamped on Apply (settings file restored afterwards) | 2/2 |
| Same image suite on the Debug build (assertions enabled; two assertions found and fixed: tooltip and sliders used during their parent's first WM_SIZE) | 122/122 |
| Regression on the final Release build: PDF viewer 58, lifecycle 23, encoding 35, untitled 11, large files 16, comments 47, search 20, Find in Files 12, Replace in Files 12, editor commands 72, round trip 25 files identical | all passed |
| Screenshots inspected: fit, orientation, transparency, GIF/WebP frames, crop and adjust panels, information panel, TIFF page 2, dark theme (information panel, markup panel) | ok |

Long paths (282 characters): refused by the application's document opening ("does not exist", path cut at 260
characters; the Debug build shows MFC's own assertion in `CDocManager::OpenDocumentFile`, which limits every document
type to MAX_PATH) before the viewer is involved; the engine itself uses `\\?\` paths.

Stress (`scratchpad/imgstress.ps1`, `handleprobe.ps1`): 120 open/close of JPEG, animated GIF and 8K images, 200
navigations, 200 zoom steps: GDI objects 444 every round, threads 34 -> 28, private memory 388 MB every round (then
100 MB after the tabs closed); handles over 20 open/close of each type after the first image: +7, -31, -20 (no growth).

## Measurements

Same machine, warm file cache, median of 3. "Window responsive": the method used for the previous viewer
(launch until the main window answers). The previous viewer decoded lazily (GDI+ decodes when drawing) and showed
some images not at all, so only the new viewer has "image on screen".

| Image | Previous: window responsive | New: window responsive | New: image on screen | Working set previous / new |
|---|---|---|---|---|
| photo.jpg 1920x1080 | 539 ms | 573 ms | 585 ms | 62 / 119 MB |
| 3840x2160 JPEG | 526 ms | 526 ms | 556 ms | 62 / 242 MB |
| 7680x4320 JPEG | 538 ms | 563 ms | 567 ms | 63 / 240 MB |
| 12000x8000 JPEG (96 MP) | 546 ms | 543 ms | 740 ms | 64 / 621 MB |
| 24000x1200 panorama | 557 ms | 561 ms | 580 ms | 64 / 246 MB |
| 8000x8000 RGBA PNG | 541 ms | 537 ms | 608 ms | 63 / 462 MB |

| New viewer only | Result |
|---|---|
| Next image, decoded ahead (small images) | median 32 ms (n=8; one unreadable file excluded) |
| Folder of 2000 JPEG files | first image 832 ms, folder listed and sorted 835 ms after start |
| Rapid next in that folder | median 16 ms, p95 142 ms |
| 96 MP: rotate applied / saved (encode + verify + safe replace) | 133 ms / 560 ms, peak working set 1.6 GB |
| GDI objects / threads with an image open | 420-434 / 30-38 (previous: 358 / 12) |

The new viewer holds the decoded image (4 bytes per pixel), its texture (Direct2D) and the prefetch cache: memory
grows with the image size instead of staying at the size of a lazily decoded GDI+ bitmap. Not measured: cold cache,
GPU usage, first frame after a DPI change, other monitors.

## Known limitations

- The application is system-DPI aware: no re-layout on a DPI change or when moving to a monitor with another DPI.
- Colors are converted to sRGB and shown as sRGB (the monitor profile is not used); HDR and wide-gamut output, 16-bit
  precision and CMYK soft proofing are not supported (16-bit images are reduced to 8 bits per channel).
- Saving writes 8-bit sRGB; the ICC profile is not written; metadata is copied by a whitelist (camera, date, author,
  GPS), not the complete EXIF/XMP (no stale EXIF thumbnail).
- Animated images and reduced previews can not be edited; saving an animation keeps only the first frame (asked).
- Only the displayed page of a multi-page TIFF / icon is saved (asked).
- SVG is not shown (no WIC decoder; SVG files open as text). WebP can be read but not written (no Windows encoder).
- Decoding runs in the application process; worker threads are not a sandbox. WIC codecs from the Microsoft Store
  (WebP, HEIF, RAW) are system components updated by Windows.
- Long paths: see Validation.
- Not tested: multiple monitors, DPI changes, high-contrast themes, screen readers, network shares, removable drives
  without a Recycle Bin (code path: permanent delete with confirmation), runs over hours.

## Files

Added: `src/ImageEngine.h/.cpp`, `src/ImageViewParts.cpp`, `src/ImageSettingDlg.h/.cpp`, `doc/dev/image_viewer.md`.
Rewritten: `src/ImageView.h/.cpp`, `src/ImageDoc.h/.cpp`.
Modified: `src/AppSettings.h/.cpp` (image settings), `src/PathUtil.h/.cpp` (image extensions from the installed
codecs, `IsGifFile` removed), `src/VinaTextApp.cpp` (workers stopped at exit, GDI+ calls qualified),
`src/VinaTextSettingDlg.h/.cpp` (Image Viewer tab), `src/VinaText.rc` (dialogs, menu), `src/Resource.h`,
`src/FileBrowser.h/.cpp` (`CImageSaveDialog` removed), `src/IconCommandTable.inc`, `tools/icons/icon_map.py`
(crop, resize, slideshow, filmstrip, markup, colors, more, reload icons), `src/localization/VinaText_Language_VN.po`
(since removed), project files.
Removed: `src/GifHandler.h/.cpp`, `src/GammaDlg.h/.cpp`, `IDD_DIALOG_GAMMA`, `IDR_IMAGE_POPUP`, the effect commands
(negative, grayscale, threshold, lighten, darken, contrast, sharpen, gamma). Kept (shared): GDI+ (visual manager),
`Memdc.h` (printer), `CEditSaveDialog`.

Third-party code: none added. Icons: Fluent UI System Icons (MIT), deployed with the existing icon tool and listed in
`Packages/icons/licenses`.
