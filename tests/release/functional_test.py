"""functional_test.py: what a user does with files, checked on disk byte for byte (Release build, isolated, see vt.py).

  1. encodings: UTF-8, UTF-8 with BOM, UTF-16 LE/BE with BOM, ANSI (Windows-1252): the text is shown correctly; after
     an edit and Save the file keeps its encoding and BOM and holds exactly the old bytes plus the new line
  2. line endings: CRLF, LF and CR files keep their line endings when saved
  3. editing state: an edit marks the tab (*), Undo goes back, Save clears the mark
  4. closing a changed tab asks; "Don't Save" leaves the file unchanged
  5. File > New opens an untitled tab
  6. a file in a folder with spaces and non-Latin characters opens and saves
  7. a read-only file: Save does not change it and VinaText keeps running
  8. viewers: Markdown preview, PDF and image tabs show their view
  9. an empty file and a file without a final line ending round-trip unchanged

usage: python tests/release/functional_test.py
"""
import os, sys, time, stat
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt, fixtures

TEXT = 'Line one: café – naïve\nLine two: 123\n'


def save(app, wait_s=1.5):
    app.cmd(vt.ID_FILE_SAVE)
    time.sleep(wait_s)


def roundtrip(s, app, iso, label, path, eol):
    original = open(path, 'rb').read()
    app.open_files([path])
    name = os.path.basename(path)
    if not s.check('%s: opens' % label, vt.wait(lambda: app.activate(name), 20)):
        return
    vt.wait(lambda: app.editor(), 10)
    return original, name


def main():
    s = vt.Suite('functional', 'Functional testing')
    with vt.Isolation() as iso:
        f = fixtures.basic_set(iso)
        app = vt.App([f['txt']])
        try:
            vt.wait(lambda: app.editor(), 10)
            # 1. encodings
            cases = [
                ('UTF-8', 'utf8.txt', b'', 'utf-8'),
                ('UTF-8 BOM', 'utf8bom.txt', b'\xef\xbb\xbf', 'utf-8'),
                ('UTF-16 LE', 'utf16le.txt', b'\xff\xfe', 'utf-16-le'),
                ('UTF-16 BE', 'utf16be.txt', b'\xfe\xff', 'utf-16-be'),
                ('ANSI 1252', 'ansi.txt', b'', 'cp1252'),
            ]
            for label, name, bom, enc in cases:
                content = TEXT.replace('\n', '\r\n')
                path = iso.file(name, bom + content.encode(enc))
                original = open(path, 'rb').read()
                app.open_files([path])
                if not s.check('%s: opens' % label, vt.wait(lambda: app.activate(name), 20)): continue
                vt.wait(lambda: app.editor(), 10)
                shown = app.get_text()
                s.check('%s: text shown correctly' % label, shown == content.encode('utf-8') or shown == content.encode(enc),
                        repr(shown[:40]))
                app.append_text('added é\r\n'.encode('utf-8') if shown == content.encode('utf-8') else 'added é\r\n'.encode(enc))
                s.check('%s: tab marked changed' % label, vt.wait(lambda: any(t.rstrip().endswith('*') and name in t for t in app.titles()), 5), app.titles())
                save(app)
                disk = open(path, 'rb').read()
                want = original + 'added é\r\n'.encode(enc)
                s.check('%s: saved with same encoding, bytes exact' % label, disk == want, '%r vs %r' % (disk[-24:], want[-24:]))
                s.check('%s: mark cleared after save' % label, not any(t.rstrip().endswith('*') and name in t for t in app.titles()), app.titles())
            # 2. line endings
            for label, eol, mode in (('CRLF', '\r\n', 0), ('LF', '\n', 2), ('CR', '\r', 1)):
                name = 'eol_%s.txt' % label.lower()
                path = iso.file(name, ('a%sb%sc%s' % (eol, eol, eol)).encode())
                original = open(path, 'rb').read()
                app.open_files([path])
                if not s.check('%s file opens' % label, vt.wait(lambda: app.activate(name), 20)): continue
                vt.wait(lambda: app.editor(), 10)
                s.check('%s detected' % label, app.sci(vt.SCI_GETEOLMODE) == mode, app.sci(vt.SCI_GETEOLMODE))
                app.append_text(('d' + eol).encode())
                save(app)
                s.check('%s kept on save' % label, open(path, 'rb').read() == original + ('d' + eol).encode(), repr(open(path, 'rb').read()))
            # 3. undo
            path = iso.file('undo.txt', 'keep me\n')
            app.open_files([path]); vt.wait(lambda: app.activate('undo.txt'), 20); vt.wait(lambda: app.editor(), 10)
            app.append_text(b'temporary\n')
            s.check('edit marks the tab', vt.wait(lambda: 'undo.txt*' in [t.replace(' ', '') for t in app.titles()], 5), app.titles())
            app.sci(vt.SCI_UNDO)
            s.check('undo restores the text', app.get_text() == b'keep me\n', app.get_text())
            s.check('undo back to saved clears the mark', vt.wait(lambda: 'undo.txt' in [t.strip() for t in app.titles()], 5), app.titles())
            # 4. closing a changed tab asks
            app.append_text(b'unsaved\n')
            before = len(app.frames())
            vt.post(app.main, vt.WM_COMMAND, vt.ID_FILE_CLOSE)
            box = vt.wait(lambda: app.dialogs(), 8)
            s.check('closing a changed tab asks', bool(box), [vt.txt(h) for h in box or []])
            for h in box or []: vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDNO)
            s.check('tab closed after "Don\'t Save"', vt.wait(lambda: len(app.frames()) == before - 1, 8), app.titles())
            s.check('file unchanged after "Don\'t Save"', open(path, 'rb').read() == b'keep me\n')
            # 5. new document
            before = len(app.frames())
            app.cmd(vt.ID_FILE_NEW, 1)
            s.check('File > New opens a tab', vt.wait(lambda: len(app.frames()) == before + 1, 8), app.titles())
            # 6. unicode folder
            name = 'tệp 日本.txt'
            path = iso.file(os.path.join('Thư mục có dấu', name), 'unicode path\n')
            app.open_files([path])
            s.check('file in a Unicode folder opens', vt.wait(lambda: app.activate(name), 20), app.titles())
            vt.wait(lambda: app.editor(), 10)
            app.append_text(b'saved\n'); save(app)
            s.check('file in a Unicode folder saves', open(path, 'rb').read() == b'unicode path\nsaved\n')
            # 7. read-only file
            path = iso.file('readonly.txt', 'locked\n')
            os.chmod(path, stat.S_IREAD)
            app.open_files([path]); vt.wait(lambda: app.activate('readonly.txt'), 20); vt.wait(lambda: app.editor(), 10)
            app.append_text(b'try\n')
            vt.post(app.main, vt.WM_COMMAND, vt.ID_FILE_SAVE)
            time.sleep(2)
            boxes = app.dialogs()
            for h in boxes: vt.post(h, vt.WM_COMMAND, vt.IDCANCEL); vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDCANCEL)
            time.sleep(1)
            s.check('read-only file unchanged by Save', open(path, 'rb').read() == b'locked\n', [vt.txt(h) for h in boxes])
            s.check('VinaText responsive after read-only save', app.responsive())
            os.chmod(path, stat.S_IREAD | stat.S_IWRITE)
            app.sci(vt.SCI_UNDO)
            # 8. viewers
            app.open_files([f['md'], f['pdf'], f['png']])
            for name, classes in (('picture.png', None), ('manual.pdf', None)):
                fr = vt.wait(lambda: app.activate(name), 20)
                s.check('%s tab shows a view' % name, fr and any(vt.visible(c) for c in vt.kids(fr)), name)
            fr = app.activate('readme.md')
            app.cmd(vt.R['ID_MARKDOWN_OPEN_PREVIEW'], 0)
            pv = vt.wait(lambda: [c for f_ in app.frames() for c in vt.kids(f_) if vt.cls(c).startswith('Chrome_WidgetWin')], 30)
            s.check('Markdown preview shows (WebView2)', bool(pv))
            # 9. empty file and no final newline
            for name, data in (('empty.txt', b''), ('nofinal.txt', b'no final newline')):
                path = iso.file(name, data)
                app.open_files([path]); vt.wait(lambda: app.activate(name), 20); vt.wait(lambda: app.editor(), 10)
                app.append_text(b'x'); app.sci(vt.SCI_UNDO)
                save(app)
                s.check('%s unchanged after edit, undo and save' % name, open(path, 'rb').read() == data, repr(open(path, 'rb').read()[:30]))
            s.check('VinaText responsive at the end', app.responsive())
        finally:
            code = app.close()
        s.check('closes normally', code == 0, code)
        s.check('no crash report', not iso.crash_reports())
    s.check('user AppData\\VinaText unchanged', not iso.user_ad_changed)
    s.finish()


if __name__ == '__main__':
    main()
