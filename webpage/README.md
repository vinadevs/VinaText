# VinaText product website

VinaText is a free, open-source Windows application for editing text, code and images, reading PDFs, playing media, and exploring folders in one tabbed workspace.

Publish the contents of this directory to the existing static host. Keep the relative paths in HTML and serve the root page as index.html. The canonical URL, robots file and sitemap use https://vinatext.dev/. Review those public URLs if the production domain changes. For a repository-subpath preview, upload the same directory contents under that path. The application build workflow does not publish the website.

## Product evidence

| Capability | v1.16 | Added in v2.0, or limits |
| --- | --- | --- |
| Text and code | Scintilla-based tabbed editing, syntax highlighting, folding, selection tools, regular-expression and folder search, encodings and line endings | Navigable minimap and newer settings |
| PDF | Page navigation, zoom, fit and text search | Thumbnail and bookmark sidebar. Scanned PDFs need a text layer for search. |
| Images | Zoom, rotate, flip, adjustments and JPEG, PNG, BMP, GIF and TIFF saving in tagged ImageView.cpp | WIC decoder and encoder availability, crop, resize and image information |
| Audio and video | Embedded Windows Media Player with playback and volume controls in tagged MediaView.cpp | Accepted extensions in PathUtil.cpp identify routing. Actual decoding depends on the Windows component, container contents and codecs. |
| Explorer | Folder browsing, tabs, item creation and renaming, search, properties and Recycle Bin commands | Current file handling additions are documented in the repository. |
| Appearance and utilities | Existing application appearance and terminal features | Theme Designer, Settings Center, Base64 and hashes documented from current commands and settings. |

The site links to the official release: the installer, the portable ZIP and SHA256SUMS.txt of the tag in the download section, the hero release label and softwareVersion in the structured data. `python tools/release/release.py --set-version X.Y` updates the links and softwareVersion and lists the other mentions of the old version to review; `release.py --check` and `tests/release/package_test.py` check that the links match the release. The format list is a set of common, source-verified examples. Check representative file samples on the intended Windows configuration before adding codec guarantees.

## Screenshot capture checklist

Use an isolated copy of VinaText with clean application data and a demo folder containing only generated examples. The current screenshots (img/screenshots, VinaText 2.0.0.0 Release, x64) were made this way: `python tools/screenshots/make_demo.py D:\Demo\weather-station` generates the demo project, and `python tools/screenshots/capture.py D:\Demo\weather-station <output folder>` starts VinaText with empty application data and captures the window. The README uses the PNG copies in doc/images/screenshots. Audio and video are not shown yet.

- **Workspace and explorer** — open a demo folder with text, PDF, image, audio and video tabs. Capture the explorer and open tabs together.
- **Text and search** — open the sample source file, show the minimap, then capture a folder search with sample results.
- **PDF** — use a generated document with selectable text and page bookmarks.
- **Image viewer and editor** — open a generated PNG. Capture fit-to-window first, then crop or adjustments.
- **Audio and video** — open a generated WAV and a compatible MP4. Capture player controls with each sample playing.
- **Appearance and Settings Center** — capture the same workspace in light and dark themes and show the Theme Designer, Settings Center and a sample utility.

Capture only the app window. Check the path bar, recent files, tabs and menus for private names before exporting. Record the build for each capture. Use optimized WebP with intrinsic dimensions, a meaningful alternative text description, a full-size link and lazy loading for gallery images below the fold.
| Crash reporting | None | Local crash reports through Crashpad, with no upload. The user reviews a sanitized summary before an optional GitHub issue. See doc/crash_reporting.md. The FAQ privacy answer describes it. |
