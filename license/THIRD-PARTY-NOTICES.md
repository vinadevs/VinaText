# Third-party notices

VinaText is distributed under the MIT License (`License-VinaText.txt`). It includes, links or ships the following
third-party software. Each component keeps its own license. The full texts are in this folder, and a copy of this
folder is placed next to `VinaText.exe` by the build (`license\`).

| Component | Used for | Where | License | File |
|---|---|---|---|---|
| Scintilla and Lexilla (Neil Hodgson) | editing component and syntax lexers | `VinaTextEditor.dll`, `VinaTextLexer.dll`, `include/scintilla` | Historical Permission Notice and Disclaimer (Scintilla license) | `License-Scintilla.txt` |
| PDFium | PDF viewer | `pdfium.dll`, `src/pdf/PDFium` | BSD 3-Clause | `License-PDFium.txt` |
| Google Crashpad, with mini_chromium and zlib | crash reports kept on the computer | `crashpad_handler.exe`, `lib/*/x64/crashpad`, `include/crashpad` | Apache 2.0, BSD 3-Clause, zlib | `License-Crashpad.txt` |
| Boost 1.57 | string algorithms (header-only) | `include/boost` | Boost Software License 1.0 | `License-Boost.txt` |
| uchardet (Mozilla universal charset detector) | text encoding detection | `src/uchardet` | Mozilla Public License 1.1 | `License-Mozilla.txt` |
| MD4C 0.5.2 | Markdown preview | `include/md4c` | MIT | `License-md4c.txt` |
| Microsoft Edge WebView2 SDK 1.0.1774.30 | Markdown preview, Word documents in the Office viewer | `include/webview2`, `WebView2LoaderStatic.lib` | BSD 3-Clause | `License-WebView2.txt` |
| miniz 3.0.2 (Rich Geldreich, RAD Game Tools, Valve Software) | reading the ZIP packages of .docx, .xlsx and .pptx files (Office viewer) | `include/miniz`, `src/OfficeMiniz.c` | MIT | `License-miniz.txt` |
| 7-Zip 26.06 (Igor Pavlov), decoders only, with the unRAR code (Alexander Roshal) | reading .zip, .7z and .rar archives (archive viewer) | `VinaTextArchive.dll`, `tools/archive` | GNU LGPL 2.1 or later, unRAR license restriction, BSD 3-Clause, BSD 2-Clause | `License-7-Zip.txt` |
| picojson | JSON settings, themes and session files | `include/json/picojson.h` | BSD 2-Clause | `License-picojson.txt` |
| RSA Data Security MD5 | checksums | `include/checksum/md5.h` | RSA MD5 license | `License-Checksum.txt` |
| sha-2 (Alain Mosnier) | checksums | `include/checksum/sha-256.h` | Zero-Clause BSD | `License-Checksum.txt` |
| HPSLIB (AlpineSoft) | reading and writing text files | `src/Hpslib.cpp`, `src/Hpsutils.h`, `src/Hpslib.hr`, `src/Textfile.cpp`, `src/Textfile.h` | GNU LGPL 2.1 | `License-HPSLIB.txt` |
| WndResizer (Mizan Rahman) | dialog layout | `src/WndResizer.*` | Code Project Open License 1.02 | `License-CodeProject.txt` |
| Extended CComboBox (_Flaviu) | multi-line combo box | `src/ComboboxMultiLine.*`, `src/ComboBoxExtList.*` | Code Project Open License 1.02 | `License-CodeProject.txt` |
| CTreeFileCtrl (PJ Naughter) | File Explorer tree (changed extensively) | `src/FileExplorerCtrl.*` | PJ Naughter's source code terms | `License-FileTreeCtrl.txt` |
| Microsoft Visual C++ and MFC runtime 14.42 | C++ standard library, MFC (shipped next to VinaText.exe so no separate runtime installation is needed) | `msvcp140.dll`, `vcruntime140.dll`, `vcruntime140_1.dll`, `mfc140u.dll` | Visual Studio distributable code terms (redist.txt) | (Microsoft) |

Not included: the Microsoft Edge WebView2 Runtime (part of Windows 11, installed on most Windows 10 systems) and the
Windows system libraries (GDI+, Common Controls, and for the Office viewer XmlLite, Direct2D, DirectWrite and WIC) are used from Windows and are not redistributed.

Other code: a few short snippets follow public examples. Their source is noted where they are used (for example the
empty-token tokenizer in `src/AppUtil.cpp`, from a Code Project tip).
