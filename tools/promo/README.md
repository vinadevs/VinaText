# Promotional video tools

Reproduces the VinaText introduction video from the Release build: demo files, screen recordings, editing.
The production folder (default `D:\VinaTextPromoVideo`) holds the outputs; see its `Documentation/` folder.

| Script | Does |
|---|---|
| `make_demo.py <folder>` | Generated demonstration files (extends `tools/screenshots/make_demo.py`): code, Markdown, JSON, PDF, picture, WAV, MP4 |
| `record.py <demo> <out> [clip ...]` | Records each scene of the real `bin/x64/Release/VinaText.exe` with ffmpeg (window area only, no pointer). Isolated AppData and registry (restored), commands sent only to its own VinaText, no simulated input, no clipboard. Stops and deletes a clip if another program's window covers the recorded area. Refuses to run while another VinaText runs |
| `build_video.py [root] [--only main\|web\|short\|vertical\|stills]` | Edits the main video (≈3 min), the 30 s and vertical cuts, website versions, subtitles (SRT, VTT, ASS), thumbnail, poster and the CapCut layer package |
| `graphics.py` | Logo (from `doc/branding/vinatext-icon-proposal.svg`), backgrounds, titles and callouts in the VinaSofts / VinaText colors |

Needs Python 3 with Pillow and ffmpeg on the PATH (`winget install Gyan.FFmpeg`). Before recording: close VinaText,
minimise other windows, keep hands off the mouse and keyboard (about 5 minutes).

Options of `record.py` (environment variables):

- `VT_CAPTURE=window`: records VinaText's own windows (Windows Graphics Capture, needs an ffmpeg that has
  `gfxcapture`; 9.1 does). Other windows can cover VinaText and are never recorded, so nothing has to be minimised.
- `VT_BUILD=<folder>`: records another build, for example an extracted portable package. Use it to show a released
  version while `bin/x64/Release` holds newer code.

The clips are recorded in English whatever the language of your own VinaText is: the recording starts with empty
application data. The clip `languages` switches the display language in Settings Center and back.

`build_video.py` joins the scenes piece by piece, so it does not need much memory. To build one version at a time, use
`--only web` (the main video and the website versions), then `--only short`, `--only vertical`.
