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
 *      unallocated texture the engine would sample as white.
 *   4. GL_COMBINE, which ES 1 has only as an extension: replaced by
 *      GL_MODULATE (schp_gl_oes.c), as the sibling port of this engine
 *      family had to.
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

/* The RGB565 / RGBA4444 uploads go through untouched: Mesa takes them. */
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

  /* PVRTC 1: 2BPP_RGB, 2BPP_RGBA, 4BPP_RGB, 4BPP_RGBA. */
  if (ifmt >= 0x8C00u && ifmt <= 0x8C03u && data && w > 0 && h > 0 && real_teximage2d) {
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
    uint8_t *rgba = malloc((size_t)w * (size_t)h * 4u);
    if (rgba && schp_pvrtc_decode((const uint8_t *)data, (size_t)(image_size > 0 ? image_size : 0),
                                  w, h, two, rgba) == 0) {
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
   * data was. */
  if (ifmt >= 0x83F0u && ifmt <= 0x83F3u && data && w > 0 && h > 0 && real_teximage2d) {
    uint8_t *rgba = malloc((size_t)w * (size_t)h * 4u);
    if (rgba && schp_dxt_decode((const uint8_t *)data, (size_t)(image_size > 0 ? image_size : 0),
                                w, h, (int)ifmt, rgba) == 0) {
      real_teximage2d(target, level, 0x1908, w, h, border, 0x1908, 0x1401, rgba);
      if (s_dxt_count++ < 4)
        debugPrintf("[gl] DXT 0x%x %dx%d level %d -> RGBA (%d bytes)\n", ifmt, w, h, level,
                    image_size);
      free(rgba);
      return;
    }
    free(rgba);
  }
  if (real_compressed) {
    real_compressed(target, level, ifmt, w, h, border, image_size, data);
    return;
  }
  /* No driver support and no decoder for it: leave a legal empty texture
   * instead of an unallocated one the engine will sample. */
  if (real_teximage2d && w > 0 && h > 0) {
    void *zero = calloc((size_t)w * (size_t)h * 4u, 1);
    if (zero) {
      real_teximage2d(target, level, 0x1908, w, h, border, 0x1908, 0x1401, zero);
      free(zero);
    }
  }
  if (s_pvrtc_count++ < 8)
    debugPrintf("[gl] compressed fmt 0x%x %dx%d: no decoder, empty RGBA uploaded\n", ifmt, w, h);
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
  return schp_gl_wrap_es1(name, real);
}
