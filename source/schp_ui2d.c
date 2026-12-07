/* schp_ui2d.c -- where the engine's 2D (menu/HUD) pass actually runs.
 *
 * The symptom this exists to settle: the 3D scene draws, touches land, menu
 * sounds play, and the menus and HUD are invisible. Everything the port had
 * measured until now was measured in the GL layer, where "glOrthox was never
 * called" only says that one of two 2D entry points did not run -- it does not
 * say whether a 2D pass ran at all, because the engine has *two* unrelated 2D
 * renderers and only one of them uses glOrthox:
 *
 *   1. Graphics2D  (lib2D, 480x320 iPhone fixed-point space). Its vtable is
 *      _ZTV10Graphics2D 0x523d20, address point 0x523d28:
 *          [0] BeginRendering 0x49ddb0   <- the only glOrthox caller (0x49de14)
 *          [1] EndRendering   0x49dd8c
 *          [2] Flush          0x49da58   -> glDrawElements, GL_FIXED arrays
 *          [3] paintModule    0x49d41c
 *      The class is instantiated in exactly one place in the whole binary:
 *      cIGP::cIGP (bl to Graphics2D::Graphics2D at 0x495d5a / 0x495e02). The
 *      only things that ever touch that instance are cIGP's own methods
 *      (cIGP::paint -> ClearScreen, ASpriteIGP::setGraphics(GraphicsXD*)).
 *      cIGP is the Gameloft store/"IGP" overlay -- Game::State_IGP controls
 *      it -- so Graphics2D is the *store* renderer, not the game's UI.
 *
 *   2. irrlicht's video driver 2D mode (CSprite/CFont -> IVideoDriver).
 *      CCommonGLDriver::beginScene2D 0x3f9f44 / endScene2D 0x3fa184 save and
 *      restore the 3D matrices and switch the driver into its 2D mode; the
 *      game's menus and HUD go through this, not through Graphics2D:
 *          Game::paint 0x2ce354
 *            -> StateMachine::UpdateState(this, state, 4) 0x37c8f0
 *                 -> vtable[0] = Game::DispatchState(state, 4) 0x2ced2c
 *                      -> Game::State_MainMenu(this, state, 4) 0x383244
 *                           +0x53c: Menu3DItemManager::DrawItems3D 0x39a36c
 *                                   MenuWorld::Draw 0x39d4f8
 *            -> <driver>->beginScene()
 *            -> StateMachine::UpdateState(this, state, 3)
 *                 -> Game::DispatchState(state, 3)
 *                      -> CScreenEffect::Draw 0x391a84
 *                      -> Game::State_MainMenu(this, state, 3)
 *                           +0x64: Menu3DItemManager::DrawItems2D 0x39a344
 *                                  *** an empty stub in this build: it only
 *                                      checks the stack canary and returns ***
 *                           +0x748, +0x7be: CFont::DrawPage 0x3ba8bc
 *                                  -> vtable[0x58] = CFont::DrawString
 *                                     0x3baa5c -> CSprite::PaintModule ...
 *            -> <driver>->endScene()
 *
 * So "is the 2D pass invoked at all?" can only be answered at these engine
 * functions, and the answers are different for the two renderers. This file
 * measures both, from inside the guest, by replacing vtable slots (and, for
 * the one target that is reached by a direct bl and has no vtable, by
 * replacing the function itself -- it is a no-op, so nothing is lost).
 *
 * Why vtable slots and not function prologues: a slot swap needs no
 * instruction copying at all, so there is nothing to relocate and no
 * PC-relative literal to break. The host C function logs, then calls the
 * original with the very arguments it was handed, which enter the original at
 * its first instruction -- the prologue runs untouched. The guest code is
 * AArch32 and so is the port, same AAPCS, so the pass-through is exact.
 *
 * MIT.
 */
#include <stdint.h>
#include <stdio.h>

#include "gl_layer.h"
#include "schp.h"
#include "so_util.h"
#include "util.h"

/* Module offsets (link-time .text/.data.rel.ro addresses in libschp.so; the
 * runtime address is load_virtbase + these). */
#define VA_GAME_DISPATCH_SLOT 0x507160u /* _ZTV4Game+8: vfn0 = Game::DispatchState */
#define VA_G2D_BEGIN_SLOT 0x523d28u     /* Graphics2D vfn0 = BeginRendering */
#define VA_G2D_END_SLOT 0x523d2cu       /* Graphics2D vfn1 = EndRendering */
#define VA_G2D_FLUSH_SLOT 0x523d30u     /* Graphics2D vfn2 = Flush */
#define VA_FONT_DRAWSTRING_SLOT 0x50bef8u /* _ZTV5CFont+8+0x58 = CFont::DrawString */
#define VA_DRIVER_BEGIN2D_SLOT 0x50e6a4u  /* _ZTV CCommonGLDriver +0x34 */
#define VA_DRIVER_END2D_SLOT 0x50e6a8u
#define VA_DRIVER_BEGIN2D_SLOT_OES 0x51ad6cu /* _ZTV COpenGLESDriver +0x34 */
#define VA_DRIVER_END2D_SLOT_OES 0x51ad70u
#define VA_DRIVER_BEGIN2D_SLOT_ZTC 0x51b094u /* construction vtable of the same */
#define VA_DRIVER_END2D_SLOT_ZTC 0x51b098u

/* The engine's own 2D submission, one level below the menus:
 *   CSprite::PaintFrame(int, float, float, unsigned, float, float, SColor)
 *   0x3be4a8 is what Game::State_MainMenu calls at 0x38343c (through
 *   [sprite vtable + 52]); CSprite's vtable is _ZTV7CSprite 0x50c018 but the
 *   font is a CSprite subclass with its own copy (_ZTV5CFont 0x50be98), so
 *   both slots are counted separately.
 *   irr::video::CCommonGLDriver::draw2DImage(ITexture*, position2d<float>&,
 *   rect<float>&, rect<float>*, SColor, bool) 0x3fb9e0 is the driver-level
 *   entry every 2D image ends in. */
#define VA_SPRITE_PAINTFRAME_SLOT 0x50c054u
#define VA_FONT_PAINTFRAME_SLOT 0x50bed4u
#define VA_SPRITE_PAINTFRAME 0x3be4a8u
#define VA_DRAW2DIMAGE_SLOT 0x51ae08u
#define VA_DRAW2DIMAGE_SLOT_GL 0x50e740u
#define VA_DRAW2DIMAGE_SLOT_ZTC 0x51b130u
#define VA_DRAW2DIMAGE 0x3fb9e0u

/* The original targets, used only to verify the slot before replacing it, and
 * as the pass-through when it matches. */
#define VA_GAME_DISPATCH 0x2ced2cu
#define VA_G2D_BEGIN 0x49ddb0u
#define VA_G2D_END 0x49dd8cu
#define VA_G2D_FLUSH 0x49da58u
#define VA_FONT_DRAWSTRING 0x3baa5cu
#define VA_DRIVER_BEGIN2D 0x3f9f44u
#define VA_DRIVER_END2D 0x3fa184u
/* setTransform/getTransform: the two engine functions the 2D manager uses to
 * read the projection beginScene2D cached and to scale the view without
 * touching GL behind irrlicht's cache.  Both are vtable-only in .text terms
 * too, so they are called by address here. */
#define VA_DRIVER_SETTRANSFORM 0x3fa200u
#define VA_DRIVER_GETTRANSFORM 0x3fa1f0u

/* Menu3DItemManager::DrawItems2D 0x39a344: called by Game::State_MainMenu at
 * 0x3832ca (state mode 3) and by nothing else. The whole body is
 *     push {lr}; sub sp,#12; ldr [canary]; cmp; bne __stack_chk_fail; return
 * i.e. it does not draw. It is therefore safe to replace the first 20 bytes of
 * it with a stub that calls the host logger: the original prologue and the
 * canary check are the only things lost. */
#define VA_DRAWITEMS2D 0x39a344u

static so_module *s_mod;
static uintptr_t s_base;
/* The originals, as resolved from the vtable. */
static void (*s_game_dispatch)(void *, int, int);
static void (*s_g2d_begin)(void *);
static void (*s_g2d_end)(void *);
static void (*s_g2d_flush)(void *);
static void (*s_font_drawstring)(void *, const void *, unsigned, unsigned, unsigned, unsigned,
                                 unsigned, unsigned, unsigned, unsigned, unsigned);
static void (*s_begin2d)(void *);
static void (*s_end2d)(void *);
static void (*s_paint_frame)(void *, int, unsigned, unsigned, unsigned, unsigned, unsigned,
                             unsigned);
static void (*s_font_paint_frame)(void *, int, unsigned, unsigned, unsigned, unsigned, unsigned,
                                  unsigned);
static void (*s_draw2dimage)(void *, void *, void *, void *, void *, unsigned, unsigned);

/* Counters. Everything here runs on the engine's render thread. */
static unsigned s_n_dispatch, s_n_drawitems2d, s_n_begin, s_n_end, s_n_flush, s_n_font;
static unsigned s_n_begin2d, s_n_end2d;
static unsigned s_n_sprite, s_n_fontframe, s_n_draw2dimage;
static unsigned s_frame, s_frames_done;
static int s_patched_dispatch, s_patched_drawitems2d, s_patched_begin, s_patched_flush;
static int s_patched_font, s_patched_begin2d;

/* What each (state, mode) pair looked like the first few times. */
#define MAX_PAIRS 8
static struct {
  int state, mode;
} s_pair[MAX_PAIRS];
static int s_n_pairs;

static uintptr_t gva(uint32_t off) { return s_base + off; }

/* Every function pointer in this engine's vtables is a Thumb entry, so its low
 * bit is set: the log of the first run showed `slot 0x50e6a4 holds 0x38377f45,
 * not 0x38377f44 -- left alone` for all seven driver slots, i.e. every probe
 * was silently skipped and `b2d` could never leave 0/0.  Compare and save the
 * *code* address, and hand the original back as a Thumb entry (|1) so calling
 * it cannot switch the core to ARM state.  The host hooks are Thumb functions
 * too, so their own addresses already carry bit 0. */
static uint32_t va_code(uint32_t off) { return (uint32_t)gva(off) & ~1u; }
static uint32_t va_thumb(uint32_t off) { return (uint32_t)gva(off) | 1u; }

static int slot_holds(uint32_t slot, uint32_t expected) {
  uint32_t cur = *(volatile uint32_t *)gva(slot);
  return (cur & ~1u) == va_code(expected);
}

/* Replace a vtable slot that must hold `expected` with `hook`; report when it
 * does not hold it (another build), and leave it alone in that case. */
static int hook_slot(uint32_t slot, uint32_t expected, void *hook, const char *what,
                     void (**original)(void *)) {
  uint32_t *p = (uint32_t *)gva(slot);
  uint32_t cur = *p;
  if ((cur & ~1u) != va_code(expected)) {
    debugPrintf("[2d] %s: slot %#x holds %#x, not %#x -- left alone\n", what, (unsigned)slot,
                (unsigned)cur, (unsigned)va_thumb(expected));
    return 0;
  }
  if (original)
    *original = (void (*)(void *))(uintptr_t)va_thumb(expected);
  *p = (uint32_t)(uintptr_t)hook;
  debugPrintf("[2d] %s: slot %#x: %#x -> %#x (host)\n", what, (unsigned)slot, (unsigned)cur,
              (unsigned)(uint32_t)(uintptr_t)hook);
  return 1;
}

/* ------------------------------------------------ the 2D segment manager
 *
 * The 2D projection is CCommonGLDriver::beginScene2D 0x3f9f44 (setTransform
 * with 2/w, -2/h) and endScene2D 0x3fa184 restores the 3D matrices.  The
 * engine's own begin/end are reached only through the driver vtable
 * (Game::paint 0x2ce376..0x2ce392 calls vptr+0x28 / vptr+0x2c, and with the
 * driver vptr at 0x50e67c those are exactly the 0x50e6a4 / 0x50e6a8 slots
 * this file patches).  When that pair runs, the port must do nothing but
 * observe: a second begin would overwrite the saved 3D matrices.
 *
 * If a 2D submission (CSprite::PaintFrame, CFont::DrawString, draw2DImage)
 * arrives while the engine is NOT inside its bracket -- e.g. because the
 * engine's own draw path left the 2D state -- the port supplies the pair
 * itself, through the very same functions, so the driver's matrix cache sees
 * a normal setTransform/restore sequence and cannot go stale.  The segment is
 * closed at the first 3D draw after it, or at the frame boundary.
 */
static void *s_driver;          /* CCommonGLDriver*, captured from draw2DImage */
static int s_engine_2d;         /* depth of the engine's own beginScene2D */
static int s_supplied_2d;       /* the port called the original beginScene2D */
static int s_in_transition;     /* inside begin/end: no re-entry, no recursion */
static unsigned s_supplied_begins, s_supplied_ends;
static int s_design_w, s_design_h; /* last window-space viewport the engine asked for */
static unsigned s_design_frame, s_current_frame;
static unsigned s_design_logged;

static void (*s_settransform)(void *, int, const float *);
static const float *(*s_gettransform)(void *, int);

/* E_TRANSFORMATION_STATE in this build (setTransform 0x3fa200 stores state 0
 * at +0x188, 1 at +0x1cc, 2 at +0x210 and applyMatricesChanges 0x3fc814
 * composes +0x188 * +0x1cc into the modelview and uploads +0x210 as the
 * projection; getTransform 0x3fa1f0 returns this+0x188+state*0x44). */
#define ETS_VIEW 0
#define ETS_PROJECTION 2

/* The design-space pass: the engine sets its viewport to 960x540 (loading and
 * store UI), 854x480 (the phone layout) or 480x320 (lib2D) but the window,
 * and therefore CCommonGLDriver::getCurrentRenderTargetSize(), is 1280x720.
 * beginScene2D then builds a 1280x720 ortho, and content authored in the
 * design space comes out as a 960x540 rectangle in the top-left corner.
 * Scaling the *modelview* through the engine's own setTransform keeps the
 * driver's cache coherent (the view matrix is a cached member, uploaded by
 * the engine's applyMatricesChanges 0x3fc814 as view*world), unlike touching
 * glScalef/glOrthof behind irrlicht's back. */
static void ui2d_note_viewport(int design_w, int design_h) {
  s_design_w = design_w;
  s_design_h = design_h;
  if (design_w > 0)
    s_design_frame = s_current_frame;
}

static void ui2d_apply_design_scale(void) {
  if (!s_driver || !s_gettransform || !s_settransform)
    return;
  if (s_design_w <= 0 || s_design_h <= 0 || s_design_frame != s_current_frame)
    return;
  const float *proj = s_gettransform(s_driver, ETS_PROJECTION);
  if (!proj || proj[0] == 0.0f || proj[5] == 0.0f)
    return;
  const float proj_w = 2.0f / proj[0];
  const float proj_h = -2.0f / proj[5];
  /* Only when the projection in force covers a *larger* space than the design
   * space: then the design-space coordinates are being mapped into a corner. */
  if (!(proj_w > (float)s_design_w * 1.01f && proj_h > (float)s_design_h * 1.01f))
    return;
  const float sx = proj_w / (float)s_design_w;
  const float sy = proj_h / (float)s_design_h;
  /* 16 floats + the byte setTransform's 65-byte memcpy reads after them. */
  static float view[20];
  for (unsigned i = 0; i < 20; i++)
    view[i] = 0.0f;
  view[0] = sx;
  view[5] = sy;
  view[10] = 1.0f;
  view[15] = 1.0f;
  s_settransform(s_driver, ETS_VIEW, view);
  if (s_design_logged++ < 4)
    debugPrintf("[2d] design space %dx%d under a %dx%d 2D projection: the 2D pass is scaled by "
                "%.3fx (engine setTransform ETS_VIEW)\n",
                s_design_w, s_design_h, (int)(proj_w + 0.5f), (int)(proj_h + 0.5f), (double)sx);
}

/* Called before a 2D submission.  Does nothing when the engine's own
 * beginScene2D already ran: its saved 3D matrices are the ones endScene2D must
 * restore. */
static void ui2d_begin_if_needed(const char *why) {
  if (s_in_transition || s_supplied_2d || s_engine_2d > 0 || !s_driver || !s_begin2d)
    return;
  s_in_transition = 1;
  s_begin2d(s_driver);
  s_supplied_2d = 1;
  s_in_transition = 0;
  if (s_supplied_begins++ < 4)
    debugPrintf("[2d] beginScene2D supplied by the port (%s)\n", why);
  ui2d_apply_design_scale();
}

/* Close a supplied segment.  Called before a 3D draw (the 3D pass sets its own
 * matrices, so the restore is what endScene2D is for) and at the frame
 * boundary.  Never closes the engine's own bracket. */
void schp_ui2d_end_if_supplied(const char *why) {
  if (s_in_transition || !s_supplied_2d)
    return;
  s_in_transition = 1;
  s_supplied_2d = 0;
  if (s_end2d)
    s_end2d(s_driver);
  s_in_transition = 0;
  if (s_supplied_ends++ < 4)
    debugPrintf("[2d] endScene2D supplied by the port (%s)\n", why);
}

void schp_ui2d_begin_if_needed(const char *why) { ui2d_begin_if_needed(why); }

void schp_ui2d_note_viewport(int design_w, int design_h) {
  ui2d_note_viewport(design_w, design_h);
}

void schp_ui2d_frame_boundary(unsigned frame) { s_current_frame = frame; }

/* ---------------------------------------------------------------- the hooks */

/* Game::DispatchState 0x2ced2c switches on the state id through the 24-entry
 * jump table at 0x4a80e4 (each entry a byte offset from that base; the case
 * bodies are the 0x2ceda0..0x2cee4e range shown by `python work/fn.py
 * 0x2ced2c 0x2cee6c`). The state ids, in that order:
 *   0 MovieTrailer, 1 GameIntro, 2 GameSplash, 3 MainMenu, 4 LoadMenuWorld,
 *   5 MenuOptions, 6 MenuConfirmMM, 7 MenuConfirmRestart, 8 MenuDead,
 *   9 - (falls through to the "not found" debug_out), 10 MenuSound,
 *   11 CheatsMenu, 12 IGMenu, 13 GamePlay, 14 LoadWorld, 15 LoadNextLevel,
 *   16 SateliteIntro, 17 MinigamesMenu, 18 LaptopMessage, 19 MinigameLockpicking,
 *   20 -, 21 IGP, 22 EquipMenu, 23 Help.
 * So the menu this port is chasing is state 3, and its 2D pass is mode 3. */
static const char *state_name(int id) {
  static const char *const names[24] = {
      "State_MovieTrailer",     "State_GameIntro",       "State_GameSplash",
      "State_MainMenu",         "State_LoadMenuWorld",   "State_MenuOptions",
      "State_MenuConfirmMM",    "State_MenuConfirmRestart", "State_MenuDead",
      "-",                      "State_MenuSound",       "State_CheatsMenu",
      "State_IGMenu",           "State_GamePlay",        "State_LoadWorld",
      "State_LoadNextLevel",    "State_SateliteIntro",   "State_MinigamesMenu",
      "State_LaptopMessage",    "State_MinigameLockpicking", "-",
      "State_IGP",              "State_EquipMenu",       "State_Help",
  };
  return (id >= 0 && id < 24) ? names[id] : "?";
}

/* Game vtable vfn0: StateMachine::UpdateState 0x37c8f0 calls this for every
 * pass of every state, so this is where "which state, which mode" is recorded.
 * Mode 3 is the 2D/paint pass of Game::paint (State_MainMenu +0x64 is its
 * DrawItems2D call); mode 4 is the 3D one (+0x53c, DrawItems3D). */
static void hk_dispatch(void *self, int state, int mode) {
  int known = 0;
  for (int i = 0; i < s_n_pairs; i++)
    if (s_pair[i].state == state && s_pair[i].mode == mode)
      known = 1;
  if (!known && s_n_pairs < MAX_PAIRS) {
    s_pair[s_n_pairs].state = state;
    s_pair[s_n_pairs].mode = mode;
    s_n_pairs++;
    debugPrintf("[2d] %s entered (mode %d)\n", state_name(state), mode);
  }
  s_n_dispatch++;
  s_game_dispatch(self, state, mode);
}

/* Graphics2D vfn0: the only glOrthox caller in the engine. */
static void hk_g2d_begin(void *self) {
  if (s_n_begin < 8)
    debugPrintf("[2d] BeginRendering entered (this %p)\n", self);
  s_n_begin++;
  s_g2d_begin(self);
}

/* Graphics2D vfn2: glDrawElements with GL_FIXED client arrays. */
static void hk_g2d_flush(void *self) {
  if (s_n_flush < 8)
    debugPrintf("[2d] Flush: batch %u\n", s_n_flush + 1);
  s_n_flush++;
  s_g2d_flush(self);
}

/* Graphics2D vfn1: glPopMatrix/glMatrixMode of the 2D block. Paired with
 * BeginRendering; counted so a begin without an end (or the reverse) shows. */
static void hk_g2d_end(void *self) {
  if (s_n_end < 8)
    debugPrintf("[2d] EndRendering entered\n");
  s_n_end++;
  s_g2d_end(self);
}

/* CFont vtable +0x58: the game's text submission (CFont::DrawPage calls it
 * once per line). x/y are passed as floats; they are taken as raw bits so the
 * pass-through cannot depend on the float ABI. */
static void hk_font_drawstring(void *self, const void *text, unsigned x_bits, unsigned y_bits,
                               unsigned flags, unsigned color, unsigned a6, unsigned a7,
                               unsigned a8, unsigned a9, unsigned a10) {
  if (s_n_font < 8) {
    union {
      unsigned u;
      float f;
    } fx = {x_bits}, fy = {y_bits};
    debugPrintf("[2d] CFont::DrawString #%u at %.1f,%.1f flags %#x colour %#x (font %p)\n",
                s_n_font + 1, fx.f, fy.f, flags, color, self);
  }
  s_n_font++;
  ui2d_begin_if_needed("CFont::DrawString");
  if (s_font_drawstring)
    s_font_drawstring(self, text, x_bits, y_bits, flags, color, a6, a7, a8, a9, a10);
}

/* The driver's own 2D bracket.  Game::paint calls exactly these slots
 * (vptr+0x28 / vptr+0x2c), so they tell the port whether the engine has
 * already entered 2D for the pass the menu draws in. */
static void hk_begin2d(void *self) {
  if (s_n_begin2d < 8)
    debugPrintf("[2d] driver beginScene2D entered (driver %p)\n", self);
  s_n_begin2d++;
  s_driver = self;
  s_engine_2d++;
  if (s_begin2d)
    s_begin2d(self);
  ui2d_apply_design_scale();
}

static void hk_end2d(void *self) {
  if (s_n_end2d < 8)
    debugPrintf("[2d] driver endScene2D entered\n");
  s_n_end2d++;
  if (s_engine_2d > 0)
    s_engine_2d--;
  else
    debugPrintf("[2d] endScene2D without a begin (the engine's bracket is odd)\n");
  if (s_supplied_2d)
    debugPrintf("[2d] the engine ended a segment the port had supplied\n");
  if (s_end2d)
    s_end2d(self);
}

/* CSprite::PaintFrame: the engine's own 2D sprite submitter. State_MainMenu's
 * mode-3 pass calls it (0x38343c) for its background/button sprite. */
static void hk_sprite_frame(void *self, int frame, unsigned x_bits, unsigned y_bits, unsigned flags,
                            unsigned a5, unsigned a6, unsigned color) {
  if (s_n_sprite < 8) {
    union {
      unsigned u;
      float f;
    } fx = {x_bits}, fy = {y_bits};
    debugPrintf("[2d] CSprite::PaintFrame #%u frame %d at %.1f,%.1f colour %#x (sprite %p)\n",
                s_n_sprite + 1, frame, fx.f, fy.f, color, self);
  }
  s_n_sprite++;
  ui2d_begin_if_needed("CSprite::PaintFrame");
  if (s_paint_frame)
    s_paint_frame(self, frame, x_bits, y_bits, flags, a5, a6, color);
}

/* The font's own copy of the same slot (CFont derives from CSprite). */
static void hk_font_frame(void *self, int frame, unsigned x_bits, unsigned y_bits, unsigned flags,
                          unsigned a5, unsigned a6, unsigned color) {
  if (s_n_fontframe < 8)
    debugPrintf("[2d] CFont(sprite)::PaintFrame #%u frame %d\n", s_n_fontframe + 1, frame);
  s_n_fontframe++;
  ui2d_begin_if_needed("CFont::PaintFrame");
  if (s_font_paint_frame)
    s_font_paint_frame(self, frame, x_bits, y_bits, flags, a5, a6, color);
}

/* ------------------------------------------------ the 2D projection itself
 *
 * The menus' 2D projection is installed by exactly one function,
 * CCommonGLDriver::beginScene2D 0x3f9f44 (setTransform with a 2/w, -2/h matrix,
 * i.e. ortho(0,w,h,0,-1,1) and an identity modelview; endScene2D restores).
 * That function is vtable-only -- nothing in .text branches to it -- and when
 * it does not run, every sprite and glyph is transformed by the 3D camera and
 * lands off screen: no GL error, no missing draw, just an invisible UI. That is
 * the one single-point explanation this engine offers for what the console was
 * showing.
 *
 * So the port installs the same projection around each 2D image and restores
 * whatever the engine had. When the engine's own beginScene2D did run, the
 * matrices are already this and the push/pop pair is a no-op.
 */
typedef void (*fn_int)(int);
typedef void (*fn_void)(void);
typedef void (*fn_orthof)(float, float, float, float, float, float);
typedef void (*fn_getiv)(unsigned, int *);

static struct {
  fn_getiv getiv;
  fn_int matrixmode, push, pop;
  fn_void loadidentity;
  fn_orthof orthof;
} s_gl2d;
static int s_gl2d_ready;

#define GL_MATRIX_MODE 0x0BA0u
#define GL_PROJECTION 0x1701u
#define GL_MODELVIEW 0x1700u

static int ui2d_gl_ready(void) __attribute__((unused));
static int ui2d_gl_ready(void) {
  if (s_gl2d_ready)
    return 1;
  s_gl2d.getiv = (fn_getiv)dcr_gl_lookup("glGetIntegerv");
  s_gl2d.matrixmode = (fn_int)dcr_gl_lookup("glMatrixMode");
  s_gl2d.push = (fn_int)dcr_gl_lookup("glPushMatrix");
  s_gl2d.pop = (fn_int)dcr_gl_lookup("glPopMatrix");
  s_gl2d.loadidentity = (fn_void)dcr_gl_lookup("glLoadIdentity");
  s_gl2d.orthof = (fn_orthof)dcr_gl_lookup("glOrthof");
  s_gl2d_ready = s_gl2d.getiv && s_gl2d.matrixmode && s_gl2d.push && s_gl2d.pop &&
                 s_gl2d.loadidentity && s_gl2d.orthof;
  if (!s_gl2d_ready)
    debugPrintf("[2d] the 2D projection cannot be supplied: a GL entry point is missing\n");
  return s_gl2d_ready;
}

static int s_ui2d_proj_installs;

static void ui2d_projection_begin(int *saved_mode) __attribute__((unused));
static void ui2d_projection_begin(int *saved_mode) {
  *saved_mode = GL_MODELVIEW;
  s_gl2d.getiv(GL_MATRIX_MODE, saved_mode);
  s_gl2d.matrixmode(GL_PROJECTION);
  s_gl2d.push(GL_PROJECTION);
  s_gl2d.loadidentity();
  s_gl2d.orthof(0.0f, (float)g_schp_screen_w, (float)g_schp_screen_h, 0.0f, -1.0f, 1.0f);
  s_gl2d.matrixmode(GL_MODELVIEW);
  s_gl2d.push(GL_MODELVIEW);
  s_gl2d.loadidentity();
  if (s_ui2d_proj_installs < 4) {
    s_ui2d_proj_installs++;
    debugPrintf("[2d] supplied the 2D projection: ortho(0,%d,%d,0,-1,1) + identity modelview\n",
                g_schp_screen_w, g_schp_screen_h);
  }
}

static void ui2d_projection_end(int saved_mode) __attribute__((unused));
static void ui2d_projection_end(int saved_mode) {
  s_gl2d.pop(GL_MODELVIEW);
  s_gl2d.matrixmode(GL_PROJECTION);
  s_gl2d.pop(GL_PROJECTION);
  s_gl2d.matrixmode(saved_mode);
}

/* CCommonGLDriver::draw2DImage: every 2D image the engine submits ends here.
 * This is also the first place the driver object is seen (self *is* the
 * CCommonGLDriver), so the 2D segment manager takes its `this` from here. */
static void hk_draw2dimage(void *self, void *tex, void *pos, void *src, void *clip, unsigned color,
                           unsigned alpha) {
  if (s_n_draw2dimage < 8)
    debugPrintf("[2d] driver draw2DImage #%u tex %p colour %#x alpha %u (driver %p)\n",
                s_n_draw2dimage + 1, tex, color, alpha, self);
  s_n_draw2dimage++;
  s_driver = self;
  ui2d_begin_if_needed("draw2DImage");
  if (s_draw2dimage)
    s_draw2dimage(self, tex, pos, src, clip, color, alpha);
}

/* Menu3DItemManager::DrawItems2D, called from State_MainMenu's mode-3 pass.
 * Reached by a direct bl, so there is no slot to swap: the function is
 * replaced. It draws nothing in this build, which is the point of measuring
 * it. */
void schp_ui2d_drawitems2d(void) {
  if (s_n_drawitems2d < 8)
    debugPrintf("[2d] DrawItems2D entered (the engine's 2D menu-item pass)\n");
  s_n_drawitems2d++;
}

/* The 20-byte Thumb stub written over DrawItems2D:
 *   push.w {r0-r5,r12,lr}     save the arguments and the link register
 *   ldr    r3,[pc,#8]         -> the literal at +0x10
 *   blx    r3                 call schp_ui2d_drawitems2d
 *   pop.w  {r0-r5,r12,pc}     restore them and return to the original caller
 * (+ 2 nops of padding, then the host address.) The guest and the host are
 * both AArch32 AAPCS, so the C function only has to preserve r4-r11, which it
 * does, and it may clobber r0-r3/r12, which are saved here. */
static const uint16_t k_drawitems2d_stub[10] = {
    0xE92D, 0x503F, /* push.w {r0,r1,r2,r3,r4,r5,r12,lr}      */
    0x4B02,         /* ldr    r3,[pc,#8]  -> address + 0x10    */
    0x4798,         /* blx    r3                               */
    0xE8BD, 0x903F, /* pop.w  {r0,r1,r2,r3,r4,r5,r12,pc}       */
    0xBF00, 0xBF00, /* nop; nop                                */
    0x0000,         /* the address, filled in at patch time    */
};

static int patch_drawitems2d(void) {
  uint16_t stub[10];
  for (int i = 0; i < 10; i++)
    stub[i] = k_drawitems2d_stub[i];
  /* The ldr above computes align4(addr+8)+8 = addr+0x10 on a 4-aligned
   * function, so the address goes in the last four bytes. Written as two
   * 16-bit halves: a uint16_t array is not guaranteed 4-aligned. */
  uint32_t hook = (uint32_t)(uintptr_t)&schp_ui2d_drawitems2d;
  stub[8] = (uint16_t)(hook & 0xFFFFu);
  stub[9] = (uint16_t)(hook >> 16);
  uintptr_t at = gva(VA_DRAWITEMS2D);
  if (*(volatile uint16_t *)at != 0xB500 || *(volatile uint16_t *)(at + 2) != 0xB083) {
    debugPrintf("[2d] DrawItems2D: %#x does not start with the expected stub prologue -- "
                "left alone\n",
                (unsigned)at);
    return 0;
  }
  if (so_patch_code((void *)at, stub, sizeof stub) != 0) {
    debugPrintf("[2d] DrawItems2D: the patch did not take\n");
    return 0;
  }
  debugPrintf("[2d] DrawItems2D: %#x -> host logger (%u bytes)\n", (unsigned)at,
              (unsigned)sizeof stub);
  return 1;
}

/* ------------------------------------------------------------------ report */

/* Game::paint runs UpdateState(state,3) once per frame; that is the frame
 * boundary as far as the 2D pass is concerned, so the summary is printed when
 * the next frame's mode-3 dispatch arrives. */
static void frame_summary(void) {
  if (s_frames_done < 8 || s_frames_done == 120 || s_frames_done == 299 || s_frames_done == 699 ||
      s_frames_done == 999 || s_frames_done == 1399 || (s_frames_done % 3600) == 0)
    debugPrintf("[2d] frame %u: begin=%u flush=%u draws=%u font=%u b2d=%u/%u sprite=%u/%u "
                "img=%u states=%u supplied=%u/%u engine2d=%d\n",
                s_frame + 1, s_n_begin, s_n_flush, s_n_drawitems2d, s_n_font, s_n_begin2d,
                s_n_end2d, s_n_sprite, s_n_fontframe, s_n_draw2dimage, s_n_dispatch,
                s_supplied_begins, s_supplied_ends, s_engine_2d);
  /* After a while with nothing at all on the 2D side, say so once: that is the
   * measurement that matters if the UI stays invisible. */
  if (s_frames_done == 120 && !s_n_begin && !s_n_flush && !s_n_drawitems2d && !s_n_font)
    debugPrintf("[2d] 120 frames in: no Graphics2D and no 2D text at all\n");
  s_frames_done++;
  s_frame++;
  s_n_begin = s_n_flush = s_n_drawitems2d = s_n_font = 0;
  s_n_begin2d = s_n_end2d = 0;
  s_n_sprite = s_n_fontframe = s_n_draw2dimage = 0;
  s_n_dispatch = 0;
}

static void hk_dispatch_frames(void *self, int state, int mode) {
  if (mode == 3)
    frame_summary();
  hk_dispatch(self, state, mode);
}

/* ------------------------------------------------------------------- setup */

void schp_ui2d_hooks(so_module *mod) {
  s_mod = mod;
  s_base = (uintptr_t)mod->load_virtbase;
  s_settransform = (void (*)(void *, int, const float *))(uintptr_t)va_thumb(VA_DRIVER_SETTRANSFORM);
  s_gettransform = (const float *(*)(void *, int))(uintptr_t)va_thumb(VA_DRIVER_GETTRANSFORM);

  debugPrintf("[2d] probes: DispatchState slot %#x, DrawItems2D %#x, Graphics2D %#x/%#x/%#x, "
              "CFont::DrawString slot %#x, driver beginScene2D slot %#x, setTransform %#x\n",
              VA_GAME_DISPATCH_SLOT, VA_DRAWITEMS2D, VA_G2D_BEGIN_SLOT, VA_G2D_END_SLOT,
              VA_G2D_FLUSH_SLOT, VA_FONT_DRAWSTRING_SLOT, VA_DRIVER_BEGIN2D_SLOT,
              (unsigned)va_thumb(VA_DRIVER_SETTRANSFORM));

  /* Game vtable vfn0 = DispatchState (its own signature is (void*,int,int)). */
  if (slot_holds(VA_GAME_DISPATCH_SLOT, VA_GAME_DISPATCH)) {
    s_game_dispatch = (void (*)(void *, int, int))(uintptr_t)va_thumb(VA_GAME_DISPATCH);
    *(uint32_t *)gva(VA_GAME_DISPATCH_SLOT) = (uint32_t)(uintptr_t)&hk_dispatch_frames;
    s_patched_dispatch = 1;
    debugPrintf("[2d] Game::DispatchState: slot %#x -> host logger\n", VA_GAME_DISPATCH_SLOT);
  } else {
    debugPrintf("[2d] Game::DispatchState: slot %#x holds %#x, not %#x -- left alone\n",
                VA_GAME_DISPATCH_SLOT, (unsigned)*(uint32_t *)gva(VA_GAME_DISPATCH_SLOT),
                (unsigned)va_thumb(VA_GAME_DISPATCH));
  }

  s_patched_begin = hook_slot(VA_G2D_BEGIN_SLOT, VA_G2D_BEGIN, (void *)&hk_g2d_begin,
                              "Graphics2D::BeginRendering", &s_g2d_begin);
  hook_slot(VA_G2D_END_SLOT, VA_G2D_END, (void *)&hk_g2d_end, "Graphics2D::EndRendering",
            &s_g2d_end);
  s_patched_flush = hook_slot(VA_G2D_FLUSH_SLOT, VA_G2D_FLUSH, (void *)&hk_g2d_flush,
                              "Graphics2D::Flush", &s_g2d_flush);

  /* CFont::DrawString's vtable slot (0x58 into the address point). */
  {
    uint32_t *p = (uint32_t *)gva(VA_FONT_DRAWSTRING_SLOT);
    if ((*p & ~1u) == va_code(VA_FONT_DRAWSTRING)) {
      s_font_drawstring =
          (void (*)(void *, const void *, unsigned, unsigned, unsigned, unsigned, unsigned,
                    unsigned, unsigned, unsigned, unsigned))(uintptr_t)va_thumb(VA_FONT_DRAWSTRING);
      *p = (uint32_t)(uintptr_t)&hk_font_drawstring;
      s_patched_font = 1;
      debugPrintf("[2d] CFont::DrawString: slot %#x -> host logger\n", VA_FONT_DRAWSTRING_SLOT);
    } else {
      debugPrintf("[2d] CFont::DrawString: slot %#x holds %#x, not %#x -- left alone\n",
                  VA_FONT_DRAWSTRING_SLOT, (unsigned)*p, (unsigned)va_thumb(VA_FONT_DRAWSTRING));
    }
  }

  /* The driver's 2D bracket, in both live vtables and in the construction one
   * (only the first two are used after construction; patching all of them
   * keeps the answer independent of which subobject the engine calls). */
  s_patched_begin2d = hook_slot(VA_DRIVER_BEGIN2D_SLOT, VA_DRIVER_BEGIN2D, (void *)&hk_begin2d,
                                "driver beginScene2D", &s_begin2d);
  hook_slot(VA_DRIVER_END2D_SLOT, VA_DRIVER_END2D, (void *)&hk_end2d, "driver endScene2D",
            &s_end2d);
  hook_slot(VA_DRIVER_BEGIN2D_SLOT_OES, VA_DRIVER_BEGIN2D, (void *)&hk_begin2d,
            "driver beginScene2D (OES)", NULL);
  hook_slot(VA_DRIVER_END2D_SLOT_OES, VA_DRIVER_END2D, (void *)&hk_end2d, "driver endScene2D (OES)",
            NULL);
  hook_slot(VA_DRIVER_BEGIN2D_SLOT_ZTC, VA_DRIVER_BEGIN2D, (void *)&hk_begin2d,
            "driver beginScene2D (ZTC)", NULL);
  hook_slot(VA_DRIVER_END2D_SLOT_ZTC, VA_DRIVER_END2D, (void *)&hk_end2d, "driver endScene2D (ZTC)",
            NULL);

  s_patched_drawitems2d = patch_drawitems2d();

  /* The engine's own 2D submitter (CSprite::PaintFrame) and the driver's 2D
   * image entry (draw2DImage). Both are virtual-only, so their slots are the
   * only handles; both forward their arguments untouched. */
  {
    uint32_t *p = (uint32_t *)gva(VA_SPRITE_PAINTFRAME_SLOT);
    if ((*p & ~1u) == va_code(VA_SPRITE_PAINTFRAME)) {
      s_paint_frame = (void (*)(void *, int, unsigned, unsigned, unsigned, unsigned, unsigned,
                                unsigned))(uintptr_t)va_thumb(VA_SPRITE_PAINTFRAME);
      *p = (uint32_t)(uintptr_t)&hk_sprite_frame;
      debugPrintf("[2d] CSprite::PaintFrame: slot %#x -> host logger\n",
                  VA_SPRITE_PAINTFRAME_SLOT);
    } else {
      debugPrintf("[2d] CSprite::PaintFrame: slot %#x holds %#x, not %#x -- left alone\n",
                  VA_SPRITE_PAINTFRAME_SLOT, (unsigned)*p,
                  (unsigned)va_thumb(VA_SPRITE_PAINTFRAME));
    }
    p = (uint32_t *)gva(VA_FONT_PAINTFRAME_SLOT);
    if ((*p & ~1u) == va_code(VA_SPRITE_PAINTFRAME)) {
      s_font_paint_frame = (void (*)(void *, int, unsigned, unsigned, unsigned, unsigned, unsigned,
                                     unsigned))(uintptr_t)va_thumb(VA_SPRITE_PAINTFRAME);
      *p = (uint32_t)(uintptr_t)&hk_font_frame;
      debugPrintf("[2d] CFont(sprite)::PaintFrame: slot %#x -> host logger\n",
                  VA_FONT_PAINTFRAME_SLOT);
    } else {
      debugPrintf("[2d] CFont(sprite)::PaintFrame: slot %#x holds %#x -- left alone\n",
                  VA_FONT_PAINTFRAME_SLOT, (unsigned)*p);
    }
  }
  {
    static const uint32_t slots[3] = {VA_DRAW2DIMAGE_SLOT, VA_DRAW2DIMAGE_SLOT_GL,
                                      VA_DRAW2DIMAGE_SLOT_ZTC};
    for (int i = 0; i < 3; i++) {
      uint32_t *p = (uint32_t *)gva(slots[i]);
      if ((*p & ~1u) != va_code(VA_DRAW2DIMAGE)) {
        debugPrintf("[2d] draw2DImage: slot %#x holds %#x, not %#x -- left alone\n", (unsigned)slots[i],
                    (unsigned)*p, (unsigned)va_thumb(VA_DRAW2DIMAGE));
        continue;
      }
      if (!s_draw2dimage)
        s_draw2dimage = (void (*)(void *, void *, void *, void *, void *, unsigned, unsigned))(
            uintptr_t)va_thumb(VA_DRAW2DIMAGE);
      *p = (uint32_t)(uintptr_t)&hk_draw2dimage;
      debugPrintf("[2d] draw2DImage: slot %#x -> host logger\n", (unsigned)slots[i]);
    }
  }

  debugPrintf("[2d] patched: dispatch=%d begin=%d flush=%d font=%d begin2d=%d drawitems2d=%d\n",
              s_patched_dispatch, s_patched_begin, s_patched_flush, s_patched_font,
              s_patched_begin2d, s_patched_drawitems2d);
}
