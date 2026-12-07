/* schp_main.c -- Splinter Cell Conviction (Android 3.0.4) on the
 * android32/dcr32 runtime: from the player's APK to the engine's frame loop.
 *
 * What the game's own Java layer does, read out of classes.dex:
 *
 *   SCHP.onCreate            SCHP.nativeGetInfo(country, deviceId,
 *                                              manufacturer_model, release)
 *                            SCHP.nativeInit(navBarHidden)
 *                            -> GameGLSurfaceView (the surface, created later)
 *   GameRenderer.onSurfaceCreated
 *                            GameRenderer.nativeInit(profile, w, h, lang)
 *                              profile = GameRenderer.isMotoPhone()  (14 = R800)
 *                              w/h     = Display.getWidth()/getHeight()
 *                              lang    = SCHP.GetDeviceLanguage()
 *                            GLMediaPlayer.init()
 *                              -> nativeInit(0), nativeGetTotalSounds(),
 *                                 nativeGetTotalSoundsOfSameInstance()
 *                            GLSoundPool.init(context)
 *                            GLResLoader.init() -> nativeInit(0)
 *                            GLUtils$Device.nativeInit()
 *   GameRenderer.onSurfaceChanged  GameRenderer.nativeResize(w, h)
 *   GameRenderer.onDrawFrame       GameRenderer.nativeRender()      one frame
 *   GameGLSurfaceView.onTouchEvent GameGLSurfaceView.nativeOnTouch(action, x, y,
 *                                                          id, source)
 *   SCHP.onKeyDown / onKeyUp       SCHP.nativeOnKeyDown/Up(keyCode, scanCode)
 *   SCHP.onResume / onPause        GameGLSurfaceView.nativeResume/nativePause
 *
 * The engine links no EGL: on Android the activity's GameGLSurfaceView gave it
 * a current ES 1.1 context. The port makes that context itself (schp_gl.c)
 * before any of the above, runs the engine's constructors, answers its
 * JNI_OnLoad, and then calls the same natives in the same order.
 *
 * The engine's data is read from the phone's own folder name
 * (gameloft/games/SCHP/data): its .pack files are ZIP archives that it opens
 * by name, and its sounds are loose Ogg files that the Java layer -- answered
 * here by schp_audio.c -- loads by id.
 * MIT.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <switch.h>

#include "dcr_boost.h"
#include "dcr_path.h"
#include "dcr_setup.h"
#include "error.h"
#include "jni.h"
#include "port_config.h"
#include "rt_applet.h"
#include "rt_apkfind.h"
#include "rt_boot.h"
#include "rt_cfg.h"
#include "rt_pad.h"
#include "rt_window.h"
#include "schp.h"
#include "so_util.h"
#include "util.h"

so_module g_schp_mod;
const char *g_schp_data_dir;
int g_schp_screen_w = SCHP_ENGINE_W;
int g_schp_screen_h = SCHP_ENGINE_H;
int g_schp_frame_no;
int g_schp_engine_ready;

JObj *g_schp_cls_schp;
JObj *g_schp_cls_renderer;
JObj *g_schp_cls_view;
JObj *g_schp_cls_media;
JObj *g_schp_cls_pool;
JObj *g_schp_cls_res;
JObj *g_schp_cls_device;
JObj *g_schp_cls_su;

int g_schp_total_sounds;
int g_schp_sounds_per_instance;

static const char *const k_libs[] = {SCHP_LIB};

/* Nothing is taken out of the APK beyond the engine library: the data set is
 * the ~420 MB the player copies to the SD card. */
const RtSetupPlan port_setup_plan = {
    .libs = k_libs,
    .nlibs = 1,
    .libs_what = "Unpacking the game's engine",
    .apk_requirement = "Splinter Cell Conviction universal (Android " SCHP_VERSION ")",
    .libs_p0 = 0,
    .libs_p1 = 900,
    .classes_p0 = 900,
    .classes_p1 = 1000,
    .steps = NULL,
    .nsteps = 0,
};

const char *port_apk_help(void) {
  return "Copy the game's APK (the " SCHP_VERSION " universal build) to\n"
         "/switch/" PORT_NAME "/ (any name; it must contain\n"
         "lib/armeabi/" SCHP_LIB "), and the game's data to\n"
         "/switch/" PORT_NAME "/gameloft/games/SCHP/\n"
         "(data/entities.pack, data/sprites.pack, data/menus.pack,\n"
         " data/strings.pack, data/particles.pack, data/location_*.pack,\n"
         " data/sound/, data/igp/, data/intro/).";
}

int port_after_apk_find(void) { return 0; }

static int has_file(const char *dir, const char *name) {
  char path[DCR_PATH_MAX];
  snprintf(path, sizeof path, "%s/%s/%s", dcr_game_root(), dir, name);
  return rt_file_size(path) > 0;
}

/* The Android data folder: <root>/gameloft/games/SCHP. The engine reads it by
 * the phone's own name and the runtime maps the absolute form, so the name
 * has to stay this one. */
static void pick_data_dir(void) {
  static const char *const dirs[] = {
      "gameloft/games/SCHP",
      "gameloft/games/schp",
      "SCHP",
  };
  for (unsigned i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
    if (has_file(dirs[i], "data/entities.pack") && has_file(dirs[i], "data/sprites.pack") &&
        has_file(dirs[i], "data/strings.pack")) {
      g_schp_data_dir = dirs[i];
      debugPrintf("[schp] data: %s\n", g_schp_data_dir);
      return;
    }
  }
  fatal_error("The game's data is missing or incomplete. It needs at least\n"
              "data/entities.pack, data/sprites.pack and data/strings.pack under\n"
              "  %s/gameloft/games/SCHP/\n\n%s",
              dcr_game_root(), port_apk_help());
}

/* ------------------------------------------------------------- the engine */
typedef void (*fn_env_cls)(void *, void *);
typedef void (*fn_env_cls_i)(void *, void *, int);
typedef void (*fn_env_cls_4i)(void *, void *, int, int, int, int);
typedef void (*fn_env_cls_4s)(void *, void *, void *, void *, void *, void *);
typedef void (*fn_env_cls_ii)(void *, void *, int, int);
typedef int (*fn_env_cls_ret_i)(void *, void *);

static fn_env_cls f_render, f_pause, f_resume, f_done;
static fn_env_cls_ii f_resize;

static void *lookup(const char *name) {
  char sym[192];
  snprintf(sym, sizeof sym, "%s%s", SCHP_PFX, name);
  return (void *)so_try_find_addr_rx(&g_schp_mod, sym);
}

static void *need(const char *name) {
  void *p = lookup(name);
  if (!p)
    fatal_error("%s has no %s: not a Splinter Cell Conviction " SCHP_VERSION
                " engine build?",
                SCHP_LIB, name);
  return p;
}

/* The engine's static initialisers run before JNI_OnLoad on Android: the
 * dynamic linker runs them at System.loadLibrary, and the JVM calls
 * JNI_OnLoad afterwards. */
static void run_jni_onload(void) {
  void *onload = (void *)so_try_find_addr_rx(&g_schp_mod, "JNI_OnLoad");
  if (!onload) {
    debugPrintf("[schp] no JNI_OnLoad (fine: the natives are called directly)\n");
    return;
  }
  int (*fn)(void *) = (int (*)(void *))onload;
  int v = fn(g_jni_vm);
  debugPrintf("[schp] JNI_OnLoad -> 0x%x (%s)\n", (unsigned)v,
              v == JNI_VERSION_1_6 ? "JNI 1.6" : "other version");
}

/* ------------------------------------------------- _settings.dat language
 *
 * The engine's own save wins over the language nativeInit is handed:
 *   appInit 0x2cbea8: if (!fileSystem->existFile("_settings.dat"))
 *                         game->language = <the language argument>;   (0x2cbf4c)
 *   Game::Init 0x2cdfb8: m_gameProfile.LoadProfile() at this+0x954 (0x2cdfd8)
 *   CGamePofile::LoadProfile 0x2cfaf0: reads 0x3FC at file offset 0, five
 *       one-byte flags at 4..8, then ReadS32 into this+8 -- file offset 9.
 *   this+8 == game+0x95c, and GApplication::Init 0x3b5b48 loads game+0x95c
 *       (literal 0x95c at 0x3b5e40) into CStrings::InitStringPack and the
 *       language switch (0x3b5c6a..0x3b5c98).
 * The on-disk layout is fixed by CGamePofile::SaveProfile 0x2cf624:
 *   4 (version 1020) + 5*1 (flags) + 7*4 + 24 + 24 + 5*4 = 105 bytes.
 * So rewriting the u32 at offset 9 is the one field the engine reads as the
 * language; a file that does not match the layout is removed instead (the
 * engine regenerates it, and without it appInit keeps the argument).
 * Called from port_load after the data dir is known and long before
 * Game::Init reads the file.
 */
#define SCHP_SETTINGS_VERSION 1020u
#define SCHP_SETTINGS_SIZE 105u
#define SCHP_SETTINGS_LANG_AT 9u

static void fix_settings_language(void) {
  char path[DCR_PATH_MAX];
  snprintf(path, sizeof path, "%s/%s/data/_settings.dat", dcr_game_root(), g_schp_data_dir);
  FILE *f = fopen(path, "rb");
  if (!f) {
    debugPrintf("[schp] _settings.dat: none, the engine keeps the language it is told (%d)\n",
                g_schp_cfg.language);
    return;
  }
  unsigned char b[SCHP_SETTINGS_SIZE];
  const size_t n = fread(b, 1, sizeof b, f);
  fclose(f);
  const unsigned version = (unsigned)b[0] | (unsigned)b[1] << 8 | (unsigned)b[2] << 16 |
                           (unsigned)b[3] << 24;
  if (n != sizeof b || version != SCHP_SETTINGS_VERSION) {
    /* Not the file this build's LoadProfile accepts: it would leave the
     * profile at its defaults (language 0 = EN), so remove it and let the
     * engine regenerate it. Nothing else in the port reads it. */
    if (remove(path) == 0)
      debugPrintf("[schp] _settings.dat is not version %u (got %u, %u bytes): removed, the engine "
                  "will write a fresh one\n",
                  SCHP_SETTINGS_VERSION, version, (unsigned)n);
    else
      debugPrintf("[schp] WARNING: _settings.dat is not version %u and could not be removed\n",
                  SCHP_SETTINGS_VERSION);
    return;
  }
  const int old = (int)((unsigned)b[SCHP_SETTINGS_LANG_AT] |
                        (unsigned)b[SCHP_SETTINGS_LANG_AT + 1] << 8 |
                        (unsigned)b[SCHP_SETTINGS_LANG_AT + 2] << 16 |
                        (unsigned)b[SCHP_SETTINGS_LANG_AT + 3] << 24);
  if (old == g_schp_cfg.language) {
    debugPrintf("[schp] _settings.dat language already %d\n", old);
    return;
  }
  b[SCHP_SETTINGS_LANG_AT] = (unsigned char)(g_schp_cfg.language & 0xFF);
  b[SCHP_SETTINGS_LANG_AT + 1] = (unsigned char)((unsigned)g_schp_cfg.language >> 8);
  b[SCHP_SETTINGS_LANG_AT + 2] = 0;
  b[SCHP_SETTINGS_LANG_AT + 3] = 0;
  f = fopen(path, "wb");
  if (!f || fwrite(b, 1, sizeof b, f) != sizeof b) {
    if (f)
      fclose(f);
    debugPrintf("[schp] WARNING: could not rewrite _settings.dat; the game's own language (%d) "
                "will win\n",
                old);
    return;
  }
  fclose(f);
  debugPrintf("[schp] _settings.dat language %d -> %d\n", old, g_schp_cfg.language);
}

int port_load(const char *apk) {
  dcr_setup_from_apk(apk);

  char path[DCR_PATH_MAX];
  rt_root_path(path, sizeof path, SCHP_LIB);
  if (so_load(&g_schp_mod, path, NULL, PORT_SO_REGION_BYTES) != 0)
    fatal_error("Could not load %s.", path);
  so_relocate(&g_schp_mod);
  int missing = so_resolve(&g_schp_mod, NULL, 0, 1);
  if (missing > 0)
    debugPrintf("[schp] WARNING: %d unresolved imports (see the lines above)\n", missing);
  so_fix_kuser_helpers(&g_schp_mod);
  so_map_writable(&g_schp_mod);
  /* The writable phase is also the hook phase: the 2D (menu/HUD) probes take
   * vtable slots in the module's own .data.rel.ro and replace one dead stub,
   * and so_finalize then seals the pages around them. */
  schp_ui2d_hooks(&g_schp_mod);
  so_finalize(&g_schp_mod);

  unsigned long size = (unsigned long)rt_file_size(path);
  debugPrintf("[schp] %s (%lu bytes) mapped at %p\n", SCHP_LIB, size, g_schp_mod.load_virtbase);
  if (size != SCHP_LIB_SIZE)
    debugPrintf("[schp] WARNING: expected %lu bytes (Android " SCHP_VERSION
                "); this may be another build\n",
                (unsigned long)SCHP_LIB_SIZE);

  pick_data_dir();
  /* The engine's save overrides the language argument (see above). Make the
   * port's configured language win before Game::Init reads the file. */
  fix_settings_language();

  /* The engine never chdir()s (it does not import it); it builds its paths
   * from the phone's data folder. Pointing the guest working directory there
   * makes the bare names it opens ("entities.pack", "igp/...", "sound/...")
   * resolve, and the runtime translates this path the same way it translates
   * the absolute ones. */
  {
    extern int b_chdir(const char *path);
    char phone_path[192];
    snprintf(phone_path, sizeof phone_path, "/sdcard/%s/data", g_schp_data_dir);
    if (b_chdir(phone_path) != 0)
      debugPrintf("[schp] WARNING: could not set the guest cwd to %s\n", phone_path);
    else
      debugPrintf("[schp] guest cwd: %s\n", phone_path);
  }
  return 0;
}

void port_run(void) {
  jni_init();
  g_jni_log = g_schp_cfg.log_jni;

  schp_jni_classes();
  debugPrintf("[schp] JNI classes ready\n");

  debugPrintf("[schp] running the engine's constructors\n");
  so_execute_init_array(&g_schp_mod);
  debugPrintf("[schp] constructors done\n");
  run_jni_onload();

  /* Java creates the GL context before onSurfaceCreated, and the engine's
   * nativeInit() issues GL calls through it. */
  if (schp_gl_init() != 0)
    fatal_error("The graphics could not start:\n%s\n\n(debug.log has the EGL details.)",
                schp_gl_error());
  schp_gl_set_interval(g_schp_cfg.swap_interval);

  /* The intro film, before the engine's first entry point -- the place the
   * phone's MyVideoView played it. The engine then plays its own logo
   * sequence (from sprites.pack), which is engine-side. */
  schp_intro_play();
  schp_gl_set_interval(g_schp_cfg.swap_interval);

  schp_audio_init();
  schp_input_init();

  /* What the surface will report, and the language the engine is told. */
  g_schp_screen_w = g_schp_cfg.engine_w;
  g_schp_screen_h = g_schp_cfg.engine_h;

  fn_env_cls_4s info = (fn_env_cls_4s)lookup("SCHP_nativeGetInfo");
  fn_env_cls_i schp_init = (fn_env_cls_i)lookup("SCHP_nativeInit");
  fn_env_cls_4i renderer_init = (fn_env_cls_4i)need("GameRenderer_nativeInit");
  fn_env_cls_i media_init = (fn_env_cls_i)lookup("GLMediaPlayer_nativeInit");
  fn_env_cls_ret_i sounds = (fn_env_cls_ret_i)lookup("GLMediaPlayer_nativeGetTotalSounds");
  fn_env_cls_ret_i sounds_same =
      (fn_env_cls_ret_i)lookup("GLMediaPlayer_nativeGetTotalSoundsOfSameInstance");
  /* GLResLoader.nativeInit, GLUtils$Device.nativeInit and GLiveMain.nativeInit
   * are declared native in the dex but NOT exported by libschp.so: the engine
   * registers them with RegisterNatives from JNI_OnLoad, which ran above. The
   * runtime captured them, so they are looked up by class and name. */
  fn_env_cls_i res_init =
      (fn_env_cls_i)jni_native("com/gameloft/android/GAND/GloftSCHP/ML/GLResLoader", "nativeInit");
  fn_env_cls device_init = (fn_env_cls)jni_native(
      "com/gameloft/android/GAND/GloftSCHP/ML/GLUtils/Device", "nativeInit");
  f_render = (fn_env_cls)need("GameRenderer_nativeRender");
  f_resize = (fn_env_cls_ii)lookup("GameRenderer_nativeResize");
  f_pause = (fn_env_cls)lookup("GameGLSurfaceView_nativePause");
  f_resume = (fn_env_cls)lookup("GameGLSurfaceView_nativeResume");
  f_done = (fn_env_cls)lookup("GameRenderer_nativeDone");

  /* SCHP.onCreate: the device information the engine logs and stores, then
   * the navigation-bar flag (0: the bar the game hides on the phone). */
  if (info) {
    JObj *country = jni_str("US");
    JObj *dev = jni_str("353918055080000");
    JObj *model = jni_str("Sony Ericsson_R800i");
    JObj *release = jni_str("2.3.4");
    info(g_jni_env, g_schp_cls_schp, country, dev, model, release);
    debugPrintf("[schp] SCHP.nativeGetInfo done\n");
  }
  if (schp_init) {
    schp_init(g_jni_env, g_schp_cls_schp, 0);
    debugPrintf("[schp] SCHP.nativeInit done\n");
  }

  /* GameRenderer.onSurfaceCreated: profile, width, height, language. */
  debugPrintf("[schp] GameRenderer.nativeInit(%d, %d, %d, %d)\n", g_schp_cfg.device_profile,
              g_schp_screen_w, g_schp_screen_h, g_schp_cfg.language);
  renderer_init(g_jni_env, g_schp_cls_renderer, g_schp_cfg.device_profile, g_schp_screen_w,
                g_schp_screen_h, g_schp_cfg.language);
  debugPrintf("[schp] engine started\n");

  /* GLMediaPlayer.init(): the engine's sound table size, then its own arrays. */
  if (media_init)
    media_init(g_jni_env, g_schp_cls_media, 0);
  g_schp_total_sounds = sounds ? sounds(g_jni_env, g_schp_cls_media) : 0;
  g_schp_sounds_per_instance = sounds_same ? sounds_same(g_jni_env, g_schp_cls_media) : 1;
  debugPrintf("[schp] sounds: %d ids, %d instances each\n", g_schp_total_sounds,
              g_schp_sounds_per_instance);
  if (g_schp_total_sounds > 0)
    schp_audio_set_sound_count(g_schp_total_sounds, g_schp_sounds_per_instance);

  if (res_init) {
    res_init(g_jni_env, g_schp_cls_res, 0);
    debugPrintf("[schp] GLResLoader.nativeInit done\n");
  }
  if (device_init) {
    device_init(g_jni_env, g_schp_cls_device);
    debugPrintf("[schp] GLUtils$Device.nativeInit done\n");
  }

  if (f_resume)
    f_resume(g_jni_env, g_schp_cls_view);

  g_schp_engine_ready = 1;
  uint64_t frame = 0;
  while (!rt_exit_requested() && appletMainLoop()) {
    rt_applet_poll();
    if (!rt_focused()) {
      svcSleepThread(50000000LL);
      continue;
    }
    dcr_boost_frame_begin();
    schp_input_poll();
    f_render(g_jni_env, g_schp_cls_renderer);
    schp_gl_swap();
    schp_audio_frame();
    g_schp_frame_no = (int)++frame;
    dcr_boost_frame_end(frame);
    if (frame <= 3)
      debugPrintf("[schp] frame %llu presented\n", (unsigned long long)frame);
    static u64 hb_last;
    static u64 hb_frames;
    u64 now = armGetSystemTick();
    if (!hb_last) {
      hb_last = now;
      hb_frames = frame;
    } else if (armTicksToNs(now - hb_last) >= 10000000000ull) {
      double secs = (double)armTicksToNs(now - hb_last) / 1e9;
      debugPrintf("[schp] %llu frames, %.1f fps\n", (unsigned long long)frame,
                  secs > 0.0 ? (double)(frame - hb_frames) / secs : 0.0);
      hb_last = now;
      hb_frames = frame;
    }
  }
  debugPrintf("[schp] exit after %llu frames\n", (unsigned long long)frame);
  if (f_done)
    f_done(g_jni_env, g_schp_cls_renderer);
  schp_audio_shutdown();
  schp_input_shutdown();
  rt_applet_stop();
  log_flush_ring();
}

void port_focus_lost(void) {
  if (f_pause && g_schp_cls_view)
    f_pause(g_jni_env, g_schp_cls_view);
}

void port_focus_gaining(void) {}

void port_focus_gained(void) {
  if (f_resume && g_schp_cls_view)
    f_resume(g_jni_env, g_schp_cls_view);
}

void schp_request_exit(void) { rt_request_exit(); }
