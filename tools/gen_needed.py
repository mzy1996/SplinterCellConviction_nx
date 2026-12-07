#!/usr/bin/env python3
"""gen_needed.py -- write tools/imports_needed.txt from the game's libraries.

The runtime's gen_imports.py builds the cache with pyelftools; this machine has
no pyelftools, so this does the same job with a small ELF reader: every symbol
the modules import and no loaded module exports, weak flag included.
"""
import struct, sys, os

def dynsyms(path):
    d = open(path, 'rb').read()
    assert d[:4] == b'\x7fELF'
    shoff = struct.unpack_from('<I', d, 0x20)[0]
    shentsize = struct.unpack_from('<H', d, 0x2e)[0]
    shnum = struct.unpack_from('<H', d, 0x30)[0]
    shstr = struct.unpack_from('<H', d, 0x32)[0]
    secs = []
    for i in range(shnum):
        o = shoff + i * shentsize
        name, typ, flags, addr, off, size, link, info, align, entsize = struct.unpack_from('<10I', d, o)
        secs.append(dict(name=name, type=typ, off=off, size=size, link=link, entsize=entsize))
    stroff = secs[shstr]['off']
    for s in secs:
        e = d.index(b'\0', stroff + s['name'])
        s['nm'] = d[stroff + s['name']:e].decode('latin1')
    out = []
    for s in secs:
        if s['type'] != 11:  # SHT_DYNSYM
            continue
        sy = secs[s['link']]
        stroff = sy['off']
        n = s['size'] // s['entsize']
        for i in range(n):
            o = s['off'] + i * s['entsize']
            nameoff, value, size, info, other, shndx = struct.unpack_from('<IIIBBH', d, o)
            if not nameoff:
                continue
            e = d.index(b'\0', stroff + nameoff)
            nm = d[stroff + nameoff:e].decode('latin1')
            bind = info >> 4
            out.append((nm, shndx, bind == 2))
    return out

def main(libdir, modules, outpath):
    und, exp = {}, set()
    for m in modules:
        for nm, shndx, weak in dynsyms(os.path.join(libdir, m)):
            if shndx == 0:
                und[nm] = und.get(nm, True) and weak
            else:
                exp.add(nm)
    need = {n: w for n, w in und.items() if n not in exp}
    with open(outpath, 'w') as f:
        f.write('# symbol weak(0/1) -- regenerate with gen_imports.py --libs\n')
        for n in sorted(need):
            f.write('%s %d\n' % (n, int(need[n])))
    print('wrote %s: %d imports' % (outpath, len(need)))

if __name__ == '__main__':
    libdir = sys.argv[1]
    outpath = sys.argv[2]
    modules = sys.argv[3:]
    main(libdir, modules, outpath)

