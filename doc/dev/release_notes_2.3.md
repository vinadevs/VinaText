# VinaText 2.3 release notes

Released on 29 December 2026.

VinaText is a file editor and viewer for Windows: text and code, PDFs, images, audio and video, Markdown, Office
documents, archives and folders in one tabbed workspace. Version 2.3 tells you when a new version is out, and improves
the Settings Center and the Markdown preview. It requires 64-bit Windows 10 (version 1607 or later) or Windows 11.

## Before you upgrade

- **Settings and sessions** of version 2.2 are kept.
- **Portable folder.** Replace the whole folder, not only `VinaText.exe`. Keep the `AppData` folder next to
  `VinaText.exe`; it holds your settings.

## New

- **VinaText tells you when a new version is out.** VinaText automatically checks GitHub for new releases and
  notifies users when a newer version is available. VinaText does not automatically download or install updates.
  About 5 seconds after start-up, and then once a day, it asks the official repository for its latest stable release
  (drafts and prereleases are not offered). When a newer one is out, a dialog shows the installed and the new version,
  and waits for a moment when you are not typing:
  - **View on GitHub** opens the release page in your browser. Download and install the new version yourself.
  - **Skip This Version**: that version is not offered again by the automatic check; a newer one is.
  - **Close**: offered again at a later start.
- **Help > Check for Updates...** checks at once and shows the answer: a new version, "VinaText is up to date", or why
  it could not check (no connection, GitHub not answering, too many requests).
- **Settings Center > General > Software updates**: turn the automatic check off, see the installed version and the
  last successful check, Check Now, and Offer Again for a skipped version.
- **Privacy.** One HTTPS request of public release information, with `User-Agent: VinaText/2.3 (release check)`. No
  account, token, cookie or identifier, nothing about you, your files or your computer, no statistics. Without a
  connection VinaText works as usual and tries again the next day. It runs in the background: start-up, typing and
  closing VinaText do not wait for it.

## Improved

- **A sample text under each font list in the Settings Center** (Font family, Text font, Code font) shows the selected
  font. You can type your own sample in it; it changes no setting.
- **Light theme and Dark theme in the Settings Center** list only the themes of that mode: light themes for light
  mode, dark themes for dark mode. A dark theme chosen as the light theme in an older version is no longer used: light
  mode shows VinaText Light until you choose another light theme.

## Fixed

- In the Markdown preview, Print, Export as PDF and the other page buttons of the toolbar looked unavailable until
  the mouse moved over the toolbar, although they worked.
- Settings Center no longer shows "Allowed actions and hidden items", which pointed to a menu command removed in 2.2.
  The File Explorer allowed actions are in Workspace > File Explorer, as before.

## Tested

This release passed the automated release test suite (`tests/release`): unit, integration, functional, regression, GUI
automation, smoke, stress, performance, memory and resource leak, security, compatibility, crash recovery, and
installer and portable package tests, on Windows 11 x64. New in this version: tests of the release check against a
mock GitHub server on the test computer (versions, release data, addresses, limits, time-outs, cancellation,
rate limits, closing during a check, the threads and handles it uses, what it sends), its cost (start-up, memory,
handles, 40 checks in a row), and regression tests of the Markdown toolbar, the font samples and the theme lists. The
tests never contact GitHub. The software update dialog with the real GitHub and browser is checked by hand
(UAT-RELEASE-001 to 014).

## Licenses

VinaText is free and open source under the MIT License. The third-party components it includes, and their
licenses, are listed in [license/THIRD-PARTY-NOTICES.md](../../license/THIRD-PARTY-NOTICES.md).
