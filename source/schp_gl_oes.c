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

/* glXxxOES -> its core name. dcr_gl_lookup(core) is safe from here: for a
 * name in this table's right-hand column port_gl_wrap returns 0, so the
 * lookup answers the driver's own function and does not re-enter this file. */
static const struct {
  const char *oes;
  const char *core;
} k_alias[] = {
    {"glBindFramebufferOES", "glBindFramebuffer"},
    {"glBindRenderbufferOES", "glBindRenderbuffer"},
    {"glCheckFramebufferStatusOES", "glCheckFramebufferStatus"},
    {"glDeleteFramebuffersOES", "glDeleteFramebuffers"},
    {"glDeleteRenderbuffersOES", "glDeleteRenderbuffers"},
    {"glFramebufferRenderbufferOES", "glFramebufferRenderbuffer"},
    {"glFramebufferTexture2DOES", "glFramebufferTexture2D"},
    {"glGenFramebuffersOES", "glGenFramebuffers"},
    {"glGenRenderbuffersOES", "glGenRenderbuffers"},
    {"glRenderbufferStorageOES", "glRenderbufferStorage"},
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
uintptr_t schp_gl_wrap_es1(const char *name, uintptr_t real) {  if (!name)
    return 0;
  for (unsigned i = 0; i < sizeof k_alias / sizeof k_alias[0]; i++) {
    if (!strcmp(name, k_alias[i].oes)) {
      uintptr_t p = dcr_gl_lookup(k_alias[i].core);
      static const char *logged[sizeof k_alias / sizeof k_alias[0]];
      if (!logged[i]) {
        logged[i] = k_alias[i].core;
        debugPrintf("[gl] %s -> %s%s\n", name, k_alias[i].core, p ? "" : " (still missing!)");
      }
      return p ? p : (uintptr_t)&gl_missing;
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
