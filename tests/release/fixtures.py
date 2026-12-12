"""fixtures.py: generated test files of the release suite (nothing personal, nothing downloaded)."""
import os, sys, struct, zlib
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools', 'screenshots'))
import make_demo

CPP = '''// fixture
#include <cstdio>

int main()
{
    std::printf("hello\\n");
    return 0;
}
'''
MARKDOWN = '# Fixture\n\nSome *text*, a list:\n\n- one\n- two\n\n| a | b |\n|---|---|\n| 1 | 2 |\n'


def png(path, w=320, h=200):
    """a small PNG without PIL"""
    raw = b''.join(b'\0' + b''.join(bytes((x * 255 // w, y * 255 // h, 128)) for x in range(w)) for y in range(h))
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    data = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + \
        chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b'')
    open(path, 'wb').write(data)
    return path


def pdf(path):
    make_demo.make_pdf(path)
    return path


def basic_set(iso):
    """one file of each main kind, in the isolation's fixture folder"""
    d = iso.fixtures
    files = {
        'txt': iso.file('notes.txt', 'plain text\nsecond line\n'),
        'cpp': iso.file('main.cpp', CPP),
        'md': iso.file('readme.md', MARKDOWN),
        'json': iso.file('config.json', '{\n    "a": 1,\n    "b": [true, null]\n}\n'),
        'png': png(os.path.join(d, 'picture.png')),
        'pdf': pdf(os.path.join(d, 'manual.pdf')),
    }
    return files
