"""peutil.py: reading imports and the manifest of a Windows executable without Visual Studio tools."""
import struct
import ctypes as C


def _sections(d, pe):
    n = struct.unpack_from('<H', d, pe + 6)[0]
    opt_size = struct.unpack_from('<H', d, pe + 20)[0]
    off = pe + 24 + opt_size
    secs = []
    for i in range(n):
        name, vsize, va, rsize, rptr = struct.unpack_from('<8sIIII', d, off + 40 * i)
        secs.append((va, max(vsize, rsize), rptr))
    return secs


def _rva(secs, rva):
    for va, size, ptr in secs:
        if va <= rva < va + size: return rva - va + ptr
    return None


def imports(path):
    """{dll name (lower case): set of function names}; delay-loaded imports are included"""
    d = open(path, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3C)[0]
    opt = pe + 24
    plus = struct.unpack_from('<H', d, opt)[0] == 0x20B
    dirs = opt + (112 if plus else 96)
    secs = _sections(d, pe)
    out = {}

    def cstr(o):
        e = d.index(b'\0', o); return d[o:e].decode('ascii', 'replace')

    def thunks(o):
        names = set()
        step = 8 if plus else 4
        flag = 1 << 63 if plus else 1 << 31
        while o is not None:
            v = struct.unpack_from('<Q' if plus else '<I', d, o)[0]
            if not v: break
            if v & flag: names.add('#%d' % (v & 0xFFFF))
            else:
                h = _rva(secs, v & 0x7FFFFFFF)
                if h is not None: names.add(cstr(h + 2))
            o += step
        return names

    imp_rva = struct.unpack_from('<I', d, dirs + 8)[0]
    o = _rva(secs, imp_rva) if imp_rva else None
    while o is not None:
        oft, ts, fc, name, ft = struct.unpack_from('<IIIII', d, o)
        if not name: break
        dll = cstr(_rva(secs, name)).lower()
        out.setdefault(dll, set()).update(thunks(_rva(secs, oft or ft)))
        o += 20
    dl_rva = struct.unpack_from('<I', d, dirs + 13 * 8)[0]
    o = _rva(secs, dl_rva) if dl_rva else None
    while o is not None:
        attrs, name, hmod, iat, int_ = struct.unpack_from('<IIIII', d, o)[:5]
        if not name: break
        dll = cstr(_rva(secs, name)).lower()
        out.setdefault(dll + ' (delay)', set()).update(thunks(_rva(secs, int_)))
        o += 32
    return out


def manifest(path):
    """the RT_MANIFEST resource (id 1) as text, or ''"""
    k = C.windll.kernel32
    k.LoadLibraryExW.restype = C.c_void_p
    k.FindResourceW.restype = C.c_void_p; k.FindResourceW.argtypes = [C.c_void_p, C.c_void_p, C.c_void_p]
    k.LoadResource.restype = C.c_void_p; k.LoadResource.argtypes = [C.c_void_p, C.c_void_p]
    k.LockResource.restype = C.c_void_p; k.LockResource.argtypes = [C.c_void_p]
    k.SizeofResource.argtypes = [C.c_void_p, C.c_void_p]
    k.FreeLibrary.argtypes = [C.c_void_p]
    h = k.LoadLibraryExW(path, None, 0x2 | 0x20)       # as data file, as image resource
    if not h: return ''
    try:
        for rid in (1, 2):
            r = k.FindResourceW(h, C.c_void_p(rid), C.c_void_p(24))
            if r:
                n = k.SizeofResource(h, r)
                p = k.LockResource(k.LoadResource(h, r))
                return C.string_at(p, n).decode('utf-8', 'replace')
        return ''
    finally:
        k.FreeLibrary(h)
