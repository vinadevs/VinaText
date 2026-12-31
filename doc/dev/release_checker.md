# Release check

VinaText asks GitHub, once a day, for its latest stable release, and tells the user when a newer version is out. It is
a notice only: VinaText never downloads, extracts, installs or runs anything, never replaces its files and never
restarts. The user opens the release page in the browser and installs the new version as usual.

    One application process. One temporary background thread per check. One metadata request per check.
    Create -> check -> compare -> notify -> destroy.

## Files

| File | What |
| --- | --- |
| `src/ReleaseCheckCore.h/.cpp` | no MFC: versions, the release data, the URL checks, scheduling, the WinHTTP request with its limits and cancellation. Built alone by the unit tests. |
| `src/ReleaseChecker.h/.cpp` | the application side: the worker thread, start-up delay, the dialogs, settings, Help menu, Settings Center, shutdown. |
| `src/MessageCatalog.inc` | `Update.*`: Available, UpToDate, Checking, Failed.Offline/Unavailable/RateLimited/Invalid/Certificate, Skipped.Reset. |
| `src/SettingsSchema.cpp` | `CheckForUpdates` (General > Software updates); Runtime: `UpdateLastAttempt`, `UpdateLastSuccess`, `UpdateNotBefore` (Unix times, per computer), `UpdateSkippedVersion`. |
| `src/SettingsCenterDlg.cpp` | the actions Check Now and Offer Again, their live descriptions, the change message. |
| `src/MainFrm.cpp`, `src/VinaTextApp.cpp` | `Tick` on the 1 s session timer, `Shutdown` in `OnDestroy`, `StartupFinished`, Help > Check for Updates. |
| `tests/releasecheck/` | unit tests (`run.py`, `release_check_test.cpp`), the mock GitHub server (`mockgithub.py`), the UAT helper (`uat_server.py`). |
| `tests/release/release_check_test.py`, `release_check_perf_test.py` | the application against the mock server: behaviour, and the measured cost. |

## Request

`GET https://api.github.com/repos/vinadevs/VinaText/releases/latest`; the address is a constant and
`IsAllowedEndpoint` accepts nothing else (the test switch below adds 127.0.0.1 / localhost only).

- Headers: `User-Agent: VinaText/<ProductVersion> (release check)`, `Accept: application/vnd.github+json`,
  `X-GitHub-Api-Version: 2022-11-28`. No token, no cookie (`WINHTTP_DISABLE_COOKIES`), no Windows logon
  (`WINHTTP_AUTOLOGON_SECURITY_LEVEL_HIGH`), no identifier. The unit runner checks the headers the mock received.
- TLS 1.2 or 1.3; the certificate is checked by Windows (no `SECURITY_FLAG_IGNORE_*` anywhere). A certificate error is
  reported as such and never retried without checking.
- Redirects are refused (`WINHTTP_OPTION_REDIRECT_POLICY_NEVER`); a 3xx answer is a failure.
- Proxy: the Windows settings (`WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY`).
- Limits (`ReleaseCheck::Limits`): resolve, connect, send, receive 5 s each; the whole request 10 s; the answer 1 MB
  (checked against `Content-Length` and counted while reading). No retries.
- 404: no release published (treated as "up to date"). 429, or 403 with `Retry-After` / `X-RateLimit-Remaining: 0`:
  the wait GitHub asks for (`Retry-After` or `X-RateLimit-Reset`, kept between 60 s and one day) is saved in
  `UpdateNotBefore`; no request, manual or automatic, is sent before it.

WinHTTP's own timeouts are coarse (a 1.5 s receive timeout ends after about 4 s here), so a thread-pool timer
(`Deadline` in ReleaseCheckCore.cpp) closes the request at the 10 s deadline. Closing the handle is also how a check is
cancelled: `Cancellation::Cancel` closes the connection and request handles from any thread, and the blocking WinHTTP
call in the worker returns at once.

## The answer

Parsed with picojson after a nesting check (at most 64 levels: picojson is recursive). Used fields: `tag_name`,
`html_url`, `name`, `published_at`, `draft`, `prerelease`. The rest (`body`, `assets`) is ignored and not kept.

- `draft` or `prerelease` true: not offered.
- `tag_name`: `v`/`V` optional, 1 to 4 numeric parts, at most 6 digits each (`v2.2`, `2.2.1`, `v1.16`); anything else
  (`v.12`, `2.2-beta`) is not a version, and the check reports invalid data.
- `html_url` must be exactly `https://github.com/vinadevs/VinaText/releases/tag/<tag_name>` (owner and repository in
  any case, no user info, port other than 443, query, fragment, `%`, `\` or spaces; the tag of letters, digits, `. _ -`).
  Checked when parsing and again before opening it. Only this address is ever opened, with `ShellExecute "open"`,
  after the user clicks View on GitHub.
- `name`: plain text, control characters and bidirectional overrides removed, at most 200 bytes; shown as text.

**Version comparison**: part by part, as numbers; missing parts are 0, so `2.2` = `v2.2.0` and `1.16` < `2.2` < `2.10`.
The installed version is the `ProductVersion` of VinaText.exe's version resource. Newer: offered. Same or older: up to
date.

## Threads and the UI

Everything except the request runs on the UI thread. `Tick()` is called by the main window's 1 s timer
(`TIMER_SESSION_SNAPSHOT`, which existed already): no new timer, no new window.

1. `StartupFinished()` (end of `InitInstance`) records the time. 5 s later the first `Tick` evaluates; after that it
   evaluates once a minute. A check is due when automatic checking is on, the last attempt (failed ones too) is 24 h
   old, and GitHub's wait has passed (`AutomaticCheckDue`). So a restart does not send a request each time.
2. `Start` saves the attempt time, creates a `Job` (shared by the UI thread and the worker through `shared_ptr`) and
   starts one thread with `_beginthreadex` ("VinaText release check", below normal priority). The worker does the
   request and the evaluation, sets `done`, and returns. One check at a time: Check for Updates while a check runs
   makes the running check the manual one (the menu item is greyed while it runs).
3. `Tick` sees `done`, joins the thread (it has only its return left), closes its handle and calls `Finish`: saves the
   times, logs one line, tells Settings Center (`ChangedMessage`, posted to the listener window), then shows:
   - manual check: the release, "up to date" or the failure, at once;
   - automatic check: a newer release that is not skipped and not shown in this session is kept as pending, and shown
     at a `Tick` when it interrupts nobody (VinaText in front, enabled, not minimized, no menu, no drag, no mouse
     capture, no input for 2 s); failures and "up to date" are only logged.
4. The dialog: View on GitHub (opens the page), Skip This Version (saved in `UpdateSkippedVersion`; a manual check
   still shows it; a newer version is offered), Close (again at the next start).

`Tick` does nothing while one of its own dialogs is open (the timer also runs in their modal loop). A safety cancel at
12 s backs up the 10 s deadline of the core. Settings Center's Apply keeps the Runtime values as the application wrote
them while it was open, so a check that ends during Settings Center is not undone.

## Shutdown

`CMainFrame::OnDestroy` calls `Shutdown()` first: nothing more is shown, a running request is cancelled (closing its
handles), and the worker is waited for up to 3 s (measured: about 0.4 s from WM_CLOSE to exit during a request that
never gets an answer). If it did not end, it is left to end with the process; `TerminateThread` is not used. The
shared WinHTTP session is closed when no worker runs.

## Resources

- The worker thread lives only during a check (the tests read the thread names during and after a check).
- One WinHTTP session per process, made at the first check and kept: measured here, every new WinHTTP session that
  sends a request leaves about one handle behind in the process, with no plateau (1000 sessions, about 1000 handles),
  while a reused session adds nothing. Keep-alive is off, so no connection stays open between checks. The first check
  loads WinHTTP and its TLS stack, which keep about 66 handles and 2 MB of working set for the rest of the process
  (measured, see Tests); 40 more checks added 1 handle.
- Nothing is written to disk but the settings and one log line per check (component "Release Check").

## Test switches

Read from the environment by ReleaseChecker.cpp; without them the real address and the browser are used.

- `VINATEXT_RELEASE_CHECK_URL=off`: no request at all. `tests/release/vt.py` and the other harnesses that start
  VinaText set it, so ordinary test runs never contact GitHub.
- `VINATEXT_RELEASE_CHECK_URL=http://127.0.0.1:<port>/...`: the mock server. Only loopback addresses are accepted;
  any other value is refused by `IsAllowedEndpoint`. With it, "VinaText in front" is not required for the automatic
  notice (a test cannot bring a window to the front); the other conditions are the same.
- `VINATEXT_RELEASE_CHECK_OPEN_LOG=<file>`: View on GitHub appends the address to the file instead of opening the
  browser.

## Tests

- `python tests/releasecheck/run.py` (run_all: unit): builds `release_check_test.cpp` with ReleaseCheckCore.cpp
  (`/W4 /WX`) and runs it against `mockgithub.py`: versions and comparison, release data (draft, prerelease, missing
  fields, wrong types, deep nesting, control and bidi characters, scripts in `body`), the URL checks (other hosts and
  repositories, user info, ports, encodings, `..`), scheduling and rate limits, and requests: 404, 403/429, 5xx,
  redirects, declared and undeclared oversized answers, a truncated answer, a server that never answers and one that
  sends a byte at a time (the 10 s deadline), cancellation, a refused connection; 200 requests and 50 cancellations
  without handle growth; the headers the server received. `--asan` builds with AddressSanitizer.
- `python tests/release/release_check_test.py` (run_all: integration): the application against the mock server
  (see its docstring: start-up delay, notification, skip, restart, manual check, up to date, failures, rate limit,
  one request at a time, automatic checking off, Settings Center, closing during a check, the thread, the headers).
- `python tests/release/release_check_perf_test.py [--runs N]` (run_all: performance): start-up with the check off and
  on, medians; 40 checks in a row on one VinaText.
- UAT-RELEASE-001..014 in `tests/release/UAT_checklist.md`, with `python tests/releasecheck/uat_server.py`: a person,
  the real dialog, the real browser.

## Known limitations

- The automatic check runs at start-up + 5 s (measured 6.6-7.2 s: the 1 s timer) and then when a day has passed since
  the last attempt; a computer that sleeps is checked at the first evaluation after it wakes (every minute).
- The release name comes from GitHub and is shown as plain text; the release notes are not shown in VinaText.
- Versions with letters (`2.3-beta`) are not understood; prereleases are not offered anyway.
- The proxy is the Windows one; a proxy that needs a password other than the Windows logon is not supported (Windows
  logon is not sent to the API).
- The check knows only the latest release; it does not say how many versions are between.
