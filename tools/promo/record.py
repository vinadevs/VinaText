"""record.py: the screen recordings of the promotional video (real VinaText Release build, generated demo files).

Isolation (as tools/screenshots/capture.py): bin/x64/Release/AppData is moved aside and VinaText starts with empty
application data; HKCU\\Software\\VinaText-Vinadevs is exported, removed and imported back at the end (also on
errors). It refuses to start while another VinaText runs.

Control: window messages go only to the windows of the VinaText started here (commands, tab activation, dialog placement, Scintilla
scrolling, WM_CHAR to the editor, the PDF search box and the terminal). No input is simulated, the clipboard is not
used. Files are opened through VinaText's own command line hand-off.

Capture: ffmpeg gdigrab of the VinaText window's visible frame only (placed at the top left of the primary screen,
1920 x 1080 physical pixels, kept on top while recording, mouse pointer not drawn). Each clip is written to
<out>/<clip>.mp4 (H.264, 30 fps, near lossless) with a still <out>/<clip>.png and the times of its actions in
<out>/timeline.json. Keep hands off the mouse and keyboard while it runs (about 4 minutes).

usage: python tools/promo/record.py <demo folder> <out folder> [clip ...]
clips: overview code compare markdown pdf image media office archive prompt explorer settings languages themes (default: all)
       VT_CAPTURE=window records only the content of VinaText's windows, which may be covered by others (WindowRecorder)
       VT_BUILD=<folder> records the VinaText.exe of that folder instead of bin/x64/Release
       memory: no recording; measures the memory of VinaText with the demo files open (<out>/memory.json)
"""
import os, sys, json, time, shutil, tempfile, subprocess
import ctypes as C
import ctypes.wintypes as W

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'screenshots'))
import capture as K                                           # noqa: E402  (App, isolation helpers, resource ids)
T, u, H, R = K.T, K.u, K.H, K.R
if os.environ.get('VT_BUILD'):           # another build, for example a copy of the portable package of a release
    K.B = os.path.abspath(os.environ['VT_BUILD'])
    K.AD, K.EXE = os.path.join(K.B, 'AppData'), os.path.join(K.B, 'VinaText.exe')
    if not os.path.exists(K.EXE): raise SystemExit('no VinaText.exe in ' + K.B)
    os.makedirs(K.AD, exist_ok=True)

FFMPEG = shutil.which('ffmpeg')
FPS = 30
VW, VH = 1920, 1080                     # physical pixels of the recorded window (the video size)
X0, Y0 = 16, 16                         # its top left corner on the primary screen
WM_COMMAND, WM_CHAR, WM_CLOSE = 0x111, 0x102, 0x10
SCI_LINESCROLL, SCI_GOTOLINE, SCI_SETFIRSTVISIBLELINE, SCI_LINEEND, SCI_DOCUMENTSTART = 2168, 2024, 2613, 2314, 2316
LB_SETCURSEL, LB_FINDSTRINGEXACT, LBN_SELCHANGE = 0x186, 0x1A2, 1
IDC_NAV = 2001
CMD = dict(
    MINIMAP=R['ID_VIEW_MINIMAP'], FOLD_ALL=R['ID_DOCUMENT_COLLAPSE_BRACKETS'], UNFOLD_ALL=R['ID_DOCUMENT_EXPAND_BRACKETS'],
    COMPARE_NEXT=R['ID_COMPARE_NEXT'], COMPARE_UNIFIED=R['ID_COMPARE_UNIFIED'], COMPARE_SIDE=R['ID_COMPARE_SIDE_BY_SIDE'],
    COMPARE_CHARS=R['ID_COMPARE_INLINE_CHARS'], COMPARE_FIRST=R['ID_COMPARE_FIRST'],
    PDF_NEXT=R['ID_PDF_PAGING_INCREMENT'], PDF_PREV=R['ID_PDF_PAGING_DECREMENT'], PDF_ZOOM_IN=R['ID_PDF_ZOOM_INCREMENT'],
    PDF_FIT_WIDTH=R['ID_PDF_ZOOM_FIT_WIDTH'], PDF_FIT_PAGE=R['ID_PDF_ZOOM_FIT_PAGE'], PDF_FIND=R['ID_PDF_FIND_TEXT'],
    PDF_FIND_NEXT=R['ID_PDF_FIND_NEXT'], PDF_FIRST=R['ID_PDF_MINIMUM_DOCUMENT'],
    IMG_ZOOM_IN=R['ID_IMAGE_ZOOM_IN'], IMG_FIT=R['ID_IMAGE_ZOOM_FIT'], IMG_ROT_R=R['ID_IMAGE_RIGHT_ROTATE'],
    IMG_ROT_L=R['ID_IMAGE_LEFT_ROTATE'], IMG_CROP=R['ID_IMAGE_CROP'], IMG_ADJUST=R['ID_IMAGE_ADJUST'],
    IMG_RESIZE=R['ID_IMAGE_RESIZE'], IMG_CANCEL=R['ID_IMAGE_EDIT_CANCEL'],
    MEDIA_PLAY=R['ID_MEDIA_PLAY'], MEDIA_PAUSE=R['ID_MEDIA_PAUSE'], MEDIA_STOP=R['ID_MEDIA_STOP'],
    TERMINAL=R['ID_OPEN_NEW_CMD_TAB'], LOCATE=K.ID['LOCATE'], SET_ROOT=R['ID_TREEFILECTRL_SETROOTFOLDER'],
    MARKDOWN=K.ID['MARKDOWN_PREVIEW'], COMPARE_FILES=K.ID['COMPARE_FILES'], SETTINGS=K.ID['SETTINGS'],
    SEARCH_PANE=K.ID['SEARCH_PANE'])
ALL = ['overview', 'code', 'compare', 'markdown', 'pdf', 'image', 'media', 'office', 'archive', 'prompt', 'explorer', 'settings', 'languages', 'themes']
THEMES = [('vinatext-light', 0), ('tokyo-night', 1), ('nord', 1), ('solarized-light', 0), ('dracula', 1)]


u.WindowFromPoint.restype = H
u.GetAncestor.restype = H


def foreign_points(pid):
    """points of the recorded area where a window of another program is on top (none may be recorded)"""
    bad = []
    for y in range(Y0 + 8, Y0 + VH, 90):
        for x in range(X0 + 8, X0 + VW, 120):
            h = u.GetAncestor(u.WindowFromPoint(W.POINT(x, y)), 2)
            d = W.DWORD(); u.GetWindowThreadProcessId(H(h), C.byref(d))
            if d.value != pid: bad.append((x, y, T.cls(h)))
    return bad


class PrivacyStop(Exception): pass


class Recorder:
    """one ffmpeg per clip; the window's visible frame only. A guard checks the recorded area 5 times a second:
    when another program's window covers any part of it, the clip is stopped and deleted and the run ends."""
    def __init__(self, app, out):
        self.app, self.out, self.p, self.t0, self.marks, self.timeline = app, out, None, 0, [], {}
        self.violation = None

    def guard(self):
        import threading
        self.running = True
        def loop():
            while self.running:
                bad = foreign_points(self.app.p.pid)
                if bad:
                    self.violation = bad[:3]
                    try: self.p.kill()
                    except Exception: pass
                    return
                time.sleep(.2)
        self.thread = threading.Thread(target=loop, daemon=True); self.thread.start()

    def check(self):
        if self.violation:
            self.running = False
            try: self.p.kill(); self.p.wait(10)
            except Exception: pass
            for ext in ('.mp4', '.png'):
                f = os.path.join(self.out, self.name + ext)
                if os.path.exists(f): os.remove(f)
            raise PrivacyStop('another window covered the recorded area %s: clip %s deleted' % (self.violation, self.name))

    def start(self, name):
        self.name = name
        self.app.front(True)
        time.sleep(.4)
        bad = foreign_points(self.app.p.pid)
        if bad: raise PrivacyStop('another window covers the recorded area %s: nothing recorded' % bad[:3])
        path = os.path.join(self.out, name + '.mp4')
        self.p = subprocess.Popen([FFMPEG, '-y', '-loglevel', 'error', '-f', 'gdigrab', '-framerate', str(FPS), '-draw_mouse', '0',
                                   '-offset_x', str(X0), '-offset_y', str(Y0), '-video_size', '%dx%d' % (VW, VH), '-i', 'desktop',
                                   '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '12', '-pix_fmt', 'yuv420p', path],
                                  stdin=subprocess.PIPE)
        self.guard()
        time.sleep(1.0)                                   # ffmpeg is capturing (the first second is lead-in)
        self.t0 = time.time(); self.marks = []
        self.mark('start')

    def overlay(self, h): pass                              # the screen area shows dialogs already
    def overlay_end(self): pass
    def hold(self): pass
    def hold_end(self): pass

    def mark(self, what):
        self.check()
        self.marks.append([round(time.time() - self.t0 + 1.0, 2), what])     # +1 s: the lead-in captured before t0
        print('   %6.2f  %s' % (self.marks[-1][0], what))

    def still(self, name=None):
        from PIL import ImageGrab
        self.check()
        if foreign_points(self.app.p.pid): self.violation = ['still']; self.check()
        ImageGrab.grab(bbox=(X0, Y0, X0 + VW, Y0 + VH), all_screens=True).save(os.path.join(self.out, (name or self.name) + '.png'))

    def stop(self, tail=1.0):
        time.sleep(tail)
        self.mark('end')
        self.running = False
        self.thread.join(2)
        self.check()
        try: self.p.communicate(b'q', timeout=30)
        except subprocess.TimeoutExpired: self.p.kill()
        self.timeline[self.name] = self.marks
        json.dump(self.timeline, open(os.path.join(self.out, 'timeline.json'), 'w'), indent=1)
        self.app.front(False)


class WindowRecorder(Recorder):
    """VT_CAPTURE=window: records the content of VinaText's own windows (ffmpeg gfxcapture, Windows Graphics Capture).
    Other programs' windows are never part of the picture, so VinaText may be covered and is not kept on top. A dialog is
    a window of its own: overlay() records it beside the clip, and stop() puts it at its place."""
    def grab(self, h, path, w, n):
        # frames come only when the window changes: they are written at once with their times, and stop() holds the last
        # one to the end and makes 30 frames a second of them (a still window is a still picture)
        if os.path.exists(path): os.remove(path)
        p = subprocess.Popen([FFMPEG, '-y', '-loglevel', 'error', '-filter_complex',
                                 'gfxcapture=hwnd=%d:capture_cursor=0:capture_border=1:max_framerate=%d,hwdownload,format=bgra,scale=%d:%d,setsar=1,format=yuv420p' % (h, FPS, w, n),
                                 '-fps_mode', 'passthrough', '-c:v', 'libx264', '-preset', 'veryfast', '-tune', 'zerolatency', '-crf', '12', '-flush_packets', '1', '-muxdelay', '0', path],
                                stdin=subprocess.PIPE)
        K.wait(lambda: os.path.exists(path) and os.path.getsize(path) > 0, 15, .01)       # the first frame: time 0 of the recording
        return p

    def check(self): pass

    def path(self, part=''): return os.path.join(self.out, self.name + part)

    def start(self, name):
        self.name, self.stills, self.dialog, self.holds = name, [], None, []
        self.p = self.grab(self.app.main, self.path('-window.ts'), VW, VH)
        self.p0 = time.time()
        time.sleep(1.0)
        self.t0 = time.time(); self.marks = []
        self.mark('start')

    def overlay(self, h):
        e = W.RECT()
        C.windll.dwmapi.DwmGetWindowAttribute(H(h), 9, C.byref(e), C.sizeof(e))
        w, n = (e.right - e.left) // 2 * 2, (e.bottom - e.top) // 2 * 2
        p = self.grab(h, self.path('-dialog.ts'), w, n)
        self.dialog = [time.time() - self.p0, e.left - X0, e.top - Y0, p]

    def overlay_end(self):
        if self.dialog and len(self.dialog) == 4:
            self.dialog.append(time.time() - self.p0); self.finish(self.dialog[3])

    @staticmethod
    def finish(p):
        time.sleep(.3)
        try: p.stdin.write(b'q'); p.stdin.flush(); p.wait(2)
        except (subprocess.TimeoutExpired, OSError): p.kill(); p.wait()      # waits for a frame that will not come: all is written

    def hold(self):
        """a new tab is drawn in several steps: until hold_end() the clip keeps the last complete picture (the time still runs)"""
        self.holds.append([time.time() - self.p0])

    def hold_end(self):
        time.sleep(.5); self.holds[-1].append(time.time() - self.p0); time.sleep(.05)
        u.RedrawWindow(H(self.app.main), None, None, 0x0581)          # invalidate, all children, frame, now: one complete new frame

    def still(self, name=None): self.stills.append((name or self.name, time.time() - self.t0 + 0.95))

    def stop(self, tail=1.0):
        time.sleep(tail)
        self.mark('end')
        length = time.time() - self.p0
        self.overlay_end(); self.finish(self.p)
        cmd, parts = [FFMPEG, '-y', '-loglevel', 'error', '-i', self.path('-window.ts')], ['-window.ts']
        hold = 'setpts=PTS-STARTPTS,fps=%d,tpad=stop=-1:stop_mode=clone' % FPS
        main = "select='not(%s)',%s" % ('+'.join('between(t,%.3f,%.3f)' % tuple(h) for h in self.holds if len(h) == 2) or '0', hold)
        main = 'setpts=PTS-STARTPTS,' + main
        if self.dialog:
            t, x, y, _, t_end = self.dialog
            cmd += ['-i', self.path('-dialog.ts')]; parts.append('-dialog.ts')
            f = "[0:v]%s[a];[1:v]%s,setpts=PTS+%.3f/TB[b];[a][b]overlay=%d:%d:enable='between(t,%.3f,%.3f)'[v]" % (main, hold, t, x, y, t, t_end)
        else:
            f = '[0:v]%s[v]' % main
        subprocess.run(cmd + ['-filter_complex', f, '-map', '[v]', '-t', '%.3f' % length, '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '12',
                              '-pix_fmt', 'yuv420p', self.path('.mp4')], check=True)
        for part in parts: os.remove(self.path(part))
        for name, t in self.stills:
            subprocess.run([FFMPEG, '-y', '-loglevel', 'error', '-ss', '%.2f' % t, '-i', self.path('.mp4'), '-frames:v', '1', os.path.join(self.out, name + '.png')], check=True)
        self.timeline[self.name] = self.marks
        json.dump(self.timeline, open(os.path.join(self.out, 'timeline.json'), 'w'), indent=1)


class PromoApp(K.App):
    def own(self, h):
        d = W.DWORD(); u.GetWindowThreadProcessId(H(h), C.byref(d))
        return d.value == self.p.pid

    def front(self, on):
        u.SetWindowPos(H(self.main), H(-1 if on else -2), 0, 0, 0, 0, 0x13)

    def place_exact(self):
        """the visible frame (DWM extended frame bounds) becomes exactly VW x VH at X0, Y0"""
        u.ShowWindow(H(self.main), 9)
        for _ in range(3):
            w, e = W.RECT(), W.RECT()
            u.GetWindowRect(H(self.main), C.byref(w))
            C.windll.dwmapi.DwmGetWindowAttribute(H(self.main), 9, C.byref(e), C.sizeof(e))
            l, t = e.left - w.left, e.top - w.top
            r, b = w.right - e.right, w.bottom - e.bottom
            u.SetWindowPos(H(self.main), None, X0 - l, Y0 - t, VW + l + r, VH + t + b, 0x0014)
            time.sleep(.6)
        C.windll.dwmapi.DwmGetWindowAttribute(H(self.main), 9, C.byref(e), C.sizeof(e))
        got = (e.left, e.top, e.right - e.left, e.bottom - e.top)
        if got != (X0, Y0, VW, VH): raise SystemExit('the window could not be placed exactly: %s' % (got,))

    def cmd(self, id_, wait_s=0.0, post=False):
        (T.post if post else T.send)(self.main, WM_COMMAND, id_)
        if wait_s: time.sleep(wait_s)

    def active_frame(self): return T.send(self.mdi(), 0x229)
    def scintilla(self):
        f = self.active_frame()
        s = [c for c in T.kids(f) if T.cls(c) == 'Scintilla' and u.IsWindowVisible(H(c))] if f else []
        return s[0] if s else None

    def handoff(self, path, wait_s=2.5):
        """open a file the way Explorer or a shortcut would: VinaText.exe <file> passes it to this instance"""
        subprocess.Popen([K.EXE, path], cwd=K.B).wait(30)
        time.sleep(wait_s)

    def type_chars(self, h, text, delay=.055):
        for ch in text:
            T.post(h, WM_CHAR, ord(ch)); time.sleep(delay)


def scroll(app, lines, step=1, delay=.045):
    s = app.scintilla()
    if not s: return
    for _ in range(abs(lines) // step):
        T.send(s, SCI_LINESCROLL, 0, step if lines > 0 else -step); time.sleep(delay)


def child_by_id(app, root, ctrl_id, cls=None):
    for c in T.kids(root):
        if u.GetDlgCtrlID(H(c)) == ctrl_id and (cls is None or T.cls(c) == cls) and u.IsWindowVisible(H(c)): return c
    return None


# ---------------------------------------------------------------- clips

def clip_overview(app, rec, demo):
    app.activate('main.cpp')
    rec.start('overview')
    for tab, hold in [('station.py', 1.8), ('config.json', 1.6), ('README.md', 1.6), ('manual.pdf', 2.0), ('sunset.png', 2.0), ('main.cpp', 2.0)]:
        app.activate(tab); rec.mark('tab ' + tab); time.sleep(hold - 1.2 if hold > 1.2 else 0)
    rec.still('overview')
    rec.stop()


def clip_code(app, rec, demo):
    app.activate('main.cpp')
    s = app.scintilla()
    T.send(s, SCI_SETFIRSTVISIBLELINE, 0)
    rec.start('code')
    time.sleep(1.2)
    rec.mark('scroll down'); scroll(app, 34)
    time.sleep(.8)
    rec.mark('scroll up'); scroll(app, -34)
    time.sleep(.6)
    rec.mark('fold all'); app.cmd(CMD['FOLD_ALL'], 2.2)
    rec.mark('unfold all'); app.cmd(CMD['UNFOLD_ALL'], 1.2)
    # type a comment after the logger line: the editor shows the change at once (the file is never saved)
    src = open(os.path.join(demo, 'src', 'main.cpp'), encoding='utf-8').read().splitlines()
    line = next(i for i, l in enumerate(src) if 'station::Logger logger(' in l)
    T.send(s, SCI_GOTOLINE, line); time.sleep(.3)
    T.send(s, SCI_LINEEND); time.sleep(.3)
    rec.mark('type'); app.type_chars(s, '  // one reading per minute')
    time.sleep(1.0)
    rec.still('code-editor')
    # search the folder
    rec.mark('search')
    find_btn = lambda: [c for c in T.kids(app.main) if u.GetDlgCtrlID(H(c)) == R['ID_EDITOR_SEARCH_ALL'] and T.txt(c) == 'Search All' and u.IsWindowVisible(H(c))]
    btn = find_btn()
    if not btn:
        app.cmd(CMD['SEARCH_PANE']); btn = K.wait(find_btn, 5)
    if btn:
        fd = u.GetParent(H(btn[0]))
        ctl = lambda n: u.GetDlgItem(H(fd), R[n])
        combo_edit = [c for c in T.kids(ctl('ID_EDITOR_SEARCH_COMBO')) if T.cls(c) == 'Edit']
        K.settext(ctl('ID_EDITOR_SEARCH_COMBO'), '')
        if combo_edit: app.type_chars(combo_edit[0], 'temperature', .07)
        else: K.settext(ctl('ID_EDITOR_SEARCH_COMBO'), 'temperature')
        b = C.create_unicode_buffer('Specific Path')
        u.SendMessageW.argtypes = [H, W.UINT, C.c_size_t, C.c_ssize_t]
        u.SendMessageW(H(ctl('ID_EDITOR_SEARCH_SCOPE_COMBO')), 0x14D, C.c_size_t(-1).value, C.cast(b, C.c_void_p).value)
        T.send(fd, WM_COMMAND, (1 << 16) | R['ID_EDITOR_SEARCH_SCOPE_COMBO'], ctl('ID_EDITOR_SEARCH_SCOPE_COMBO'))
        K.settext(ctl('ID_EDITOR_SEARCH_PATH_SPECIFIC_EDIT'), demo)
        K.settext(ctl('ID_EDITOR_SEARCH_FILE_FILTER_EDIT'), '*.*')
        time.sleep(.5)
        T.post(fd, WM_COMMAND, R['ID_EDITOR_SEARCH_ALL'], btn[0])
        rec.mark('search all')
        time.sleep(3.0)
        rec.still('search')
    rec.stop(1.0)


def clip_compare(app, rec, demo):
    T.post(app.main, WM_COMMAND, CMD['COMPARE_FILES'])
    dlg = K.wait(lambda: app.titled('Compare Files'), 10)
    if not dlg: print('   no Compare Files window'); return
    d = dlg[0]
    K.settext(u.GetDlgItem(H(d), R['IDC_COMPARE_ORIGINAL']), os.path.join(demo, 'src', 'main_v1.cpp'))
    K.settext(u.GetDlgItem(H(d), R['IDC_COMPARE_MODIFIED']), os.path.join(demo, 'src', 'main.cpp'))
    T.post(d, WM_COMMAND, 1)
    time.sleep(3.5)
    app.cmd(CMD['COMPARE_FIRST'], .5)
    rec.start('compare')
    time.sleep(1.5)
    for i in range(3):
        rec.mark('next difference'); app.cmd(CMD['COMPARE_NEXT'], 1.6)
    rec.still('compare-side-by-side')
    rec.mark('unified'); app.cmd(CMD['COMPARE_UNIFIED'], 3.0)
    rec.still('compare-unified')
    rec.mark('side by side'); app.cmd(CMD['COMPARE_SIDE'], 2.0)
    rec.stop()


def clip_markdown(app, rec, demo):
    app.activate('README.md')
    s = app.scintilla()
    if s: T.send(s, SCI_SETFIRSTVISIBLELINE, 0)
    rec.start('markdown')
    time.sleep(1.5)
    rec.mark('scroll source'); scroll(app, 12, 1, .08); time.sleep(.5); scroll(app, -12, 1, .05)
    rec.mark('open preview'); app.cmd(CMD['MARKDOWN'], 0)
    time.sleep(5.0)
    rec.still('markdown-preview')
    rec.stop(1.0)


def clip_pdf(app, rec, demo):
    app.activate('manual.pdf')
    app.cmd(CMD['PDF_FIT_PAGE'], .5); app.cmd(CMD['PDF_FIRST'], .8)
    rec.start('pdf')
    time.sleep(1.2)
    for i in range(2):
        rec.mark('next page'); app.cmd(CMD['PDF_NEXT'], 1.4)
    rec.mark('first page'); app.cmd(CMD['PDF_FIRST'], 1.0)
    rec.mark('fit width'); app.cmd(CMD['PDF_FIT_WIDTH'], 1.6)
    rec.mark('zoom in'); app.cmd(CMD['PDF_ZOOM_IN'], 1.2)
    rec.mark('fit page'); app.cmd(CMD['PDF_FIT_PAGE'], 1.2)
    rec.mark('find'); app.cmd(CMD['PDF_FIND'], .8)
    f = app.active_frame()
    edit = None
    for c in T.kids(f):
        if T.cls(c) == 'Edit' and u.GetDlgCtrlID(H(c)) == 101 and u.IsWindowVisible(H(c)): edit = c
    if edit:
        app.type_chars(edit, 'calibration', .09)
        time.sleep(1.8)
        rec.mark('find next'); app.cmd(CMD['PDF_FIND_NEXT'], 1.6)
        rec.still('pdf-search')
    else:
        print('   no PDF search box')
    rec.stop()


def clip_image(app, rec, demo):
    app.activate('sunset.png')
    app.cmd(CMD['IMG_FIT'], .6)
    rec.start('image')
    time.sleep(1.2)
    for i in range(2):
        rec.mark('zoom in'); app.cmd(CMD['IMG_ZOOM_IN'], .9)
    rec.mark('fit'); app.cmd(CMD['IMG_FIT'], 1.0)
    rec.mark('rotate right'); app.cmd(CMD['IMG_ROT_R'], 1.3)
    rec.mark('rotate left'); app.cmd(CMD['IMG_ROT_L'], 1.2)
    rec.mark('crop'); app.cmd(CMD['IMG_CROP'], 2.6)
    rec.still('image-crop')
    rec.mark('cancel'); app.cmd(CMD['IMG_CANCEL'], .8)
    rec.mark('adjust'); app.cmd(CMD['IMG_ADJUST'], 2.8)
    rec.still('image-adjust')
    rec.mark('cancel'); app.cmd(CMD['IMG_CANCEL'], .8)
    rec.mark('resize'); app.cmd(CMD['IMG_RESIZE'], 0, post=True)
    dlg = K.wait(lambda: [h for h in app.tops() if h != app.main and T.cls(h) == '#32770'], 6)
    time.sleep(2.4)
    if dlg:
        rec.still('image-resize')
        T.post(dlg[0], WM_COMMAND, 2)                     # Cancel: the picture is not changed
        K.wait(lambda: not [h for h in app.tops() if h == dlg[0]], 5)
    rec.stop(1.0)


def clip_media(app, rec, demo):
    app.handoff(os.path.join(demo, 'media', 'garden-chimes.wav'), 3)
    app.cmd(CMD['MEDIA_STOP'], .3)
    rec.start('media')
    time.sleep(1.0)
    rec.mark('play audio'); app.cmd(CMD['MEDIA_PLAY'], 3.5)
    rec.still('audio-player')
    app.cmd(CMD['MEDIA_PAUSE'], .2)
    rec.mark('open video'); app.handoff(os.path.join(demo, 'media', 'garden-timelapse.mp4'), 0)
    rec.mark('play video'); app.cmd(CMD['MEDIA_PLAY'], 5.0)
    rec.still('video-player')
    rec.stop(.5)
    app.cmd(CMD['MEDIA_PAUSE'], .2)


# version 2.1: the Office and archive viewers (read-only). Their views answer the test queries of tests/office and
# tests/archive (registered messages, also in the Release build): select a range or a row, show a sheet, run a command.
Q_OFFICE = u.RegisterWindowMessageW('VinaText.Test.Office')
Q_ARCHIVE = u.RegisterWindowMessageW('VinaText.Test.Archive')


def fnv(text):
    """the name hash of the archive view's test queries"""
    h = 2166136261
    data = text.encode('utf-16-le')
    for i in range(0, len(data), 2):
        h ^= data[i] | (data[i + 1] << 8); h = (h * 16777619) & 0xFFFFFFFF
    return h


def view_of(app, query, magic, t=10):
    def find():
        f = app.active_frame()
        for c in T.kids(f) if f else []:
            if T.send(c, query, 0, 0, 3000) == magic: return c
    return K.wait(find, t)


def clip_office(app, rec, demo):
    office = os.path.join(demo, 'office')
    app.activate('main.cpp')
    rec.start('office')
    time.sleep(.8)
    rec.mark('open word'); rec.hold(); app.handoff(os.path.join(office, 'november-report.docx'), 0)
    v = view_of(app, Q_OFFICE, 0x0FF1CE)
    if v: K.wait(lambda: T.send(v, Q_OFFICE, 1) & 0x100, 15)
    rec.hold_end(); time.sleep(2.2)
    rec.still('office-word')
    rec.mark('open excel'); rec.hold(); app.handoff(os.path.join(office, 'readings.xlsx'), 0)
    v = view_of(app, Q_OFFICE, 0x0FF1CE)
    if v:
        K.wait(lambda: (T.send(v, Q_OFFICE, 17) or 0) > 0, 15); rec.hold_end(); time.sleep(.9)
        rec.mark('select'); T.send(v, Q_OFFICE, 26, 1 | (1 << 20) | (12 << 34) | (1 << 54)); time.sleep(1.8)
        rec.mark('summary sheet'); T.send(v, Q_OFFICE, 25, 1); time.sleep(.8)
        T.send(v, Q_OFFICE, 26, 1 | (1 << 20) | (1 << 34) | (1 << 54)); time.sleep(2.0)
        rec.still('office-excel')
    rec.mark('open powerpoint'); rec.hold(); app.handoff(os.path.join(office, 'november-review.pptx'), 0)
    v = view_of(app, Q_OFFICE, 0x0FF1CE)
    if v:
        K.wait(lambda: T.send(v, Q_OFFICE, 14) & 1, 15); rec.hold_end(); time.sleep(1.2)
        for i in range(2):
            rec.mark('next slide'); T.send(v, Q_OFFICE, 20, R['ID_OFFICE_SLIDE_NEXT']); time.sleep(1.9)
        rec.still('office-powerpoint')
    else:
        print('   no Office view')
    rec.stop(.6)


def clip_archive(app, rec, demo):
    app.activate('main.cpp')
    rec.start('archive')
    time.sleep(.8)
    rec.mark('open archive'); rec.hold(); app.handoff(os.path.join(demo, 'weather-station-backup.zip'), 0)
    v = view_of(app, Q_ARCHIVE, 0xA2C41E)
    if not v: print('   no archive view'); rec.stop(); return
    q = lambda w, l=0: T.send(v, Q_ARCHIVE, w, l, 20000)
    K.wait(lambda: q(1) & 0xF == 1, 20)
    def row(name):
        h = fnv(name)
        for i in range(q(2) or 0):
            if (q(7, i) or 0) & 0xFFFFFFFF == h: return i
        return -1
    def select(name):
        i = row(name); return i >= 0 and q(8, i) == 1
    def enter(name):
        if select(name): time.sleep(.5); q(9, R['ID_ARCHIVE_OPEN']); K.wait(lambda: (q(6) or 0) & 0xFFFFFFFF != 0, 5)
    rec.hold_end(); time.sleep(1.0)
    rec.mark('folder'); enter('WeatherStation'); time.sleep(1.2)
    enter('src'); time.sleep(.8)
    rec.mark('preview text'); select('main.cpp'); time.sleep(2.4)
    rec.still('archive-preview')
    q(9, R['ID_ARCHIVE_PARENT']); time.sleep(.8)
    enter('images'); time.sleep(.6)
    rec.mark('preview picture'); select('sunset.png'); time.sleep(2.4)
    q(9, R['ID_ARCHIVE_PARENT']); time.sleep(.6)
    enter('office'); time.sleep(.6)
    rec.mark('open inside'); select('readings.xlsx'); time.sleep(.6); rec.hold(); q(9, R['ID_ARCHIVE_OPEN'])
    time.sleep(.4); rec.hold_end(); time.sleep(2.4)
    rec.still('archive-office')
    rec.stop(.6)


Q_PROMPT = u.RegisterWindowMessageW('VinaText.Test.Prompt')
Q_LIBRARY = u.RegisterWindowMessageW('VinaText.Test.PromptLibrary')


def clip_prompt(app, rec, demo):
    """AI Prompt Studio: template, form, a file as context, the finished prompt"""
    k = C.windll.kernel32
    k.GlobalAddAtomW.restype = W.ATOM
    def atom(h, query, s):
        a = k.GlobalAddAtomW(s)
        try: return T.send(h, Q_PROMPT, query, a)
        finally: k.GlobalDeleteAtom(a)
    app.activate('main.cpp')
    rec.start('prompt')
    time.sleep(.8)
    rec.mark('library'); app.cmd(R['ID_PROMPT_LIBRARY'], 0, post=True)
    dlg = K.wait(lambda: [h for h in app.tops() if h != app.main and T.cls(h) == '#32770'], 10)
    if not dlg: print('   no template library'); rec.stop(); return
    d = dlg[0]
    r = T.rect(d); w, n = r[2] - r[0], r[3] - r[1]                      # centered in the recorded area
    u.SetWindowPos(H(d), None, X0 + max(0, (VW - w) // 2), Y0 + max(0, (VH - n) // 2), 0, 0, 0x0015); time.sleep(.2)
    rec.overlay(d)
    q = lambda w, l=0: T.send(d, Q_LIBRARY, w, l, 10000) or 0
    K.wait(lambda: q(1) > 4, 10); time.sleep(1.4)
    rec.mark('category'); q(3, 4); time.sleep(1.0)                       # Software Engineering
    preview = u.GetDlgItem(H(d), R['IDC_PROMPT_LIB_PREVIEW'])
    def text(h):
        b = C.create_unicode_buffer(64); u.SendMessageW.argtypes = [H, W.UINT, C.c_size_t, C.c_ssize_t]
        u.SendMessageW(H(h), 0x0D, 64, C.cast(b, C.c_void_p).value); return b.value
    for i in range(10):
        q(4, i); time.sleep(.2)
        if text(preview).startswith('Code Review'): break
    rec.mark('template'); time.sleep(1.8)
    rec.still('prompt-library'); time.sleep(.4); rec.overlay_end()
    rec.hold(); T.post(d, WM_COMMAND, 1)
    view = view_of(app, Q_PROMPT, 0xA2C430)
    if not view: print('   no prompt tab'); rec.stop(); return
    ready = lambda: K.wait(lambda: not T.send(view, Q_PROMPT, 1) & 1, 10)
    ready(); T.send(view, Q_PROMPT, 11, 3)                              # the section with the fields of the template
    ready(); rec.hold_end()
    time.sleep(1.2)
    rec.mark('fill in'); atom(view, 21, 'intent'); time.sleep(.3)
    app.type_chars(atom(view, 12, 'intent'), 'Logs one reading per minute', .05); ready(); time.sleep(.4)
    code = [l for l in open(os.path.join(demo, 'src', 'main.cpp'), encoding='utf-8').read().splitlines()]
    i = next(i for i, l in enumerate(code) if 'void Add(' in l)
    b = C.create_unicode_buffer('\r\n'.join(l[8:] for l in code[i:i + 5])); u.SendMessageW.argtypes = [H, W.UINT, C.c_size_t, C.c_ssize_t]
    rec.mark('code'); u.SendMessageW(H(atom(view, 12, 'code')), 0xC2, 1, C.cast(b, C.c_void_p).value); ready(); time.sleep(1.2)
    rec.mark('add file'); atom(view, 13, os.path.join(demo, 'src', 'main.cpp')); ready(); time.sleep(2.4)
    T.send(view, Q_PROMPT, 11, 3); ready(); time.sleep(1.2)
    rec.still('prompt-studio')
    rec.mark('json'); T.send(view, Q_PROMPT, 9, R['ID_PROMPT_FORMAT_JSON']); ready(); time.sleep(2.2)
    rec.mark('markdown'); T.send(view, Q_PROMPT, 9, R['ID_PROMPT_FORMAT_MARKDOWN']); ready(); time.sleep(1.4)
    rec.stop(.6)


def process_memory(pid):
    """working set and private bytes of VinaText and every process it started (WebView2 of the Markdown preview and the
    Word view, the terminal's console host...), in bytes"""
    ps = ('$all = Get-CimInstance Win32_Process | Select-Object ProcessId,ParentProcessId,Name,WorkingSetSize,PrivatePageCount;'
          '$ids = @(%d); do { $n = $ids.Count; $ids = @($all | Where-Object { $ids -contains $_.ProcessId -or $ids -contains $_.ParentProcessId } | '
          'ForEach-Object ProcessId | Sort-Object -Unique) } while ($ids.Count -ne $n);'
          '$all | Where-Object { $ids -contains $_.ProcessId } | ConvertTo-Json' % pid)
    rows = json.loads(subprocess.run(['powershell', '-NoProfile', '-Command', ps], capture_output=True, text=True).stdout or '[]')
    rows = rows if isinstance(rows, list) else [rows]
    return [dict(name=r['Name'], pid=r['ProcessId'], working_set=int(r['WorkingSetSize']), private=int(r['PrivatePageCount'])) for r in rows]


def clip_memory(app, rec, demo):
    """not a recording: the memory of this VinaText with the demo workspace open (version 2.1 viewers included)"""
    # VT_MEMORY=basic: the everyday files only (code, text, Markdown source, JSON, PDF, picture); default: also Office and ZIP
    extra = ['notes.txt'] if os.environ.get('VT_MEMORY') == 'basic' else \
        ['office\\november-report.docx', 'office\\readings.xlsx', 'office\\november-review.pptx', 'weather-station-backup.zip', 'notes.txt']
    for f in extra:
        app.handoff(os.path.join(demo, f), 2.5)
    app.activate('main.cpp')
    time.sleep(15)                                    # loading, thumbnails and previews have settled
    tabs = [T.txt(f) for f in app.frames()]
    procs = process_memory(app.p.pid)
    main_p = [p for p in procs if p['pid'] == app.p.pid]
    res = dict(when=time.strftime('%Y-%m-%d %H:%M'), exe=K.EXE, tabs=tabs, processes=procs,
               vinatext_working_set_mb=round(main_p[0]['working_set'] / 2**20, 1) if main_p else None,
               vinatext_private_mb=round(main_p[0]['private'] / 2**20, 1) if main_p else None,
               total_working_set_mb=round(sum(p['working_set'] for p in procs) / 2**20, 1),
               total_private_mb=round(sum(p['private'] for p in procs) / 2**20, 1))
    res['set'] = os.environ.get('VT_MEMORY', 'all')
    json.dump(res, open(os.path.join(rec.out, 'memory-%s.json' % res['set']), 'w'), indent=1)
    print('   memory: %d tabs, VinaText %.0f MB, with its child processes %.0f MB (working set)'
          % (len(tabs), res['vinatext_working_set_mb'] or 0, res['total_working_set_mb']))


def clip_explorer(app, rec, demo):
    app.activate('README.md')
    rec.start('explorer')
    time.sleep(1.0)
    for tab in ('main.cpp', 'station.py', 'sunset.png', 'README.md'):
        app.activate(tab); app.cmd(CMD['LOCATE'], 0); rec.mark('locate ' + tab); time.sleep(.6)
    rec.mark('open notes.txt'); app.handoff(os.path.join(demo, 'notes.txt'), 1.5)
    app.activate('README.md')
    rec.mark('terminal 1'); rec.hold(); app.cmd(CMD['TERMINAL'], 0, post=True)
    time.sleep(1.2); rec.hold_end(); time.sleep(1.2)
    t1 = find_terminal(app)
    if t1:
        rec.mark('dir'); app.type_chars(t1, 'dir /b\r', .09); time.sleep(1.6)
        rec.mark('type config.json'); app.type_chars(t1, 'type config.json\r', .07); time.sleep(2.0)
        rec.still('terminal')
        rec.mark('terminal 2'); rec.hold(); app.cmd(CMD['TERMINAL'], 0, post=True); time.sleep(1.2); rec.hold_end(); time.sleep(1.2)
        t2 = find_terminal(app)
        if t2 and t2 != t1:
            rec.mark('dir src'); app.type_chars(t2, 'dir /b src\r', .08); time.sleep(2.2)
    else:
        print('   no terminal control')
    rec.stop(1.0)


def find_terminal(app):
    f = app.active_frame()
    if not f: return None
    for c in T.kids(f):
        if u.IsWindowVisible(H(c)) and T.cls(c) not in ('Scintilla', 'Edit', 'Button', 'Static', 'msctls_statusbar32', 'ScrollBar'):
            # the terminal control is the largest visible child window of the terminal tab that takes characters
            r = T.rect(c)
            if (r[2] - r[0]) > 600 and (r[3] - r[1]) > 300 and not T.kids(c): return c
    return None


def clip_settings(app, rec, demo):
    app.activate('main.cpp')
    T.post(app.main, WM_COMMAND, CMD['SETTINGS'])
    dlg = K.wait(lambda: app.titled('Settings Center'), 10)
    if not dlg: print('   no Settings Center'); return
    d = dlg[0]
    r = T.rect(d)                                         # inside the recorded area, centered
    w, h = r[2] - r[0], r[3] - r[1]
    u.SetWindowPos(H(d), None, X0 + max(0, (VW - w) // 2), Y0 + max(0, (VH - h) // 2), 0, 0, 0x0015)
    time.sleep(1.5)
    rec.start('settings')
    rec.overlay(d)
    nav = u.GetDlgItem(H(d), IDC_NAV)
    time.sleep(1.2)
    for cat in ('Appearance', 'Text Editor', 'Viewers and Tools', 'Office Viewer'):
        b = C.create_unicode_buffer(cat)
        u.SendMessageW.argtypes = [H, W.UINT, C.c_size_t, C.c_ssize_t]
        i = u.SendMessageW(H(nav), LB_FINDSTRINGEXACT, C.c_size_t(-1).value, C.cast(b, C.c_void_p).value)
        if i >= 0:
            T.send(nav, LB_SETCURSEL, i)
            T.send(d, WM_COMMAND, (LBN_SELCHANGE << 16) | IDC_NAV, nav)
            rec.mark('category ' + cat); time.sleep(2.0)
            if cat == 'Appearance': rec.still('settings-appearance')
    rec.stop(.5)
    T.post(d, WM_COMMAND, 2)
    K.wait(lambda: not app.titled('Settings Center'), 10)


LANGUAGES = ['en-US', 'vi-VN', 'zh-CN', 'ja-JP', 'ko-KR', 'es-ES', 'fr-FR', 'de-DE', 'ru-RU']      # the order of the list


def clip_languages(app, rec, demo):
    """Settings Center > Language: the window, its menus and the settings change at once; the documents stay open"""
    app.activate('main.cpp')
    before = [h for h in app.tops() if h != app.main]
    T.post(app.main, WM_COMMAND, CMD['SETTINGS'])
    dlg = K.wait(lambda: [h for h in app.tops() if h != app.main and h not in before and T.cls(h) == '#32770'], 10)
    if not dlg: print('   no Settings Center'); return
    d = dlg[0]; r = T.rect(d); w, h = r[2] - r[0], r[3] - r[1]
    h = min(h, VH - 190)
    u.SetWindowPos(H(d), None, X0 + VW - w - 60, Y0 + VH - h - 60, w, h, 0x0014)          # the menu bar and the toolbar stay visible above it
    nav = u.GetDlgItem(H(d), IDC_NAV)
    T.send(nav, LB_SETCURSEL, 1); T.send(d, WM_COMMAND, (LBN_SELCHANGE << 16) | IDC_NAV, nav); time.sleep(1.2)
    def choose(tag):
        combo = [c for c in T.kids(d) if T.cls(c) == 'ComboBox' and u.IsWindowVisible(H(c))][0]
        T.send(combo, 0x14E, LANGUAGES.index(tag))                        # CB_SETCURSEL, then CBN_SELCHANGE
        T.send(u.GetParent(H(combo)), WM_COMMAND, (1 << 16) | u.GetDlgCtrlID(H(combo)), combo)
    rec.start('languages')
    rec.overlay(d); time.sleep(1.4)
    for tag in ('vi-VN', 'ja-JP', 'de-DE', 'es-ES'):
        choose(tag); time.sleep(.5)
        T.send(d, WM_COMMAND, 2005, 0, 30000)                             # Apply
        rec.mark('language ' + tag); time.sleep(2.0)
        if tag == 'ja-JP': rec.still('languages')
    rec.stop(.4)
    choose('en-US'); T.send(d, WM_COMMAND, 2005, 0, 30000); time.sleep(1)
    T.post(d, WM_COMMAND, 2); K.wait(lambda: not u.IsWindow(H(d)), 10)


def theme_clip(app, rec, demo, name):
    app.activate('main.cpp')
    rec.start('theme-' + name)
    time.sleep(2.5)
    rec.still('theme-' + name)
    rec.stop(.5)


CLIPS = dict(overview=clip_overview, code=clip_code, compare=clip_compare, markdown=clip_markdown, pdf=clip_pdf,
             image=clip_image, media=clip_media, office=clip_office, archive=clip_archive, prompt=clip_prompt, memory=clip_memory, explorer=clip_explorer, settings=clip_settings, languages=clip_languages)


def session(demo, out, clips, theme, mode, rec_timeline):
    files = [os.path.join(demo, p) for p in ('README.md', 'src\\station.py', 'config.json', 'docs\\manual.pdf', 'images\\sunset.png',
                                            'src\\sensor.h', 'src\\main.cpp')]
    subprocess.run(['reg', 'delete', r'HKCU\Software\VinaText-Vinadevs', '/f'], capture_output=True)
    shutil.rmtree(os.path.join(K.AD, 'backup'), ignore_errors=True)
    K.settings_file(ThemeMode=mode, **({'DarkTheme': theme} if mode == 1 else {'LightTheme': theme}))
    app = PromoApp(files)
    K.CURRENT_APP = None
    rec = (WindowRecorder if os.environ.get('VT_CAPTURE') == 'window' else Recorder)(app, out); rec.timeline = rec_timeline
    try:
        if not app.main: raise SystemExit('VinaText did not start')
        time.sleep(3)
        app.place_exact()
        app.activate('README.md')
        app.cmd(CMD['LOCATE'], 1.5)
        tree = app.explorer_tree()
        if tree: T.send(tree, WM_COMMAND, CMD['SET_ROOT']); time.sleep(1.5)
        if clips == ['theme']:
            theme_clip(app, rec, demo, theme)
        for c in clips:
            if c in CLIPS:
                print('== clip', c); CLIPS[c](app, rec, demo)
    finally:
        app.front(False)
        app.close()
    return rec.timeline


def main():
    demo, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    clips = sys.argv[3:] or ALL
    if not FFMPEG and clips != ['memory']: raise SystemExit('ffmpeg is needed (winget install Gyan.FFmpeg)')
    if subprocess.run(['powershell', '-NoProfile', '-Command', '(Get-Process VinaText -ErrorAction SilentlyContinue | Measure-Object).Count'],
                      capture_output=True, text=True).stdout.strip() != '0':
        raise SystemExit('another VinaText is running: not started')
    os.makedirs(out, exist_ok=True)
    tl_path = os.path.join(out, 'timeline.json')
    timeline = json.load(open(tl_path)) if os.path.exists(tl_path) else {}
    work = tempfile.mkdtemp(prefix='vt-promo-')
    bak, regbak = os.path.join(work, 'AppData'), os.path.join(work, 'registry.reg')
    shutil.move(K.AD, bak)
    subprocess.run(['reg', 'export', r'HKCU\Software\VinaText-Vinadevs', regbak, '/y'], capture_output=True)
    subprocess.run(['reg', 'delete', r'HKCU\Software\VinaText-Vinadevs', '/f'], capture_output=True)
    try:
        os.makedirs(K.AD)
        a = K.App([os.path.join(demo, 'notes.txt')]); time.sleep(4); a.close()      # default settings are written
        shutil.rmtree(os.path.join(K.AD, 'backup'), ignore_errors=True)
        K.settings_file(ThemeMode=1, DarkTheme='vinatext-dark', LightTheme='vinatext-light', KeepPreviousEditorState=0, CrashShowWarning=0)
        main_clips = [c for c in clips if c in CLIPS]
        # the code clip opens the search windows: the clips after it start in a new VinaText, without them
        k = main_clips.index('code') + 1 if 'code' in main_clips else 0
        for part in (main_clips[:k], main_clips[k:]):
            if part: timeline = session(demo, out, part, 'vinatext-dark', 1, timeline)
        if 'themes' in clips:
            for name, mode in THEMES:
                print('== theme', name)
                timeline = session(demo, out, ['theme'], name, mode, timeline)
    finally:
        shutil.rmtree(K.AD, ignore_errors=True)
        shutil.move(bak, K.AD)
        subprocess.run(['reg', 'delete', r'HKCU\Software\VinaText-Vinadevs', '/f'], capture_output=True)
        subprocess.run(['reg', 'import', regbak], capture_output=True)
        shutil.rmtree(work, ignore_errors=True)
    print('done:', out)


if __name__ == '__main__':
    main()
