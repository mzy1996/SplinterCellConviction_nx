/* schp_dxt.c -- an S3TC (DXT1/DXT3/DXT5) decoder to RGBA8.
 *
 * The universal 3.0.4 data set's textures are not TGA and not PVRTC: every one
 * of the 1070 texture entries inside the .pack ZIPs is a DDS file whose
 * pixel format is FourCC "DXT5" (see docs/analysis/E_universal_build.md, "Input
 * and textures"). The engine's NVHHDDSLoad strips the 128-byte DDS header and
 * calls glCompressedTexImage2D once per mip level with
 * internalformat = GL_COMPRESSED_RGBA_S3TC_DXT5_EXT (0x83f3) -- and Mesa's
 * GLES 1.1 front end has no S3TC, so every upload was rejected with
 * GL_INVALID_ENUM and the texture stayed unallocated: sampling it returns
 * white, which is exactly the "all geometry is white" symptom.
 *
 * The formats, as S3TC defines them: a 4x4 block is 8 bytes (DXT1) or 16
 * bytes (DXT3, DXT5). The colour half is two RGB565 endpoints plus 2-bit
 * per-pixel indices; the alpha half is either 4-bit explicit alpha (DXT3) or
 * two 8-bit endpoints plus 3-bit per-pixel indices (DXT5). Written from the
 * format's description. MIT.
 *
 * Two robustness rules, both learned from the sprite path (2026-12-07):
 *
 *   - A level's size follows from the format and the dimensions, so src_len 0
 *     (a caller without a size) is decoded as the level's own size rather than
 *     rejected. The engine uploads one level more than its size table holds --
 *     `mipCount + 1` uploads over `mipCount` entries (schp2_disasm.txt,
 *     LoadTextureFromDDSData 0x4066c6 vs NVHHDDSAllocData 0x407070) -- so the
 *     last upload of every DDS in this data set has imageSize 0 and data NULL;
 *     a non-NULL pointer with size 0 must still decode.
 *   - A short-but-nonzero length is a real error and still fails.
 */
#include <stdint.h>
#include <string.h>

/* The 64-entry 8-bit expansion of a 6-bit channel. */
static uint8_t s6(uint32_t v) { return (uint8_t)((v << 2) | (v >> 4)); }
static uint8_t s5(uint32_t v) { return (uint8_t)((v << 3) | (v >> 2)); }

/* A block's four colours, expanded to RGBA8 (a = 255 unless DXT1's punch-through
 * mode makes one of them transparent). */
static void colour_block(const uint8_t *p, int dxt1, uint8_t out[4][4], int *n) {
  const uint32_t c0 = (uint32_t)p[0] | ((uint32_t)p[1] << 8);
  const uint32_t c1 = (uint32_t)p[2] | ((uint32_t)p[3] << 8);
  uint8_t r[4], g[4], b[4], a[4];

  r[0] = s5((c0 >> 11) & 31), g[0] = s6((c0 >> 5) & 63), b[0] = s5(c0 & 31), a[0] = 255;
  r[1] = s5((c1 >> 11) & 31), g[1] = s6((c1 >> 5) & 63), b[1] = s5(c1 & 31), a[1] = 255;
  if (!dxt1 || c0 > c1) {
    /* four opaque colours: 2/3 and 1/3 of the way from c0 to c1 */
    r[2] = (uint8_t)((2 * r[0] + r[1]) / 3);
    g[2] = (uint8_t)((2 * g[0] + g[1]) / 3);
    b[2] = (uint8_t)((2 * b[0] + b[1]) / 3);
    a[2] = 255;
    r[3] = (uint8_t)((r[0] + 2 * r[1]) / 3);
    g[3] = (uint8_t)((g[0] + 2 * g[1]) / 3);
    b[3] = (uint8_t)((b[0] + 2 * b[1]) / 3);
    a[3] = 255;
    *n = 4;
  } else {
    /* DXT1's three-colour mode: the third mixes 1/2, the fourth is
     * transparent black */
    r[2] = (uint8_t)((r[0] + r[1]) / 2);
    g[2] = (uint8_t)((g[0] + g[1]) / 2);
    b[2] = (uint8_t)((b[0] + b[1]) / 2);
    a[2] = 255;
    r[3] = g[3] = b[3] = 0;
    a[3] = 0;
    *n = 3;
  }
  for (int i = 0; i < 4; i++) {
    out[i][0] = r[i];
    out[i][1] = g[i];
    out[i][2] = b[i];
    out[i][3] = a[i];
  }
}

/* DXT5's alpha block: two endpoints and sixteen 3-bit indices. */
static void alpha_dxt5(const uint8_t *p, uint8_t a[16]) {
  const int a0 = p[0], a1 = p[1];
  uint8_t table[8];
  table[0] = (uint8_t)a0;
  table[1] = (uint8_t)a1;
  if (a0 > a1) {
    for (int i = 1; i < 7; i++)
      table[i + 1] = (uint8_t)(((7 - i) * a0 + i * a1) / 7);
  } else {
    for (int i = 1; i < 5; i++)
      table[i + 1] = (uint8_t)(((5 - i) * a0 + i * a1) / 5);
    table[6] = 0;
    table[7] = 255;
  }
  /* 48 bits of indices, three bits each, low bits first */
  uint64_t bits = 0;
  for (int i = 0; i < 6; i++)
    bits |= (uint64_t)p[2 + i] << (8 * i);
  for (int i = 0; i < 16; i++)
    a[i] = table[(bits >> (3 * i)) & 7u];
}

/* The number of bytes one level of `ifmt` at w x h occupies: the block count
 * S3TC defines, on 4x4 blocks of 8 (DXT1) or 16 (DXT3/DXT5) bytes. A level of
 * the engine's data is always exactly this, which is why a caller that has no
 * size (imageSize 0) can still be served: the geometry alone decides it. */
size_t schp_dxt_level_bytes(int ifmt, int w, int h) {
  const int dxt1 = (ifmt == 0x83F0 || ifmt == 0x83F1);
  const int dxt3 = (ifmt == 0x83F2);
  const int dxt5 = (ifmt == 0x83F3);
  if ((!dxt1 && !dxt3 && !dxt5) || w <= 0 || h <= 0)
    return 0;
  return (size_t)((w + 3) / 4) * (size_t)((h + 3) / 4) * (dxt1 ? 8u : 16u);
}

int schp_dxt_decode(const uint8_t *src, size_t src_len, int w, int h, int ifmt,
                    uint8_t *dst) {
  const int dxt1 = (ifmt == 0x83F0 || ifmt == 0x83F1); /* RGB/RGBA DXT1 */
  const int dxt3 = (ifmt == 0x83F2);
  const int dxt5 = (ifmt == 0x83F3);
  if ((!dxt1 && !dxt3 && !dxt5) || !src || !dst || w <= 0 || h <= 0)
    return -1;

  const int bw = (w + 3) / 4, bh = (h + 3) / 4;
  const size_t block = dxt1 ? 8u : 16u;
  const size_t need = (size_t)bw * (size_t)bh * block;
  /* src_len 0 means "the caller has no size for this level", not "no data":
   * the engine's size table is one entry shorter than the number of levels it
   * uploads (see the top of schp_gl.c's DXT branch), and a level's byte count
   * is fixed by the format. Any other short length is a real error. */
  if (src_len != 0 && src_len < need)
    return -1;

  for (int by = 0; by < bh; by++) {
    for (int bx = 0; bx < bw; bx++, src += block) {
      uint8_t alpha[16];
      if (dxt3) {
        /* four bits of explicit alpha a pixel */
        for (int i = 0; i < 16; i++) {
          const int nib = (src[i >> 1] >> ((i & 1) * 4)) & 15;
          alpha[i] = (uint8_t)(nib * 17);
        }
      } else if (dxt5) {
        alpha_dxt5(src, alpha);
      }
      uint8_t col[4][4];
      int n = 4;
      colour_block(src + (dxt1 ? 0 : 8), dxt1, col, &n);
      const uint8_t *idx = src + (dxt1 ? 4 : 12);
      uint32_t bits = (uint32_t)idx[0] | ((uint32_t)idx[1] << 8) |
                      ((uint32_t)idx[2] << 16) | ((uint32_t)idx[3] << 24);
      for (int py = 0; py < 4; py++) {
        const int y = by * 4 + py;
        if (y >= h)
          break;
        for (int px = 0; px < 4; px++) {
          const int x = bx * 4 + px;
          if (x >= w)
            continue;
          const int i = py * 4 + px;
          const int k = (int)((bits >> (2 * i)) & 3u);
          uint8_t *o = dst + ((size_t)y * (size_t)w + (size_t)x) * 4u;
          o[0] = col[k][0];
          o[1] = col[k][1];
          o[2] = col[k][2];
          if (dxt1)
            o[3] = k < n ? 255 : col[k][3];
          else
            o[3] = alpha[i];
        }
      }
    }
  }
  return 0;
}
