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

/* The 2D (UI) pass is measured per frame (the section at the end of this file
 * says how and why). The counters live up here because the frame boundary --
 * the swap -- is above the section that uses them. */
static unsigned s_frames, s_draws, s_draws_2d, s_2d_segments, s_2d_fbo_nonzero;
static void ui2d_frame_report(void);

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
  ui2d_frame_report();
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

/* The spaces this engine lays its UI out in, independent of the surface it
 * renders to. 960x540 is the loading/store screen, 854x480 the phone's, and
 * 480x320 lib2D's fixed-point space (Graphics2D::BeginRendering). */
static int schp_gl_is_design_space(int w, int h) {
  return (w == 960 && h == 540) || (w == 854 && h == 480) || (w == 480 && h == 320);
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
  /* Two rules, in this order:
   *
   *   1. A pass drawn in one of the engine's design spaces (960x540 for the
   *      loading/store UI, 854x480 for the phone, 480x320 for lib2D) is
   *      stretched to the window. Without this, the loading screen came out as
   *      a 960x540 rectangle in the top-left corner of a 1280x720 frame: the
   *      engine had set the viewport to its design size and drawn inside it.
   *   2. A pass in engine-space pixels is scaled by window/engine, which is
   *      1.0 when the engine was told the window size (the normal case).
   *
   * Anything else -- a pass that already asks for the window -- is left alone,
   * and render targets are never touched. */
  if (g_fbo == 0 && s_w > 0 && s_h > 0 && w > 0 && h > 0 && !(w == s_w && h == s_h)) {
    if (schp_gl_is_design_space(w, h)) {
      const double sx = (double)s_w / (double)w;
      const double sy = (double)s_h / (double)h;
      x = (int)(x * sx + 0.5);
      y = (int)(y * sy + 0.5);
      w = s_w;
      h = s_h;
    } else if (g_schp_cfg.engine_w > 0 && g_schp_cfg.engine_h > 0 &&
               w <= g_schp_cfg.engine_w && h <= g_schp_cfg.engine_h) {
      const double sx = (double)s_w / (double)g_schp_cfg.engine_w;
      const double sy = (double)s_h / (double)g_schp_cfg.engine_h;
      x = (int)(x * sx + 0.5);
      y = (int)(y * sy + 0.5);
      w = (int)(w * sx + 0.5);
      h = (int)(h * sy + 0.5);
    }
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
  if (g_fbo == 0 && s_w > 0 && s_h > 0 && w > 0 && h > 0) {
    if (schp_gl_is_design_space(w, h) && !(w == s_w && h == s_h)) {
      const double sx = (double)s_w / (double)w;
      const double sy = (double)s_h / (double)h;
      x = (int)(x * sx + 0.5);
      y = (int)(y * sy + 0.5);
      w = (int)(w * sx + 0.5);
      h = (int)(h * sy + 0.5);
    } else if (g_schp_cfg.engine_w > 0 && g_schp_cfg.engine_h > 0 &&
               w <= g_schp_cfg.engine_w && h <= g_schp_cfg.engine_h) {
      const double sx = (double)s_w / (double)g_schp_cfg.engine_w;
      const double sy = (double)s_h / (double)g_schp_cfg.engine_h;
      x = (int)(x * sx + 0.5);
      y = (int)(y * sy + 0.5);
      w = (int)(w * sx + 0.5);
      h = (int)(h * sy + 0.5);
    }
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
  {
    /* Every bind of a framebuffer, with its target: if the UI pass renders into
     * an off-screen one, this and the draw probe's "fbo N" say so. */
    static unsigned logged;
    if (logged++ < 32)
      debugPrintf("[fbo] glBindFramebuffer(target 0x%x, %u)%s\n", target, fb,
                  fb ? "" : " -- the window");
  }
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
 * Where the engine's menu/HUD is submitted, read out of work/schp2_disasm.txt
 * (names from work/schp2_nm.txt). Every address below is a .text address in
 * work/apk2/lib/armeabi/libschp.so.
 *
 *   Game::State_MainMenu(int, int)      0x383244. Mode 3 (paint) starts at
 *       0x3832a8 and calls Menu3DItemManager::DrawItems2D() 0x39a344 -- an
 *       EMPTY stub in this build (it only checks the stack canary and
 *       returns) -- then a sprite draw through GApplication and CFont's text
 *       draw. The menu's own items are 3D (Menu3DItemManager::DrawItems3D
 *       0x39a36c -> GameObject::MasterDraw3D), which is why the 3D pass is
 *       the part that works.
 *
 * The projection. glOrthox is imported (PLT 0x2cb680) and called from exactly
 * two places in the whole binary:
 *
 *   Graphics2D::BeginRendering  0x49ddb0, glOrthox at 0x49de14:
 *       glGetIntegerv(GL_VIEWPORT) 0x49ddc4, glMatrixMode(GL_PROJECTION)
 *       0x49ddca, glPushMatrix 0x49ddce, glMatrixMode(GL_MODELVIEW) 0x49ddd6,
 *       glPushMatrix 0x49ddda, glMatrixMode(GL_PROJECTION) 0x49dde0,
 *       glLoadIdentity 0x49dde4, glViewport(0,0,w,h) 0x49ddfa,
 *       glOrthox(0, 480<<16, 320<<16, 0, -100<<16, 1000<<16) 0x49de14,
 *       glTranslatef(0, 320, 0) 0x49de1e, glRotatef(-90, 0, 0, 1) 0x49de2c,
 *       glMatrixMode(GL_MODELVIEW) 0x49de34, glLoadIdentity 0x49de38,
 *       glDisable(GL_DEPTH_TEST) 0x49de40, glEnable(GL_ALPHA_TEST) 0x49de48,
 *       glEnableClientState(GL_VERTEX_ARRAY) 0x49de50, glEnable(GL_BLEND)
 *       0x49de58, glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA) 0x49de64.
 *     The translate and the rotate are post-multiplied onto the PROJECTION
 *     matrix (the modelview is then loaded with identity): the engine's UI
 *     space is the iPhone's 320x480 portrait, mapped onto a 480x320 landscape
 *     screen.
 *   cIGP::setOrientationOrtho   0x492cc0, glOrthox at 0x492d0a:
 *       glMatrixMode/glLoadIdentity on both matrices 0x492ccc-0x492cdc,
 *       glViewport(0,0,w,h) 0x492cf0,
 *       glOrthox(0, w<<16, h<<16, 0, -100<<16, 1000<<16) 0x492d0a.
 *
 * There is no glOrthof import at all -- the engine's 95 gl* imports carry
 * glOrthox only -- and the only glLoadMatrixf/glMultMatrixf users are
 * irrlicht's CCommonGLDriver::applyMatricesChanges and ::setupArrays, i.e. the
 * 3D pass. glFrustumf is called from cIGP::setOrientation (the IGP's own 3D).
 * So the 2D projection is glOrthox and nothing else, and the previous probe --
 * which keyed on glOrthox -- could only fire if one of those two functions ran.
 *
 * The submission:
 *   Graphics2D::Flush          0x49da58: glEnableClientState(GL_VERTEX_ARRAY)
 *       0x49da86, (GL_TEXTURE_COORD_ARRAY) 0x49da8e, glEnable(GL_TEXTURE_2D)
 *       0x49da96, glVertexPointer(3, GL_FIXED, 0, buf) 0x49daac,
 *       glColorPointer(4, GL_FLOAT, 0, buf) 0x49daba,
 *       glTexCoordPointer(2, GL_FIXED, 0, buf) 0x49dacc, glEnable(GL_BLEND)
 *       0x49dadc, then per texture batch glBindTexture 0x49db04, glColor4f
 *       0x49dc56, glEnableClientState(GL_COLOR_ARRAY) 0x49dd0a and
 *       glDrawElements(GL_TRIANGLES, n, GL_UNSIGNED_SHORT, idx) 0x49dd1c.
 *   Graphics2D::DrawTexture    0x49d554: glEnableClientState, glColor4f
 *       0x49d63a, glBindTexture 0x49d644, glTexCoordPointer(2, GL_FLOAT)
 *       0x49d652, glVertexPointer(2, GL_FLOAT) 0x49d660,
 *       glDrawArrays(GL_TRIANGLE_STRIP, 0, 4) 0x49d66a.
 *   Graphics2D::DrawCircle     0x49d860: glVertexPointer(2, GL_FIXED) 0x49d9e2,
 *       glDrawArrays 0x49d9f0.
 *   IGPTexture::paint          0x4842f8: glMatrixMode(GL_MODELVIEW) 0x484504,
 *       glPushMatrix, glTranslatef, glScalef, glRotatef, glEnableClientState
 *       x3 0x48453a-0x48454a, glEnable(GL_TEXTURE_2D) 0x484552, glBindTexture
 *       0x48455c, glVertexPointer(4, GL_FLOAT) 0x48456a, glTexCoordPointer(2,
 *       GL_FLOAT) 0x484578, glColorPointer(4, GL_FLOAT) 0x484586,
 *       glDrawArrays(GL_TRIANGLE_STRIP, 0, 4) 0x484590, glPopMatrix 0x4845e4.
 *
 * GL_FIXED client arrays are the Lib2D marker: only Graphics2D::Flush
 * (0x49daac) and Graphics2D::DrawCircle (0x49d9e2) ask for them. Every
 * irrlicht path uses GL_FLOAT (glVertexPointer call sites 0x3fac76, 0x3fc198,
 * 0x3fd6f4, 0x403f8c, 0x403fbe, 0x439bf8, 0x439f36) and the IGP texture path
 * uses GL_FLOAT too. So a GL_FIXED vertex array is unambiguously the 2D pass.
 *
 * What the 2D pass sets, and what it leaves alone. GLStateIGP::Set() 0x482e74
 * is the IGP's whole 2D state block: glAlphaFunc 0x482e7c, glEnable/Disable
 * (GL_ALPHA_TEST) 0x482e88/0x482e92, (GL_BLEND) 0x482e9e/0x482ea8,
 * glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE) 0x482ec0, (GL_CULL_FACE)
 * 0x482ecc/0x482ed6, the client arrays 0x482ee2-0x482f02, (GL_TEXTURE_2D)
 * 0x482f0e/0x482f18 and glViewport 0x482f24. It never touches GL_DEPTH_TEST,
 * GL_DEPTH_WRITEMASK, GL_SCISSOR_TEST, glBlendFunc or the texture unit, and
 * BeginRendering does not touch GL_CULL_FACE, GL_SCISSOR_TEST, GL_DEPTH_WRITEMASK
 * or the texture unit either. Whatever the 3D pass of the same frame left
 * enabled therefore still applies to the 2D pass.
 *
 * What the port does with this:
 *   1. Measure. The probe below reads the projection matrix at draw time
 *      (glGetFloatv) and classifies it, and it logs the first draws whatever
 *      the projection is -- keying on one entry point is what let the old
 *      probe miss the pass entirely.
 *   2. Rescue. A 2D draw (a GL_FIXED client array, or any draw while the
 *      projection is orthographic) that arrives with a perspective projection
 *      means neither BeginRendering nor setOrientationOrtho ran: the sprite
 *      coordinates are then transformed by the 3D camera and land off screen,
 *      with no GL error to show for it. For such a segment the port supplies
 *      the projection BeginRendering would have installed -- its exact
 *      constants, in the engine's own 480x320 UI space, so nothing here
 *      depends on engine_width/engine_height -- plus the 2D state the 2D path
 *      needs but does not set (depth test and mask off, cull off, scissor off,
 *      blend on with SRC_ALPHA/ONE_MINUS_SRC_ALPHA, texture unit 0). The
 *      enable states are put back at the first 3D draw that follows; the
 *      matrices are left alone, because the 3D pass sets its own every frame
 *      (CCommonGLDriver::applyMatricesChanges). */
#define GL_FIXED 0x1402
#define GL_PROJECTION 0x1701
#define GL_MODELVIEW 0x1700
#define GL_MATRIX_MODE 0x0BA0
#define GL_PROJECTION_MATRIX 0x0BA7
#define GL_MODELVIEW_MATRIX 0x0BA6
#define GL_VIEWPORT 0x0BA2
#define GL_DEPTH_TEST 0x0B71
#define GL_DEPTH_WRITEMASK 0x0B72
#define GL_CULL_FACE 0x0B44
#define GL_CULL_FACE_MODE 0x0B45
#define GL_SCISSOR_TEST 0x0C11
#define GL_SCISSOR_BOX 0x0C10
#define GL_BLEND 0x0BE2
#define GL_BLEND_SRC 0x0BE1
#define GL_BLEND_DST 0x0BE0
#define GL_ALPHA_TEST 0x0BC0
#define GL_ALPHA_TEST_FUNC 0x0BC1
#define GL_ALPHA_TEST_REF 0x0BC2
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_BINDING_2D 0x8069
#define GL_ACTIVE_TEXTURE 0x84E0
#define GL_CLIENT_ACTIVE_TEXTURE 0x84E1
#define GL_TEXTURE0 0x84C0
#define GL_VERTEX_ARRAY 0x8074
#define GL_COLOR_ARRAY 0x8076
#define GL_TEXTURE_COORD_ARRAY 0x8078
#define GL_VERTEX_ARRAY_SIZE 0x807A
#define GL_VERTEX_ARRAY_TYPE 0x807B
#define GL_VERTEX_ARRAY_STRIDE 0x807C
#define GL_COLOR_ARRAY_SIZE 0x8081
#define GL_COLOR_ARRAY_TYPE 0x8082
#define GL_COLOR_ARRAY_STRIDE 0x8083
#define GL_TEXTURE_COORD_ARRAY_SIZE 0x8088
#define GL_TEXTURE_COORD_ARRAY_TYPE 0x8089
#define GL_TEXTURE_COORD_ARRAY_STRIDE 0x808A
#define GL_TEXTURE_ENV 0x2300
#define GL_TEXTURE_ENV_MODE 0x2200
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303

/* The driver's own entry points. Every one of them is captured in
 * port_gl_wrap from the pointer the engine's import resolution was handed, so
 * nothing here can re-enter a wrapper. */
static void (*real_orthox)(int, int, int, int, int, int);
static void (*real_drawarrays)(unsigned, int, int);
static void (*real_drawelements)(unsigned, int, unsigned, const void *);
static void (*real_matrixmode)(unsigned);
static void (*real_loadidentity)(void);
static void (*real_loadmatrixf)(const float *);
static void (*real_multmatrixf)(const float *);
static void (*real_frustumf)(float, float, float, float, float, float);
static void (*real_pushmatrix)(void);
static void (*real_popmatrix)(void);
static void (*real_translatef)(float, float, float);
static void (*real_rotatef)(float, float, float, float);
static void (*real_vertexpointer)(int, unsigned, int, const void *);
static void (*real_texcoordpointer)(int, unsigned, int, const void *);
static void (*real_colorpointer)(int, unsigned, int, const void *);
static void (*real_activetexture)(unsigned);
static void (*real_clientactivetexture)(unsigned);
static void (*real_depthmask)(unsigned char);
static void (*real_enable)(unsigned);
static void (*real_disable)(unsigned);
static void (*real_blendfunc)(unsigned, unsigned);

/* The projection, classified from the calls that change it. 1 = orthographic,
 * 0 = not, -1 = needs a glGetFloatv (a glMultMatrixf in projection mode, or
 * the moment a 2D segment ends). */
static int s_proj_ortho = -1;
static unsigned s_matrix_mode;

/* The last client-array shape the engine set: the vertex array's type is the
 * Lib2D marker (GL_FIXED) the rescue keys on. */
static int s_va_size = -1, s_va_stride = -1;
static unsigned s_va_type;
static const void *s_va_ptr;
static int s_tc_size = -1, s_tc_stride = -1;
static unsigned s_tc_type;
static const void *s_tc_ptr;
static int s_ca_size = -1, s_ca_stride = -1;
static unsigned s_ca_type;
static const void *s_ca_ptr;

static unsigned s_ui_dumps, s_ortho_logged, s_draw_logged;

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

static float gl_get_float(unsigned pname) {
  typedef void (*get_float_fn)(unsigned, float *);
  get_float_fn f = (get_float_fn)dcr_gl_lookup("glGetFloatv");
  float v = 0.0f;
  if (f)
    f(pname, &v);
  return v;
}

/* An orthographic projection has no perspective divide and no z shear: the
 * fourth row is (0, 0, 0, 1) and the third column has no x/y terms. */
static int proj_is_ortho(const float m[16]) {
  const float e = 1e-6f;
  if (!(m[15] > 0.5f))
    return 0;
  return (m[3] < e && m[3] > -e) && (m[7] < e && m[7] > -e) && (m[11] < e && m[11] > -e) &&
         (m[15] - 1.0f < e && m[15] - 1.0f > -e) && (m[2] < e && m[2] > -e) &&
         (m[6] < e && m[6] > -e);
}

/* The classification, resolved from the driver when a wrapper could not make
 * it (glMultMatrixf in projection mode, or after a 2D segment ended). */
static int proj_ortho_now(void) {
  if (s_proj_ortho >= 0)
    return s_proj_ortho;
  {
    float m[16];
    gl_get_mat(GL_PROJECTION_MATRIX, m);
    s_proj_ortho = proj_is_ortho(m);
  }
  return s_proj_ortho;
}

static void ui2d_dump(const char *fn, unsigned mode, int count, unsigned type) {
  typedef void (*get_tex_env_fn)(unsigned, unsigned, int *);
  get_tex_env_fn get_env = (get_tex_env_fn)dcr_gl_lookup("glGetTexEnviv");
  int vp[4], box[4], env = -1;
  gl_get_ints(GL_VIEWPORT, vp, 4);
  gl_get_ints(GL_SCISSOR_BOX, box, 4);
  if (get_env)
    get_env(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, &env);
  debugPrintf("[ui2d] 2D draw #%u %s(mode 0x%x, count %d%s): fbo %u, viewport %d,%d %dx%d\n",
              s_draws, fn, mode, count,
              type ? ", type 0x1403 (GL_UNSIGNED_SHORT)" : "", g_fbo, vp[0], vp[1], vp[2], vp[3]);
  debugPrintf("[ui2d]   blend %d src 0x%x dst 0x%x | depth test %d mask %d | cull %d (mode 0x%x) | "
              "scissor test %d box %d,%d %dx%d\n",
              gl_get_int(GL_BLEND), gl_get_int(GL_BLEND_SRC), gl_get_int(GL_BLEND_DST),
              gl_get_int(GL_DEPTH_TEST), gl_get_int(GL_DEPTH_WRITEMASK), gl_get_int(GL_CULL_FACE),
              gl_get_int(GL_CULL_FACE_MODE), gl_get_int(GL_SCISSOR_TEST), box[0], box[1], box[2],
              box[3]);
  debugPrintf("[ui2d]   alpha test %d (func 0x%x ref %.2f) | texture2d %d binding %d | active "
              "texture 0x%x client 0x%x | texenv mode 0x%x\n",
              gl_get_int(GL_ALPHA_TEST), gl_get_int(GL_ALPHA_TEST_FUNC),
              (double)gl_get_float(GL_ALPHA_TEST_REF), gl_get_int(GL_TEXTURE_2D),
              gl_get_int(GL_TEXTURE_BINDING_2D), gl_get_int(GL_ACTIVE_TEXTURE),
              gl_get_int(GL_CLIENT_ACTIVE_TEXTURE), env);
  debugPrintf("[ui2d]   client arrays: vertex %d (size %d type 0x%x stride %d ptr %p) | texcoord "
              "%d (size %d type 0x%x stride %d ptr %p) | color %d (size %d type 0x%x stride %d ptr "
              "%p)\n",
              gl_get_int(GL_VERTEX_ARRAY), s_va_size, s_va_type, s_va_stride, s_va_ptr,
              gl_get_int(GL_TEXTURE_COORD_ARRAY), s_tc_size, s_tc_type, s_tc_stride, s_tc_ptr,
              gl_get_int(GL_COLOR_ARRAY), s_ca_size, s_ca_type, s_ca_stride, s_ca_ptr);
  {
    float proj[16], mv[16];
    gl_get_mat(GL_PROJECTION_MATRIX, proj);
    gl_get_mat(GL_MODELVIEW_MATRIX, mv);
    debugPrintf("[ui2d]   projection %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f | %.4f %.4f %.4f "
                "%.4f | %.4f %.4f %.4f %.4f\n",
                (double)proj[0], (double)proj[1], (double)proj[2], (double)proj[3], (double)proj[4],
                (double)proj[5], (double)proj[6], (double)proj[7], (double)proj[8], (double)proj[9],
                (double)proj[10], (double)proj[11], (double)proj[12], (double)proj[13],
                (double)proj[14], (double)proj[15]);
    debugPrintf("[ui2d]   modelview  %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f | %.4f %.4f %.4f "
                "%.4f | %.4f %.4f %.4f %.4f\n",
                (double)mv[0], (double)mv[1], (double)mv[2], (double)mv[3], (double)mv[4],
                (double)mv[5], (double)mv[6], (double)mv[7], (double)mv[8], (double)mv[9],
                (double)mv[10], (double)mv[11], (double)mv[12], (double)mv[13], (double)mv[14],
                (double)mv[15]);
  }
  /* A query the driver dislikes must not be left pending for the engine's own
   * glGetError checks to trip over. */
  {
    typedef unsigned (*get_err_fn)(void);
    get_err_fn get_err = (get_err_fn)dcr_gl_lookup("glGetError");
    if (get_err)
      get_err();
  }
}

/* ------------------------------------------------------- the 2D rescue
 * One segment = the run of 2D draws between two 3D ones. The enable states the
 * 2D pass does not set are applied at its start and put back at its end; the
 * matrices are never restored (the 3D pass loads its own every frame). */
typedef struct {
  int on, depth_test, depth_mask, cull, scissor, blend, blend_src, blend_dst, active_tex;
  int scissor_box[4];
  int perspective; /* the 2D pass arrived with a perspective projection */
} twod_ctx;
static twod_ctx s_2d;

static void twod_enter(void) {
  twod_ctx *c = &s_2d;
  memset(c, 0, sizeof *c);
  c->on = 1;
  c->perspective = !proj_ortho_now();
  c->depth_test = gl_get_int(GL_DEPTH_TEST);
  c->depth_mask = gl_get_int(GL_DEPTH_WRITEMASK);
  c->cull = gl_get_int(GL_CULL_FACE);
  c->scissor = gl_get_int(GL_SCISSOR_TEST);
  gl_get_ints(GL_SCISSOR_BOX, c->scissor_box, 4);
  c->blend = gl_get_int(GL_BLEND);
  c->blend_src = gl_get_int(GL_BLEND_SRC);
  c->blend_dst = gl_get_int(GL_BLEND_DST);
  c->active_tex = gl_get_int(GL_ACTIVE_TEXTURE);

  if (real_disable)
    real_disable(GL_DEPTH_TEST);
  if (real_depthmask)
    real_depthmask(0);
  if (real_disable)
    real_disable(GL_CULL_FACE);
  if (real_disable)
    real_disable(GL_SCISSOR_TEST);
  if (real_enable)
    real_enable(GL_BLEND);
  if (real_blendfunc)
    real_blendfunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  if (real_activetexture)
    real_activetexture(GL_TEXTURE0);
  if (real_clientactivetexture)
    real_clientactivetexture(GL_TEXTURE0);

  /* The projection BeginRendering would have installed, when it is missing:
   * ortho 0..480 x 0..320 with y down, z -100..1000, then the engine's own
   * translate/rotate onto the 320x480 portrait UI space. Those are the
   * engine's constants (0x49de14-0x49de2c), not the engine size. */
  {
    const int mode = gl_get_int(GL_MATRIX_MODE);
    if (c->perspective && real_matrixmode && real_orthox) {
      real_matrixmode(GL_PROJECTION);
      if (real_loadidentity)
        real_loadidentity();
      real_orthox(0, 480 * 65536, 320 * 65536, 0, -100 * 65536, 1000 * 65536);
      if (real_translatef)
        real_translatef(0.0f, 320.0f, 0.0f);
      if (real_rotatef)
        real_rotatef(-90.0f, 0.0f, 0.0f, 1.0f);
      real_matrixmode(GL_MODELVIEW);
      if (real_loadidentity)
        real_loadidentity();
      s_proj_ortho = 1;
      debugPrintf("[ui2d] the 2D pass arrived with no ortho projection: installed the engine's own "
                  "(ortho 0..480 x 0..320, -100..1000, translate y+320, rotate -90 about z)\n");
    }
    if (real_matrixmode)
      real_matrixmode(mode >= 0 ? (unsigned)mode : GL_MODELVIEW);
  }
  s_2d_segments++;
}

static void twod_leave(void) {
  twod_ctx *c = &s_2d;
  if (!c->on)
    return;
  c->on = 0;
  if (real_enable && real_disable) {
    if (c->depth_test)
      real_enable(GL_DEPTH_TEST);
    else
      real_disable(GL_DEPTH_TEST);
    if (c->cull)
      real_enable(GL_CULL_FACE);
    else
      real_disable(GL_CULL_FACE);
    if (c->scissor) {
      if (real_scissor)
        real_scissor(c->scissor_box[0], c->scissor_box[1], c->scissor_box[2], c->scissor_box[3]);
      real_enable(GL_SCISSOR_TEST);
    } else {
      real_disable(GL_SCISSOR_TEST);
    }
    if (c->blend)
      real_enable(GL_BLEND);
    else
      real_disable(GL_BLEND);
  }
  if (real_depthmask)
    real_depthmask(c->depth_mask ? 1 : 0);
  if (real_blendfunc)
    real_blendfunc((unsigned)c->blend_src, (unsigned)c->blend_dst);
  if (real_activetexture && c->active_tex >= 0)
    real_activetexture((unsigned)c->active_tex);
  /* The driver's matrix is whatever the engine last set; let the next draw
   * read it again instead of trusting a classification we just invalidated. */
  s_proj_ortho = -1;
}

/* A draw is 2D when its vertex array is the Lib2D one (GL_FIXED) or when the
 * projection is orthographic -- but only once the engine's own 2D pass has
 * been seen. The port's intro also draws with an ortho projection (its own
 * glOrthof(-1,1,-1,1) at schp_intro.c:288) and must not be mistaken for the
 * engine's 2D pass, so the probe arms on one of the three things only the
 * engine's 2D pass produces: a glOrthox call, a GL_FIXED client array, or an
 * ortho projection that is not the intro's clip-space (-1..1) one. */
static int s_armed;

static int intro_clipspace_ortho(void) {
  float m[16];
  gl_get_mat(GL_PROJECTION_MATRIX, m);
  if (!proj_is_ortho(m))
    return 0;
  return m[0] > 0.9f && m[0] < 1.1f && m[5] > 0.9f && m[5] < 1.1f;
}

static int draw_is_2d(void) {
  if (!s_armed) {
    if (s_va_type == GL_FIXED) {
      s_armed = 1;
      debugPrintf("[ui2d] the engine's 2D pass is drawing: a GL_FIXED client array arrived\n");
    } else if (proj_ortho_now() && !intro_clipspace_ortho()) {
      s_armed = 1;
      debugPrintf("[ui2d] the engine's 2D pass is drawing: an ortho projection arrived\n");
    } else {
      return 0;
    }
  }
  if (s_va_type == GL_FIXED)
    return 1;
  return proj_ortho_now();
}

/* One line per draw for the first few, whatever the projection: this is what
 * makes the probe unable to miss a 2D pass that is drawing with the wrong
 * projection. */
static void ui2d_note(const char *fn, unsigned mode, int count, unsigned type) {
  const int ortho = proj_ortho_now();
  const int two_d = s_armed && ((s_va_type == GL_FIXED) || ortho);
  if (!s_armed)
    return;
  s_draws++;
  if (two_d) {
    s_draws_2d++;
    if (g_fbo)
      s_2d_fbo_nonzero++;
  }
  if (s_draw_logged < 4) {
    s_draw_logged++;
    debugPrintf("[ui2d] draw #%u %s(mode 0x%x, count %d) vertex array type 0x%x%s, projection %s, "
                "fbo %u -> %s%s\n",
                s_draws, fn, mode, count, s_va_type,
                s_va_type == GL_FIXED ? " (GL_FIXED: the Lib2D 2D path)" : "",
                s_2d.on && s_2d.perspective ? "perspective, RESCUED" : (ortho ? "ortho" : "perspective"),
                g_fbo, two_d ? "2D" : "3D",
                s_2d.on && s_2d.perspective ? " (the port supplied the 2D projection)" : "");
  }
  if (ortho && s_ui_dumps < 2) {
    s_ui_dumps++;
    ui2d_dump(fn, mode, count, type);
  }
}

/* Three reports and then silence: they say whether the 2D pass draws at all,
 * which is the one thing the previous probe could not answer. */
static void ui2d_frame_report(void) {
  s_frames++;
  /* The intro is ~490 frames of this counter, so these three land well inside
   * the menu: in-game frames ~210, ~510 and ~910. */
  if (s_frames != 700 && s_frames != 1000 && s_frames != 1400)
    return;
  debugPrintf("[ui2d] frame %u: %u draws, %u 2D draws, %u 2D segments, %u 2D draws into a "
              "non-zero fbo, ortho projection seen %s\n",
              s_frames, s_draws, s_draws_2d, s_2d_segments, s_2d_fbo_nonzero,
              s_ortho_logged ? "yes" : "NO");
}

/* The projection entry points. They are wrapped for the trace and for the
 * classification the rescue needs; each forwards to the driver unchanged. */
static void my_glMatrixMode(unsigned mode) {
  s_matrix_mode = mode;
  if (real_matrixmode)
    real_matrixmode(mode);
  {
    static unsigned logged;
    if (mode == GL_PROJECTION && logged++ < 6)
      debugPrintf("[ui2d] glMatrixMode(GL_PROJECTION)\n");
  }
}

static void my_glLoadIdentity(void) {
  if (real_loadidentity)
    real_loadidentity();
  if (s_matrix_mode == GL_PROJECTION) {
    /* An identity projection is not a usable 2D one; treat it as "not ortho"
     * so a following glOrthox/glLoadMatrixf decides. */
    s_proj_ortho = 0;
    {
      static unsigned logged;
      if (logged++ < 6)
        debugPrintf("[ui2d] glLoadIdentity() on the projection matrix\n");
    }
  }
}

static void my_glLoadMatrixf(const float *m) {
  if (real_loadmatrixf)
    real_loadmatrixf(m);
  if (s_matrix_mode == GL_PROJECTION && m) {
    const int ortho = proj_is_ortho(m);
    if (ortho && s_proj_ortho != 1 && s_ortho_logged < 8) {
      s_ortho_logged++;
      debugPrintf("[ui2d] the projection is orthographic now: glLoadMatrixf [%.3f %.3f %.3f %.3f "
                  "...]\n",
                  (double)m[0], (double)m[5], (double)m[10], (double)m[15]);
    }
    s_proj_ortho = ortho;
  }
}

static void my_glMultMatrixf(const float *m) {
  if (real_multmatrixf)
    real_multmatrixf(m);
  if (s_matrix_mode == GL_PROJECTION) {
    static unsigned logged;
    if (logged++ < 4)
      debugPrintf("[ui2d] glMultMatrixf() on the projection matrix\n");
    s_proj_ortho = -1; /* needs the driver's answer at the next draw */
  }
}

static void my_glFrustumf(float l, float r, float b, float t, float n, float f) {
  if (real_frustumf)
    real_frustumf(l, r, b, t, n, f);
  {
    static unsigned logged;
    if (logged++ < 3)
      debugPrintf("[ui2d] glFrustumf(%.3f, %.3f, %.3f, %.3f, %.3f, %.3f): a perspective "
                  "projection (the 3D pass)\n",
                  (double)l, (double)r, (double)b, (double)t, (double)n, (double)f);
  }
  if (s_matrix_mode == GL_PROJECTION)
    s_proj_ortho = 0;
}

static void my_glPushMatrix(void) {
  if (real_pushmatrix)
    real_pushmatrix();
}

static void my_glPopMatrix(void) {
  if (real_popmatrix)
    real_popmatrix();
  /* A pop can restore any projection; do not guess. */
  if (s_matrix_mode == GL_PROJECTION)
    s_proj_ortho = -1;
}

static unsigned s_ortho_remaps;

static void my_glOrthox(int l, int r, int b, int t, int n, int f) {
  /* The engine builds its 2D projection from the render target -- the window --
   * while the 2D layout itself is its own virtual screen (960x540, the value
   * the dex carries as IGPActivity.w/v). With the window's projection the
   * loading screen and every menu item came out as a 960x540 patch in the
   * frame's top-left corner: nothing was missing, everything was drawn in the
   * wrong scale. Mapping that one call to the layout space spreads the content
   * over the frame; the viewport is left alone, so nothing else changes. */
  int nl = l, nr = r, nb = b, nt = t;
  if (s_matrix_mode == GL_PROJECTION && r > 0 && b > 0) {
    const int ow = (int)(r / 65536), oh = (int)(b / 65536);
    if (ow == s_w && oh == s_h && s_w > 0 && s_h > 0 &&
        (ow != SCHP_ENGINE_W || oh != SCHP_ENGINE_H)) {
      nl = 0;
      nr = SCHP_ENGINE_W * 65536;
      nb = SCHP_ENGINE_H * 65536;
      nt = 0;
      if (s_ortho_remaps++ == 0)
        debugPrintf("[2d] the 2D projection spans the window (%dx%d) but the layout is %dx%d: "
                    "remapped to the layout\n",
                    ow, oh, SCHP_ENGINE_W, SCHP_ENGINE_H);
    }
  }
  if (real_orthox)
    real_orthox(nl, nr, nb, nt, n, f);
  {
    static unsigned logged;
    if (logged++ < 4)
      debugPrintf("[ui2d] glOrthox(%d, %d, %d, %d, %d, %d) = (%.1f, %.1f, %.1f, %.1f, %.1f, %.1f): "
                  "a 2D projection\n",
                  l, r, b, t, n, f, (double)l / 65536.0, (double)r / 65536.0, (double)b / 65536.0,
                  (double)t / 65536.0, (double)n / 65536.0, (double)f / 65536.0);
  }
  if (s_matrix_mode == GL_PROJECTION) {
    s_proj_ortho = 1;
    if (s_ortho_logged++ == 0)
      debugPrintf("[ui2d] the projection is orthographic now: glOrthox(0..%d, %d..0, %d..%d) in "
                  "16.16 fixed point\n",
                  r, b, n, f);
  }
}

/* The client arrays: recorded so the probe can print them and so the rescue can
 * tell the Lib2D 2D path (GL_FIXED) from every 3D one (GL_FLOAT). */
static void my_glVertexPointer(int size, unsigned type, int stride, const void *ptr) {
  if (size != s_va_size || type != s_va_type || stride != s_va_stride) {
    static unsigned logged;
    if (logged++ < 6)
      debugPrintf("[ui2d] glVertexPointer(size %d, type 0x%x%s, stride %d, ptr %p)\n", size, type,
                  type == GL_FIXED ? " GL_FIXED" : "", stride, ptr);
  }
  s_va_size = size;
  s_va_type = type;
  s_va_stride = stride;
  s_va_ptr = ptr;
  if (real_vertexpointer)
    real_vertexpointer(size, type, stride, ptr);
}

static void my_glTexCoordPointer(int size, unsigned type, int stride, const void *ptr) {
  s_tc_size = size;
  s_tc_type = type;
  s_tc_stride = stride;
  s_tc_ptr = ptr;
  if (real_texcoordpointer)
    real_texcoordpointer(size, type, stride, ptr);
}

static void my_glColorPointer(int size, unsigned type, int stride, const void *ptr) {
  s_ca_size = size;
  s_ca_type = type;
  s_ca_stride = stride;
  s_ca_ptr = ptr;
  if (real_colorpointer)
    real_colorpointer(size, type, stride, ptr);
}

static void my_glDrawArrays(unsigned mode, int first, int count) {
  if (!real_drawarrays) {
    dcr_gl_lookup("glDrawArrays");
    if (!real_drawarrays)
      real_drawarrays = (void (*)(unsigned, int, int))resolve_real("glDrawArrays", &my_glDrawArrays);
  }
  if (!real_drawarrays)
    return;
  const int two_d = draw_is_2d();
  const int was_on = s_2d.on;
  /* The 2D rescue is OFF: supplying the projection from the GL layer writes the
   * matrices behind irrlicht's cache, and the next 3D draw then uses the 2D
   * projection (models gone, scaling wrong). The 2D projection has to come from
   * the engine itself. The classification below still runs, for the log. */
  (void)two_d;
  real_drawarrays(mode, first, count);
  ui2d_note("glDrawArrays", mode, count, 0);
  /* The segment ends *after* the 3D draw, never before it: the driver sets its
   * material state immediately before calling here (setBasicRenderStates), and
   * restoring over that would undo the state this very draw was given. */
  (void)was_on;
}

static void my_glDrawElements(unsigned mode, int count, unsigned type, const void *indices) {
  if (!real_drawelements) {
    dcr_gl_lookup("glDrawElements");
    if (!real_drawelements)
      real_drawelements = (void (*)(unsigned, int, unsigned, const void *))resolve_real(
          "glDrawElements", &my_glDrawElements);
  }
  if (!real_drawelements)
    return;
  const int two_d = draw_is_2d();
  const int was_on = s_2d.on;
  /* The 2D rescue is OFF: supplying the projection from the GL layer writes the
   * matrices behind irrlicht's cache, and the next 3D draw then uses the 2D
   * projection (models gone, scaling wrong). The 2D projection has to come from
   * the engine itself. The classification below still runs, for the log. */
  (void)two_d;
  real_drawelements(mode, count, type, indices);
  ui2d_note("glDrawElements", mode, count, type);
  (void)was_on;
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
  if (!strcmp(name, "glDrawElements")) {
    if (!real_drawelements && real)
      real_drawelements = (void (*)(unsigned, int, unsigned, const void *))real;
    return real_drawelements ? (uintptr_t)&my_glDrawElements : 0;
  }
  /* The projection and client-array entry points the 2D pass uses. Each one is
   * captured here and forwarded unchanged; they exist for the trace and for the
   * classification the rescue needs. */
  if (!strcmp(name, "glMatrixMode")) {
    if (!real_matrixmode && real)
      real_matrixmode = (void (*)(unsigned))real;
    return real_matrixmode ? (uintptr_t)&my_glMatrixMode : 0;
  }
  if (!strcmp(name, "glLoadIdentity")) {
    if (!real_loadidentity && real)
      real_loadidentity = (void (*)(void))real;
    return real_loadidentity ? (uintptr_t)&my_glLoadIdentity : 0;
  }
  if (!strcmp(name, "glLoadMatrixf")) {
    if (!real_loadmatrixf && real)
      real_loadmatrixf = (void (*)(const float *))real;
    return real_loadmatrixf ? (uintptr_t)&my_glLoadMatrixf : 0;
  }
  if (!strcmp(name, "glMultMatrixf")) {
    if (!real_multmatrixf && real)
      real_multmatrixf = (void (*)(const float *))real;
    return real_multmatrixf ? (uintptr_t)&my_glMultMatrixf : 0;
  }
  if (!strcmp(name, "glFrustumf")) {
    if (!real_frustumf && real)
      real_frustumf = (void (*)(float, float, float, float, float, float))real;
    return real_frustumf ? (uintptr_t)&my_glFrustumf : 0;
  }
  if (!strcmp(name, "glPushMatrix")) {
    if (!real_pushmatrix && real)
      real_pushmatrix = (void (*)(void))real;
    return real_pushmatrix ? (uintptr_t)&my_glPushMatrix : 0;
  }
  if (!strcmp(name, "glPopMatrix")) {
    if (!real_popmatrix && real)
      real_popmatrix = (void (*)(void))real;
    return real_popmatrix ? (uintptr_t)&my_glPopMatrix : 0;
  }
  if (!strcmp(name, "glVertexPointer")) {
    if (!real_vertexpointer && real)
      real_vertexpointer = (void (*)(int, unsigned, int, const void *))real;
    return real_vertexpointer ? (uintptr_t)&my_glVertexPointer : 0;
  }
  if (!strcmp(name, "glTexCoordPointer")) {
    if (!real_texcoordpointer && real)
      real_texcoordpointer = (void (*)(int, unsigned, int, const void *))real;
    return real_texcoordpointer ? (uintptr_t)&my_glTexCoordPointer : 0;
  }
  if (!strcmp(name, "glColorPointer")) {
    if (!real_colorpointer && real)
      real_colorpointer = (void (*)(int, unsigned, int, const void *))real;
    return real_colorpointer ? (uintptr_t)&my_glColorPointer : 0;
  }
  /* The state the rescue sets, kept here so it can forward the driver's own
   * pointer rather than looking one up (which would answer a wrapper). */
  if (!strcmp(name, "glTranslatef")) {
    if (!real_translatef && real)
      real_translatef = (void (*)(float, float, float))real;
    return 0; /* not wrapped: only the rescue calls it, through real_translatef */
  }
  if (!strcmp(name, "glRotatef")) {
    if (!real_rotatef && real)
      real_rotatef = (void (*)(float, float, float, float))real;
    return 0;
  }
  if (!strcmp(name, "glDepthMask")) {
    if (!real_depthmask && real)
      real_depthmask = (void (*)(unsigned char))real;
    return 0;
  }
  if (!strcmp(name, "glEnable")) {
    if (!real_enable && real)
      real_enable = (void (*)(unsigned))real;
    return 0;
  }
  if (!strcmp(name, "glDisable")) {
    if (!real_disable && real)
      real_disable = (void (*)(unsigned))real;
    return 0;
  }
  if (!strcmp(name, "glBlendFunc")) {
    if (!real_blendfunc && real)
      real_blendfunc = (void (*)(unsigned, unsigned))real;
    return 0;
  }
  if (!strcmp(name, "glActiveTexture")) {
    if (!real_activetexture && real)
      real_activetexture = (void (*)(unsigned))real;
    return 0;
  }
  if (!strcmp(name, "glClientActiveTexture")) {
    if (!real_clientactivetexture && real)
      real_clientactivetexture = (void (*)(unsigned))real;
    return 0;
  }
  return schp_gl_wrap_es1(name, real);
}
