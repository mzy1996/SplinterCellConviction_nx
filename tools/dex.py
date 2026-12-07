#!/usr/bin/env python3
"""Minimal DEX reader + disassembler for the Java layer of an Android game.

Reads classes.dex, prints every class, its methods (with prototypes) and for
methods that have code, a linear disassembly naming the strings, types, fields
and methods each instruction refers to.  Enough to recover the order of the
JNI calls the Java side makes (onSurfaceCreated, onDrawFrame, ...).
"""
import struct, sys

class Dex:
    def __init__(self, path):
        self.d = open(path, 'rb').read()
        d = self.d
        assert d[:4] == b'dex\n', 'not a dex'
        (self.string_ids_size, self.string_ids_off) = struct.unpack_from('<II', d, 0x38)
        (self.type_ids_size, self.type_ids_off) = struct.unpack_from('<II', d, 0x40)
        (self.proto_ids_size, self.proto_ids_off) = struct.unpack_from('<II', d, 0x48)
        (self.field_ids_size, self.field_ids_off) = struct.unpack_from('<II', d, 0x50)
        (self.method_ids_size, self.method_ids_off) = struct.unpack_from('<II', d, 0x58)
        (self.class_defs_size, self.class_defs_off) = struct.unpack_from('<II', d, 0x60)
        self._strings = {}
        self._types = {}
        self._protos = {}
        self._methods = {}
        self._fields = {}

    def u16(self, off): return struct.unpack_from('<H', self.d, off)[0]
    def u32(self, off): return struct.unpack_from('<I', self.d, off)[0]

    def uleb(self, off):
        result = 0; shift = 0
        while True:
            b = self.d[off]; off += 1
            result |= (b & 0x7f) << shift
            if not (b & 0x80):
                return result, off
            shift += 7

    def mutf8(self, off):
        # string_data_item: uleb128 utf16 length, then MUTF-8 bytes to NUL
        n, off = self.uleb(off)
        out = []
        while True:
            b = self.d[off]; off += 1
            if b == 0: break
            if b < 0x80:
                out.append(chr(b))
            elif (b & 0xe0) == 0xc0:
                b2 = self.d[off]; off += 1
                out.append(chr(((b & 0x1f) << 6) | (b2 & 0x3f)))
            else:
                b2 = self.d[off]; b3 = self.d[off+1]; off += 2
                out.append(chr(((b & 0x0f) << 12) | ((b2 & 0x3f) << 6) | (b3 & 0x3f)))
        return ''.join(out)

    def string(self, i):
        if i not in self._strings:
            self._strings[i] = self.mutf8(self.u32(self.string_ids_off + 4*i))
        return self._strings[i]

    def type(self, i):
        if i not in self._types:
            self._types[i] = self.string(self.u32(self.type_ids_off + 4*i))
        return self._types[i]

    def proto(self, i):
        if i in self._protos: return self._protos[i]
        off = self.proto_ids_off + 12*i
        shorty_idx, ret_idx, params_off = struct.unpack_from('<III', self.d, off)
        params = []
        if params_off:
            n = self.u32(params_off)
            for k in range(n):
                params.append(self.type(self.u16(params_off + 4 + 2*k)))
        self._protos[i] = (self.type(ret_idx), params)
        return self._protos[i]

    def method(self, i):
        if i in self._methods: return self._methods[i]
        off = self.method_ids_off + 8*i
        cls_idx, proto_idx, name_idx = struct.unpack_from('<HHI', self.d, off)
        cls = self.type(cls_idx)
        ret, params = self.proto(proto_idx)
        name = self.string(name_idx)
        s = '%s->%s(%s)%s' % (cls, name, ''.join(params), ret)
        self._methods[i] = s
        return s

    def field(self, i):
        if i in self._fields: return self._fields[i]
        off = self.field_ids_off + 8*i
        cls_idx, type_idx, name_idx = struct.unpack_from('<HHI', self.d, off)
        s = '%s->%s:%s' % (self.type(cls_idx), self.string(name_idx), self.type(type_idx))
        self._fields[i] = s
        return s

    def classes(self):
        out = []
        for i in range(self.class_defs_size):
            off = self.class_defs_off + 32*i
            (class_idx, access, super_idx, ifaces, src, ann, data_off, sv) = struct.unpack_from('<IIIIIIII', self.d, off)
            out.append((self.type(class_idx), access, self.type(super_idx) if super_idx != 0xffffffff else None, data_off))
        return out

    def class_methods(self, data_off):
        """returns list of (method_idx, access, code_off, is_direct)"""
        res = []
        if not data_off: return res
        off = data_off
        sf, off = self.uleb(off)
        inf, off = self.uleb(off)
        dm, off = self.uleb(off)
        vm, off = self.uleb(off)
        for _ in range(sf):
            _, off = self.uleb(off); _, off = self.uleb(off)
        for _ in range(inf):
            _, off = self.uleb(off); _, off = self.uleb(off)
        for direct in (1, 0):
            n = dm if direct else vm
            idx = 0
            for _ in range(n):
                diff, off = self.uleb(off); idx += diff
                acc, off = self.uleb(off)
                code, off = self.uleb(off)
                res.append((idx, acc, code, direct))
        return res

FMT_LEN = {}
def _set(fmt, ops, ln):
    for op in ops: FMT_LEN[op] = (fmt, ln)

# opcode -> (format, code units)
_set('10x', [0x00, 0x0e], 1)
_set('12x', [0x01, 0x04, 0x07, 0x21], 1)
_set('11x', [0x0a,0x0b,0x0c,0x0d,0x0f,0x10,0x11,0x1d,0x1e,0x27], 1)
_set('11n', [0x12], 1)
_set('21s', [0x13,0x16], 2)
_set('31i', [0x14,0x17], 3)
_set('21h', [0x15,0x19], 2)
_set('51l', [0x18], 5)
_set('21c', [0x1a,0x1c,0x1f,0x22,0x60,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6a,0x6b,0x6c,0x6d,0xfe,0xff], 2)
_set('31c', [0x1b], 3)
_set('22c', [0x20,0x23,0x52,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x5b,0x5c,0x5d,0x5e,0x5f], 2)
_set('35c', [0x24,0x6e,0x6f,0x70,0x71,0x72,0xfc], 3)
_set('3rc', [0x25,0x74,0x75,0x76,0x77,0x78,0xfd], 3)
_set('31t', [0x26,0x2b,0x2c], 3)
_set('10t', [0x28], 1)
_set('20t', [0x29], 2)
_set('30t', [0x2a], 3)
_set('23x', list(range(0x2d,0x32)) + list(range(0x44,0x52)) + list(range(0x90,0xb0)), 2)
_set('22t', list(range(0x32,0x38)), 2)
_set('21t', list(range(0x38,0x3e)), 2)
_set('22s', list(range(0xd0,0xd8)), 2)
_set('22b', list(range(0xd8,0xe3)), 2)
_set('12x', list(range(0x7b,0x90)) + list(range(0xb0,0xd0)), 1)
_set('32x', [0x02,0x05,0x08], 3)
_set('45cc', [0xfa], 4)
_set('4rcc', [0xfb], 4)

def s8(v): return v - 256 if v & 0x80 else v
def s16(v): return v - 65536 if v & 0x8000 else v
def s32(v): return v - 0x100000000 if v & 0x80000000 else v

def disasm(dex, code_off, regs=None):
    d = dex.d
    regs_size = dex.u16(code_off); ins_size = dex.u16(code_off+2)
    insns_size = dex.u32(code_off+12)
    base = code_off + 16
    out = []
    pc = 0
    while pc < insns_size:
        u = dex.u16(base + 2*pc)
        op = u & 0xff
        fmt, ln = FMT_LEN.get(op, ('?', 1))
        txt = ''
        try:
            if fmt == '10x':
                txt = ''
            elif fmt == '12x':
                a = (u >> 8) & 0xf; b = (u >> 12) & 0xf
                txt = 'v%d, v%d' % (a, b)
            elif fmt == '11n':
                a = (u >> 8) & 0xf; lit = (u >> 12) & 0xf
                if lit & 8: lit -= 16
                txt = 'v%d, #%d' % (a, lit)
            elif fmt == '11x':
                txt = 'v%d' % ((u >> 8) & 0xff)
            elif fmt == '21s':
                txt = 'v%d, #%d' % ((u >> 8) & 0xff, s16(dex.u16(base+2*pc+2)))
            elif fmt == '21h':
                txt = 'v%d, #0x%x' % ((u >> 8) & 0xff, dex.u16(base+2*pc+2) << 16)
            elif fmt == '31i':
                txt = 'v%d, #0x%x' % ((u >> 8) & 0xff, dex.u32(base+2*pc+2))
            elif fmt == '51l':
                lo = dex.u32(base+2*pc+2); hi = dex.u32(base+2*pc+4)
                txt = 'v%d, #0x%x' % ((u >> 8) & 0xff, (hi << 32) | lo)
            elif fmt == '21c':
                idx = dex.u16(base+2*pc+2)
                if op in (0x1a,): txt = 'v%d, "%s"' % ((u >> 8) & 0xff, dex.string(idx))
                elif op == 0x1c: txt = 'v%d, %s' % ((u >> 8) & 0xff, dex.type(idx))
                elif op == 0x1f: txt = 'v%d, %s' % ((u >> 8) & 0xff, dex.type(idx))
                elif op == 0x22: txt = 'v%d, %s' % ((u >> 8) & 0xff, dex.type(idx))
                else: txt = 'v%d, %s' % ((u >> 8) & 0xff, dex.field(idx))
            elif fmt == '31c':
                idx = dex.u32(base+2*pc+2)
                txt = 'v%d, "%s"' % ((u >> 8) & 0xff, dex.string(idx))
            elif fmt == '22c':
                a = (u >> 8) & 0xf; b = (u >> 12) & 0xf
                idx = dex.u16(base+2*pc+2)
                if op == 0x20: txt = 'v%d, v%d, %s' % (a, b, dex.type(idx))
                elif op == 0x23: txt = 'v%d, v%d, %s' % (a, b, dex.type(idx))
                else: txt = 'v%d, v%d, %s' % (a, b, dex.field(idx))
            elif fmt == '35c':
                a = (u >> 12) & 0xf; g = (u >> 8) & 0xf
                idx = dex.u16(base+2*pc+2)
                w = dex.u16(base+2*pc+4)
                c = w & 0xf; dd = (w >> 4) & 0xf; e = (w >> 8) & 0xf; f = (w >> 12) & 0xf
                regs_used = [c, dd, e, f, g][:a]
                what = dex.method(idx) if op in (0x6e,0x6f,0x70,0x71,0x72,0xfa) else dex.type(idx)
                txt = '{%s}, %s' % (', '.join('v%d' % r for r in regs_used), what)
            elif fmt == '3rc':
                a = (u >> 8) & 0xff
                idx = dex.u16(base+2*pc+2)
                start = dex.u16(base+2*pc+4)
                what = dex.method(idx) if op in (0x74,0x75,0x76,0x77,0x78,0xfb) else dex.type(idx)
                txt = '{v%d..v%d}, %s' % (start, start + a - 1, what)
            elif fmt == '22t':
                a = (u >> 8) & 0xf; b = (u >> 12) & 0xf
                txt = 'v%d, v%d, %+d' % (a, b, s16(dex.u16(base+2*pc+2)))
            elif fmt == '21t':
                txt = 'v%d, %+d' % ((u >> 8) & 0xff, s16(dex.u16(base+2*pc+2)))
            elif fmt == '10t':
                txt = '%+d' % s8((u >> 8) & 0xff)
            elif fmt == '20t':
                txt = '%+d' % s16(dex.u16(base+2*pc+2))
            elif fmt == '30t':
                txt = '%+d' % s32(dex.u32(base+2*pc+2))
            elif fmt == '23x':
                a = (u >> 8) & 0xff; w = dex.u16(base+2*pc+2)
                txt = 'v%d, v%d, v%d' % (a, w & 0xff, (w >> 8) & 0xff)
            elif fmt == '22s':
                a = (u >> 8) & 0xf; b = (u >> 12) & 0xf
                txt = 'v%d, v%d, #%d' % (a, b, s16(dex.u16(base+2*pc+2)))
            elif fmt == '22b':
                a = (u >> 8) & 0xff; w = dex.u16(base+2*pc+2)
                txt = 'v%d, v%d, #%d' % (a, w & 0xff, s8((w >> 8) & 0xff))
            elif fmt == '32x':
                txt = 'v%d, v%d' % (dex.u16(base+2*pc+2), dex.u16(base+2*pc+4))
            elif fmt == '31t':
                txt = 'v%d, %+d' % ((u >> 8) & 0xff, s32(dex.u32(base+2*pc+2)))
            else:
                txt = '<%02x>' % op
        except Exception as e:
            txt = '<err %s>' % e
        out.append((pc, op, txt))
        pc += ln
    return out, regs_size, ins_size

def main(argv):
    dex = Dex(argv[1])
    want = argv[2] if len(argv) > 2 else None
    out = []
    names = {0x1a:'const-string',0x1b:'const-string/jumbo',0x6e:'invoke-virtual',0x6f:'invoke-super',
             0x70:'invoke-direct',0x71:'invoke-static',0x72:'invoke-interface',
             0x74:'invoke-virtual/range',0x75:'invoke-super/range',0x76:'invoke-direct/range',
             0x77:'invoke-static/range',0x78:'invoke-interface/range',
             0x22:'new-instance',0x1c:'const-class',0x20:'instance-of',0xfe:'const-method-handle',
             0xff:'const-method-type',0xfc:'invoke-custom'}
    out.append('classes: %d, methods: %d, strings: %d' % (dex.class_defs_size, dex.method_ids_size, dex.string_ids_size))
    for cls, access, sup, data in dex.classes():
        methods = dex.class_methods(data)
        if want and want not in cls:
            continue
        out.append('')
        out.append('class %s (super %s) flags=0x%x methods=%d' % (cls, sup, access, len(methods)))
        for midx, acc, code, direct in methods:
            out.append('  %s  [%s%s]' % (dex.method(midx), 'direct' if direct else 'virtual',
                                          ', code' if code else ''))
            if code and (want or True):
                ins, rs, isz = disasm(dex, code)
                out.append('    regs=%d ins=%d units=%d' % (rs, isz, len(ins)))
                for pc, op, txt in ins:
                    nm = names.get(op, '')
                    out.append('      %04x  %-4s %-22s %s' % (pc, nm, '', txt))
    open(argv[3] if len(argv) > 3 else argv[1] + '.dump.txt', 'w', encoding='utf-8').write('\n'.join(out))
    print('wrote', argv[3] if len(argv) > 3 else argv[1] + '.dump.txt', len(out), 'lines')

if __name__ == '__main__':
    main(sys.argv)
