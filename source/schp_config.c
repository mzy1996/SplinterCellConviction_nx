/* schp_config.c -- config.ini for the Splinter Cell Conviction port. MIT. */
#include <stdio.h>
#include <string.h>

#include <switch.h>

#include "rt_cfg.h"
#include "rt_settings.h"
#include "schp.h"
#include "util.h"

SchpConfig g_schp_cfg = {
    .fps60 = 1,
    .engine_w = SCHP_ENGINE_W,
    .engine_h = SCHP_ENGINE_H,
    .language = 0,
    .device_profile = SCHP_DEVICE_PROFILE,
    .swap_interval = 1,
    .log_jni = 0,
    .touch = 1,
    .skip_intro = 0,
    .touch_flip = 0,
    .touch_height = 0,
    .log_touch = 1,
    .show_buttons = 0,
    .audio_master = 2.0f,
    .look_sensitivity = 1.0f,
    .invert_y = 0,
    .deadzone = 0.18f,
    /* The on-screen HUD. The engine draws it itself at 854x480; these are a
     * first guess from the layout this engine family uses (a stick bottom
     * left, the action cluster bottom right, the weapon widget top right),
     * and every one of them is movable from config.ini without a rebuild. */
    .stick_x = 98,
    .stick_y = 330,
    .stick_r = 39,
    .camera_x = 380,
    .camera_y = 213,
    .camera_r = 133,
    .fire_x = 660,
    .fire_y = 338,
    .aim_x = 711,
    .aim_y = 267,
    .crouch_x = 622,
    .crouch_y = 382,
    .action_x = 702,
    .action_y = 382,
    .jump_x = 569,
    .jump_y = 391,
    .reload_x = 707,
    .reload_y = 21,
    .pause_x = 27,
    .pause_y = 21,
};

static int s_fps = 60;
static int s_language = 8; /* 0 auto, 1 en ... 8 ch */
static int s_profile = SCHP_DEVICE_PROFILE;

static const CfgOpt k_opts[] = {
    CFG_ROW_RESOLUTION("auto", CFG_HELP_RESOLUTION),
    {"display", "fps", "60", "Frame rate: 60 or 30.", CFG_INT, "60,30", &s_fps, 0, 0, 0, 0},
    {"display", "engine_width", "960",
     "Width the engine renders at. This build computes its 3D projection\n"
     "# from the surface itself -- it calls glViewport with the window size\n"
     "# whatever it is told here -- so this has to match the window, or the\n"
     "# picture is scaled wrongly. 854x480 and 960x540 only suit a surface of\n"
     "# that size.",
     CFG_INT, "854,960,1280", &g_schp_cfg.engine_w, 0, 0, 0, 0},
    {"display", "engine_height", "540",
     "Height the engine renders at; the window's, see engine_width.",
     CFG_INT, "480,540,720", &g_schp_cfg.engine_h, 0, 0, 0, 0},
    {"display", "swap_interval", "1", "0 presents immediately, 1 waits for vblank.",
     CFG_INT, "0,1", &g_schp_cfg.swap_interval, 0, 0, 0, 0},
        {"game", "language", "ch",
     "ch (Simplified Chinese) by default, because this data set ships it and it\n"
     "# is what a Chinese player wants first. The engine's own index is\n"
     "# 0 en, 1 fr, 2 de, 3 es, 4 it, 5 jp, 6 kr, 7 ch (CStrings::InitStringPack\n"
     "# switches on exactly those, from the fifth argument of\n"
     "# GameRenderer.nativeInit); auto follows the console, and any of en, fr,\n"
     "# de, es, it, jp, kr, ch can be forced here.",
     CFG_CHOICE, "auto,en,fr,de,es,it,jp,kr,ch", &s_language, 0, 0, 0, 0},
    {"game", "device_profile", "14",
     "What GameRenderer.isMotoPhone() answers. 14 is the Sony Ericsson R800\n"
     "# (Xperia Play), the phone this data set was built for; -1 is an unknown\n"
     "# device, 2-12 the Adreno/Galaxy/Motorola classes the engine has profiles\n"
     "# for. It selects the engine's quality and skin set, so it is a switch to\n"
     "# try if a picture comes out wrong.",
     CFG_INT, NULL, &s_profile, -1, 14, 0, 0},
    {"video", "skip_intro", "false",
     "Skip the port's Intro.mjpeg and go straight to the engine (which then\n"
     "# plays its own logo sequence).",
     CFG_BOOL, NULL, &g_schp_cfg.skip_intro, 0, 0, 0, 0},
    {"controls", "touch_flip", "false",
     "Flip the touch Y before it is sent (height - y). The Java layer on the\n"
     "# phone did that against a hard-coded 540; the engine's own menu is\n"
     "# hit-tested from the top left, so this is off by default. Turn it on if\n"
     "# every tap lands mirrored.",
     CFG_BOOL, NULL, &g_schp_cfg.touch_flip, 0, 0, 0, 0},
    {"controls", "touch_height", "0",
     "The height the touch Y is flipped against: 0 uses the engine's own (480).\n"
     "# The Java layer flipped against a hard-coded 540, so 540 is the other\n"
     "# candidate if taps land at the wrong height.",
     CFG_INT, "0,480,540", &g_schp_cfg.touch_height, 0, 0, 0, 0},
    {"game", "touch", "true",
     "Pass the touch panel's own touches to the game (the on-screen menus).",
     CFG_BOOL, NULL, &g_schp_cfg.touch, 0, 0, 0, 0},

    /* ------------------------------------------------------------ controls
     * The game is played on its own on-screen HUD, and every Switch button is
     * a touch at the HUD control it stands for, in the engine's 854x480
     * pixels. If a control sits a few pixels off on screen, correct it here. */
    {"controls", "look_sensitivity", "1.00", "Camera speed for the right stick (0.25 to 4.00).",
     CFG_FLOAT, NULL, &g_schp_cfg.look_sensitivity, 0.25f, 4.0f, 0, 0},
    {"controls", "invert_y", "false", "Invert the right stick's up/down axis.", CFG_BOOL, NULL,
     &g_schp_cfg.invert_y, 0, 0, 0, 0},
    {"controls", "deadzone", "0.18", "Stick dead zone, 0.00 to 0.50.", CFG_FLOAT, NULL,
     &g_schp_cfg.deadzone, 0.0f, 0.5f, 0, 0},

    {"controls", "stick_x", "98", "Movement stick centre, x.", CFG_INT, NULL,
     &g_schp_cfg.stick_x, 0, 854, 0, 0},
    {"controls", "stick_y", "330", "Movement stick centre, y.", CFG_INT, NULL,
     &g_schp_cfg.stick_y, 0, 480, 0, 0},
    {"controls", "stick_r", "39",
     "How far a full deflection moves the touch from the base, in engine pixels.",
     CFG_INT, NULL, &g_schp_cfg.stick_r, 0, 200, 0, 0},
    {"controls", "camera_x", "380", "Camera drag centre, x.", CFG_INT, NULL,
     &g_schp_cfg.camera_x, 0, 854, 0, 0},
    {"controls", "camera_y", "213", "Camera drag centre, y.", CFG_INT, NULL,
     &g_schp_cfg.camera_y, 0, 480, 0, 0},
    {"controls", "camera_r", "133", "How far the camera drag may travel before it wraps.",
     CFG_INT, NULL, &g_schp_cfg.camera_r, 0, 400, 0, 0},

    {"controls", "fire_x", "660", "ZR: fire, x.", CFG_INT, NULL, &g_schp_cfg.fire_x, 0, 854, 0, 0},
    {"controls", "fire_y", "338", "ZR: fire, y.", CFG_INT, NULL, &g_schp_cfg.fire_y, 0, 480, 0, 0},
    {"controls", "aim_x", "711", "ZL: aim, x.", CFG_INT, NULL, &g_schp_cfg.aim_x, 0, 854, 0, 0},
    {"controls", "aim_y", "267", "ZL: aim, y.", CFG_INT, NULL, &g_schp_cfg.aim_y, 0, 480, 0, 0},
    {"controls", "crouch_x", "622", "B: crouch / take cover, x.", CFG_INT, NULL,
     &g_schp_cfg.crouch_x, 0, 854, 0, 0},
    {"controls", "crouch_y", "382", "B: crouch / take cover, y.", CFG_INT, NULL,
     &g_schp_cfg.crouch_y, 0, 480, 0, 0},
    {"controls", "action_x", "702", "A: contextual action / interact, x.", CFG_INT, NULL,
     &g_schp_cfg.action_x, 0, 854, 0, 0},
    {"controls", "action_y", "382", "A: contextual action / interact, y.", CFG_INT, NULL,
     &g_schp_cfg.action_y, 0, 480, 0, 0},
    {"controls", "jump_x", "569", "X: jump / climb, x.", CFG_INT, NULL, &g_schp_cfg.jump_x, 0, 854,
     0, 0},
    {"controls", "jump_y", "391", "X: jump / climb, y.", CFG_INT, NULL, &g_schp_cfg.jump_y, 0, 480,
     0, 0},
    {"controls", "reload_x", "707", "Y: reload (the weapon widget), x.", CFG_INT, NULL,
     &g_schp_cfg.reload_x, 0, 854, 0, 0},
    {"controls", "reload_y", "21", "Y: reload, y.", CFG_INT, NULL, &g_schp_cfg.reload_y, 0, 480, 0,
     0},
    {"controls", "pause_x", "27", "+: the pause button, x.", CFG_INT, NULL, &g_schp_cfg.pause_x, 0,
     854, 0, 0},
    {"controls", "pause_y", "21", "+: the pause button, y.", CFG_INT, NULL, &g_schp_cfg.pause_y, 0,
     480, 0, 0},

    /* The Java layer's own mix is quiet: playSoundBig's volume collapses to
     * 0.1 (0.8 when it is above 512), times the group volume. This lifts the
     * whole mix without touching the game's relative levels. */
    {"audio", "master", "2.00",
     "Master gain for the whole mix (1.00 = the phone's own level).",
     CFG_FLOAT, NULL, &g_schp_cfg.audio_master, 0.0f, 8.0f, 0, 0},

    CFG_ROW_BOOST(CFG_HELP_BOOST, NULL),
    CFG_ROW_GL_SELFTEST(NULL),
    CFG_ROW_BOOT_LOG(CFG_HELP_BOOT_LOG, NULL),
    CFG_ROW_LOG_JNI(CFG_HELP_LOG_JNI, &g_schp_cfg.log_jni),
    {"debug", "log_touch", "true",
     "Log every touch sent to the engine (its type, the point and the pointer\n"
     "# id). A diagnosis switch for a HUD that does not respond.",
     CFG_BOOL, NULL, &g_schp_cfg.log_touch, 0, 0, 0, 0},
    {"debug", "show_buttons", "false",
     "Draw a cross where every synthetic touch lands (calibrating the HUD\n"
     "# without a rebuild).", CFG_BOOL, NULL, &g_schp_cfg.show_buttons, 0, 0, 0, 0},
};

/* The engine's language index: 0 en, 1 fr, 2 de, 3 es, 4 it, 5 jp, 6 kr, 7 ch
 * -- the order SCHP.GetDeviceLanguage() answers in, extended with the two
 * extra text sets the strings pack carries. */
static int console_language(void) {
  u64 code = 0;
  if (R_FAILED(appletGetDesiredLanguage(&code)))
    return 0;
  switch ((SetLanguage)code) {
  case SetLanguage_FR:
  case SetLanguage_FRCA: return 1;
  case SetLanguage_DE: return 2;
  case SetLanguage_ES:
  case SetLanguage_ES419: return 3;
  case SetLanguage_IT: return 4;
  case SetLanguage_JA: return 5;
  case SetLanguage_KO: return 6;
  case SetLanguage_ZHCN:
  case SetLanguage_ZHTW:
  case SetLanguage_ZHHANS:
  case SetLanguage_ZHHANT: return 7;
  default: return 0;
  }
}

static void apply(void) {
  g_schp_cfg.fps60 = s_fps >= 60;
  g_schp_cfg.language = s_language > 0 ? s_language - 1 : console_language();
  g_schp_cfg.device_profile = s_profile;
  g_schp_cfg.log_jni = rt_config()->log_jni;
  schp_audio_set_master(g_schp_cfg.audio_master);
  if (g_schp_cfg.stick_r < 16)
    g_schp_cfg.stick_r = 16;
  if (g_schp_cfg.camera_r < 40)
    g_schp_cfg.camera_r = 40;
  debugPrintf("[cfg] engine %dx%d, %s fps, language %d, device profile %d, swap %d\n",
              g_schp_cfg.engine_w, g_schp_cfg.engine_h, g_schp_cfg.fps60 ? "60" : "30",
              g_schp_cfg.language, g_schp_cfg.device_profile, g_schp_cfg.swap_interval);
  debugPrintf("[cfg] hud: stick %d,%d r%d  camera %d,%d r%d  fire %d,%d  aim %d,%d\n",
              g_schp_cfg.stick_x, g_schp_cfg.stick_y, g_schp_cfg.stick_r, g_schp_cfg.camera_x,
              g_schp_cfg.camera_y, g_schp_cfg.camera_r, g_schp_cfg.fire_x, g_schp_cfg.fire_y,
              g_schp_cfg.aim_x, g_schp_cfg.aim_y);
  debugPrintf("[cfg] hud: crouch %d,%d  action %d,%d  jump %d,%d  reload %d,%d  pause %d,%d\n",
              g_schp_cfg.crouch_x, g_schp_cfg.crouch_y, g_schp_cfg.action_x, g_schp_cfg.action_y,
              g_schp_cfg.jump_x, g_schp_cfg.jump_y, g_schp_cfg.reload_x, g_schp_cfg.reload_y,
              g_schp_cfg.pause_x, g_schp_cfg.pause_y);
}

/* Builds before the universal package told the engine 854x480, which put its
 * menu off screen: those files are moved to the window size here instead of
 * keeping a value the player never chose. */
static const CfgMigrate k_migrate[] = {
    /* 960x540 is the space this engine's own UI layer is laid out in. A
     * value of 1280x720 made the 2D pass map that layout into the frame's
     * top-left corner (the loading screen and the menu items alike); the
     * viewport wrapper stretches 960x540 back to the window. */
    {"display", "engine_width", "1280", "960", 5},
    {"display", "engine_height", "720", "540", 5},
    {"display", "engine_width", "854", "960", 5},
    {"display", "engine_height", "480", "540", 5},
};

static const CfgTable k_table = {
    .opts = k_opts,
    .nopts = CFG_COUNT(k_opts),
    .migrate = k_migrate,
    .nmigrate = CFG_COUNT(k_migrate),
    .version = 5,
};

/* main.c calls this before anything else. */
void dcr_config_load(void) {
  rt_config_load(&k_table);
  apply();
}
