"""Writes the synthetic archives of the archive viewer tests. Nothing in them comes from a real user.

usage: python tests/archive/make_fixtures.py <output folder> [--large]
           ZIP files (ordinary, hostile, damaged) written with Python alone; copies the prebuilt ones next to them
       python tests/archive/make_fixtures.py --prebuilt <7zz.exe> <Rar.exe>
           writes tests/archive/prebuilt again: 7z, RAR4, RAR5 and the ZIP methods Python cannot write. Only needed to
           change them; the programs are not needed to run the tests (and never by VinaText)

The password of every protected archive is  test-pass  .
"""
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
PREBUILT = os.path.join(HERE, 'prebuilt')
PASSWORD = 'test-pass'
DATE = (2026, 3, 4, 5, 6, 8)


def png(width, height, rgb):
    row = b'\0' + bytes(rgb) * width
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(row * height)) + chunk(b'IEND', b''))


def pdf(text):
    stream = ('BT /F1 24 Tf 72 700 Td (%s) Tj ET' % text).encode()
    objects = [b'<< /Type /Catalog /Pages 2 0 R >>', b'<< /Type /Pages /Kids [3 0 R] /Count 1 >>',
               b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Contents 4 0 R /Resources << /Font << /F1 5 0 R >> >> >>',
               b'<< /Length %d >>\nstream\n' % len(stream) + stream + b'\nendstream',
               b'<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>']
    out, offsets = b'%PDF-1.4\n', []
    for i, o in enumerate(objects, 1):
        offsets.append(len(out))
        out += b'%d 0 obj\n' % i + o + b'\nendobj\n'
    start = len(out)
    out += b'xref\n0 %d\n0000000000 65535 f \n' % (len(objects) + 1) + b''.join(b'%010d 00000 n \n' % o for o in offsets)
    return out + b'trailer << /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (len(objects) + 1, start)


def wav(seconds=1):
    data = bytes(128 for _ in range(8000 * seconds))
    return (b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 1, 8000, 8000, 1, 8)
            + b'data' + struct.pack('<I', len(data)) + data)


def numbers():
    return ''.join('%d,%d,%d\r\n' % (i, i * i, (i * 7919) % 10007) for i in range(12000)).encode()


def sample():
    """the ordinary content, path -> bytes (None: a folder)"""
    return {
        'readme.txt': b'Synthetic archive of the VinaText tests.\r\nSecond line.\r\n',
        'src/main.cpp': b'#include <cstdio>\nint main()\n{\n\tprintf("hello from the archive\\n");\n\treturn 0;\n}\n',
        'src/util/helper.h': b'#pragma once\nint Helper(int value);\n',
        'docs/guide.md': b'# Guide\n\nText with **bold** and a [link](https://example.com/).\n\n![logo](../images/logo.png)\n\n- one\n- two\n',
        'data/numbers.csv': numbers(),
        'images/logo.png': png(64, 48, (30, 120, 210)),
        't\u00e0i li\u1ec7u/Ghi ch\u00fa.txt': 'Ti\u1ebfng Vi\u1ec7t: xin ch\u00e0o\n'.encode('utf-8'),
        '\u65e5\u672c\u8a9e/\u30d5\u30a1\u30a4\u30eb.txt': '\u3053\u3093\u306b\u3061\u306f\n'.encode('utf-8'),
        'empty.txt': b'',
        'empty folder': None,
        'deep/a/b/c/d/e/f/g/leaf.txt': b'leaf\n',
    }


def info(name, mode=0o100644, date=DATE):
    z = zipfile.ZipInfo(name, date)
    z.external_attr = mode << 16
    z.create_system = 3
    z.compress_type = zipfile.ZIP_DEFLATED
    return z


def write_zip(path, entries, compression=zipfile.ZIP_DEFLATED, comment=b''):
    """entries: (ZipInfo or name, bytes or None)"""
    import warnings
    with warnings.catch_warnings(), zipfile.ZipFile(path, 'w', compression, allowZip64=True) as z:
        warnings.simplefilter('ignore')   # duplicate names are wanted here
        for item, data in entries:
            if isinstance(item, str):
                item = info(item + ('/' if data is None else ''), 0o40755 if data is None else 0o100644)
                item.compress_type = compression
            z.writestr(item, b'' if data is None else data)
        z.comment = comment


def number7z(n):
    for extra in range(9):
        if n < 1 << (7 * (extra + 1)) or extra == 8:
            break
    if extra == 8:
        return b'\xff' + struct.pack('<Q', n)
    first = (0xFF << (8 - extra)) & 0xFF | (n >> (8 * extra))
    return bytes([first]) + (n & ((1 << (8 * extra)) - 1)).to_bytes(extra, 'little')


def header_bomb(unpack):
    """a 7z file whose packed list of files says it needs `unpack` bytes"""
    packed = b'\x00' * 64
    header = (b'\x17' + b'\x06' + number7z(0) + number7z(1) + b'\x09' + number7z(len(packed)) + b'\x00'
              + b'\x07\x0b' + number7z(1) + b'\x00' + number7z(1) + b'\x23\x03\x01\x01\x05' + b'\x5d' + struct.pack('<I', 1 << 20)
              + b'\x0c' + number7z(unpack) + b'\x00\x00')
    start = struct.pack('<QQI', len(packed), len(header), zlib.crc32(header))
    return b"7z\xbc\xaf'\x1c\x00\x04" + struct.pack('<I', zlib.crc32(start)) + start + packed + header


def make(out, large):
    os.makedirs(out, exist_ok=True)
    j = lambda n: os.path.join(out, n)
    s = sample()
    write_zip(j('sample.zip'), s.items(), comment=b'Comment of the archive')
    write_zip(j('stored.zip'), s.items(), zipfile.ZIP_STORED)
    write_zip(j('bzip2.zip'), s.items(), zipfile.ZIP_BZIP2)
    write_zip(j('lzma.zip'), s.items(), zipfile.ZIP_LZMA)
    write_zip(j('empty.zip'), [])
    write_zip(j('unicode n\u00e0y \u65e5\u672c.zip'), s.items())
    open(j('zero.zip'), 'wb').close()
    open(j('text.zip'), 'wb').write(b'this is not an archive at all\n' * 40)
    write_zip(j('implicit.zip'), [('one/two/three/file.txt', b'x'), ('one/other.txt', b'y')])   # no entries for the folders
    write_zip(j('duplicate.zip'), [('same.txt', b'first'), ('same.txt', b'second!'), ('Case.txt', b'A'), ('case.txt', b'bb'),
                                   ('folder', None), ('folder', None), ('both', b'file'), ('both', None), ('both/in.txt', b'in')])
    hostile = ['../../evil.txt', '/absolute.txt', '\\\\server\\share\\unc.txt', 'C:/Windows/drive.txt', 'C:relative.txt', 'a/../../b/../up.txt',
               'stream.txt:hidden', 'NUL', 'con.txt', 'COM1', 'trailing. ', 'dots...', 'ctl\x01\x1f.txt', 'safe\u202etxt.exe',
               './dot/./x.txt', 'a//b///c.txt', '\\\\?\\C:\\device.txt', 'x' * 300 + '.txt', '/'.join(['d'] * 400) + '/deep.txt', 'normal.txt']
    write_zip(j('hostile-names.zip'), [(info(n), n.encode('utf-8', 'replace')[:40]) for n in hostile])
    links = [(info('link-to-passwd', 0o120777), b'../../../etc/passwd'), (info('link-abs', 0o120777), b'C:\\Windows\\win.ini'),
             (info('device', 0o020666), b''), (info('pipe', 0o010666), b''), (info('real.txt'), b'real')]
    write_zip(j('links.zip'), links)
    write_zip(j('scripts.zip'), [(n, b'echo this must never run\r\n') for n in ('run.bat', 'run.ps1', 'run.js', 'run.py', 'run.vbs', 'run.cmd')]
              + [('setup.exe', b'MZ' + b'\0' * 200), ('lib.dll', b'MZ' + b'\0' * 100), ('link.lnk', b'L\0\0\0' + b'\0' * 72), ('setup.msi', b'\xd0\xcf\x11\xe0' + b'\0' * 60)])
    write_zip(j('binary.zip'), [('data.unknown', bytes(range(256)) * 20), ('utf16.txt', 'UTF-16 text \u00e9\u4e2d\r\n'.encode('utf-16')), ('latin.txt', b'caf\xe9 cr\xe8me\n' * 5),
                                ('big.log', b''.join(b'line %d of a long log file\n' % i for i in range(200000)))])
    write_zip(j('media.zip'), [('sound.wav', wav()), ('picture.png', png(320, 200, (200, 60, 40))), ('page.pdf', pdf('PDF in an archive')), ('notes.md', b'# Notes\n\nText.\n')])
    # a ZIP bomb: 300 MB of zeros in about 300 KB
    write_zip(j('bomb.zip'), [('zeros.txt', bytes(300 * 1024 * 1024)), ('small.txt', b'small')])
    # the sizes in both headers lie: 100 bytes declared, 5 MB inside
    data = bytes(5 * 1024 * 1024)
    write_zip(j('lying.zip'), [('liar.txt', data)])
    raw = bytearray(open(j('lying.zip'), 'rb').read())
    for signature, at in ((b'PK\x03\x04', 22), (b'PK\x01\x02', 24)):
        p = raw.find(signature) + at
        assert raw[p:p + 4] == struct.pack('<I', len(data))
        raw[p:p + 4] = struct.pack('<I', 100)
    open(j('lying.zip'), 'wb').write(raw)
    # ZIP64 records although nothing is large
    with zipfile.ZipFile(j('zip64.zip'), 'w', zipfile.ZIP_DEFLATED) as z:
        for name, content in (('a.txt', b'zip64 a'), ('b/c.txt', b'zip64 c')):
            with z.open(info(name), 'w', force_zip64=True) as f:
                f.write(content)
    good = open(j('sample.zip'), 'rb').read()
    open(j('truncated.zip'), 'wb').write(good[:len(good) * 2 // 3])
    open(j('prefix.zip'), 'wb').write(b'#!/bin/sh\necho a self-extracting archive\nexit\n' * 20 + good)
    bad = bytearray(good)
    at = bad.find(b'src/main.cpp') + len('src/main.cpp') + 12
    bad[at] ^= 0xFF
    bad[at + 1] ^= 0xFF
    open(j('badcrc.zip'), 'wb').write(bad)
    # archives inside archives, seven deep
    inner = open(j('implicit.zip'), 'rb').read()
    for level in range(7):
        write_zip(j('nested.zip'), [('inner%d.zip' % level, inner), ('level%d.txt' % level, b'level %d' % level)], zipfile.ZIP_STORED)
        inner = open(j('nested.zip'), 'rb').read()
    open(j('header-bomb.7z'), 'wb').write(header_bomb(10 << 30))
    open(j('header-ok-size.7z'), 'wb').write(header_bomb(1000))        # the size is fine, the data is not
    open(j('wrong-name.rar'), 'wb').write(good)                        # a ZIP called .rar
    rnd = random.Random(31)
    open(j('random.rar'), 'wb').write(b'Rar!\x1a\x07\x01\x00' + bytes(rnd.randrange(256) for _ in range(4000)))
    open(j('random4.rar'), 'wb').write(b'Rar!\x1a\x07\x00' + bytes(rnd.randrange(256) for _ in range(4000)))
    open(j('random.7z'), 'wb').write(b"7z\xbc\xaf'\x1c\x00\x04" + bytes(rnd.randrange(256) for _ in range(4000)))
    for name in os.listdir(PREBUILT):
        shutil.copy2(os.path.join(PREBUILT, name), out)
    with open(j('encrypted-nested.zip'), 'wb') as f:                   # a protected archive inside a plain one
        write_zip(f, [('secret.7z', open(os.path.join(PREBUILT, 'encrypted-headers.7z'), 'rb').read()), ('plain.txt', b'plain')])
    cut = open(j('solid.7z'), 'rb').read()
    open(j('truncated.7z'), 'wb').write(cut[:len(cut) // 2])
    cut = open(j('rar5.rar'), 'rb').read()
    open(j('truncated.rar'), 'wb').write(cut[:len(cut) // 2])
    if large:
        with zipfile.ZipFile(j('many.zip'), 'w', zipfile.ZIP_STORED) as z:
            for i in range(200000):
                z.writestr(zipfile.ZipInfo('folder%03d/sub%02d/file%06d.txt' % (i % 400, i % 37, i), DATE), b'')
        block = bytes(rnd.getrandbits(8) for _ in range(1 << 20))
        with zipfile.ZipFile(j('large.zip'), 'w', zipfile.ZIP_DEFLATED, compresslevel=1) as z:
            with z.open(zipfile.ZipInfo('random.bin', DATE), 'w') as f:
                for i in range(200):
                    f.write(block)
            z.writestr(info('text.log'), b''.join(b'%08d a line of a large log file, nothing special\n' % i for i in range(800000)))


def prebuilt(sevenzip, rar):
    shutil.rmtree(PREBUILT, ignore_errors=True)
    os.makedirs(PREBUILT)
    with tempfile.TemporaryDirectory() as work:
        tree = os.path.join(work, 'tree')
        stamp = 1772600768
        for name, data in sample().items():
            path = os.path.join(tree, *name.split('/'))
            os.makedirs(path if data is None else os.path.dirname(path), exist_ok=True)
            if data is not None:
                open(path, 'wb').write(data)
                os.utime(path, (stamp, stamp))
        for folder, _, _ in os.walk(tree, topdown=False):
            os.utime(folder, (stamp, stamp))
        def run(*args):
            r = subprocess.run(args, cwd=tree, capture_output=True, text=True, errors='replace')
            if r.returncode:
                sys.exit('%s\n%s%s' % (args, r.stdout, r.stderr))
        z = lambda name, *o: run(sevenzip, 'a', '-mmt1', *o, os.path.join(PREBUILT, name), '.')
        z('plain.7z', '-ms=off')
        z('solid.7z', '-ms=on')
        z('copy.7z', '-mx0')
        z('lzma.7z', '-m0=LZMA')
        z('ppmd.7z', '-m0=PPMd')
        z('bzip2.7z', '-m0=BZip2')
        z('deflate.7z', '-m0=Deflate')
        z('bcj.7z', '-m0=BCJ', '-m1=LZMA2')
        z('encrypted.7z', '-p' + PASSWORD)
        z('encrypted-headers.7z', '-p' + PASSWORD, '-mhe=on')
        z('aes256.zip', '-tzip', '-p' + PASSWORD, '-mem=AES256')
        z('zipcrypto.zip', '-tzip', '-p' + PASSWORD, '-mem=ZipCrypto')
        z('deflate64.zip', '-tzip', '-mm=Deflate64')
        z('ppmd.zip', '-tzip', '-mm=PPMd')
        z('xz.zip', '-tzip', '-mm=XZ')
        r = lambda name, *o: run(rar, 'a', '-r', '-idq', '-cfg-', '-ep1', '-tsm1', '-mt1', *o, os.path.join(PREBUILT, name), '.')
        comment = os.path.join(work, 'comment.txt')
        open(comment, 'w').write('Comment of the RAR archive')
        for v in '45':
            r('rar%s.rar' % v, '-ma' + v, '-z' + comment)
            r('rar%s-solid.rar' % v, '-ma' + v, '-s')
            r('rar%s-stored.rar' % v, '-ma' + v, '-m0')
            r('rar%s-encrypted.rar' % v, '-ma' + v, '-p' + PASSWORD)
            r('rar%s-encrypted-headers.rar' % v, '-ma' + v, '-hp' + PASSWORD)
            r('rar%s-volume.rar' % v, '-ma' + v, '-v30k')
        r('rar4-oldvolume.rar', '-ma4', '-v30k', '-vn')
    for name in sorted(os.listdir(PREBUILT)):
        print('%8d %s' % (os.path.getsize(os.path.join(PREBUILT, name)), name))


if __name__ == '__main__':
    if len(sys.argv) == 4 and sys.argv[1] == '--prebuilt':
        prebuilt(sys.argv[2], sys.argv[3])
    elif len(sys.argv) >= 2 and not sys.argv[1].startswith('-'):
        make(sys.argv[1], '--large' in sys.argv)
    else:
        sys.exit(__doc__)
