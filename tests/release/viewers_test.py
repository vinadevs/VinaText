"""viewers_test.py: the Image, PDF and Media menus, checked in the state line each viewer writes (page, zoom, rotation...).

Image: previous, next, first and last image of the folder, zoom (in, out, actual size, fit window, width, height), rotate left
and right, flip horizontal and vertical, reset view, filmstrip and information panels, full screen and back, slideshow (it
moves on by itself; stopped again), the edit modes (edit, crop, adjust, markup: entered and cancelled; the file is unchanged),
resize (VinaText's box, cancelled), reload, rename (the name typed into VinaText's box: the file is renamed on disk), delete
(the question; No keeps the file). PDF: next, previous, first, last page, Go to Page (the page box; the number typed, then Enter), zoom (in, out, actual size, fit
page, fit width), rotate left and right, select and hand tools, thumbnails sidebar, find (the search bar opens; the word is
found on another page; next and previous). Media: play, pause, stop, volume, forward and rewind run on a generated WAV
(the Windows Media Player control shows no state VinaText could be checked by: the checks are that nothing hangs or fails).
Not run: Copy Image (clipboard), Open File Location (Windows Explorer).
Window messages only (Enter is a key message posted to VinaText's own page box).
"""
import ctypes as C
import math
import os
import re
import struct
import sys
import time
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fixtures  # noqa: E402
import vt  # noqa: E402
from vt import R, cls, kids, send, txt, visible, wait  # noqa: E402


def main():
    s = vt.Suite('viewers', 'functional')
    with vt.Isolation() as iso:
        d = iso.fixtures
        imgs = [fixtures.png(os.path.join(d, 'p%d.png' % i), 200 + 40 * i, 150) for i in range(3)]
        pdf = fixtures.pdf(os.path.join(d, 'manual.pdf'))
        wav = os.path.join(d, 'tone.wav')
        w = wave.open(wav, 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(8000)
        w.writeframes(b''.join(struct.pack('<h', int(3000 * math.sin(i / 8))) for i in range(8000 * 8))); w.close()
        disk0 = open(imgs[0], 'rb').read()
        app = vt.App([imgs[0]])
        wait(lambda: app.frames(), 20); time.sleep(1.5)
        bufs = []

        def frame_of(prefix):
            return next((f for f in app.frames() if txt(f).rstrip('*').strip().lower().startswith(prefix)), None)

        def state(frame, word):
            """the state line of a viewer: the child whose text starts with word"""
            for c in kids(frame) if frame else []:
                t = txt(c)
                if t.startswith(word): return t
            return ''

        def num(text, key):
            m = re.search(key + r'\s*(-?\d+)', text)
            return int(m.group(1)) if m else None

        def cmd(name, pause=.5):
            app.post_cmd(R[name]); time.sleep(pause)

        def panel(frame, title): return any(visible(c) for c in kids(frame) if txt(c) == title)

        def typed(value):
            h = wait(app.dialogs, 6)
            if not h: return False
            edits = [c for c in kids(h[0]) if cls(c) == 'Edit' and visible(c)]
            if edits:
                b = C.create_unicode_buffer(value); bufs.append(b)
                send(edits[0], vt.WM_SETTEXT, 0, C.addressof(b)); time.sleep(.2)
            send(h[0], vt.WM_COMMAND, vt.IDOK if edits else vt.IDCANCEL)
            wait(lambda: not app.dialogs(), 5)
            return bool(edits)

        try:
            # ================= image
            fi = wait(lambda: frame_of('p0.png'), 10)
            st = lambda: state(frame_of('p') if not fi or not vt.u.IsWindow(vt.H(fi)) else fi, 'Image')
            if not s.check('the image viewer shows its state line', st().startswith('Image 1 / 3'), st()):
                return s.finish()
            app.activate(txt(fi).rstrip('*').strip())
            cmd('ID_IMAGE_NEXT'); a = st(); cmd('ID_IMAGE_LAST'); b = st(); cmd('ID_IMAGE_PREVIOUS'); c = st(); cmd('ID_IMAGE_FIRST'); e = st()
            s.check('Next, Last, Previous, First image', a.startswith('Image 2 / 3') and b.startswith('Image 3 / 3') and
                    c.startswith('Image 2 / 3') and e.startswith('Image 1 / 3'), (a[:12], b[:12], c[:12], e[:12]))
            cmd('ID_IMAGE_ZOOM_ACTUAL'); z1 = num(st(), 'Zoom')
            cmd('ID_IMAGE_ZOOM_IN'); z2 = num(st(), 'Zoom')
            cmd('ID_IMAGE_ZOOM_OUT'); cmd('ID_IMAGE_ZOOM_OUT'); z3 = num(st(), 'Zoom')
            s.check('Actual Size is 100%', z1 == 100, z1)
            s.check('Zoom In, Zoom Out', z2 > z1 and z3 < z1, (z1, z2, z3))
            zs = {}
            for name in ('ID_IMAGE_ZOOM_FIT', 'ID_IMAGE_ZOOM_FIT_WIDTH', 'ID_IMAGE_ZOOM_FIT_HEIGHT'):
                cmd(name); zs[name[14:]] = num(st(), 'Zoom')
            s.check('Fit Width and Fit Height enlarge a small image to the window', zs['FIT_WIDTH'] > 100 and zs['FIT_HEIGHT'] > 100, zs)
            s.check('Fit Window shows a small image at its size (it only shrinks)',
                    zs['FIT'] == min(100, zs['FIT_WIDTH'], zs['FIT_HEIGHT']), zs)
            cmd('ID_IMAGE_RIGHT_ROTATE'); r1 = num(st(), 'Rotation')
            cmd('ID_IMAGE_LEFT_ROTATE'); cmd('ID_IMAGE_LEFT_ROTATE'); r2 = num(st(), 'Rotation')
            s.check('Rotate Right, Rotate Left', r1 == 90 and r2 in (270, -90), (r1, r2))
            cmd('ID_IMAGE_MIRROR'); m1 = num(st(), 'Mirror')
            cmd('ID_IMAGE_FLIP'); f1 = st()
            cmd('ID_IMAGE_RETURN_ORIGINAL'); m2, r3 = num(st(), 'Mirror'), num(st(), 'Rotation')
            s.check('Flip Horizontal, Flip Vertical, Reset View', m1 and m1 != 0 and f1 != '' and m2 == 0 and r3 == 0, (m1, f1, m2, r3))
            s.check('the view commands leave the file unchanged', open(imgs[0], 'rb').read() == disk0)
            for name, title in (('ID_IMAGE_FILMSTRIP', 'Filmstrip'), ('ID_IMAGE_INFO', 'Image Information')):
                a = panel(fi, title); cmd(name); b = panel(fi, title); cmd(name); c = panel(fi, title)
                s.check('%s panel shows and hides' % title, a != b and c == a, (a, b, c))
            tops = set(app.tops()); cmd('ID_IMAGE_FULLSCREEN', 1)
            full = [h for h in app.tops() if h not in tops]
            cmd('ID_IMAGE_FULLSCREEN', 1)
            s.check('Full Screen opens a window of its own, and closes it again', full and not any(vt.u.IsWindow(vt.H(h)) and visible(h)
                                                                                                for h in full), [cls(h) for h in full])
            cmd('ID_IMAGE_FIRST'); cmd('ID_IMAGE_SLIDESHOW')
            moved = wait(lambda: not st().startswith('Image 1 / 3') or None, 15)
            cmd('ID_IMAGE_SLIDESHOW', 1); stopped = st()[:12]; time.sleep(6)
            s.check('Slideshow moves on by itself and stops', moved and st()[:12] == stopped, (moved, stopped, st()[:12]))
            cmd('ID_IMAGE_FIRST')
            for name in ('ID_IMAGE_EDIT', 'ID_IMAGE_CROP', 'ID_IMAGE_ADJUST', 'ID_IMAGE_MARKUP'):
                cmd(name, .8); on = panel(fi, 'ImageEditPanel') or 'Edit' in st() or 'edit' in st().lower()
                cmd('ID_IMAGE_EDIT_CANCEL', .8); off = not panel(fi, 'ImageEditPanel')
                s.check('%s opens the edit panel; Cancel closes it' % name[9:].title(), on and off, st()[:80])
            s.check('cancelled edits leave the file unchanged', open(imgs[0], 'rb').read() == disk0)
            app.post_cmd(R['ID_IMAGE_RESIZE']); h = wait(app.dialogs, 6)
            if h: send(h[0], vt.WM_COMMAND, vt.IDCANCEL); wait(lambda: not app.dialogs(), 4)
            s.check('Resize opens its box; Cancel keeps the size', h and 'Size 200x150' in st(), st()[-40:])
            os.utime(imgs[0], None); cmd('ID_IMAGE_RELOAD', 1)
            s.check('Reload keeps the image shown', st().startswith('Image 1 / 3'), st()[:30])
            cmd('ID_IMAGE_LAST'); app.post_cmd(R['ID_IMAGE_RENAME'])
            renamed = os.path.join(d, 'p9.png')
            s.check('Rename asks for the name', typed('p9.png'))
            s.check('... and renames the file on disk', wait(lambda: os.path.exists(renamed) and not os.path.exists(imgs[2]), 5),
                    sorted(os.listdir(d)))
            app.post_cmd(R['ID_IMAGE_DELETE']); h = wait(app.dialogs, 5)
            if h: vt.post(h[0], vt.TDM_CLICK_BUTTON, vt.IDNO); send(h[0], vt.WM_COMMAND, vt.IDNO); wait(lambda: not app.dialogs(), 5)
            s.check('Delete asks; No keeps the file', h and (os.path.exists(renamed) or os.path.exists(imgs[2])))
            s.skip('Copy Image', 'uses the clipboard (tests never read or write it)')
            s.skip('Open File Location', 'opens Windows Explorer')

            # ================= pdf
            app.open_files([pdf]); fp = wait(lambda: frame_of('manual.pdf'), 10); time.sleep(1.5)
            ps = lambda: state(fp, 'Page')
            if s.check('the PDF viewer shows its state line', ps().startswith('Page 1 / 3'), ps()):
                cmd('ID_PDF_PAGING_INCREMENT'); a = num(ps(), 'Page'); cmd('ID_PDF_MAXIMUM_DOCUMENT'); b = num(ps(), 'Page')
                cmd('ID_PDF_PAGING_DECREMENT'); c = num(ps(), 'Page'); cmd('ID_PDF_MINIMUM_DOCUMENT'); e = num(ps(), 'Page')
                s.check('Next, Last, Previous, First page', (a, b, c, e) == (2, 3, 2, 1), (a, b, c, e))
                cmd('ID_PDF_GOTO_PAGE')
                pagebox = next((c for c in kids(fp) if cls(c) == 'Edit' and visible(c)), None)
                s.check('Go to Page selects the page box', pagebox is not None)
                if pagebox:
                    b = C.create_unicode_buffer('3'); bufs.append(b)
                    send(pagebox, vt.WM_SETTEXT, 0, C.addressof(b))
                    vt.post(pagebox, 0x100, 0x0D, 0)   # Enter, posted to VinaText's page box
                    s.check('... the number typed there goes to that page', wait(lambda: num(ps(), 'Page') == 3, 4), ps())
                cmd('ID_PDF_ZOOM_ONE_TO_ONE'); z1 = num(ps(), 'Zoom')
                cmd('ID_PDF_ZOOM_INCREMENT'); z2 = num(ps(), 'Zoom')
                cmd('ID_PDF_ZOOM_DECREMENT'); cmd('ID_PDF_ZOOM_DECREMENT'); z3 = num(ps(), 'Zoom')
                cmd('ID_PDF_ZOOM_FIT_PAGE'); zp = num(ps(), 'Zoom'); cmd('ID_PDF_ZOOM_FIT_WIDTH'); zw = num(ps(), 'Zoom')
                s.check('Actual Size, Zoom In, Zoom Out', z1 == 100 and z2 > z1 and z3 < z1, (z1, z2, z3))
                s.check('Fit Page is smaller than Fit Width', zp and zw and zp <= zw, (zp, zw))
                cmd('ID_PDF_ROTATE_RIGHT'); r1 = num(ps(), 'Rotation'); cmd('ID_PDF_ROTATE_LEFT'); cmd('ID_PDF_ROTATE_LEFT')
                r2 = num(ps(), 'Rotation'); cmd('ID_PDF_ROTATE_RIGHT'); r3 = num(ps(), 'Rotation')
                s.check('Rotate Right, Rotate Left', r1 == 90 and r2 in (270, -90) and r3 == 0, (r1, r2, r3))
                a = panel(fp, 'PdfSidebar'); cmd('ID_PDF_TOGGLE_SIDEBAR'); b = panel(fp, 'PdfSidebar'); cmd('ID_PDF_TOGGLE_SIDEBAR')
                s.check('Thumbnails and Bookmarks sidebar shows and hides', a != b and panel(fp, 'PdfSidebar') == a, (a, b))
                cmd('ID_PDF_TOOL_HAND'); cmd('ID_PDF_TOOL_SELECT')
                s.check('Hand Tool and Select Text run', app.responsive())
                cmd('ID_PDF_MINIMUM_DOCUMENT'); cmd('ID_PDF_FIND_TEXT')
                bar = panel(fp, 'PdfSearch')
                s.check('Find opens the search bar', bar)
                edits = [c for c in kids(fp) if cls(c) == 'Edit' and visible(c)]
                box = None
                for c in kids(fp):
                    if txt(c) == 'PdfSearch':
                        box = next((e for e in kids(c) if cls(e) == 'Edit'), None)
                box = box or (edits[-1] if edits else None)
                if box:
                    b = C.create_unicode_buffer('barometer'); bufs.append(b)
                    send(box, vt.WM_SETTEXT, 0, C.addressof(b)); time.sleep(.3)
                    cmd('ID_PDF_FIND_NEXT', 1.5)
                    s.check('Find Next goes to the page with the word', wait(lambda: num(ps(), 'Page') == 2, 5), ps())
                    b2 = C.create_unicode_buffer('Calibration'); bufs.append(b2)
                    send(box, vt.WM_SETTEXT, 0, C.addressof(b2)); time.sleep(.3)
                    cmd('ID_PDF_MINIMUM_DOCUMENT'); cmd('ID_PDF_FIND_NEXT', 1.2); p1 = num(ps(), 'Page')
                    cmd('ID_PDF_FIND_NEXT', 1.2); p2 = num(ps(), 'Page'); cmd('ID_PDF_FIND_PREVIOUS', 1.2); p3 = num(ps(), 'Page')
                    s.check('Find Next and Find Previous walk the matches', p2 is not None and p2 > (p1 or 0) and p3 <= p2, (p1, p2, p3))
                else:
                    s.check('the search bar has a box', False)

            # ================= media
            app.open_files([wav]); fm = wait(lambda: frame_of('tone.wav'), 10); time.sleep(2)
            if s.check('the media tab opens', fm):
                app.activate('tone.wav')
                for name in ('ID_MEDIA_PLAY', 'ID_MEDIA_PAUSE', 'ID_MEDIA_PLAY', 'ID_MEDIA_VOLUME_UP', 'ID_MEDIA_VOLUME_DOWN',
                             'ID_MEDIA_NEXT_FRAME', 'ID_MEDIA_PREVIOUS_FRAME', 'ID_MEDIA_STOP'):
                    cmd(name, .6)
                s.check('Play, Pause, Volume, Forward, Rewind, Stop run without a message or a hang',
                        app.responsive() and not app.dialogs() and frame_of('tone.wav'), [txt(h) for h in app.dialogs()])
            s.check('VinaText answers', app.responsive())
        finally:
            code = app.close()
        s.check('VinaText closes cleanly', code == 0, code)
        s.check('no crash report', not iso.crash_reports(), iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
