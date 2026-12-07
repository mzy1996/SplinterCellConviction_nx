/* schp_gl.c -- the GL context the game's Java side would have made, and the
 * differences between the phone's driver and Mesa's on this port.
 *
 * libschp.so links no EGL: on Android the activity's GameGLSurfaceView owned
 * the context and the engine only ever made GL calls. It imports 95 gl*
 * entry points and not one of them is a shader call -- this is an OpenGL ES
 * 1.1 fixed-function engine (glMatrixMode/glLoadIdentity/glOrthox/
 * glColorPointer/glTexEnvi), with the OES framebuffer extension for its
 * render targets. The port therefore makes an ES 1 context, and Mesa's
 * GLES 1.1 front end is the whole renderer.
 *
 * Four things are answered here, all through the runtime's port_gl_wrap():
 *
 *   1. glViewport/glScissor. The engine lays out an 854x480 screen (the
 *      Xperia Play's, the size this data set was authored for) and would draw
 *      it into the bottom-left corner of a 1280x720 window. The viewport and
 *      scissor of the default framebuffer are scaled to the window; 854x480
 *      and 1280x720 are both 16:9, so the picture fills it unchanged. Render
 *      targets (a bound framebuffer) are left exactly as the engine asked.
 *   2. The OES framebuffer entry points. Mesa's AArch32 ES 1 front end does
 *      not export the gl*OES names this engine imports; each one is served by
 *      its core equivalent (schp_gl_oes.c has the table).
 *   3. glCompressedTexImage2D. The texture payloads are compressed, and which
 *      codec depends on the data set: PVRTC (2/4 bpp, the old Xperia Play data)
 *      or S3TC/DXT1/3/5 (the universal build's DDS textures). Mesa serves
 *      neither, so both are decoded to RGBA8 here (schp_pvrtc.c, schp_dxt.c);
 *      anything left over becomes an empty RGBA image rather than an
 *      unallocated texture the engine would sample as white. Every level of a
 *      format served here gets an RGBA image, including the one level the
 *      engine uploads past the end of its own size table with no payload at
 *      all (see the DXT branch: that upload is the sprite path's).
 *   4. GL_COMBINE, which ES 1 has only as an extension: replaced by
 *      GL_MODULATE (schp_gl_oes.c), as the sibling port of this engine
 *      family had to.
 *   5. glOrthox/glDrawArrays, only to measure the 2D (menu/HUD) pass once if
 *      it ever needs diagnosing: the first two draws after a 2D ortho are
 *      logged with the state the UI is using.
 * MIT.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <switch.h>

#include "dcr_boost.h"
#include "dcr_path.h"
#include "gl_layer.h"
#include "rt_window.h"
#include "schp.h"
#include "util.h"

typedef int32_t EGLint;
typedef uint32_t EGLBoolean;
#define EGL_SUCCESS 0x3000
#define EGL_ALPHA_SIZE 0x3021
#define EGL_BLUE_SIZE 0x3022
#define EGL_GREEN_SIZE 0x3023
#define EGL_RED_SIZE 0x3024
#define EGL_DEPTH_SIZE 0x3025
#define EGL_STENCIL_SIZE 0x3026
#define EGL_SURFACE_TYPE 0x3033
#define EGL_NONE 0x3038
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_CONTEXT_CLIENT_VERSION 0x3098
#define EGL_WINDOW_BIT 0x0004
#define EGL_OPENGL_ES_BIT 0x0001

void *b_eglGetDisplay(void *native);
EGLBoolean b_eglInitialize(void *dpy, EGLint *major, EGLint *minor);
EGLint b_eglGetError(void);
EGLBoolean b_eglChooseConfig(void *dpy, const EGLint *attrs, void **configs, EGLint cap,
                             EGLint *num);
void *b_eglCreateWindowSurface(void *dpy, void *cfg, void *win, const EGLint *attrs);
void *b_eglCreateContext(void *dpy, void *cfg, void *share, const EGLint *attrs);
EGLBoolean b_eglMakeCurrent(void *dpy, void *draw, void *read, void *ctx);
EGLBoolean b_eglSwapInterval(void *dpy, EGLint interval);
EGLBoolean b_eglSwapBuffers(void *dpy, void *surface);

#define GL_EXTENSIONS 0x1F03
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02

static void *s_dpy, *s_surf, *s_ctx;
static int s_w, s_h;
static char s_err[128];
static unsigned g_fbo; /* the framebuffer the engine last bound (0 = window) */

const char *schp_gl_error(void) { return s_err[0] ? s_err : "unknown"; }

void schp_gl_size(int *w, int *h) {
  if (w)
    *w = s_w;
  if (h)
    *h = s_h;
}

static void probe(const char *when) {
  typedef const unsigned char *(*get_str_fn)(unsigned);
  get_str_fn get_str = (get_str_fn)dcr_gl_lookup("glGetString");
  if (get_str) {
    debugPrintf("[egl] %s: vendor %s | renderer %s | version %s\n", when,
                (const char *)get_str(GL_VENDOR), (const char *)get_str(GL_RENDERER),
                (const char *)get_str(GL_VERSION));
  }
}

int schp_gl_init(void) {
  static char cache_dir[192];
  snprintf(cache_dir, sizeof cache_dir, "%s/mesa_cache", dcr_game_root());
  mkdir(cache_dir, 0777);
  setenv("MESA_GLSL_CACHE_DIR", cache_dir, 1);

  probe("before a context");

  s_dpy = b_eglGetDisplay(NULL);
  if (!s_dpy || !b_eglInitialize(s_dpy, NULL, NULL)) {
    snprintf(s_err, sizeof s_err, "no EGL display, error 0x%x", (unsigned)b_eglGetError());
    debugPrintf("[egl] %s\n", s_err);
    return -1;
  }

  /* An ES 1 config with a depth buffer and a stencil: the engine clears and
   * tests depth and its menu path uses the stencil for masks. RGBA8888 first,
   * RGB565 + depth-only as the fallbacks. */
  static const EGLint cfg_rgba[] = {
      EGL_RENDERABLE_TYPE, EGL_OPENGL_ES_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
      EGL_RED_SIZE,        8,                 EGL_GREEN_SIZE,   8,
      EGL_BLUE_SIZE,       8,                 EGL_ALPHA_SIZE,   8,
      EGL_DEPTH_SIZE,      24,                EGL_STENCIL_SIZE, 8,
      EGL_NONE};
  static const EGLint cfg_rgb565[] = {
      EGL_RENDERABLE_TYPE, EGL_OPENGL_ES_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
      EGL_RED_SIZE,        5,                 EGL_GREEN_SIZE,   6,
      EGL_BLUE_SIZE,       5,                 EGL_DEPTH_SIZE,   16,
      EGL_NONE};

  void *cfg = NULL;
  EGLint n = 0;
  if (!(b_eglChooseConfig(s_dpy, cfg_rgba, &cfg, 1, &n) && n >= 1) &&
      !(b_eglChooseConfig(s_dpy, cfg_rgb565, &cfg, 1, &n) && n >= 1)) {
    snprintf(s_err, sizeof s_err, "no usable window config (last error 0x%x)",
             (unsigned)b_eglGetError());
    debugPrintf("[egl] %s\n", s_err);
    return -1;
  }

  s_surf = b_eglCreateWindowSurface(s_dpy, cfg, nwindowGetDefault(), NULL);
  if (!s_surf) {
    snprintf(s_err, sizeof s_err, "no window surface, error 0x%x", (unsigned)b_eglGetError());
    debugPrintf("[egl] %s\n", s_err);
    return -1;
  }

  static const EGLint ctx1[] = {EGL_CONTEXT_CLIENT_VERSION, 1, EGL_NONE};
  s_ctx = b_eglCreateContext(s_dpy, cfg, NULL, ctx1);
  if (!s_ctx || !b_eglMakeCurrent(s_dpy, s_surf, s_surf, s_ctx)) {
    snprintf(s_err, sizeof s_err, "no GLES 1 context, error 0x%x", (unsigned)b_eglGetError());
    debugPrintf("[egl] %s\n", s_err);
    return -1;
  }
  probe("with the context");

  int w = 0, h = 0;
  dcr_window_size(&w, &h);
  s_w = w;
  s_h = h;
  debugPrintf("[egl] GLES 1 context, window %dx%d, engine %dx%d%s\n", w, h, g_schp_cfg.engine_w,
              g_schp_cfg.engine_h, DCR_GL_MESA ? "" : " (null renderer: nothing is drawn)");
  return 0;
}

void schp_gl_set_interval(int interval) {
  if (s_dpy)
    b_eglSwapInterval(s_dpy, interval);
}

/* A plain present, for the intro (no frame hooks, no boost bookkeeping). */
void schp_gl_present(void) {
  static int first = 1;
  if (first) {
    first = 0;
    dcr_boost_first_picture();
  }
  if (s_dpy && s_surf)
    b_eglSwapBuffers(s_dpy, s_surf);
}

void schp_gl_swap(void) {
  static int first = 1;
  if (first) {
    first = 0;
    dcr_boost_first_picture();
  }
  if (s_dpy && s_surf)
    b_eglSwapBuffers(s_dpy, s_surf);
  dcr_boost_launch_tick();
}

/* ------------------------------------------------------- GL interception
 * The engine resolves every gl* import through dcr_gl_lookup, which asks
 * port_gl_wrap for a wrapper. The real function pointers are fetched lazily
 * (the import may be resolved before a context exists, and eglGetProcAddress
 * may answer differently then). */
static void (*real_viewport)(int, int, int, int);
static void (*real_scissor)(int, int, int, int);
static void (*real_bind_fb)(unsigned, unsigned);

/* The real entry point behind a wrapped name. dcr_gl_lookup("glX") answers
 * the *wrapper* (port_gl_wrap is what it asks), so calling it from inside a
 * wrapper would recurse into itself; the pointer is captured when the engine
 * resolves the import (port_gl_wrap's `real`). */
static void *resolve_real(const char *name, void *self) {
  uintptr_t p = dcr_gl_lookup(name);
  return p == (uintptr_t)self ? NULL : (void *)p;
}

static void my_glViewport(int x, int y, int w, int h) {
  if (!real_viewport) {
    dcr_gl_lookup("glViewport");
    if (!real_viewport)
      real_viewport = (void (*)(int, int, int, int))resolve_real("glViewport", &my_glViewport);
  }
  if (!real_viewport)
    return;
  const int ox = x, oy = y, ow = w, oh = h;
  /* Only a rectangle inside the engine's own screen is scaled: a pass that
   * already asks for the window (or an odd larger rect) is left alone. */
  if (g_fbo == 0 && s_w > 0 && s_h > 0 && g_schp_cfg.engine_w > 0 &&
      g_schp_cfg.engine_h > 0 && w <= g_schp_cfg.engine_w && h <= g_schp_cfg.engine_h) {
    const double sx = (double)s_w / (double)g_schp_cfg.engine_w;
    const double sy = (double)s_h / (double)g_schp_cfg.engine_h;
    x = (int)(x * sx + 0.5);
    y = (int)(y * sy + 0.5);
    w = (int)(w * sx + 0.5);
    h = (int)(h * sy + 0.5);
  }
  {
    static unsigned seen;
    if (seen < 8) {
      seen++;
      debugPrintf("[gl] glViewport(%d,%d,%d,%d) fbo %u -> (%d,%d,%d,%d)\n", ox, oy, ow, oh,
                  g_fbo, x, y, w, h);
    }
  }
  real_viewport(x, y, w, h);
}

static void my_glScissor(int x, int y, int w, int h) {
  if (!real_scissor) {
    dcr_gl_lookup("glScissor");
    if (!real_scissor)
      real_scissor = (void (*)(int, int, int, int))resolve_real("glScissor", &my_glScissor);
  }
  if (!real_scissor)
    return;
  if (g_fbo == 0 && s_w > 0 && s_h > 0 && g_schp_cfg.engine_w > 0 &&
      g_schp_cfg.engine_h > 0 && w <= g_schp_cfg.engine_w && h <= g_schp_cfg.engine_h) {
    const double sx = (double)s_w / (double)g_schp_cfg.engine_w;
    const double sy = (double)s_h / (double)g_schp_cfg.engine_h;
    x = (int)(x * sx + 0.5);
    y = (int)(y * sy + 0.5);
    w = (int)(w * sx + 0.5);
    h = (int)(h * sy + 0.5);
  }
  real_scissor(x, y, w, h);
}

static void my_glBindFramebuffer(unsigned target, unsigned fb) {
  if (!real_bind_fb) {
    dcr_gl_lookup("glBindFramebuffer");
    if (!real_bind_fb)
      real_bind_fb =
          (void (*)(unsigned, unsigned))resolve_real("glBindFramebuffer", &my_glBindFramebuffer);
    if (!real_bind_fb) {
      dcr_gl_lookup("glBindFramebufferOES");
      if (!real_bind_fb)
        real_bind_fb =
            (void (*)(unsigned, unsigned))resolve_real("glBindFramebufferOES", &my_glBindFramebuffer);
    }
  }
  g_fbo = fb;
  if (real_bind_fb)
    real_bind_fb(target, fb);
}

/* ---------------------------------------------------------- the textures
 * Two upload shapes matter for this data set:
 *
 *   1. glTexImage2D with GL_BGRA (0x80E1). The engine's TGA loader keeps the
 *      file's own byte order and tells GL it is BGRA; the phones' ES 1 had
 *      GL_EXT_texture_format_BGRA8888 and Mesa does not, so every uncompressed
 *      texture (menus, sprites, particle sheets) would come out blue and red
 *      swapped. The pixels are swizzled here.
 *   2. glCompressedTexImage2D with a PVRTC format (0x8C00..0x8C03). All 589
 *      textures inside the location_*.pack files are PVRTC 4 bpp (a BTEXpvr
 *      wrapper the engine strips before the upload), which the Switch's GPU
 *      cannot sample, so they are decoded to RGBA8 first (schp_pvrtc.c) and
 *      uploaded uncompressed.
 * MIT. */
extern int schp_pvrtc_decode(const uint8_t *src, size_t src_len, int w, int h, int two_bpp,
                             uint8_t *dst);
/* The universal build's data set is DDS/S3TC instead (schp_dxt.c). */
extern int schp_dxt_decode(const uint8_t *src, size_t src_len, int w, int h, int ifmt,
                           uint8_t *dst);
/* the byte count of one S3TC level, from the format and the dimensions */
extern size_t schp_dxt_level_bytes(int ifmt, int w, int h);

#define GL_BGRA 0x80E1
#define GL_RGB 0x1907
#define GL_UNSIGNED_SHORT_5_6_5 0x8363
#define GL_UNSIGNED_SHORT_4_4_4_4 0x8033

static void (*real_teximage2d)(unsigned, int, int, int, int, int, unsigned, unsigned,
                               const void *);
static void (*real_compressed)(unsigned, int, unsigned, int, int, int, int, const void *);
static unsigned s_pvrtc_count, s_bgra_count, s_dxt_count;

static void my_glTexImage2D(unsigned target, int level, int ifmt, int w, int h, int border,
                            unsigned fmt, unsigned type, const void *data) {
  if (!real_teximage2d) {
    dcr_gl_lookup("glTexImage2D");
    if (!real_teximage2d)
      real_teximage2d = (void (*)(unsigned, int, int, int, int, int, unsigned, unsigned,
                                  const void *))resolve_real("glTexImage2D", &my_glTexImage2D);
  }
  if (!real_teximage2d)
    return;
  /* BGRA8888 -> RGBA8888, the one format the engine asks for and Mesa lacks. */
  if (fmt == GL_BGRA && type == 0x1401u && data && w > 0 && h > 0) {
    const size_t px = (size_t)w * (size_t)h;
    uint8_t *rgba = malloc(px * 4u);
    if (rgba) {
      const uint8_t *s8 = data;
      for (size_t i = 0; i < px; i++) {
        rgba[i * 4 + 0] = s8[i * 4 + 2];
        rgba[i * 4 + 1] = s8[i * 4 + 1];
        rgba[i * 4 + 2] = s8[i * 4 + 0];
        rgba[i * 4 + 3] = s8[i * 4 + 3];
      }
      real_teximage2d(target, level, 0x1908 /*GL_RGBA*/, w, h, border, 0x1908, 0x1401, rgba);
      free(rgba);
      if (s_bgra_count++ < 4)
        debugPrintf("[gl] BGRA %dx%d -> RGBA\n", w, h);
      return;
    }
  }
  real_teximage2d(target, level, ifmt, w, h, border, fmt, type, data);
}

/* What the compressed branch below has served (the first few of each are
 * logged) and how many levels it had to leave empty. */
static unsigned s_pvrtc_count, s_bgra_count, s_dxt_count, s_comp_empty;

/* How many bytes one level of a compressed format holds, from the format and
 * the dimensions alone. This is what a caller that passes imageSize 0 still
 * means, and it is exactly what the two decoders here expect. */
static size_t compressed_level_bytes(unsigned ifmt, int w, int h) {
  if (ifmt >= 0x83F0u && ifmt <= 0x83F3u) /* S3TC: the decoder's own maths */
    return schp_dxt_level_bytes((int)ifmt, w, h);
  if (ifmt >= 0x8C00u && ifmt <= 0x8C03u) { /* PVRTC */
    const int two = (ifmt == 0x8C01u || ifmt == 0x8C03u);
    const int bw = two ? 8 : 4;
    int nbx = (w + bw - 1) / bw, nby = (h + 3) / 4;
    if (nbx < 2)
      nbx = 2;
    if (nby < 2)
      nby = 2;
    return (size_t)nbx * (size_t)nby * 8u;
  }
  return 0;
}

/* Leave a level the engine named but has no payload for as a defined RGBA
 * image. It has to exist: with GL_NEAREST_MIPMAP_NEAREST set by the loader
 * (schp2_disasm.txt, glTexParameterf 0x2600 at 0x4066d0) a missing level makes
 * the whole texture incomplete, and with a zeroed level the sample is simply
 * transparent black. Returns 1 when the level was allocated. */
static int upload_empty_level(unsigned target, int level, int w, int h, int border) {
  if (!real_teximage2d || w <= 0 || h <= 0)
    return 0;
  void *zero = calloc((size_t)w * (size_t)h * 4u, 1);
  if (!zero)
    return 0;
  real_teximage2d(target, level, 0x1908, w, h, border, 0x1908, 0x1401, zero);
  free(zero);
  return 1;
}

/* One log per shape of upload the decoders cannot serve, with every argument:
 * the next run's debug.log then names the format and the numbers instead of a
 * bare GL error. */
static void log_unhandled(const char *what, unsigned ifmt, int level, int w, int h, int border,
                          int image_size, const void *data) {
  static unsigned budget = 8;
  if (budget) {
    budget--;
    debugPrintf("[gl] %s: fmt 0x%x level %d %dx%d border %d imageSize %d data %p\n", what, ifmt,
                level, w, h, border, image_size, data);
  }
}

static void my_glCompressedTexImage2D(unsigned target, int level, unsigned ifmt, int w, int h,
                                      int border, int image_size, const void *data) {
  if (!real_compressed)
    real_compressed =
        (void (*)(unsigned, int, unsigned, int, int, int, int, const void *))resolve_real(
            "glCompressedTexImage2D", &my_glCompressedTexImage2D);
  if (!real_teximage2d) {
    dcr_gl_lookup("glTexImage2D"); /* port_gl_wrap stores the real one */
    if (!real_teximage2d)
      real_teximage2d =
          (void (*)(unsigned, int, int, int, int, int, unsigned, unsigned,
                    const void *))resolve_real("glTexImage2D", &my_glTexImage2D);
  }

  const int pvrtc_fmt = (ifmt >= 0x8C00u && ifmt <= 0x8C03u);
  const int dxt_fmt = (ifmt >= 0x83F0u && ifmt <= 0x83F3u);
  const int can_make_level = real_teximage2d && w > 0 && h > 0;
  const int is_pvrtc = pvrtc_fmt && data && can_make_level;
  const int is_dxt = dxt_fmt && data && can_make_level;

  /* PVRTC 1: 2BPP_RGB, 2BPP_RGBA, 4BPP_RGB, 4BPP_RGBA. */
  if (is_pvrtc) {
    int two = (ifmt == 0x8C01u || ifmt == 0x8C03u);
    /* The data size decides the real block size when the engine mislabels a
     * level (it names this game's 4 bpp data with the 4 bpp formats, but the
     * 2 bpp check is cheap and the sibling ports needed it). */
    {
      const int nb2 = (w / 8 > 2 ? w / 8 : 2) * (h / 4 > 2 ? h / 4 : 2) * 8;
      const int nb4 = (w / 4 > 2 ? w / 4 : 2) * (h / 4 > 2 ? h / 4 : 2) * 8;
      if (image_size == nb2 && image_size != nb4)
        two = 1;
      else if (image_size == nb4 && image_size != nb2)
        two = 0;
    }
    const size_t need = compressed_level_bytes(ifmt, w, h);
    const size_t have = image_size > 0 ? (size_t)image_size : need;
    uint8_t *rgba = malloc((size_t)w * (size_t)h * 4u);
    if (rgba && have >= need &&
        schp_pvrtc_decode((const uint8_t *)data, have, w, h, two, rgba) == 0) {
      real_teximage2d(target, level, 0x1908, w, h, border, 0x1908, 0x1401, rgba);
      if (s_pvrtc_count++ < 4)
        debugPrintf("[gl] PVRTC %dx%d level %d format 0x%x -> RGBA (%d bytes)\n", w, h, level, ifmt,
                    image_size);
      free(rgba);
      return;
    }
    free(rgba);
  }
  /* S3TC/DXT 1/3/5: the data set this build ships is DDS ("DXT5" FourCC, see
   * docs/analysis/E_universal_build.md). The engine's NVHHDDSLoad uploads it
   * level by level with one of these four internal formats, and Mesa's GLES 1
   * front end has no S3TC at all -- the upload was rejected with
   * GL_INVALID_ENUM, the texture stayed unallocated, and sampling it returns
   * white, which is why every model was white. Decoded here like the PVRTC
   * data was.
   *
   * The sprite path then does something the model path never showed: the
   * engine uploads ONE LEVEL MORE than its size table has entries.
   * NVHHDDSAllocData prepares `mipMapCount` level sizes and pointers
   * (schp2_disasm.txt 0x407070, the loop over image+24), memset(0) over the
   * 0x62c-byte image having left the rest zero (0x407028); LoadTextureFromDDSData
   * then loops `i < image[24] + 1` (0x4066c6) before the glTexParameterf
   * calls. So the last upload of every DDS in this data set -- the sprite
   * sheets included, they carry a full 9- or 11-level chain -- is
   *   glCompressedTexImage2D(GL_TEXTURE_2D, mipMapCount, 0x83f3,
   *                          w=1, h=1, border=0, imageSize=0, data=NULL).
   * Requiring `data` here made that upload fall through to Mesa with an S3TC
   * internal format, which raised GL_INVALID_ENUM; NvCreateTextureFromDDSEx
   * checks glGetError after the uploads (0x40648e / 0x4064f4), so it logged
   * "NvCreateTextureFromDDSEx error -" and freed the image for every DDS
   * texture the game made. The level itself is still allocated: it is the
   * zeroed tail of the image, i.e. "no payload for this level".
   *
   * Both shapes are handled without ever handing an S3TC/PVRTC internal format
   * to Mesa: a payload decodes (its size computed from the format when the
   * engine gives none), and no payload leaves a zeroed RGBA level. */
  if (is_dxt) {
    const size_t need = compressed_level_bytes((unsigned)ifmt, w, h);
    const size_t have = image_size > 0 ? (size_t)image_size : need;
    uint8_t *rgba = malloc((size_t)w * (size_t)h * 4u);
    if (rgba && have >= need &&
        schp_dxt_decode((const uint8_t *)data, have, w, h, (int)ifmt, rgba) == 0) {
      real_teximage2d(target, level, 0x1908, w, h, border, 0x1908, 0x1401, rgba);
      if (s_dxt_count++ < 4)
        debugPrintf("[gl] DXT 0x%x %dx%d level %d -> RGBA (%d bytes)\n", ifmt, w, h, level,
                    image_size);
      free(rgba);
      return;
    }
    free(rgba);
    if (have < need)
      log_unhandled("DXT level shorter than its format", ifmt, level, w, h, border, image_size,
                    data);
  }
  /* Every level of a format served here gets a legal RGBA image, payload or
   * not: a compressed internal format must not reach Mesa, and a missing level
   * must not leave the chain incomplete. */
  if ((dxt_fmt || pvrtc_fmt) && can_make_level) {
    if (upload_empty_level(target, level, w, h, border)) {
      if (s_comp_empty++ < 8)
        debugPrintf("[gl] fmt 0x%x level %d %dx%d border %d imageSize %d data %p: no payload -> "
                    "empty RGBA level\n",
                    ifmt, level, w, h, border, image_size, data);
    } else {
      log_unhandled("compressed level could not be decoded or allocated", ifmt, level, w, h, border,
                    image_size, data);
    }
    return;
  }
  if (dxt_fmt || pvrtc_fmt) {
    /* No way to make a legal RGBA level here (no glTexImage2D behind the call,
     * or a degenerate size): drop it rather than hand Mesa a format it does
     * not have, which is the GL_INVALID_ENUM this branch exists to prevent. */
    log_unhandled("compressed level dropped (no usable level size)", ifmt, level, w, h, border,
                  image_size, data);
    return;
  }
  if (real_compressed) {
    log_unhandled("compressed format not decoded here", ifmt, level, w, h, border, image_size, data);
    real_compressed(target, level, ifmt, w, h, border, image_size, data);
    return;
  }
  /* No driver support and no decoder for it: leave a legal empty texture
   * instead of an unallocated one the engine will sample. */
  if (upload_empty_level(target, level, w, h, border)) {
    log_unhandled("compressed format with no decoder and no driver support", ifmt, level, w, h,
                  border, image_size, data);
    return;
  }
  log_unhandled("compressed level dropped", ifmt, level, w, h, border, image_size, data);
}

/* The engine hands its lights colours far above 1 (a colour multiplied by an
 * intensity). The phones' ES 1 drivers clamped light colours to 0..1; Mesa
 * does not, so every lit surface comes out blown-out white. Clamp AMBIENT,
 * DIFFUSE and SPECULAR here, as the sibling ports of this engine did. */
static void (*real_lightfv)(unsigned, unsigned, const float *);
static unsigned s_light_clamped;

static void my_glLightfv(unsigned light, unsigned pname, const float *params) {
  if (!real_lightfv) {
    dcr_gl_lookup("glLightfv");
    if (!real_lightfv)
      real_lightfv =
          (void (*)(unsigned, unsigned, const float *))resolve_real("glLightfv", &my_glLightfv);
  }
  if (!real_lightfv)
    return;
  if (params && pname >= 0x1200u && pname <= 0x1202u) {
    float c[4];
    for (int i = 0; i < 4; i++) {
      const float v = params[i];
      c[i] = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
    }
    if (s_light_clamped++ < 4)
      debugPrintf("[gl] glLightfv clamped (0x%x): %.3f %.3f %.3f -> %.3f %.3f %.3f\n", pname,
                  (double)params[0], (double)params[1], (double)params[2], (double)c[0],
                  (double)c[1], (double)c[2]);
    real_lightfv(light, pname, c);
    return;
  }
  real_lightfv(light, pname, params);
}

/* ------------------------------------------------------- the 2D (UI) pass
 * What the port does for the menu/HUD pass is only what it does for the 3D
 * one: its textures exist (the DXT branch above), its viewport and scissor are
 * scaled like the 3D pass's, and GL_COMBINE never reaches Mesa (schp_gl_oes.c).
 * Everything else the 2D pass sets itself, through entry points this file does
 * not wrap: it is a fixed-function 2D blit, an ortho projection plus
 * client-array quads. From work/schp2_disasm.txt:
 *
 *   irr::video::CCommonGLDriver::draw2DImage   0x3fb9e0 / 0x3fbb04
 *   Graphics2D::BeginRendering                  0x49ddb0 -> glMatrixMode,
 *        glPushMatrix, glLoadIdentity, glViewport, glOrthox, glTranslatef,
 *        glRotatef, glDisable, glEnable, glEnableClientState, glBlendFunc
 *   Graphics2D::DrawTexture                     0x49d554 -> glEnableClientState,
 *        glColor4f, glBindTexture, glTexCoordPointer, glVertexPointer,
 *        glDrawArrays(GL_TRIANGLE_STRIP)
 *   Graphics2D::Flush                          0x49da58 -> glVertexPointer,
 *        glColorPointer, glTexCoordPointer, glDrawElements
 *   CSprite::PaintFrame / PaintModule          0x3be4a8 / 0x3be92c -> the
 *        sprite quad geometry handed to the driver's 2D draw
 *
 * If the UI still does not appear while the sprites load cleanly, measure
 * instead of guessing: the first two draw calls that follow a 2D ortho are
 * logged with the state the 2D pass is using -- matrices, viewport, blend,
 * texture env, client arrays and bound texture -- once the engine has set them
 * up and is drawing. */
static void (*real_orthox)(int, int, int, int, int, int);
static void (*real_drawarrays)(unsigned, int, int);
static unsigned s_orthox_seen, s_ui_dumps;

static void gl_get_ints(unsigned pname, int *out, int n) {
  typedef void (*get_int_fn)(unsigned, int *);
  get_int_fn f = (get_int_fn)dcr_gl_lookup("glGetIntegerv");
  for (int i = 0; i < n; i++)
    out[i] = -1;
  if (f)
    f(pname, out);
}

static int gl_get_int(unsigned pname) {
  int v = -1;
  gl_get_ints(pname, &v, 1);
  return v;
}

static void gl_get_mat(unsigned pname, float out[16]) {
  typedef void (*get_float_fn)(unsigned, float *);
  get_float_fn f = (get_float_fn)dcr_gl_lookup("glGetFloatv");
  for (int i = 0; i < 16; i++)
    out[i] = 0.0f;
  if (f)
    f(pname, out);
}

static void ui_state_dump(unsigned mode, int first, int count) {
  typedef void (*get_tex_env_fn)(unsigned, unsigned, int *);
  get_tex_env_fn get_env = (get_tex_env_fn)dcr_gl_lookup("glGetTexEnviv");
  int vp[4], env = -1;
  float proj[16], mv[16];
  gl_get_ints(0x0BA2 /*GL_VIEWPORT*/, vp, 4);
  if (get_env)
    get_env(0x2300 /*GL_TEXTURE_ENV*/, 0x2200 /*GL_TEXTURE_ENV_MODE*/, &env);
  gl_get_mat(0x0BA7 /*GL_PROJECTION_MATRIX*/, proj);
  gl_get_mat(0x0BA6 /*GL_MODELVIEW_MATRIX*/, mv);
  debugPrintf("[ui] draw mode 0x%x first %d count %d, fbo %u: viewport %d,%d %dx%d\n", mode, first,
              count, g_fbo, vp[0], vp[1], vp[2], vp[3]);
  debugPrintf("[ui]   blend %d (src 0x%x dst 0x%x), depth test %d, scissor %d, texture2d %d, "
              "binding %d, texenv mode 0x%x\n",
              gl_get_int(0x0BE2), gl_get_int(0x0BE1), gl_get_int(0x0BE0), gl_get_int(0x0B71),
              gl_get_int(0x0C11), gl_get_int(0x0DE1), gl_get_int(0x8069), env);
  debugPrintf("[ui]   client arrays: vertex %d, texcoord %d, color %d\n", gl_get_int(0x8074),
              gl_get_int(0x8078), gl_get_int(0x8076));
  debugPrintf("[ui]   projection row0 %.3f %.3f %.3f %.3f | row3 %.3f %.3f %.3f %.3f\n",
              (double)proj[0], (double)proj[4], (double)proj[8], (double)proj[12],
              (double)proj[3], (double)proj[7], (double)proj[11], (double)proj[15]);
  debugPrintf("[ui]   modelview  row0 %.3f %.3f %.3f %.3f | row3 %.3f %.3f %.3f %.3f\n",
              (double)mv[0], (double)mv[4], (double)mv[8], (double)mv[12], (double)mv[3],
              (double)mv[7], (double)mv[11], (double)mv[15]);
  /* A query the driver dislikes must not be left pending for the engine's own
   * glGetError checks to trip over. */
  {
    typedef unsigned (*get_err_fn)(void);
    get_err_fn get_err = (get_err_fn)dcr_gl_lookup("glGetError");
    if (get_err)
      get_err();
  }
}

static void my_glOrthox(int l, int r, int b, int t, int n, int f) {
  if (!real_orthox) {
    dcr_gl_lookup("glOrthox");
    if (!real_orthox)
      real_orthox = (void (*)(int, int, int, int, int, int))resolve_real("glOrthox", &my_glOrthox);
  }
  if (real_orthox)
    real_orthox(l, r, b, t, n, f);
  {
    static unsigned logged;
    if (logged++ < 3)
      debugPrintf("[gl] glOrthox(%d, %d, %d, %d, %d, %d) -- a 2D pass\n", l, r, b, t, n, f);
  }
  if (s_orthox_seen < 4)
    s_orthox_seen++;
}

static void my_glDrawArrays(unsigned mode, int first, int count) {
  if (!real_drawarrays) {
    dcr_gl_lookup("glDrawArrays");
    if (!real_drawarrays)
      real_drawarrays = (void (*)(unsigned, int, int))resolve_real("glDrawArrays", &my_glDrawArrays);
  }
  if (real_drawarrays)
    real_drawarrays(mode, first, count);
  /* Two dumps, and only after a 2D ortho has been set up: one look at what the
   * UI pass actually draws with, then silence. */
  if (s_orthox_seen && s_ui_dumps < 2) {
    s_ui_dumps++;
    ui_state_dump(mode, first, count);
  }
}

uintptr_t port_gl_wrap(const char *name, uintptr_t real) {
  if (!name)
    return 0;
  if (!strcmp(name, "glViewport")) {
    if (!real_viewport && real)
      real_viewport = (void (*)(int, int, int, int))real;
    return (uintptr_t)&my_glViewport;
  }
  if (!strcmp(name, "glScissor")) {
    if (!real_scissor && real)
      real_scissor = (void (*)(int, int, int, int))real;
    return (uintptr_t)&my_glScissor;
  }
  if (!strcmp(name, "glBindFramebuffer") || !strcmp(name, "glBindFramebufferOES")) {
    if (!real_bind_fb && real)
      real_bind_fb = (void (*)(unsigned, unsigned))real;
    return (uintptr_t)&my_glBindFramebuffer;
  }
  if (!strcmp(name, "glTexImage2D")) {
    if (!real_teximage2d && real)
      real_teximage2d = (void (*)(unsigned, int, int, int, int, int, unsigned, unsigned,
                                  const void *))real;
    return (uintptr_t)&my_glTexImage2D;
  }
  if (!strcmp(name, "glCompressedTexImage2D")) {
    if (!real_compressed && real)
      real_compressed = (void (*)(unsigned, int, unsigned, int, int, int, int, const void *))real;
    return (uintptr_t)&my_glCompressedTexImage2D;
  }
  if (!strcmp(name, "glLightfv")) {
    if (!real_lightfv && real)
      real_lightfv = (void (*)(unsigned, unsigned, const float *))real;
    return (uintptr_t)&my_glLightfv;
  }
  if (!strcmp(name, "glOrthox")) {
    if (!real_orthox && real)
      real_orthox = (void (*)(int, int, int, int, int, int))real;
    /* A wrapper that cannot forward would drop the engine's 2D projection
     * silently; leave the name unresolved instead (the same result as not
     * being wrapped at all). */
    return real_orthox ? (uintptr_t)&my_glOrthox : 0;
  }
  if (!strcmp(name, "glDrawArrays")) {
    if (!real_drawarrays && real)
      real_drawarrays = (void (*)(unsigned, int, int))real;
    return real_drawarrays ? (uintptr_t)&my_glDrawArrays : 0;
  }
  return schp_gl_wrap_es1(name, real);
}
