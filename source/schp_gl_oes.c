/* schp_gl_oes.c -- the GL entry points libschp.so imports that Mesa's AArch32
 * ES 1 front end does not serve under the name the engine uses, and the one
 * ES 1 gap that changes what the engine draws.
 *
 * The engine imports ten gl*OES entry points (the OES framebuffer object
 * extension: it renders its menus and its mirror/thermal effects into
 * framebuffers). Mesa's libGLESv1_CM.a carries the ES 1 API only, so
 * eglGetProcAddress is not expected to answer those names here; each one is
 * served by its core equivalent from the ES 2 front end, which is the same
 * driver function underneath.
 *
 * Each of them is also *logged* (the first 32 of each, then silence). A menu
 * that is alive but invisible is exactly what a framebuffer that nothing
 * composites looks like, and the last run's log could not answer the question
 * at all: nothing recorded which framebuffer the UI pass rendered into, with
 * what attachment, or whether the framebuffer was complete. The lines are
 *
 *   [fbo] glGenFramebuffersOES(1) -> 1
 *   [fbo] glBindFramebufferOES(target 0x8d40, 1)        (schp_gl.c logs binds)
 *   [fbo] glRenderbufferStorageOES(target 0x8d41, fmt 0x81a5, 480x320)
 *   [fbo] glFramebufferTexture2DOES(target 0x8d40, att 0x8ce0, textarget 0xde1,
 *         texture 7, level 0)
 *   [fbo] glCheckFramebufferStatusOES(target 0x8d40) -> 0x8cd5 (COMPLETE), bound 1
 *
 * and the draw probe in schp_gl.c prints the bound framebuffer of every 2D
 * draw, so "the UI goes into fbo N and nothing ever composites N" is readable
 * straight off the log.
 *
 * The second item is GL_COMBINE: ES 1 has texture-combine only as an
 * extension, and Mesa's fixed pipeline does not reproduce it. This engine
 * family's multi-textured model path goes white with it, so the mode becomes
 * GL_MODULATE (the sibling ports of the same engine made the same trade).
 * MIT.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "gl_layer.h"
#include "rt_settings.h"
#include "schp.h"
#include "util.h"

#define GL_TEXTURE_ENV 0x2300
#define GL_TEXTURE_ENV_MODE 0x2200
#define GL_COMBINE 0x8570
#define GL_MODULATE 0x2100
#define GL_FRAMEBUFFER_BINDING 0x8CA6

/* The core entry points behind the OES names. They are captured on the way in
 * (the pointer dcr_gl_lookup answered for the core name) and never looked up
 * again from inside a wrapper: dcr_gl_lookup would ask port_gl_wrap again. */
static void (*r_gen_fb)(int, unsigned *);
static void (*r_gen_rb)(int, unsigned *);
static void (*r_bind_rb)(unsigned, unsigned);
static void (*r_rb_storage)(unsigned, unsigned, int, int);
static void (*r_fb_tex2d)(unsigned, unsigned, unsigned, unsigned, int);
static void (*r_fb_rb)(unsigned, unsigned, unsigned, unsigned);
static unsigned (*r_fb_status)(unsigned);
static void (*r_del_fb)(int, const unsigned *);
static void (*r_del_rb)(int, const unsigned *);

static int bound_fbo(void) {
  typedef void (*get_int_fn)(unsigned, int *);
  get_int_fn f = (get_int_fn)dcr_gl_lookup("glGetIntegerv");
  int v = -1;
  if (f)
    f(GL_FRAMEBUFFER_BINDING, &v);
  return v;
}

static void w_gen_fb(int n, unsigned *ids) {
  if (r_gen_fb)
    r_gen_fb(n, ids);
  static unsigned logged;
  if (logged++ < 32)
    debugPrintf("[fbo] glGenFramebuffersOES(%d) -> %u\n", n, ids && n > 0 ? ids[0] : 0u);
}

static void w_gen_rb(int n, unsigned *ids) {
  if (r_gen_rb)
    r_gen_rb(n, ids);
  static unsigned logged;
  if (logged++ < 32)
    debugPrintf("[fbo] glGenRenderbuffersOES(%d) -> %u\n", n, ids && n > 0 ? ids[0] : 0u);
}

static void w_bind_rb(unsigned target, unsigned rb) {
  if (r_bind_rb)
    r_bind_rb(target, rb);
  static unsigned logged;
  if (logged++ < 32)
    debugPrintf("[fbo] glBindRenderbufferOES(target 0x%x, %u)\n", target, rb);
}

static void w_rb_storage(unsigned target, unsigned fmt, int w, int h) {
  if (r_rb_storage)
    r_rb_storage(target, fmt, w, h);
  static unsigned logged;
  if (logged++ < 32)
    debugPrintf("[fbo] glRenderbufferStorageOES(target 0x%x, fmt 0x%x, %dx%d)\n", target, fmt, w, h);
}

static void w_fb_tex2d(unsigned target, unsigned att, unsigned textarget, unsigned tex, int level) {
  if (r_fb_tex2d)
    r_fb_tex2d(target, att, textarget, tex, level);
  static unsigned logged;
  if (logged++ < 32)
    debugPrintf("[fbo] glFramebufferTexture2DOES(target 0x%x, att 0x%x, textarget 0x%x, texture "
                "%u, level %d)\n",
                target, att, textarget, tex, level);
}

static void w_fb_rb(unsigned target, unsigned att, unsigned rbtarget, unsigned rb) {
  if (r_fb_rb)
    r_fb_rb(target, att, rbtarget, rb);
  static unsigned logged;
  if (logged++ < 32)
    debugPrintf("[fbo] glFramebufferRenderbufferOES(target 0x%x, att 0x%x, rbtarget 0x%x, "
                "renderbuffer %u)\n",
                target, att, rbtarget, rb);
}

static unsigned w_fb_status(unsigned target) {
  unsigned st = r_fb_status ? r_fb_status(target) : 0;
  static unsigned logged;
  if (logged++ < 32)
    debugPrintf("[fbo] glCheckFramebufferStatusOES(target 0x%x) -> 0x%x%s, bound %d\n", target, st,
                st == 0x8CD5u ? " (COMPLETE)" : " (NOT COMPLETE)", bound_fbo());
  return st;
}

static void w_del_fb(int n, const unsigned *ids) {
  if (r_del_fb)
    r_del_fb(n, ids);
  static unsigned logged;
  if (logged++ < 32)
    debugPrintf("[fbo] glDeleteFramebuffersOES(%d) -> %u\n", n, ids && n > 0 ? ids[0] : 0u);
}

static void w_del_rb(int n, const unsigned *ids) {
  if (r_del_rb)
    r_del_rb(n, ids);
  static unsigned logged;
  if (logged++ < 32)
    debugPrintf("[fbo] glDeleteRenderbuffersOES(%d) -> %u\n", n, ids && n > 0 ? ids[0] : 0u);
}

/* glXxxOES -> its core name and the logging wrapper that serves it. The
 * pointers are filled in on the first resolution (which happens once, while
 * the engine's imports are bound). glBindFramebufferOES is not here: schp_gl.c
 * wraps both spellings itself, because it tracks the bound framebuffer for the
 * viewport/scissor scaling. */
static const struct {
  const char *oes;
  const char *core;
  uintptr_t wrapper;
  void **slot;
} k_alias[] = {
    {"glBindRenderbufferOES", "glBindRenderbuffer", (uintptr_t)&w_bind_rb, (void **)&r_bind_rb},
    {"glCheckFramebufferStatusOES", "glCheckFramebufferStatus", (uintptr_t)&w_fb_status,
     (void **)&r_fb_status},
    {"glDeleteFramebuffersOES", "glDeleteFramebuffers", (uintptr_t)&w_del_fb, (void **)&r_del_fb},
    {"glDeleteRenderbuffersOES", "glDeleteRenderbuffers", (uintptr_t)&w_del_rb,
     (void **)&r_del_rb},
    {"glFramebufferRenderbufferOES", "glFramebufferRenderbuffer", (uintptr_t)&w_fb_rb,
     (void **)&r_fb_rb},
    {"glFramebufferTexture2DOES", "glFramebufferTexture2D", (uintptr_t)&w_fb_tex2d,
     (void **)&r_fb_tex2d},
    {"glGenFramebuffersOES", "glGenFramebuffers", (uintptr_t)&w_gen_fb, (void **)&r_gen_fb},
    {"glGenRenderbuffersOES", "glGenRenderbuffers", (uintptr_t)&w_gen_rb, (void **)&r_gen_rb},
    {"glRenderbufferStorageOES", "glRenderbufferStorage", (uintptr_t)&w_rb_storage,
     (void **)&r_rb_storage},
};

/* Counts of what the engine asked for that nothing could serve: two logs and
 * then silence, so a broken frame does not turn the log into a firehose. */
static unsigned s_unserved;

static void gl_missing(void) {
  if (s_unserved++ < 8)
    debugPrintf("[gl] an ES 1.1 entry point this backend has no equivalent for was called\n");
}

/* --- GL_COMBINE ------------------------------------------------------------
 *
 * The real function pointer is the one the caller was handed by
 * dcr_gl_lookup (port_gl_wrap's `real`), captured on the way in. It must NOT
 * be looked up again from inside the wrapper: dcr_gl_lookup("glTexEnvi")
 * asks port_gl_wrap again, which answers this very wrapper -- and assigning
 * that to s_real_texenvi produced infinite recursion (a stack overflow on the
 * first glTexEnvi call, which is the intro's texture setup: the first hardware
 * run died there, with the log ending right after the viewport). */
static void (*s_real_texenvi)(unsigned, unsigned, int);
static void (*s_real_texenvf)(unsigned, unsigned, float);

static void wrap_glTexEnvi(unsigned target, unsigned pname, int param) {
  if (!s_real_texenvi)
    return;
  if (target == GL_TEXTURE_ENV && pname == GL_TEXTURE_ENV_MODE && param == GL_COMBINE) {
    static unsigned logged;
    if (logged++ < 4)
      debugPrintf("[gl] GL_COMBINE -> GL_MODULATE (ES 1 fixed pipeline)\n");
    param = GL_MODULATE;
  }
  s_real_texenvi(target, pname, param);
}

static void wrap_glTexEnvf(unsigned target, unsigned pname, float param) {
  if (!s_real_texenvf)
    return;
  if (target == GL_TEXTURE_ENV && pname == GL_TEXTURE_ENV_MODE && (int)param == GL_COMBINE)
    param = (float)GL_MODULATE;
  s_real_texenvf(target, pname, param);
}

/* Called from schp_gl.c's port_gl_wrap for every name it does not handle. */
uintptr_t schp_gl_wrap_es1(const char *name, uintptr_t real) {
  (void)real;
  if (!name)
    return 0;
  for (unsigned i = 0; i < sizeof k_alias / sizeof k_alias[0]; i++) {
    if (!strcmp(name, k_alias[i].oes)) {
      uintptr_t p = dcr_gl_lookup(k_alias[i].core);
      static const char *logged[sizeof k_alias / sizeof k_alias[0]];
      if (!*k_alias[i].slot)
        *k_alias[i].slot = (void *)p;
      if (!logged[i]) {
        logged[i] = k_alias[i].core;
        debugPrintf("[gl] %s -> %s%s\n", name, k_alias[i].core, p ? "" : " (still missing!)");
      }
      if (!p)
        return (uintptr_t)&gl_missing;
      return k_alias[i].wrapper;
    }
  }
  /* GL_COMBINE: keep the driver's own entry point as `real` and hand back the
   * wrapper. It is captured here and never looked up again (see above). */
  if (!strcmp(name, "glTexEnvi")) {
    if (!s_real_texenvi && real)
      s_real_texenvi = (void (*)(unsigned, unsigned, int))real;
    return (uintptr_t)&wrap_glTexEnvi;
  }
  if (!strcmp(name, "glTexEnvf")) {
    if (!s_real_texenvf && real)
      s_real_texenvf = (void (*)(unsigned, unsigned, float))real;
    return (uintptr_t)&wrap_glTexEnvf;
  }
  return 0;
}
