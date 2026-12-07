import struct, sys

d = open(r"work/apk/classes.dex", 'rb').read()

# --- minimal dex helpers -------------------------------------------------
string_ids_size, string_ids_off = struct.unpack_from('<II', d, 0x38)
type_ids_size, type_ids_off = struct.unpack_from('<II', d, 0x40)
proto_ids_size, proto_ids_off = struct.unpack_from('<II', d, 0x48)
method_ids_size, method_ids_off = struct.unpack_from('<II', d, 0x58)
class_defs_size, class_defs_off = struct.unpack_from('<II', d, 0x60)


def u16(o): return struct.unpack_from('<H', d, o)[0]
def u32(o): return struct.unpack_from('<I', d, o)[0]


def uleb(o):
    r = s = 0
    while True:
        b = d[o]; o += 1
        r |= (b & 0x7f) << s
        if not b & 0x80:
            return r, o
        s += 7


def mutf8(o):
    n, o = uleb(o)
    out = []
    while True:
        b = d[o]; o += 1
        if b == 0:
            break
        if b < 0x80:
            out.append(chr(b))
        elif b & 0xe0 == 0xc0:
            b2 = d[o]; o += 1
            out.append(chr(((b & 0x1f) << 6) | (b2 & 0x3f)))
        else:
            b2 = d[o]; b3 = d[o + 1]; o += 2
            out.append(chr(((b & 0x0f) << 12) | ((b2 & 0x3f) << 6) | (b3 & 0x3f)))
    return ''.join(out)


def sid(i): return mutf8(u32(string_ids_off + 4 * i))
def tid(i): return sid(u32(type_ids_off + 4 * i))


def proto(i):
    o = proto_ids_off + 12 * i
    _shorty, ret, params = struct.unpack_from('<III', d, o)
    ps = []
    if params:
        n = u32(params)
        for k in range(n):
            ps.append(tid(u16(params + 4 + 2 * k)))
    return tid(ret), ps


def meth(i):
    cls, pr, nm = struct.unpack_from('<HHI', d, method_ids_off + 8 * i)
    r, ps = proto(pr)
    return '%s->%s(%s)%s' % (tid(cls), sid(nm), ''.join(ps), r)


def class_methods(data_off):
    res = []
    off = data_off
    sf, off = uleb(off); inf, off = uleb(off); dm, off = uleb(off); vm, off = uleb(off)
    for _ in range(sf):
        _, off = uleb(off); _, off = uleb(off)
    for _ in range(inf):
        _, off = uleb(off); _, off = uleb(off)
    for direct in (1, 0):
        idx = 0
        for _ in range(dm if direct else vm):
            diff, off = uleb(off); idx += diff
            acc, off = uleb(off); code, off = uleb(off)
            res.append((idx, code))
    return res


NAMES = {0x01:'move',0x04:'move-wide',0x07:'move-object',0x0a:'move-result',
 0x0b:'move-result-wide',0x0c:'move-result-object',0x0d:'move-exception',
 0x0e:'return-void',0x0f:'return',0x10:'return-wide',0x11:'return-object',
 0x12:'const/4',0x13:'const/16',0x14:'const',0x15:'const/high16',
 0x16:'const-wide/16',0x17:'const-wide/32',0x18:'const-wide',0x19:'const-wide/high16',
 0x1a:'const-string',0x1c:'const-class',0x1f:'check-cast',0x22:'new-instance',
 0x27:'throw',0x28:'goto',0x29:'goto/16',0x2a:'goto/32',0x32:'if-eq',0x33:'if-ne',
 0x34:'if-lt',0x35:'if-ge',0x36:'if-gt',0x37:'if-le',0x38:'if-eqz',0x39:'if-nez',
 0x3a:'if-ltz',0x3b:'if-gez',0x3c:'if-gtz',0x3d:'if-lez',0x52:'iget',0x53:'iget-wide',
 0x54:'iget-object',0x60:'sget',0x62:'sget-object',0x6e:'invoke-virtual',
 0x70:'invoke-direct',0x71:'invoke-static',0x72:'invoke-interface',
 0x81:'int-to-long',0x82:'int-to-float',0x83:'int-to-double',0x84:'long-to-int',
 0x87:'float-to-int',0x8a:'double-to-int',0x8e:'int-to-char',0x90:'add-int',
 0x91:'sub-int',0x92:'mul-int',0x93:'div-int',0xab:'add-double',0xac:'sub-double',
 0xad:'mul-double',0xae:'div-double',0xd0:'add-int/lit16',0xd1:'rsub-int',
 0xd2:'mul-int/lit16',0xdb:'div-int/lit8',0xd8:'add-int/lit8'}

LEN = {}
def s(fmt, ops, n):
    for o in ops:
        LEN[o] = (fmt, n)
s('1x', [0x01,0x04,0x07,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,0x10,0x11,0x12,0x27], 1)
s('2x', [0x02,0x05,0x08], 3)
s('12x', list(range(0x32,0x38))+list(range(0x7b,0x90))+list(range(0xb0,0xd0)), 1)
s('21s', [0x13,0x16], 2)
s('31i', [0x14,0x17], 3)
s('21h', [0x15,0x19], 2)
s('51l', [0x18], 5)
s('21c', [0x1a,0x1c,0x1f,0x22,0x60,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6a,0x6b,0x6c,0x6d], 2)
s('22c', [0x20,0x23,0x52,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x5b,0x5c,0x5d,0x5e,0x5f], 2)
s('35c', [0x24,0x6e,0x6f,0x70,0x71,0x72], 3)
s('3rc', [0x25,0x74,0x75,0x76,0x77,0x78], 3)
s('10t', [0x28], 1)
s('20t', [0x29], 2)
s('30t', [0x2a], 3)
s('21t', list(range(0x38,0x3e)), 2)
s('22t', list(range(0x32,0x38)), 2)
s('23x', list(range(0x2d,0x32))+list(range(0x44,0x52))+list(range(0x90,0xb0)), 2)
s('22s', list(range(0xd0,0xd8)), 2)
s('22b', list(range(0xd8,0xe3)), 2)

def s16(v): return v - 65536 if v & 0x8000 else v
def s32(v): return v - 0x100000000 if v & 0x80000000 else v


def dump(method_sub, argnames=''):
    for i in range(class_defs_size):
        o = class_defs_off + 32 * i
        cls_idx, acc, sup, ifc, src, ann, data, sv = struct.unpack_from('<8I', d, o)
        name = tid(cls_idx)
        if 'GloftR6HP/Game;' not in name:
            continue
        for midx, code in class_methods(data):
            full = meth(midx)
            if method_sub not in full:
                continue
            print('====', full)
            insns = u32(code + 12)
            base = code + 16
            pc = 0
            while pc < insns:
                u = u16(base + 2 * pc)
                op = u & 0xff
                fmt, ln = LEN.get(op, ('?', 1))
                txt = ''
                if fmt == '1x':
                    txt = ''
                elif fmt == '12x':
                    txt = 'v%d, v%d' % ((u >> 8) & 0xf, (u >> 12) & 0xf)
                elif fmt == '2x':
                    txt = 'v%d, v%d' % (u16(base + 2 * pc + 2), u16(base + 2 * pc + 4))
                elif fmt == '21s':
                    txt = 'v%d, #%d' % ((u >> 8) & 0xff, s16(u16(base + 2 * pc + 2)))
                elif fmt == '21h':
                    txt = 'v%d, #0x%x' % ((u >> 8) & 0xff, u16(base + 2 * pc + 2) << 16)
                elif fmt == '31i':
                    txt = 'v%d, #0x%x' % ((u >> 8) & 0xff, u32(base + 2 * pc + 2))
                elif fmt == '51l':
                    lo = u32(base + 2 * pc + 2); hi = u32(base + 2 * pc + 4)
                    txt = 'v%d, #0x%x' % ((u >> 8) & 0xff, (hi << 32) | lo)
                elif fmt == '21c':
                    txt = ' #%d' % u16(base + 2 * pc + 2)
                elif fmt == '22c':
                    txt = 'v%d, v%d, #%d' % ((u >> 8) & 0xf, (u >> 12) & 0xf, u16(base + 2 * pc + 2))
                elif fmt == '35c':
                    txt = 'args %x, #%d' % ((u >> 12) & 0xf, u16(base + 2 * pc + 2))
                elif fmt == '21t':
                    txt = 'v%d, %+d' % ((u >> 8) & 0xff, s16(u16(base + 2 * pc + 2)))
                elif fmt == '22t':
                    txt = 'v%d, v%d, %+d' % ((u >> 8) & 0xf, (u >> 12) & 0xf, s16(u16(base + 2 * pc + 2)))
                elif fmt == '10t':
                    v = (u >> 8) & 0xff
                    txt = '%+d' % (v - 256 if v & 0x80 else v)
                elif fmt == '20t':
                    txt = '%+d' % s16(u16(base + 2 * pc + 2))
                elif fmt == '30t':
                    txt = '%+d' % s32(u32(base + 2 * pc + 2))
                elif fmt == '23x':
                    w = u16(base + 2 * pc + 2)
                    txt = 'v%d, v%d, v%d' % ((u >> 8) & 0xff, w & 0xff, (w >> 8) & 0xff)
                elif fmt == '22s':
                    txt = 'v%d, v%d, #%d' % ((u >> 8) & 0xf, (u >> 12) & 0xf,
                                            s16(u16(base + 2 * pc + 2)))
                elif fmt == '22b':
                    w = u16(base + 2 * pc + 2)
                    b = (w >> 8) & 0xff
                    txt = 'v%d, v%d, #%d' % ((u >> 8) & 0xff, w & 0xff, b - 256 if b & 0x80 else b)
                else:
                    txt = 'RAW %04x' % u
                print('  %04x  %-18s %s' % (pc, NAMES.get(op, 'op%02x' % op), txt))
                pc += ln


if __name__ == '__main__':
    dump(sys.argv[1])
