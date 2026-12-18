# VinaTextArchive.dll

The archive viewer reads .zip, .7z and .rar with this library. It is 7-Zip 26.06 built with **decoders only**: it has no
encoder, no function that writes an archive, and no other format. VinaText loads it when the first archive is opened.

| | |
|---|---|
| Source | https://github.com/ip7z/7zip, tag 26.06, commit `d3296e39e1f1f92c7b41c0c3848e65640428d42d` |
| Change to 7-Zip files | `7zip-26.06-vinatext.patch` (one header, so the zip reader compiles without the encoders) |
| VinaText's own files | `bundle/`: the makefile, exports, resources and `ZipReadOnly.cpp` |
| Result | `lib/Release/x64/archive/VinaTextArchive.dll`, copied next to `VinaText.exe` by the build |
| License | GNU LGPL 2.1 or later, with the unRAR restriction for `CPP/7zip/Compress/Rar*`, and BSD parts (`license/License-7-Zip.txt`) |

**unRAR restriction.** The RAR decompression code was developed using the source code of unRAR (Alexander Roshal). The code
may not be used to develop a RAR (WinRAR) compatible archiver.

## Build

    python tools/archive/build_archive_dll.py <empty work folder>

This needs git and Visual Studio 2022 (x64). Afterwards run `python tests/archive/run.py --fuzz 40`.

## Replacing the library

Anyone may build a changed version with the steps above and put it next to `VinaText.exe` (LGPL 2.1, section 6).
VinaText uses these exports: see `bundle/VinaTextArchive.def`.

## Updating 7-Zip

Change `TAG` and `COMMIT` in the script, renew the patch if it no longer applies, build, run the tests (also with
`--asan` and `--large`), and update the version here, in `license/` and in `doc/dev/archive_viewer.md`. Follow 7-Zip's
security fixes: this library reads untrusted files.
