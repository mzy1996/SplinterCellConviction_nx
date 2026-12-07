#!/usr/bin/env python3
"""Extract printable strings with virtual addresses from an ELF32 ARM .so."""
import sys, struct, re

def parse_elf(data):
    assert data[:4] == b'\x7fELF'
    is64 = data[4] == 2
    e_shoff = struct.unpack_from('<I', data, 0x20)[0]
    e_shentsize = struct.unpack_from('<H', data, 0x2e)[0]
    e_shnum = struct.unpack_from('<H', data, 0x30)[0]
    e_shstrndx = struct.unpack_from('<H', data, 0x32)[0]
    secs = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        name, stype, flags, addr, offset, size = struct.unpack_from('<IIIIII', data, off)
        secs.append(dict(name_off=name, type=stype, flags=flags, addr=addr, off=offset, size=size))
    stroff = secs[e_shstrndx]['off']
    for s in secs:
        end = data.index(b'\0', stroff + s['name_off'])
        s['name'] = data[stroff + s['name_off']:end].decode('latin1')
    return secs

def strings(data, sec, minlen=3):
    out = []
    blob = data[sec['off']:sec['off'] + sec['size']]
    for m in re.finditer(rb'[\x20-\x7e]{%d,}' % minlen, blob):
        out.append((sec['addr'] + m.start(), m.group().decode('latin1')))
    return out

def main(path):
    data = open(path, 'rb').read()
    secs = parse_elf(data)
    rows = []
    for s in secs:
        if s['type'] == 1 and s['size'] and (s['flags'] & 0x2):  # PROGBITS, ALLOC
            rows.extend(strings(data, s))
    rows.sort()
    with open(path + '.strings.txt', 'w', encoding='utf-8') as f:
        for a, t in rows:
            f.write('%08x %s\n' % (a, t))
    print('wrote', path + '.strings.txt', len(rows), 'strings')

if __name__ == '__main__':
    main(sys.argv[1])
