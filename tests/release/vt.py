"""vt.py: shared harness of the release test suite (tests/release).

Every test that starts VinaText uses the Release build (or a portable package folder, VT_BIN) through this module:

  Isolation   the application data of the build folder (AppData) and HKCU\\Software\\VinaText-Vinadevs are moved aside
              for the run and put back afterwards, also after an error; %APPDATA%\\VinaText is checked to be unchanged.
              VinaText starts with fresh application data, and the first start (which writes the default settings)
              always opens a file.
  App         one VinaText process: its windows, its commands (window messages to its own windows only), its editor
              (Scintilla messages with memory in its own process), its resource use. No input is simulated, the
              clipboard is never used, modal dialogs are closed with posted messages.
  Suite       the checks of one test file; results go to the console and, when VT_RESULTS names a file, to JSON.

A test refuses to start while another VinaText runs (the user's copy is never touched).
"""
import os, sys, json, time, shutil, tempfile, subprocess, re, datetime, glob
os.environ.setdefault('VINATEXT_RELEASE_CHECK_URL', 'off')   # no request to GitHub from the tests (tests/releasecheck: a mock server)
import ctypes as C
import ctypes.wintypes as W

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
B = os.path.abspath(os.environ.get('VT_BIN') or os.path.join(ROOT, 'bin', 'x64', 'Release'))
AD = os.path.join(B, 'AppData')
EXE = os.path.join(B, 'VinaText.exe')
REG = r'HKCU\Software\VinaText-Vinadevs'
USER_AD = os.path.join(os.environ.get('APPDATA', ''), 'VinaText')
ARTIFACTS = os.environ.get('VT_ARTIFACTS') or os.path.join(tempfile.gettempdir(), 'vinatext-release-tests')

u, k, g = C.windll.user32, C.windll.kernel32, C.windll.gdi32
H = C.c_void_p
try: u.SetProcessDpiAwarenessContext(C.c_void_p(-4))
except Exception: pass
for f in ('GetMenu', 'GetParent', 'GetDlgItem', 'GetAncestor', 'GetSubMenu', 'GetWindow'): getattr(u, f).restype = H
u.SendMessageW.restype = C.c_ssize_t
u.SendMessageW.argtypes = [H, W.UINT, C.c_size_t, C.c_ssize_t]
u.SendMessageTimeoutW.argtypes = [H, W.UINT, C.c_size_t, C.c_ssize_t, W.UINT, W.UINT, C.POINTER(C.c_ssize_t)]
u.PostMessageW.argtypes = [H, W.UINT, C.c_size_t, C.c_ssize_t]
u.GetMenuItemID.restype = W.UINT
k.OpenProcess.restype = H
k.VirtualAllocEx.restype = H; k.VirtualAllocEx.argtypes = [H, H, C.c_size_t, W.DWORD, W.DWORD]
k.VirtualFreeEx.argtypes = [H, H, C.c_size_t, W.DWORD]
k.WriteProcessMemory.argtypes = [H, H, C.c_char_p, C.c_size_t, H]
k.ReadProcessMemory.argtypes = [H, H, H, C.c_size_t, H]
k.CloseHandle.argtypes = [H]
CB = C.WINFUNCTYPE(C.c_bool, H, H)

WM_CLOSE, WM_COMMAND, WM_SETTEXT, WM_GETTEXT, WM_GETTEXTLENGTH, WM_NULL = 0x10, 0x111, 0x0C, 0x0D, 0x0E, 0
WM_COPYDATA, WM_MDIACTIVATE, WM_MDIGETACTIVE = 0x4A, 0x222, 0x229
TDM_CLICK_BUTTON = 0x400 + 102
IDOK, IDCANCEL, IDNO = 1, 2, 7
COPYDATA_OPEN_FILE = 0x56540001
# MFC standard commands
ID_FILE_NEW, ID_FILE_CLOSE, ID_FILE_SAVE, ID_APP_ABOUT = 0xE100, 0xE102, 0xE103, 0xE140
# Scintilla
SCI_GETLENGTH, SCI_GETTEXT, SCI_SETTEXT, SCI_APPENDTEXT, SCI_GETMODIFY = 2006, 2182, 2181, 2282, 2159
SCI_GETCODEPAGE, SCI_GETEOLMODE, SCI_GETLINECOUNT, SCI_UNDO, SCI_CANUNDO, SCI_GOTOPOS = 2137, 2030, 2154, 2176, 2174, 2025


def resource_ids():
    ids = {}
    text = open(os.path.join(ROOT, 'src', 'resource.h'), encoding='utf-8', errors='replace').read()
    for m in re.finditer(r'#define\s+(\w+)\s+(\d+)', text):
        ids[m.group(1)] = int(m.group(2))
    return ids
R = resource_ids()


# ---- small window helpers -------------------------------------------------------------------------------------

def cls(h): b = C.create_unicode_buffer(128); u.GetClassNameW(H(h), b, 128); return b.value
def txt(h):
    n = u.GetWindowTextLengthW(H(h)); b = C.create_unicode_buffer(n + 2); u.GetWindowTextW(H(h), b, n + 2); return b.value
def send(h, m, w=0, l=0, t=30000):
    r = C.c_ssize_t()
    ok = u.SendMessageTimeoutW(H(h), m, C.c_size_t(w).value, C.c_ssize_t(l).value, 2, t, C.byref(r))
    return r.value if ok else None
def post(h, m, w=0, l=0): u.PostMessageW(H(h), m, C.c_size_t(w).value, C.c_ssize_t(l).value)
def kids(h):
    r = []
    def f(c, l): r.append(c); return True
    u.EnumChildWindows(H(h), CB(f), None); return r
def visible(h): return bool(u.IsWindowVisible(H(h)))
def settext(h, s):
    b = C.create_unicode_buffer(s)            # WM_SETTEXT is copied across processes by the system
    return send(h, WM_SETTEXT, 0, C.cast(b, C.c_void_p).value)
def gettext(h):
    n = send(h, WM_GETTEXTLENGTH) or 0
    b = C.create_unicode_buffer(n + 2)
    send(h, WM_GETTEXT, n + 2, C.cast(b, C.c_void_p).value)
    return b.value


def wait(f, t=15, step=.15):
    end = time.time() + t
    while time.time() < end:
        v = f()
        if v: return v
        time.sleep(step)
    return f()


def vinatext_running():
    out = subprocess.run(['powershell', '-NoProfile', '-Command',
                          '(Get-Process VinaText,VinaTextCrashReporter -ErrorAction SilentlyContinue | Measure-Object).Count'],
                         capture_output=True, text=True).stdout.strip()
    return out != '0'


def tree_listing(path):
    if not os.path.isdir(path): return None
    r = []
    for d, ds, fs in os.walk(path):
        for f in fs:
            p = os.path.join(d, f)
            try: r.append((os.path.relpath(p, path), os.path.getsize(p), int(os.path.getmtime(p))))
            except OSError: pass
    return sorted(r)


# ---- results --------------------------------------------------------------------------------------------------

class Suite:
    """checks of one test file; JSON to VT_RESULTS (one file per test) when it is set"""
    def __init__(self, name, category):
        self.name, self.category = name, category
        self.items, self.metrics, self.t0 = [], {}, time.time()

    def check(self, name, ok, detail=''):
        self.items.append({'name': name, 'status': 'pass' if ok else 'fail', 'detail': str(detail)})
        print('%-4s %s %s' % ('ok' if ok else 'FAIL', name, detail), flush=True)
        return bool(ok)

    def skip(self, name, why):
        self.items.append({'name': name, 'status': 'skip', 'detail': why})
        print('skip %s (%s)' % (name, why), flush=True)

    def metric(self, name, value, unit=''):
        self.metrics[name] = {'value': value, 'unit': unit}
        print('     %s = %s %s' % (name, value, unit), flush=True)

    def failed(self): return [i for i in self.items if i['status'] == 'fail']

    def finish(self):
        passed = sum(i['status'] == 'pass' for i in self.items)
        print('%s: %d passed, %d failed, %d skipped (%.0f s)' % (self.name, passed, len(self.failed()),
              sum(i['status'] == 'skip' for i in self.items), time.time() - self.t0), flush=True)
        out = os.environ.get('VT_RESULTS')
        if out:
            json.dump({'name': self.name, 'category': self.category, 'items': self.items, 'metrics': self.metrics,
                       'seconds': round(time.time() - self.t0, 1)}, open(out, 'w', encoding='utf-8'), indent=1)
        sys.exit(1 if self.failed() else 0)


# ---- isolation ------------------------------------------------------------------------------------------------

def _pid_alive(pid):
    h = k.OpenProcess(0x1000, False, pid)          # PROCESS_QUERY_LIMITED_INFORMATION
    if not h: return False
    code = W.DWORD(); k.GetExitCodeProcess(H(h), C.byref(code)); k.CloseHandle(H(h))
    return code.value == 259                        # STILL_ACTIVE


def _remove_test_data(kept):
    """removes the test run's application data before the user's is put back. A program still holding a file in it
    (a WebView2 process left by a killed VinaText) would make the move nest the user's data inside: refuse instead."""
    for i in range(20):
        shutil.rmtree(AD, ignore_errors=True)
        if not os.path.exists(AD): return
        time.sleep(.5)
    raise SystemExit('the test data in %s could not be removed (is a WebView2 or VinaText process of the test still running?). '
                     'The user data is kept in %s: end that process and run the tests again to restore it' % (AD, kept))


def recover_interrupted():
    """A run that was killed (out of memory, closed window) could not put the user's data back. Its folder
    (%TEMP%\\vt-release-*, owner.pid of a process that has ended) still holds the backup. The oldest such backup is
    the user's real data: later runs only saved test data. It is put back, and the stale folders are removed."""
    stale = []
    for d in glob.glob(os.path.join(tempfile.gettempdir(), 'vt-release-*')):
        if not (os.path.exists(os.path.join(d, 'AppData.bak')) or os.path.exists(os.path.join(d, 'registry.reg'))): continue
        try: pid = int(open(os.path.join(d, 'owner.pid')).read())
        except Exception: pid = 0
        if pid and _pid_alive(pid): continue
        stale.append(d)
    if not stale: return
    if vinatext_running():
        raise SystemExit('an interrupted test run left the user data in %s; close VinaText and run the tests again to restore it' % stale)
    stale.sort(key=os.path.getmtime)
    real = stale[0]
    print('restoring the user data saved by an interrupted test run (%s)' % real)
    if os.path.isdir(os.path.join(real, 'AppData.bak')):
        _remove_test_data(os.path.join(real, 'AppData.bak'))
        shutil.move(os.path.join(real, 'AppData.bak'), AD)
    if os.path.exists(os.path.join(real, 'registry.reg')):
        subprocess.run(['reg', 'delete', REG, '/f'], capture_output=True)
        subprocess.run(['reg', 'import', os.path.join(real, 'registry.reg')], capture_output=True)
    for d in stale:
        shutil.rmtree(d, ignore_errors=True)


STARTED = []    # the VinaText processes of this run


class Isolation:
    """fresh application data and registry key for the run; everything is put back afterwards"""
    def __init__(self, settings=None, first_file=None):
        self.settings = dict(KeepPreviousEditorState=0, CrashShowWarning=0)
        self.settings.update(settings or {})
        self.first_file = first_file

    def __enter__(self):
        if vinatext_running():
            raise SystemExit('VinaText is running: the release tests do not start (close it first)')
        if not os.path.exists(EXE):
            raise SystemExit('not built: ' + EXE)
        recover_interrupted()
        self.work = tempfile.mkdtemp(prefix='vt-release-')
        open(os.path.join(self.work, 'owner.pid'), 'w').write(str(os.getpid()))
        self.fixtures = os.path.join(self.work, 'files')
        os.makedirs(self.fixtures)
        self.bak = os.path.join(self.work, 'AppData.bak')
        self.had_ad = os.path.isdir(AD)
        if self.had_ad:
            try:
                os.rename(AD, self.bak)          # same drive: one step
            except OSError:
                # another drive: copy, then remove. A failed copy leaves the user's data untouched (the half-made copy
                # is dropped, so that a later recovery cannot take it for the user's data); a failed removal keeps the
                # complete copy, which the next run restores.
                try:
                    shutil.copytree(AD, self.bak)
                except Exception:
                    shutil.rmtree(self.work, ignore_errors=True)
                    raise SystemExit('the application data could not be copied (a program holds a file in %s): nothing was changed' % AD)
                shutil.rmtree(AD, ignore_errors=True)
                if os.path.exists(AD):
                    raise SystemExit('the application data could not be set aside (a program holds a file in %s). Its copy is in %s: '
                                     'end that program and run the tests again to restore it' % (AD, self.bak))
        self.regbak = os.path.join(self.work, 'registry.reg')
        self.had_reg = subprocess.run(['reg', 'export', REG, self.regbak, '/y'], capture_output=True).returncode == 0
        subprocess.run(['reg', 'delete', REG, '/f'], capture_output=True)
        self.user_ad_before = tree_listing(USER_AD)
        os.makedirs(AD)
        self.reports = os.path.join(self.work, 'crash-reports')
        os.environ['VINATEXT_CRASH_REPORTS_DIR'] = self.reports
        # first start: default settings are written; then the test settings
        first = self.first_file or self.file('first.txt', 'first start\n')
        a = App([first]); time.sleep(3); a.close()
        self.reset_session()
        self.set_settings(**dict({'LogDirectory': os.path.join(self.work, 'logs')}, **self.settings))
        return self

    def file(self, name, content='', encoding='utf-8', newline='\n'):
        p = os.path.join(self.fixtures, name)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        if isinstance(content, bytes):
            open(p, 'wb').write(content)
        else:
            open(p, 'w', encoding=encoding, newline=newline).write(content)
        return p

    def reset_session(self):
        shutil.rmtree(os.path.join(AD, 'backup'), ignore_errors=True)   # no tab of an earlier start comes back

    def settings_path(self): return os.path.join(AD, 'vinatext-app-settings.json')

    def set_settings(self, **values):
        F = self.settings_path()
        doc = json.load(open(F, encoding='utf-8'))
        doc['VinaText Setting'].update({k_: str(v) for k_, v in values.items()})
        json.dump(doc, open(F, 'w', encoding='utf-8'), indent=4)

    def crash_reports(self):
        r = []
        for d, ds, fs in os.walk(self.reports):
            r += [os.path.join(d, f) for f in fs if f.endswith('.dmp')]
        return r

    def __exit__(self, *exc):
        os.environ.pop('VINATEXT_CRASH_REPORTS_DIR', None)
        dumps = self.crash_reports()
        if dumps:
            # kept for analysis (symbols: the .pdb files of the same build)
            keep = os.path.join(ARTIFACTS, 'crash-dumps')
            os.makedirs(keep, exist_ok=True)
            for d in dumps:
                shutil.copy(d, os.path.join(keep, datetime.datetime.now().strftime('%Y%m%d-%H%M%S-') + os.path.basename(d)))
            print('crash dumps kept in', keep)
        # a script that failed half-way leaves its VinaText open: it would keep the user's data from coming back
        for p in STARTED:
            if p.poll() is None:
                p.kill(); p.wait(10)
        for i in range(20):
            if not vinatext_running(): break
            time.sleep(.5)
        if self.had_ad:
            _remove_test_data(self.bak)
            shutil.move(self.bak, AD)
        else:
            shutil.rmtree(AD, ignore_errors=True)
        subprocess.run(['reg', 'delete', REG, '/f'], capture_output=True)
        if self.had_reg: subprocess.run(['reg', 'import', self.regbak], capture_output=True)
        self.user_ad_changed = tree_listing(USER_AD) != self.user_ad_before
        if self.user_ad_changed:
            print('WARNING: %s changed during the run' % USER_AD)
        shutil.rmtree(self.work, ignore_errors=True)
        return False


# ---- one VinaText process -------------------------------------------------------------------------------------

class PMC(C.Structure):
    _fields_ = [('cb', W.DWORD), ('PageFaultCount', W.DWORD), ('PeakWorkingSetSize', C.c_size_t), ('WorkingSetSize', C.c_size_t),
                ('QuotaPeakPagedPoolUsage', C.c_size_t), ('QuotaPagedPoolUsage', C.c_size_t), ('QuotaPeakNonPagedPoolUsage', C.c_size_t),
                ('QuotaNonPagedPoolUsage', C.c_size_t), ('PagefileUsage', C.c_size_t), ('PeakPagefileUsage', C.c_size_t),
                ('PrivateUsage', C.c_size_t)]


class App:
    def __init__(self, files, cwd=None, env=None, wait_main=60, exe=None, answer_startup=None):
        """answer_startup: a button ID; questions shown before the main window (a damaged settings file, a file that
        cannot be opened) are recorded in startup_dialogs and answered with it"""
        self.t_start = time.perf_counter()
        self.startup_dialogs = []
        self.p = subprocess.Popen([exe or EXE] + list(files), cwd=cwd or os.path.dirname(exe or EXE), env=env)
        STARTED.append(self.p)
        self.hp = k.OpenProcess(0x0008 | 0x0010 | 0x0020 | 0x0400 | 0x1000, False, self.p.pid)
        def started():
            mains = [h for h in self.tops() if u.GetMenu(H(h))]
            if not mains and answer_startup is not None:
                for h in self.dialogs():
                    if h not in [d for d, t_ in self.startup_dialogs]:
                        self.startup_dialogs.append((h, txt(h)))
                    post(h, TDM_CLICK_BUTTON, answer_startup)
            return mains
        m = wait(started, wait_main)
        self.main = m[0] if m else None
        self.t_window = time.perf_counter() - self.t_start
        self.exit_code = None

    # windows
    def tops(self, only_visible=True):
        r = []
        def f(h, l):
            d = W.DWORD(); u.GetWindowThreadProcessId(H(h), C.byref(d))
            if d.value == self.p.pid and (not only_visible or visible(h)): r.append(h)
            return True
        u.EnumWindows(CB(f), None)
        return r
    def titled(self, title): return [h for h in self.tops() if txt(h) == title]
    def dialogs(self, exclude=()): return [h for h in self.tops() if cls(h) == '#32770' and h not in exclude]
    def alive(self): return self.p.poll() is None
    def responsive(self, t=5000): return self.main is not None and send(self.main, WM_NULL, 0, 0, t) is not None
    def cmd(self, id_, wait_s=0.0):
        r = send(self.main, WM_COMMAND, id_)
        if wait_s: time.sleep(wait_s)
        return r
    def post_cmd(self, id_): post(self.main, WM_COMMAND, id_)

    def mdi(self):
        m = [c for c in kids(self.main) if cls(c) == 'MDIClient']
        return m[0] if m else None
    def frames(self):
        m = self.mdi()
        return [c for c in kids(m) if u.GetParent(H(c)) == m] if m else []
    def titles(self): return [txt(f) for f in self.frames()]
    def active_frame(self):
        m = self.mdi()
        return send(m, WM_MDIGETACTIVE) if m else None
    def activate(self, name):
        for f in self.frames():
            if txt(f).rstrip('*').strip().lower() == name.lower():
                send(self.mdi(), WM_MDIACTIVATE, f); time.sleep(.6); return f
        return None
    def wait_tabs(self, n, t=30): return wait(lambda: len(self.frames()) >= n, t)

    def open_files(self, paths):
        """what a second VinaText started with these files does: WM_COPYDATA to this window (copied by the system)"""
        class CDS(C.Structure): _fields_ = [('dwData', C.c_size_t), ('cbData', W.DWORD), ('lpData', C.c_void_p)]
        for p in paths:
            b = C.create_unicode_buffer(p)
            cds = CDS(COPYDATA_OPEN_FILE, C.sizeof(b), C.cast(b, C.c_void_p))
            send(self.main, WM_COPYDATA, 0, C.addressof(cds))

    # memory in VinaText for messages that carry pointers
    def alloc(self, n): return k.VirtualAllocEx(H(self.hp), None, n, 0x3000, 0x04)
    def free(self, p): k.VirtualFreeEx(H(self.hp), H(p), 0, 0x8000)
    def write(self, p, data): k.WriteProcessMemory(H(self.hp), H(p), data, len(data), None)
    def read(self, p, n):
        b = C.create_string_buffer(n); k.ReadProcessMemory(H(self.hp), H(p), C.cast(b, C.c_void_p), n, None); return b.raw

    # the editor of the active tab
    def editor(self, frame=None):
        f = frame or self.active_frame()
        if not f: return None
        eds = [c for c in kids(f) if cls(c) == 'Scintilla' and visible(c)]
        return eds[0] if eds else None
    def sci(self, msg, w=0, l=0, ed=None): return send(ed or self.editor(), msg, w, l)
    def get_text(self, ed=None):
        ed = ed or self.editor()
        n = send(ed, SCI_GETLENGTH) or 0
        mem = self.alloc(n + 1)
        try:
            send(ed, SCI_GETTEXT, n + 1, mem)
            return self.read(mem, n)
        finally:
            self.free(mem)
    def set_text(self, data, ed=None):
        """bytes in the editor's own encoding (UTF-8 for Unicode documents)"""
        ed = ed or self.editor()
        mem = self.alloc(len(data) + 1)
        try:
            self.write(mem, data + b'\0'); send(ed, SCI_SETTEXT, 0, mem)
        finally:
            self.free(mem)
    def append_text(self, data, ed=None):
        ed = ed or self.editor()
        mem = self.alloc(len(data) + 1)
        try:
            self.write(mem, data + b'\0'); send(ed, SCI_APPENDTEXT, len(data), mem)
        finally:
            self.free(mem)

    # resources
    def metrics(self):
        pmc = PMC(); pmc.cb = C.sizeof(pmc)
        C.windll.psapi.GetProcessMemoryInfo(H(self.hp), C.byref(pmc), pmc.cb)
        n = W.DWORD(); k.GetProcessHandleCount(H(self.hp), C.byref(n))
        return {'gdi': u.GetGuiResources(H(self.hp), 0), 'user': u.GetGuiResources(H(self.hp), 1), 'handles': n.value,
                'private_mb': round(pmc.PrivateUsage / 1048576, 1), 'working_set_mb': round(pmc.WorkingSetSize / 1048576, 1),
                'peak_working_set_mb': round(pmc.PeakWorkingSetSize / 1048576, 1)}

    def dismiss_boxes(self, button=IDNO):
        for h in self.dialogs():
            post(h, TDM_CLICK_BUTTON, button)

    def close(self, t=30):
        """closes VinaText; save questions are answered "Don't Save"; returns the exit code (None if it was killed)"""
        if self.main and self.alive():
            post(self.main, WM_CLOSE)
            end = time.time() + t
            last = time.time()
            while time.time() < end and self.alive():
                boxes = self.dialogs()
                self.dismiss_boxes(IDNO)
                # a close asked while a question was open is refused (VinaText brings the question forward): ask again
                if not boxes and time.time() - last > 3 and u.IsWindow(H(self.main)):
                    post(self.main, WM_CLOSE); last = time.time()
                time.sleep(.4)
        if self.alive():
            self.p.kill(); self.p.wait(); self.exit_code = None
        else:
            self.exit_code = self.p.returncode
        if self.hp: k.CloseHandle(H(self.hp)); self.hp = None
        return self.exit_code


def pe_info(path):
    """PE header facts: machine, subsystem version, DLL characteristics, imports"""
    import struct
    d = open(path, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3C)[0]
    machine = struct.unpack_from('<H', d, pe + 4)[0]
    opt = pe + 24
    magic = struct.unpack_from('<H', d, opt)[0]
    major_os, minor_os = struct.unpack_from('<HH', d, opt + 40)
    major_sub, minor_sub = struct.unpack_from('<HH', d, opt + 48)
    dllchar = struct.unpack_from('<H', d, opt + 70)[0]
    return {'machine': machine, 'pe32plus': magic == 0x20B, 'os': (major_os, minor_os), 'subsystem': (major_sub, minor_sub),
            'aslr': bool(dllchar & 0x40), 'high_entropy_va': bool(dllchar & 0x20), 'nx': bool(dllchar & 0x100),
            'cfg': bool(dllchar & 0x4000), 'no_seh': bool(dllchar & 0x400)}


def version_of(path):
    """FileVersion string of the version resource"""
    v = C.windll.version
    n = v.GetFileVersionInfoSizeW(path, None)
    if not n: return None
    b = C.create_string_buffer(n)
    v.GetFileVersionInfoW(path, 0, n, b)
    p, l = C.c_void_p(), W.UINT()
    out = {}
    if v.VerQueryValueW(b, '\\VarFileInfo\\Translation', C.byref(p), C.byref(l)) and l.value >= 4:
        lang, cp = C.cast(p, C.POINTER(W.WORD))[0], C.cast(p, C.POINTER(W.WORD))[1]
        for key in ('FileVersion', 'ProductVersion', 'FileDescription', 'LegalCopyright', 'ProductName'):
            if v.VerQueryValueW(b, '\\StringFileInfo\\%04x%04x\\%s' % (lang, cp, key), C.byref(p), C.byref(l)):
                out[key] = C.wstring_at(p, l.value).rstrip('\0')
    return out


def app_version():
    """the version the release is built as (VinaText.rc ProductVersion)"""
    m = re.search(r'VALUE "ProductVersion", "([\d.]+)"', open(os.path.join(ROOT, 'src', 'VinaText.rc'), encoding='utf-16' if
                  open(os.path.join(ROOT, 'src', 'VinaText.rc'), 'rb').read(2) in (b'\xff\xfe', b'\xfe\xff') else 'utf-8', errors='replace').read())
    return m.group(1) if m else '?'
