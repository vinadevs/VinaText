# Archive viewer

Read-only viewer for ZIP (`.zip`), RAR (`.rar`) and 7z (`.7z`) archives, shown as ordinary VinaText document tabs. It is an
**archive viewer, not an archive manager**: it browses, searches and previews. It does not create, change, repair, convert
or extract archives, and it never runs anything from them.

| Light | Dark |
|---|---|
| ![Archive viewer](../images/screenshots/archive-viewer.png) | ![Archive viewer, dark theme](../images/screenshots/archive-viewer-dark.png) |

![Search in an archive, dark theme](../images/screenshots/archive-search-dark.png)

The screenshots show a synthetic archive.

## What it does

| Area | Behavior |
|---|---|
| Opening | Open dialog, File Explorer, drag and drop, command line, recent files. The content decides the format, not only the name. The file is not locked. |
| Navigation | Folder tree, list, path bar, Back, Forward, Parent, Root, keyboard |
| List | Name, type, size, compressed size, saved, modified, attributes, encrypted, CRC-32. Sorting by every column, folders first, numbers in natural order |
| Search | By name or path, `*` and `?`, match case, current folder only, by type |
| Preview | Text and pictures of the selected entry in the preview pane |
| Open an entry | Text, Markdown, picture, PDF, Word, Excel, PowerPoint, audio, video and nested archives in VinaText's own viewers, in a read-only tab |
| Properties | Of the archive and of an entry. The size the archive declares and the checked content are told apart |
| Passwords | ZIP (ZipCrypto and AES), RAR and 7z, encrypted file names included |
| Refresh | A change by another program is noticed; F5 reads the archive again |

### Keyboard

| Key | Action |
|---|---|
| Enter | open the folder or file |
| Space | preview |
| Backspace, Alt+Up | folder above |
| Alt+Left, Alt+Right, Alt+Home | back, forward, root |
| Ctrl+F; F3, Shift+F3; Esc | search; next and previous result; close the search |
| Alt+Enter | properties |
| Ctrl+C, Ctrl+Shift+C | copy the name, copy the path in the archive |
| Tab, Shift+Tab | list, preview, search box, tree |
| F5; Esc | read again; stop the running operation |

## Formats: verified matrix

"Verified" means that `tests/archive` lists the archive and compares the decompressed content of its entries.

| Format | Verified |
|---|---|
| ZIP | Stored, Deflate, Deflate64, BZip2, LZMA, PPMd, XZ; UTF-8 names; ZIP64-sized lists (200,000 entries); ZipCrypto, AES-256 |
| 7z | Copy, LZMA, LZMA2, PPMd, BZip2, Deflate, BCJ filter; ordinary and solid; AES-256, encrypted names |
| RAR 4 | compressed, stored, solid, encrypted, encrypted names, volumes (`.part1.rar` and `.rar`/`.r00`) |
| RAR 5 | compressed, stored, solid, encrypted, encrypted names, volumes (`.part1.rar`) |

| Not supported | What happens |
|---|---|
| Split 7z sets (`.7z.001`) | not opened as an archive |
| Other formats (TAR, GZ, ISO, CAB, JAR, ...) | not part of the viewer; opened as before |
| Damaged archives | explained in the tab; no repair |

Split ZIP sets (`.z01`) and archives made by very old or unusual programs were not tested.

## Backend

**Choice: 7-Zip 26.06**, built as a small separate library (`VinaTextArchive.dll`) with decoders only. VinaText loads it
when the first archive is opened.

| Candidate | Formats | Passwords, encrypted names | License | Result |
|---|---|---|---|---|
| 7-Zip source (ip7z/7zip) | ZIP, 7z, RAR 4 and 5 | all | LGPL 2.1 or later, unRAR restriction, BSD parts | **chosen**: one library for everything, maintained, its reading interface needs no files on the disk |
| libarchive | ZIP, 7z, RAR (partly) | no RAR or 7z passwords | BSD 2-Clause | rejected: misses required features, needs four more compression libraries |
| UnRAR library | RAR only | all | freeware with restriction | rejected: covers one format, a second backend would be needed |
| miniz (already in VinaText) | ZIP: Stored and Deflate only | none | MIT | stays with the Office viewer |
| Installed WinRAR or 7-Zip | depends on the PC | depends | | rejected: users must not need them, and it starts other programs |
| Commercial SDKs | all | all | paid | not considered without approval |

**License.** The library is a replaceable DLL, as the LGPL asks. The source revision, the one changed header, VinaText's
own files and the build script are in `tools/archive` ([README](../../tools/archive/README.md)). The license texts are in
`license/License-7-Zip.txt`. The RAR code was developed using the source code of unRAR: **it may not be used to develop a
RAR (WinRAR) compatible archiver.** When a release is published, keep the 7-Zip source of this revision available with it
(for example as a source archive next to the downloads).

**Read-only by construction.** The DLL is built without encoders and without archive writers. 7-Zip's ZIP reader
always has an updating interface; `ZipReadOnly.cpp` replaces its functions with ones that refuse. VinaText opens archives with read access and
lets other programs read, write and delete them.

## Architecture

| Part | Files | What it does |
|---|---|---|
| Core | `src/ArchiveCore.*` | entries, folder index, names, sorting, search, text decoding, limits. No Windows UI, no DLL |
| Reader | `src/ArchiveReader.*`, `src/ArchiveSevenZip.h` | opens, lists and decompresses through the DLL, turns its results into errors a person understands |
| Entries | `src/VirtualFile.*` | an entry as a read-only document, cache, private temporary files, budget for nested archives |
| Document | `src/ArchiveDoc.*` | `CArchiveDoc`, background tasks, opening an entry in its viewer, blocked commands |
| View | `src/ArchiveView.*`, `src/ArchiveViewList.cpp`, `src/ArchiveViewParts.cpp` | toolbar, path bar, tree, list, search, preview, status |

**Entries as documents.** An opened entry is a document with the path `<archive>|<generation>-<index>\<safe name>`. The `|`
cannot be in a Windows file name, so the path names nothing on the disk: a save, rename or delete that some command might
still try can only fail. The title bar and messages show `D:\Files\Project.zip!/src/main.cpp`. Each viewer asks
`VirtualFile::Find` for the content. The generation changes when the archive is read again, so nothing old is found.

**Threads.** Opening, decompressing, searching and sorting run on threads of their own. Each task has a cancel flag; closing the
tab, Esc and a newer selection or search set it. VinaText waits for the tasks when it ends.

**Solid archives.** To reach an entry the decoder must go through the data before it. This is limited (`maxSkipBytes`), can
be stopped, and the result is kept in the memory cache.

## Limits

| Limit | Default | Setting |
|---|---|---|
| Entries in one archive | 1,000,000 | fixed |
| Entry opened in memory | 64 MB | `ArchiveMaxPreviewMB`, up to 1 GB |
| Audio or video entry | 1 GB | `ArchiveMaxMediaMB`, up to 8 GB |
| Archives inside archives | 3 levels, 4 GB decompressed in all | `ArchiveNestedDepth`, up to 5 levels |
| Memory for one decoder | 1.5 GB | fixed |
| 7z file list | 256 MB | fixed |
| Memory for recent entries | 128 MB | `ArchiveMemoryCacheMB` |
| Disk space for recent media | 1 GB, and 256 MB stay free on the drive | `ArchiveDiskCacheMB` |

The size limits apply to the bytes that really come out, not only to the size the archive declares. All settings:
[settings_center.md](settings_center.md), category Archive Viewer.

## Security and privacy

- **Hostile names.** Names from an archive are never used as paths on the disk: `..\`, absolute paths, device names,
  alternate data streams, and control and direction characters are only text to show. Links are never followed.
- **Nothing is run.** Programs, installers and scripts are not started. Scripts open as text. Entries are never passed to
  other Windows programs.
- **Bombs.** See the limits above.
- **Temporary data.** Text, Markdown, pictures, PDF, Office documents and nested archives are read from memory. Audio and
  video are written decompressed to `%TEMP%\VinaText-Archive`, because the Windows player reads a file. The folder is open
  to the current user and Windows only, the file name is random, and the file is deleted when the tab is closed (or when it
  leaves the cache). After a crash or a power cut it stays until the next start of VinaText, which deletes it.
  Deleted is not wiped: the data may be recoverable from the drive. For an **encrypted** audio or video entry VinaText asks
  first, and does not keep it. Windows itself may write memory to its page file, and components of Windows (WebView2 for
  Markdown preview and Word) may keep files of their own. So do not assume that no content ever reaches the disk.
- **Passwords** are kept in memory for the tab and cleared when it is closed. They are never written to settings, sessions,
  the log or crash annotations. There is no password recovery.
- **Log.** Records say what happened and the format, not the names of archives' entries.
- **Crash dumps** are memory of the process and can contain parts of open entries and passwords. They stay on the computer
  unless the user shares them. See [crash_reporting.md](crash_reporting.md).

### Process isolation (evaluated)

The decoders are C and C++ code that reads untrusted files inside the VinaText process. A separate process with low rights
would contain a decoder bug better. It would also add a program, start-up time, and a channel for all data, and the spec asks
for no extra services or programs. Instead: the smallest set of decoders, Control Flow Guard, CET, ASLR and DEP on the DLL,
hard limits, fuzzing with damaged archives (also with AddressSanitizer), and a pinned version that is easy to update.
**The remaining risk is a memory error in 7-Zip's decoders**: follow its security releases. If isolation is wanted later,
`ArchiveReader.h` is the place: it has no window and no MFC.

## Performance

Measured on the development PC (Windows 11 x64, Release build, synthetic files already in the Windows file cache). These
are single measurements for comparison, not promises.

| Engine (`tests/archive/run.py --large`) | Result |
|---|---|
| Loading the DLL | 0.6 to 2.3 ms |
| Open and list a small archive | below 1.5 ms for every format |
| First entry, ordinary ZIP, 7z, RAR | about 0.1 ms |
| First and last entry of a small solid 7z | 2.8 ms (up to 12 ms in another run) |
| 200,000 entries: open and list | 422 ms (2.2 s in another run while the PC was busy), 83 MB more memory |
| 200,000 entries: search by name, sort by name | 15 ms, 272 ms |
| 200 MB entry | 2.9 GB/s of very compressible data, no growing memory |

| In the app (`tests/archive/app_test.py`) | Result |
|---|---|
| First ZIP, with the tab and the DLL | 167 to 230 ms |
| Open a text entry in a tab | 159 to 224 ms |
| ZIP with 150,000 entries | about 300 ms; 147 MB private memory with it |
| Folder with 30,000 entries | 153 ms |
| Search in 150,000 entries | 53 ms after the typing pause |
| After 8 more open and close cycles | no more GDI or USER objects, no more handles |

**Size.** `VinaTextArchive.dll` is 582,656 bytes. `VinaText.exe` grew from 5,986,816 to 6,311,936 bytes. The DLL is not loaded
when VinaText starts (tested), and the start memory is unchanged (22.3 MB private). The portable ZIP is 11,601,338 bytes; the
build before the Office and archive viewers was 10,831,308 bytes.

## Features and their tests

`E` is `tests/archive/run.py` (engine), `A` is `tests/archive/app_test.py` (the Release build), both run by
`tests/release/run_all.py`. `U` are the checks by a person in `tests/release/UAT_checklist.md`.

| Feature | Tests |
|---|---|
| Formats and compression methods | E formats, volumes; A 7z and RAR section; U 001 |
| Listing, counts, folder tree | E index; A ZIP; U 001 |
| Navigation | A navigate; U 002 |
| Sorting | E index; A sort; U 003 |
| Search | E index; A search; U 003 |
| Preview pane | A preview, 300 quick selections |
| Text, Markdown, picture, PDF, Office entries | A text, image, PDF, Markdown, Office; U 004 |
| Audio and video, temporary files | E virtual files; A audio, killed, next start; U 005 (video: only U) |
| Read-only | A blocked commands, SHA-256 and modified time; U 006 |
| Passwords | E formats; A encrypted archives; U 007 |
| Damaged and incomplete archives | E hostile, volumes, fuzz; A damaged files; U 008 |
| Hostile names, links, bombs, sizes that lie | E hostile; A hostile names, ZIP bomb, link |
| Nested archives | E virtual files; A nested |
| Changed by another program, refresh | E changed and cancelled; A changed |
| Large archives, cancelling | E `--large`; A 150,000 entries, closed while loading; U 009 |
| Settings, session | `tests/settings/run.py`; A setting, session |
| Privacy of log, settings, registry, crash reports | A log, settings |
| Leaks | A leaks |
| Themes, display scale, keyboard, screen reader | U 010 (screenshots looked at during development) |
| Packaging, licenses | `tests/release/smoke_test.py`, `package_test.py` |

Run them alone:

    python tests/archive/run.py --large --fuzz 40      # --asan: with AddressSanitizer, --debug: debug build
    python tests/archive/app_test.py

The files in `tests/archive/prebuilt` are synthetic. Their password is `test-pass`.

## Known limitations

- No extraction, by design. Use File Explorer or an archive program.
- Entries have no bookmarks. No entry can be saved as a copy, and PDF entries cannot be printed.
- Compressed sizes are not shown for entries of solid archives: the archive does not record them.
- An archive with encrypted content but readable names lists its names without the password. That is how the format works.
- Audio and video depend on the Windows Media Player component and its codecs, as for ordinary files.
- Closing VinaText keeps the archive tabs of the session, not the entry tabs.
