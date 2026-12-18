# Terminal engine (2.0)

The terminal is still a document tab (Terminal > New CMD / PowerShell / WSL tab, the toolbar button, the File
Explorer commands). Only what runs inside the tab changed.

## Before: what the audit found

| Area | Finding |
|---|---|
| Backend | The shell's own console window was started, found with `EnumWindows` and re-parented into the tab (`SetParent`). When Windows Terminal is the default console host (the Windows 11 default), there is no console window to embed: the shell opens in Windows Terminal and the tab shows an error. |
| UI thread | Every terminal open blocked the UI for a fixed `Sleep(500)` before looking for the window. |
| Bug | `CreateWin32ProcessWithHWND`: a statement between `if (CreateProcessW(...))` and its block, so the block ran even when the process was not created, with an uninitialized `PROCESS_INFORMATION`. |
| Leaks | The job handle was never closed; a message box appeared when there was no job to end. |
| Focus | `OnSetFocus` was declared but not in the message map: the keyboard did not reach the shell when the tab was activated. |
| Security | Shells started by bare name (`cmd.exe`) right after the process-wide current folder was changed to the document folder: a `cmd.exe` in that folder would have run instead. |
| Clipboard | "Open terminal tab here" on a file overwrote the user's clipboard with the file name, then sent the console's paste command after another `Sleep(500)`. |
| Engine | None: no parser, screen, scrollback, selection or paste handling of its own. |
| Dead code | `TerminalWindow.cpp/.h`: an empty dock pane, not in the project. |

## After: architecture

```
CHostView (the tab, unchanged in the MDI layout)
 └─ CTerminalCtrl            TerminalCtrl.cpp    GDI drawing, keyboard, mouse selection, clipboard, scrollbar
     ├─ Terminal::Screen     TerminalScreen.cpp  cells, cursor, modes, scroll region, alternate screen, scrollback
     │   └─ VtParser         TerminalEngine.cpp  UTF-8 decoder, VT state machine (ESC, CSI, OSC, DCS), widths
     └─ Terminal::Session    TerminalSession.cpp pseudoconsole (ConPTY), job object, reader/writer threads
```

- **Session** (no MFC): `CreatePseudoConsole` loaded at run time; the shell is created suspended, put in an unnamed
  job (`KILL_ON_JOB_CLOSE`), then resumed, so nothing it starts escapes. Programs are started by full path from the
  system folder; the working folder is passed to `CreateProcess`.
  - A reader thread fills a buffer and posts one message when the buffer stops being empty. It waits once 8 MB is
    pending (backpressure: nothing is dropped, and ConPTY slows the shell).
  - A writer thread sends input, so the UI never blocks on a full pipe.
  - A thread-pool wait reports the exit.
  - Stop order:
    1. unregister the wait;
    2. end the job;
    3. stop the writer;
    4. `ClosePseudoConsole` on a helper thread with a 3 s limit, while the reader keeps draining (this avoids the
       known ConPTY deadlock);
    5. the reader ends (`CancelSynchronousIo` after a limit);
    6. the handles close (RAII).
- **Parser**:
  - DEC/xterm state machine;
  - sequences may be split anywhere, including inside UTF-8 characters;
  - numbers are capped, parameters limited to 32, and an OSC is limited to 8 KB (longer ones are dropped and counted).
- **Screen**:
  - SGR: 16, 256 and true colour, `;` and `:` forms; bold, faint, italic, underline and double underline, blink,
    inverse, hidden, strike;
  - cursor movement, erase, insert and delete of characters and lines;
  - scroll regions, tabs, origin mode, autowrap with the pending-wrap rule, insert mode, DEC line drawing;
  - alternate screen 47/1047/1049, application cursor and keypad modes, bracketed paste, focus events, cursor shapes;
  - replies to DA, DA2, DSR/CPR and window size;
  - wide (CJK, emoji) and combining characters;
  - bounded scrollback with trailing blanks trimmed; resize keeps the cursor line visible.
- **Control**:
  - drawing: back buffer, only changed rows, at most ~30 paints a second while output streams (queued messages
    cannot starve `WM_PAINT`);
  - fonts: Cascadia Mono (Consolas fallback), DPI-scaled, Ctrl+wheel zoom; per-character fallback faces for
    symbols, CJK, Hangul and emoji, on one baseline;
  - colours: Campbell (dark) or One Half Light palettes, default colours and selection from the theme, system
    colours in high contrast;
  - IME window placed at the cursor.

## Keyboard and clipboard

| Key | Action |
|---|---|
| Letters, Ctrl+letters, Alt+letters, F1-F12, arrows, Home/End, PgUp/PgDn, Ins/Del, numpad | Sent to the shell (xterm encoding, modifiers as `CSI 1;m`) |
| Mouse drag, Shift+click, double click (a word) | Select (wide characters as a whole; wrapped lines are copied joined) |
| Ctrl+C | Copies and clears the selection when text is selected, otherwise interrupts (^C) |
| Ctrl+Shift+C, Ctrl+Insert | Copies (the selection stays) |
| Ctrl+V, Ctrl+Shift+V, Shift+Insert | Paste |
| Right click, Shift+F10, the menu key | Menu: Copy, Paste, Select All |
| Document > Edit > Copy / Paste / Select All, toolbar Copy / Paste | Same as above for the active terminal tab |
| Document > Edit > Cut | Disabled (output cannot be cut); Ctrl+X goes to the shell (nano, readline) |
| Shift+PgUp/PgDn, wheel, scrollbar | Scroll back (the view stays there while output continues; typing returns to the end) |
| Ctrl+Shift+Home/End | Top / end of the scrollback |
| Ctrl+Tab, Ctrl+Shift+Tab, Ctrl+F4, Alt+F4, Alt+Space, Ctrl+Shift+letter/digit (except C, V) | Left to VinaText |
| Enter after the shell ended | Starts the shell again |

Paste protection:
- Line breaks become CR. ESC, other C0 controls (except tab) and C1 controls are removed, so a pasted `ESC[201~`
  cannot end a bracketed paste early.
- Text of several lines asks first ("Terminal.Paste.MultiLine", default Cancel) unless the shell uses bracketed paste.

Security:
- The output cannot reach the clipboard (no OSC 52), change the tab title, open links (OSC 8: text only) or run
  anything.
- Program output never reaches the command line.

## Setting

`TerminalScrollbackLines` (Viewers and Tools > Terminal): 10000 by default, 0–100000.

## Measurements

The **before** column comes from code analysis: running the old embedded console here would have opened tabs in
the user's Windows Terminal.

| | Before | After (measured) |
|---|---|---|
| Opening a tab (UI blocked) | ≥ 500 ms (fixed `Sleep`), every time | 0 ms blocked; first cmd prompt shown after 120–340 ms |
| Parser throughput | (none) | 78 MB/s (Release, plain and coloured/Unicode text) |
| Output from the pseudoconsole | (conhost) | 270,000 lines/s, 12 MB/s (limited by ConPTY), every line in order |
| Memory while the window does not read | (n/a) | stops at 8 MB pending; test process working set 20 MB |
| Closing a tab with a running command | job ended, job handle leaked | shell and children gone after ~100 ms |
| 30 sessions started and stopped (some mid-flood) | (n/a) | worst stop 14 ms; handles 109 → 109; threads unchanged |
| 8 terminal tabs opened and closed in the app | (n/a) | GDI 374 → 374, USER 347 → 347, handles 528 → 528 |
| Scrollback of 10,000 lines × 120 columns | (n/a) | ~15 MB of cells |

## Tests

- `python tests/terminal/run.py`: checked debug build, 298 checks. Add `--release` for benchmark numbers, `--unit`
  for unit tests only.
  - **Unit:** UTF-8 (split, overlong, surrogates, truncated); widths; wrap and pending wrap; wide and combining
    characters; cursor, erase, ECH/ICH/DCH, tabs; scroll regions; SGR (including malformed input); modes and
    replies; alternate screen; resize; scrollback limits; text extraction.
  - **Robustness:** random fragmentation (20 rounds, results must equal the unfragmented feed); malformed and
    oversized input (1 MB OSC, 1000 parameters, 2 MB of random bytes).
  - **Encoding:** keys, paste and command-line quoting (checked against `CommandLineToArgvW`).
  - **Integration with cmd and `vtfixture.exe` in pseudoconsoles:**
    - working folder with spaces and CJK;
    - echo of Vietnamese, Japanese and Korean input;
    - colours, Unicode output, progress redrawn with CR, alternate screen;
    - resize reported to the program; Ctrl+C; exit codes;
    - child processes ended with the session.
  - **Stress:** 200,000-line flood, backpressure, 4 parallel sessions, 30 start/stop cycles, leak counts.
- In the app, the Debug build's test hook ("VinaText.Test.ThemeStep" 14 types into the active terminal, 15 dumps
  its state). The checks covered:
  - cmd and PowerShell tabs, starting in the document folder;
  - typed commands, Vietnamese/CJK/Korean input, colour output;
  - Ctrl+C stopping `ping`, 3000 lines of output kept in the scrollback;
  - window resize reaching `mode con`, theme refresh;
  - exit code line, tab close ending the shell and its command;
  - no leaks over 8 tabs, no console window opened.

## Limitations

- No mouse reporting to programs (modes 1000/1002/1003 are recorded, not reported): the mouse selects text even in
  full-screen programs such as Vim or htop.
- No win32-input-mode (9001): key releases and some rare key combinations are not distinguishable by programs.
- Resize does not re-wrap earlier lines (no reflow); ConPTY redraws the visible screen.
- GDI draws emoji in monochrome; sequences joined with ZWJ show as their separate parts.
- OSC window titles and hyperlinks are ignored on purpose (security); the tab keeps the shell's name.
- Copy and paste are tested in the app with a file standing in for the clipboard (Debug hook step 16):
  - keys are routed through the application like real ones (step 17);
  - mouse gestures are handed to the control as its mouse messages (step 18);
  - the context menu is checked by step 19 and once shown for real.

  The Windows clipboard calls themselves (OpenClipboard, SetClipboardData, GetClipboardData) and physical
  keyboard/mouse input are checked by code review only. Restart (Enter after exit) is checked by code review too.
- WSL and Git Bash tabs were not started by the tests: no WSL distribution was assumed, and Git Bash has no menu
  entry. They run through the same session code as cmd and PowerShell.
- Windows before 10 1809 keeps the legacy embedded console (fixed: full paths, job handle closed, no fixed sleep).
