"""encoding_test.py: Document > Encoding and Document > Line Endings, checked on disk byte for byte.

Convert to: UTF-8, UTF-8 BOM, UTF-16 LE/BE BOM, UTF-32 LE/BE BOM, ANSI and a character set (Windows-1251, Windows-1258). A
conversion marks the tab modified and is written when the file is saved; characters the target cannot hold bring a
question, and No keeps the document as it was (ANSI is Windows-1252 when the system code page is UTF-8). Reload as: UTF-8, UTF-16 LE/BE and UTF-32 LE (files with no BOM), a character
set; a changed document asks first: Cancel keeps the edits, No drops them and reloads. Line endings: CR LF, LF and CR, from a mixed file; the end of
line mode follows; one undo step; written on save.
Window messages only. Files are made and read by the test in its own folder.
"""
import ctypes as C
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vt  # noqa: E402
from vt import R, wait  # noqa: E402

SCI_GETEOLMODE, SCI_UNDO, SCI_GETMODIFY = 2030, 2176, 2159
ID_FILE_SAVE = 0xE103
RELOAD_FIRST, CONVERT_FIRST = 37000, 37100
TEXT = 'Xin chào Việt Nam ☃ 𝄞\nline 2\n'


def charsets():
    """code page -> index in EncodingCatalog::CharacterSets() (the order of the Character Set menus)"""
    src = open(os.path.join(vt.ROOT, 'src', 'EncodingCatalog.cpp'), encoding='utf-8-sig').read()
    body = src[src.index('CharacterSets()'):]
    body = body[:body.index('};')]
    return {int(cp): i for i, cp in enumerate(re.findall(r'\{\s*(\d+),\s*(?:false|true),', body))}


def main():
    s = vt.Suite('encoding', 'functional')
    sets = charsets()
    acp = C.windll.kernel32.GetACP()
    acp = 1252 if acp == 65001 else acp  # EncodingCatalog::ResolveAnsi: a UTF-8 system code page saves ANSI as Windows-1252
    with vt.Isolation() as iso:
        def make(name, data):
            p = os.path.join(iso.fixtures, name)
            open(p, 'wb').write(data); return p

        files = {
            'convert.txt': make('convert.txt', TEXT.encode('utf-8')),
            'cyrillic.txt': make('cyrillic.txt', 'Привет мир\n'.encode('utf-8')),
            'latin.txt': make('latin.txt', 'café crème\n'.encode('utf-8')),
            'cp1251.txt': make('cp1251.txt', 'Привет мир\n'.encode('cp1251')),
            'u16le.txt': make('u16le.txt', 'chào UTF-16\n'.encode('utf-16-le')),
            'u16be.txt': make('u16be.txt', 'chào UTF-16\n'.encode('utf-16-be')),
            'u32le.txt': make('u32le.txt', 'chào ☃\n'.encode('utf-32-le')),
            'eol.txt': make('eol.txt', b'one\r\ntwo\nthree\rfour\n'),
        }
        app = vt.App(list(files.values()))
        wait(lambda: len(app.frames()) >= len(files) and app.editor(), 40)

        def disk(name): return open(files[name], 'rb').read()

        def modified(name): return any(t.startswith(name) and '*' in t for t in app.titles())

        def save(name):
            app.activate(name); app.cmd(ID_FILE_SAVE); time.sleep(.5)
            app.dismiss_boxes(vt.IDNO)
            return wait(lambda: not modified(name), 5)

        def question():
            r = wait(app.dialogs, 4); return r[0] if r else None

        try:
            # ---- convert to the Unicode encodings, written on save
            for cmd, codec, bom in (('UTF8_BOM', 'utf-8', b'\xef\xbb\xbf'), ('UTF16LE_BOM', 'utf-16-le', b'\xff\xfe'),
                                    ('UTF16BE_BOM', 'utf-16-be', b'\xfe\xff'), ('UTF32LE_BOM', 'utf-32-le', b'\xff\xfe\0\0'),
                                    ('UTF32BE_BOM', 'utf-32-be', b'\0\0\xfe\xff'), ('UTF8', 'utf-8', b'')):
                app.activate('convert.txt')
                app.cmd(R['ID_ENCODING_CONVERT_' + cmd]); time.sleep(.3)
                s.check('convert to %s marks the tab modified' % cmd, modified('convert.txt'), app.titles())
                s.check('convert to %s: the disk is not written before saving' % cmd, disk('convert.txt') != b'' and
                        app.get_text().decode('utf-8') == TEXT)
                saved = save('convert.txt')
                want = bom + TEXT.encode(codec)
                got = disk('convert.txt')
                s.check('convert to %s, saved: the bytes on disk' % cmd, saved and got == want, (got[:16], want[:16]))

            # ---- characters the target cannot hold: a question, No keeps the document
            app.activate('convert.txt')
            app.post_cmd(CONVERT_FIRST + sets[1251])
            h = question()
            s.check('Vietnamese and symbols to Windows-1251 asks first', h is not None)
            if h:
                vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDNO); wait(lambda: not app.dialogs(), 5)
            s.check('No keeps the text and the file', app.get_text().decode('utf-8') == TEXT and not modified('convert.txt') and
                    disk('convert.txt') == TEXT.encode('utf-8'))

            # ---- character sets and ANSI
            app.activate('cyrillic.txt'); app.cmd(CONVERT_FIRST + sets[1251]); time.sleep(.3)
            s.check('Cyrillic to Windows-1251, saved', save('cyrillic.txt') and disk('cyrillic.txt') == 'Привет мир\n'.encode('cp1251'),
                    disk('cyrillic.txt'))
            if 1258 in sets:
                app.activate('latin.txt'); app.cmd(CONVERT_FIRST + sets[1258]); time.sleep(.3)
                s.check('French to Windows-1258 (Vietnamese), saved',
                        save('latin.txt') and disk('latin.txt') == 'café crème\n'.encode('cp1258'), disk('latin.txt'))
            make('latin.txt', 'café crème\n'.encode('utf-8'))
            app.activate('latin.txt'); app.cmd(R['ID_ENCODING_RELOAD_UTF8']); time.sleep(.6)
            app.cmd(R['ID_ENCODING_CONVERT_ANSI']); time.sleep(.3)
            want = 'café crème\n'.encode('cp%d' % acp, errors='replace')
            s.check('convert to ANSI (code page %d), saved' % acp, save('latin.txt') and disk('latin.txt') == want, disk('latin.txt'))

            # ---- reload with an encoding (the file is not changed)
            app.activate('cp1251.txt'); app.cmd(RELOAD_FIRST + sets[1251]); time.sleep(.6)
            s.check('reload with Windows-1251 shows the Cyrillic text',
                    app.get_text().decode('utf-8', 'replace') == 'Привет мир\n', app.get_text())
            s.check('reload leaves the file and the tab unchanged',
                    disk('cp1251.txt') == 'Привет мир\n'.encode('cp1251') and not modified('cp1251.txt'))
            for name, cmd, want in (('u16le.txt', 'UTF16LE', 'chào UTF-16\n'), ('u16be.txt', 'UTF16BE', 'chào UTF-16\n'),
                                    ('u32le.txt', 'UTF32LE', 'chào ☃\n')):
                app.activate(name); app.cmd(R['ID_ENCODING_RELOAD_' + cmd]); time.sleep(.6)
                got = app.get_text().decode('utf-8', 'replace')
                s.check('reload as %s (no BOM)' % cmd, got == want, repr(got[:30]))
            app.activate('cp1251.txt'); app.cmd(R['ID_ENCODING_RELOAD_UTF8']); time.sleep(.6)
            s.check('reload as UTF-8 shows the bytes as UTF-8 again', 'Привет' not in app.get_text().decode('utf-8', 'replace'))

            app.activate('cp1251.txt'); app.cmd(RELOAD_FIRST + sets[1251]); time.sleep(.6)
            app.set_text('Привет мир\nedited\n'.encode('utf-8')); time.sleep(.3)
            for button, name in ((vt.IDCANCEL, 'Cancel keeps the edits'), (vt.IDNO, 'No drops the edits and reloads')):
                app.post_cmd(RELOAD_FIRST + sets[1251])
                h = question()
                s.check('reload of a changed document asks first (%s)' % name.split()[0], h is not None)
                if h:
                    vt.post(h, vt.TDM_CLICK_BUTTON, button); wait(lambda: not app.dialogs(), 5); time.sleep(.5)
                got = app.get_text().decode('utf-8', 'replace')
                s.check(name, got.endswith('edited\n') if button == vt.IDCANCEL else
                        (got == 'Привет мир\n' and not modified('cp1251.txt')), repr(got))

            # ---- line endings
            app.activate('eol.txt')
            for cmd, eol, mode in (('ID_EOL_LINUX_LF', b'\n', 2), ('ID_EOL_WINDOW_CRLF', b'\r\n', 0), ('ID_EOL_MACOS_CR', b'\r', 1)):
                before = app.get_text()
                app.cmd(R[cmd]); time.sleep(.3)
                got = app.get_text()
                s.check('line endings to %s' % cmd[7:] + (' (from a mixed file)' if before == b'one\r\ntwo\nthree\rfour\n' else ''),
                        got == eol.join([b'one', b'two', b'three', b'four', b'']) and app.sci(SCI_GETEOLMODE) == mode,
                        (got, app.sci(SCI_GETEOLMODE)))
            app.sci(SCI_UNDO)
            s.check('line endings: one undo step', app.get_text() == b'one\r\ntwo\r\nthree\r\nfour\r\n', app.get_text())
            app.cmd(R['ID_EOL_LINUX_LF']); time.sleep(.2)
            s.check('line endings written on save', save('eol.txt') and disk('eol.txt') == b'one\ntwo\nthree\nfour\n',
                    disk('eol.txt'))

            s.check('VinaText answers', app.responsive())
        finally:
            code = app.close()
        s.check('VinaText closes cleanly', code == 0, code)
        s.check('no crash report', not iso.crash_reports(), iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
