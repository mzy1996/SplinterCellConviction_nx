/* schp_input.c -- the controller and the touch panel, fed to the engine the
 * way the game's Java activity fed it.
 *
 * The game is played entirely on its own on-screen HUD, so every Switch
 * button is a synthetic touch (or a key) at the HUD control it stands for.
 * The Java activity forwarded touches with
 *
 *   GameGLSurfaceView.nativeOnTouch(source, type, x, 540 - y, pointerId)
 *
 * where type is 0 = press, 1 = release, 2 = drag (see docs/RE_NOTES.md, read
 * out of SCHP.onTouchEvent). The engine takes those in *its own* pixels, so
 * everything here is expressed against the reference screen the HUD was
 * measured in (854x480, the Xperia Play's) and converted to whatever the
 * engine was actually told at run time: change [display] engine_width/height
 * to 960x540 or 1280x720 and the controls still land on the same widgets.
 * The same goes the other way for the panel's own touches, which arrive in
 * window pixels and are scaled to the engine's space.
 *
 * Keys go through SCHP.nativeOnKeyDown/Up(keyCode, scanCode); the D-pad codes
 * are the ones the engine compares against.
 * MIT.
 */
#include <stdio.h>
#include <string.h>

#include <switch.h>

#include "rt_applet.h"
#include "rt_pad.h"
#include "rt_settings.h"
#include "rt_window.h"
#include "schp.h"
#include "util.h"


/* ---------------------------------------------------------- the HUD's space
 * The [controls] coordinates in config.ini are pixels of the reference screen
 * the layout was drawn for -- the Xperia Play's 854x480. The engine is told
 * whatever [display] engine_width/height says (854x480 by default), and every
 * coordinate goes through these before it is sent, so the controls follow the
 * size and stay on their widgets. At 854x480 they are the identity. */
#define HUD_REF_W SCHP_REF_W
#define HUD_REF_H SCHP_REF_H

static int hud_x(int x) {
  return g_schp_screen_w > 0 ? x * g_schp_screen_w / HUD_REF_W : x;
}
static int hud_y(int y) {
  return g_schp_screen_h > 0 ? y * g_schp_screen_h / HUD_REF_H : y;
}
/* A radius or a distance: the vertical ratio (a 16:9 space scales both axes
 * by the same factor, so either would do). */
static int hud_d(int d) {
  return g_schp_screen_h > 0 ? d * g_schp_screen_h / HUD_REF_H : d;
}

typedef void (*fn_touch)(void *, void *, int, int, int, int);
typedef void (*fn_key)(void *, void *, int, int);

static fn_touch s_on_touch;
static fn_key s_on_key_down, s_on_key_up;

static PadState s_pad;
static int s_ready;
static int s_touch_ready;
static u64 s_prev;

/* ------------------------------------------------------------ synthetic touches
 * A finger here is a pointer id the engine has seen pressed and not yet
 * released. The id is the finger's own slot, i.e. the 0-based pointer id
 * Android's MotionEvent would have carried and the Java layer passed straight
 * through, because the engine treats 0 and 1 specially: TouchScreenWin32::
 * OnEvent (0x3b95b0) keeps two statics, isDown0 and isDown1, that it sets only
 * from [event+4] == 0 (0x3b96ea) and == 1 (0x3b96f4), and its EMIE_MOUSE_MOVED
 * arm discards the event outright when neither is set (0x3b964e). Handing out
 * ids from 1 up instead -- which is what the port used to do -- put every
 * synthetic *stick drag* outside that pair, so the engine saw the press and
 * threw the movement away. Slot 8 is the highest the button table below uses,
 * well inside the 20-entry pad table the id indexes.
 * The array is ten entries for those nine slots. */
#define FINGER_MAX 10
static struct {
  int down, id, x, y;
} s_finger[FINGER_MAX];

#define FINGER_STICK 1
#define FINGER_LOOK 2

/* The height the Y is flipped against: the engine's own by default. The
 * Java layer used a hard-coded 540, which is what [controls] touch_height
 * switches to if the engine turns out to read its events in that space. */
static int touch_flip_h(void) {
  return g_schp_cfg.touch_height > 0 ? g_schp_cfg.touch_height : g_schp_screen_h;
}

/* The engine's appOnTouch() builds an Irrlicht mouse event from its action
 * argument *the other way round*: 0 lands in EMIE_LMOUSE_LEFT_UP and 1 in
 * EMIE_LMOUSE_PRESSED_DOWN (see appOnTouch in the disassembly). A UI that
 * clicks on a matched down/up pair never sees one if the port passes the
 * natural order, which is exactly why the menus ignored every touch on the
 * first hardware run: our press was delivered as the button *up*. The port
 * keeps its own convention (0 press, 1 release, 2 drag) and swaps here.
 * The universal build's appOnTouch (0x2cc014) maps them the same way round --
 * 0 -> 3 (LEFT_UP) at 0x2cc028, 1 -> 0 (PRESSED_DOWN) at 0x2cc054, 2 -> 6
 * (MOUSE_MOVED) at 0x2cc04a, all into [sp+20] -- so this swap stays as it is;
 * inverting it for 3.0.4 would put the button up where it belongs. */
static int engine_action(int type) {
  if (type == 0)
    return 1; /* press   -> EMIE_LMOUSE_PRESSED_DOWN */
  if (type == 1)
    return 0; /* release -> EMIE_LMOUSE_LEFT_UP */
  return 2;   /* drag    -> EMIE_MOUSE_MOVED */
}

static void touch_send(int id, int type, int x, int y) {
  static unsigned logged;
  if (!s_on_touch || !g_schp_engine_ready)
    return;
  if (x < 0)
    x = 0;
  if (y < 0)
    y = 0;
  if (x >= g_schp_screen_w)
    x = g_schp_screen_w - 1;
  if (y >= g_schp_screen_h)
    y = g_schp_screen_h - 1;
  /* The engine's y arrives pre-flipped by the Java layer (540 - y). */
  if (g_schp_cfg.log_touch && logged < 400) {
    logged++;
    debugPrintf("[touch] %s id %d at (%d,%d) -> (%d,%d)%s engine %dx%d\n",
                type == 0 ? "press" : (type == 1 ? "release" : "drag"), id, x, y, x,
                g_schp_cfg.touch_flip ? touch_flip_h() - y : y,
                g_schp_cfg.touch_flip ? " (flipped)" : "", g_schp_screen_w, g_schp_screen_h);
  }
  /* GameGLSurfaceView.nativeOnTouch(IIII)V in the universal build: the
   * leading "source" argument the Xperia Play build had is gone, so the four
   * ints are (action, x, y, pointerId). Passing the old five made the engine
   * read 0x100008 as the action and drop every touch. */
  s_on_touch(g_jni_env, g_schp_cls_view, engine_action(type), x,
             g_schp_cfg.touch_flip ? touch_flip_h() - y : y, id);
}

static void finger_down(int slot, int x, int y) {
  if (slot < 0 || slot >= FINGER_MAX || s_finger[slot].down)
    return;
  s_finger[slot].down = 1;
  s_finger[slot].id = slot;
  s_finger[slot].x = x;
  s_finger[slot].y = y;
  /* A mouse-style UI tracks the cursor from move events and clicks where the
   * cursor last was, so the point is announced before the press. */
  touch_send(s_finger[slot].id, 2, x, y);
  touch_send(s_finger[slot].id, 0, x, y);
}

static void finger_move(int slot, int x, int y) {
  if (slot < 0 || slot >= FINGER_MAX || !s_finger[slot].down)
    return;
  if (x == s_finger[slot].x && y == s_finger[slot].y)
    return;
  s_finger[slot].x = x;
  s_finger[slot].y = y;
  touch_send(s_finger[slot].id, 2, x, y);
}

static void finger_up(int slot) {
  if (slot < 0 || slot >= FINGER_MAX || !s_finger[slot].down)
    return;
  s_finger[slot].down = 0;
  touch_send(s_finger[slot].id, 1, s_finger[slot].x, s_finger[slot].y);
}

/* A tap: press and release at the same point. The engine reads its HUD on the
 * frame after the press, so a tap that is released in the same frame is still
 * seen -- but a held button is a press until the button comes up. */
static void tap(int x, int y) {
  finger_down(FINGER_STICK + 4, x, y);
  finger_up(FINGER_STICK + 4);
}

static void key_send(int code, int down) {
  if (!g_schp_engine_ready)
    return;
  if (down && s_on_key_down)
    s_on_key_down(g_jni_env, g_schp_cls_schp, code, code);
  if (!down && s_on_key_up)
    s_on_key_up(g_jni_env, g_schp_cls_schp, code, code);
}

/* --------------------------------------------------------------- the panel */
/* The panel's touches are in window pixels; the engine's space is 854x480. */
static void panel_touches(void) {
  if (!g_schp_cfg.touch || !s_touch_ready)
    return;
  HidTouchScreenState ts;
  memset(&ts, 0, sizeof ts);
  if (!hidGetTouchScreenStates(&ts, 1) || ts.count <= 0) {
    /* Everything released. */
    for (int i = 0; i < 8; i++)
      finger_up(i);
    return;
  }
  int w = 1280, h = 720;
  dcr_window_size(&w, &h); /* the panel is in window pixels, the engine is not */
  for (u32 i = 0; i < ts.count && i < 8; i++) {
    const int x = (int)((long)ts.touches[i].x * g_schp_screen_w / (w > 0 ? w : 1280));
    const int y = (int)((long)ts.touches[i].y * g_schp_screen_h / (h > 0 ? h : 720));
    finger_down(i, x, y);
    finger_move(i, x, y);
  }
  /* The fingers that lifted this frame. */
  for (u32 i = ts.count; i < 8; i++)
    finger_up((int)i);
}

/* ------------------------------------------------------------- the buttons */
void schp_input_init(void) {
  rt_pad_setup(1, 1);
  padInitializeWithMask(&s_pad, BITL(HidNpadIdType_Handheld) | BITL(HidNpadIdType_No1) |
                                    BITL(HidNpadIdType_No2) | BITL(HidNpadIdType_No3) |
                                    BITL(HidNpadIdType_No4));
  s_ready = 1;
  hidInitializeTouchScreen();
  s_touch_ready = 1;

  char sym[192];
  snprintf(sym, sizeof sym, "%s%s", SCHP_PFX, "GameGLSurfaceView_nativeOnTouch");
  s_on_touch = (fn_touch)so_try_find_addr_rx(&g_schp_mod, sym);
  snprintf(sym, sizeof sym, "%s%s", SCHP_PFX, "SCHP_nativeOnKeyDown");
  s_on_key_down = (fn_key)so_try_find_addr_rx(&g_schp_mod, sym);
  snprintf(sym, sizeof sym, "%s%s", SCHP_PFX, "SCHP_nativeOnKeyUp");
  s_on_key_up = (fn_key)so_try_find_addr_rx(&g_schp_mod, sym);
  debugPrintf("[input] touch %p, key down %p, key up %p\n", (void *)s_on_touch,
              (void *)s_on_key_down, (void *)s_on_key_up);
}

static void axis_to_stick(float lx, float ly) {
  /* Dead zone, then a point on the stick's disc. */
  const float dz = g_schp_cfg.deadzone;
  const float mag = (lx < 0 ? -lx : lx) > (ly < 0 ? -ly : ly) ? (lx < 0 ? -lx : lx)
                                                              : (ly < 0 ? -ly : ly);
  if (mag < dz) {
    finger_up(FINGER_STICK);
    return;
  }
  /* The engine's stick reads a finger *held* at a deflection, not a drag:
   * press once and move it while the stick is pushed. */
  const int r = hud_d(g_schp_cfg.stick_r);
  const int cx = hud_x(g_schp_cfg.stick_x), cy = hud_y(g_schp_cfg.stick_y);
  const int x = cx + (int)(lx * (float)r);
  const int y = cy - (int)(ly * (float)r);
  if (!s_finger[FINGER_STICK].down)
    finger_down(FINGER_STICK, cx, cy);
  finger_move(FINGER_STICK, x, y);
}

static void look_stick(float rx, float ry) {
  const float dz = g_schp_cfg.deadzone;
  const float mag = (rx < 0 ? -rx : rx) > (ry < 0 ? -ry : ry) ? (rx < 0 ? -rx : rx)
                                                              : (ry < 0 ? -ry : ry);
  if (mag < dz) {
    finger_up(FINGER_LOOK);
    return;
  }
  /* The camera is turned by dragging across empty screen, so the finger is
   * placed, dragged for a while, then lifted and replaced: a swipe. */
  const int cx = hud_x(g_schp_cfg.camera_x), cy = hud_y(g_schp_cfg.camera_y);
  const int r = hud_d(g_schp_cfg.camera_r);
  const int step = (int)(g_schp_cfg.look_sensitivity *
                         (float)hud_d(s_finger[FINGER_LOOK].down ? 26 : 4));
  int x = s_finger[FINGER_LOOK].x + (int)(rx * (float)step);
  int y = s_finger[FINGER_LOOK].y + (int)((g_schp_cfg.invert_y ? ry : -ry) * (float)step);
  if (!s_finger[FINGER_LOOK].down) {
    s_finger[FINGER_LOOK].x = cx;
    s_finger[FINGER_LOOK].y = cy;
    finger_down(FINGER_LOOK, cx, cy);
    return;
  }
  if (x < cx - r || x > cx + r || y < cy - r || y > cy + r) {
    /* Out of the drag's reach: lift and start again from the centre, which is
     * what a finger does when it runs out of screen. */
    finger_up(FINGER_LOOK);
    finger_down(FINGER_LOOK, cx, cy);
    return;
  }
  finger_move(FINGER_LOOK, x, y);
}

void schp_input_poll(void) {
  if (!s_ready)
    return;
  padUpdate(&s_pad);
  const u64 held = padGetButtons(&s_pad);
  const u64 pressed = held & ~s_prev;
  const u64 released = ~held & s_prev;
  s_prev = held;

  float sticks[4] = {0, 0, 0, 0};
  rt_pad_read(&s_pad, sticks);

  /* Panel touches first: a finger on the glass is the player's own. */
  panel_touches();
  if (s_touch_ready && g_schp_cfg.touch) {
    HidTouchScreenState ts;
    memset(&ts, 0, sizeof ts);
    if (hidGetTouchScreenStates(&ts, 1) && ts.count > 0) {
      /* The panel is in use: leave the sticks alone so two inputs do not
       * fight over the same HUD control. */
      return;
    }
  }

  axis_to_stick(sticks[0], sticks[1]);
  look_stick(sticks[2], sticks[3]);

  /* The pad's buttons: each is a touch at its HUD control (a hold is a press
   * for as long as it is held). */
  static const struct {
    u64 mask;
    int x, y;
  } k_buttons[] = {
      {HidNpadButton_ZR, 0, 0}, /* filled in below from the config */
      {HidNpadButton_ZL, 0, 0},
      {HidNpadButton_B, 0, 0},
      {HidNpadButton_A, 0, 0},
      {HidNpadButton_X, 0, 0},
      {HidNpadButton_Y, 0, 0},
  };
  const int bx[6] = {hud_x(g_schp_cfg.fire_x),   hud_x(g_schp_cfg.aim_x),
                     hud_x(g_schp_cfg.crouch_x), hud_x(g_schp_cfg.action_x),
                     hud_x(g_schp_cfg.jump_x),   hud_x(g_schp_cfg.reload_x)};
  const int by[6] = {hud_y(g_schp_cfg.fire_y),   hud_y(g_schp_cfg.aim_y),
                     hud_y(g_schp_cfg.crouch_y), hud_y(g_schp_cfg.action_y),
                     hud_y(g_schp_cfg.jump_y),   hud_y(g_schp_cfg.reload_y)};
  /* A and X also send a "confirm" key code. The on-screen HUD is touch, but
   * the menus of this engine generation can be key-driven (the Xperia Play had
   * a D-pad and buttons, and Game::keyPressed only takes the D-pad specially --
   * every other code lands in Game+0x2a8 for the state machine to read). Which
   * code the menu wants is not visible from outside, so the two usual ones go
   * out with the touch: A = DPAD_CENTER (23), X = ENTER (66). Harmless if the
   * menu is touch-driven. */
  static const int k_btn_keys[6] = {0, 0, 0, 23, 66, 0};
  for (unsigned i = 0; i < 6; i++) {
    const int slot = 3 + (int)i;
    if (pressed & k_buttons[i].mask) {
      finger_down(slot, bx[i], by[i]);
      if (k_btn_keys[i])
        key_send(k_btn_keys[i], 1);
    }
    if (released & k_buttons[i].mask) {
      finger_up(slot);
      if (k_btn_keys[i])
        key_send(k_btn_keys[i], 0);
    }
  }

  /* The D-pad, BACK and MENU are key codes: the engine's key path, the same
   * ones the Java onKeyDown forwarded. */
  static const struct {
    u64 mask;
    int code;
  } k_keys[] = {
      {HidNpadButton_Up, 19},    {HidNpadButton_Down, 20}, {HidNpadButton_Left, 21},
      {HidNpadButton_Right, 22}, {HidNpadButton_Minus, 4}, {HidNpadButton_Plus, 82},
      {HidNpadButton_L, 102},    {HidNpadButton_R, 103},
  };
  for (unsigned i = 0; i < sizeof k_keys / sizeof k_keys[0]; i++) {
    if (pressed & k_keys[i].mask)
      key_send(k_keys[i].code, 1);
    if (released & k_keys[i].mask)
      key_send(k_keys[i].code, 0);
  }

  /* + also taps the HUD's pause button, where the game has one. */
  if (pressed & HidNpadButton_Plus)
    tap(hud_x(g_schp_cfg.pause_x), hud_y(g_schp_cfg.pause_y));
}

void schp_input_shutdown(void) {
  for (int i = 0; i < FINGER_MAX; i++)
    finger_up(i);
  s_ready = 0;
}
