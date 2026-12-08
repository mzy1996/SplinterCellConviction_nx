/* schp_jni.c -- the Java layer libschp.so talks to.
 *
 * The engine exports its natives by name and, inside them, caches method ids
 * for a fixed set of static methods on two classes (it takes the jclass from
 * the native it was handed -- there is no FindClass anywhere in the binary
 * except for android/view/ViewRoot):
 *
 *   GLMediaPlayer   the whole audio layer, and the video controls
 *   SCHP            the activity: backgrounding, exit, logging, market
 *   GameRenderer    isMotoPhone()  (the device profile, also a native argument)
 *
 * The runtime's JNI is table-driven: every entry below answers one lookup. A
 * NULL signature matches whatever signature the engine passes, but the exact
 * descriptors are given where they are known (they were read out of the dex
 * and match the strings the .so keeps next to its jmethodIDs).
 *
 * The engine calls these with GetStaticMethodID on the jclass its native was
 * handed, so the objects schp_main.c creates are what every lookup resolves
 * against.
 * MIT.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <switch.h>

#include "dcr_path.h"
#include "error.h"
#include "jni.h"
#include "schp.h"
#include "rt_boot.h"
#include "util.h"

/* 3.2.0's package has no .ML suffix (the natives lost it too; see
 * port_config.h's SCHP_PFX). */
#define PKG "com/gameloft/android/GAND/GloftSCHP/"

/* ------------------------------------------------------------ argument reads
 * The runtime checks each argument against the method's signature before it
 * marshals it, so reading the wrong slot is the only mistake to avoid. */
static int iarg(const jvalue *a, int n) { return a[n].i; }
static float farg(const jvalue *a, int n) { return a[n].f; }
static const char *sarg(const jvalue *a, int n) { return jni_utf(a[n].l); }

/* ------------------------------------------------------------------- audio */
/* Java answers 0 for "loaded" and -1 for "not": the engine compares against
 * 0. */
static jvalue h_is_loaded(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  return jv_i(schp_audio_is_loaded(iarg(a, 0), iarg(a, 1)) ? 0 : -1);
}

static jvalue h_is_loaded_big(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  return jv_i(schp_audio_is_loaded_big(iarg(a, 0)) ? 0 : -1);
}

static jvalue h_load(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m, (void)a;
  return jv_none();
}

static jvalue h_play(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_play(iarg(a, 0), iarg(a, 1), farg(a, 2));
  return jv_none();
}

static jvalue h_play_big(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_play_big(iarg(a, 0), farg(a, 1), iarg(a, 2));
  return jv_none();
}

static jvalue h_unload(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_stop(iarg(a, 0), iarg(a, 1));
  return jv_none();
}

static jvalue h_unload_big(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_stop_big(iarg(a, 0));
  return jv_none();
}

static jvalue h_pause(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_pause(iarg(a, 0), iarg(a, 1));
  return jv_none();
}

static jvalue h_pause_big(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_pause_big(iarg(a, 0));
  return jv_none();
}

static jvalue h_resume(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_resume(iarg(a, 0), iarg(a, 1));
  return jv_none();
}

static jvalue h_resume_big(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_resume_big(iarg(a, 0));
  return jv_none();
}

static jvalue h_stop(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_stop(iarg(a, 0), iarg(a, 1));
  return jv_none();
}

/* stopSoundBig(II)V: the engine passes (id, something) -- the id is the id. */
static jvalue h_stop_big(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_stop_big(iarg(a, 0));
  return jv_none();
}

static jvalue h_set_volume(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_set_volume(iarg(a, 0), iarg(a, 1), farg(a, 2));
  return jv_none();
}

static jvalue h_set_volume_big(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_set_volume_big(iarg(a, 0), farg(a, 1));
  return jv_none();
}

static jvalue h_get_volume_big(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  return jv_f(schp_audio_get_volume_big(iarg(a, 0)));
}

static jvalue h_reset_sound(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_reset(iarg(a, 0));
  return jv_none();
}

static jvalue h_set_pitch(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_set_pitch(iarg(a, 0), iarg(a, 1), farg(a, 2));
  return jv_none();
}

static jvalue h_stop_all_pool(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  schp_audio_stop_all_pool(iarg(a, 0));
  return jv_none();
}

static jvalue h_stop_all_big(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  /* stopAllBig(keep): every Big voice except that id. */
  schp_audio_stop_all_big(iarg(a, 0));
  return jv_none();
}

/* -------------------------------------------------------------- the video
 * Game::State_MovieTrailer asks the Java layer to play a film
 * (nativeLoadMovie) and polls nativeIsVideoCompleted until it is over. The
 * engine also has its own logo sequence -- the logo_splash / ubisoft sprites
 * inside sprites.pack, drawn by the GameIntro state -- which needs nothing
 * from here (the first build with a port-side player showed it playing right
 * after our film).
 *
 * The port therefore answers the two questions the way a phone with no player
 * would, and never makes the engine wait: loadMovie logs which film was asked
 * for, isVideoCompleted is 1 from the start. Nothing of the port is on the
 * video path.
 */
static jvalue h_load_movie(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  debugPrintf("[video] the engine asked for \"%s\" (its own logo sequence plays)\n",
              sarg(a, 0));
  return jv_none();
}

static jvalue h_is_media_playing(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  /* isMediaPlaying(id): the engine polls this for the sound it started. */
  return jv_i(schp_audio_is_playing(iarg(a, 0)) ? 1 : 0);
}

static jvalue h_video_completed(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_i(1);
}

static jvalue h_reset_video(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_none();
}

/* ------------------------------------------------------------------- SCHP */
static jvalue h_void_logged(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a;
  if (m && g_jni_log)
    debugPrintf("[jni] %s\n", m->name);
  return jv_none();
}

static jvalue h_exit(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  debugPrintf("[jni] SCHP.Exit -- quitting\n");
  schp_request_exit();
  return jv_none();
}

static jvalue h_debug_log(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  debugPrintf("[game] %s\n", sarg(a, 0));
  return jv_none();
}

/* SCHP.SetIGPLanguage(int): the Java side tells the engine which language its
 * IGP UI (the cIGP/UIViewController menu layer) should use. The port already
 * chooses the language itself -- config.ini's "language", which is what
 * GameRenderer.nativeInit's last argument carries -- so the value is only
 * logged and remembered; leaving the call unanswered put
 * "[jni] unhandled static ...SCHP.SetIGPLanguage(I)V" in every run's log. */
static int s_igp_language = -1;

static jvalue h_set_igp_language(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  s_igp_language = iarg(a, 0);
  debugPrintf("[jni] SCHP.SetIGPLanguage(%d) (the port's language is %d, from config.ini)\n",
              s_igp_language, g_schp_cfg.language);
  return jv_none();
}

static jvalue h_current_time(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_j((jlong)(armTicksToNs(armGetSystemTick()) / 1000000ULL));
}

static jvalue h_open_browser(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  debugPrintf("[jni] openBrowser(\"%s\") (no browser)\n", sarg(a, 0));
  return jv_none();
}

static jvalue h_phone_lang(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_i(-1); /* Java's detectPhoneLang() always answers -1 */
}

static jvalue h_phone_manufacturer(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_i(0);
}

/* GameRenderer.isMotoPhone(): the device profile. 14 is the Xperia Play. */
static jvalue h_device_profile(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_i(g_schp_cfg.device_profile);
}

/* ------------------------------------------------------------------ tables */
const JMethodDef jni_method_defs[] = {
    /* ---- GLMediaPlayer: audio */
    {PKG "GLMediaPlayer", "isSoundLoaded", "(II)I", h_is_loaded},
    {PKG "GLMediaPlayer", "isSoundLoadedBig", "(I)I", h_is_loaded_big},
    {PKG "GLMediaPlayer", "loadSound", NULL, h_load},
    {PKG "GLMediaPlayer", "loadSoundBig", NULL, h_load},
    {PKG "GLMediaPlayer", "playSound", "(IIF)V", h_play},
    {PKG "GLMediaPlayer", "playSoundBig", "(IFZ)V", h_play_big},
    {PKG "GLMediaPlayer", "unloadSound", "(II)V", h_unload},
    {PKG "GLMediaPlayer", "unloadSoundBig", "(I)V", h_unload_big},
    {PKG "GLMediaPlayer", "pauseSound", "(II)V", h_pause},
    {PKG "GLMediaPlayer", "pauseSoundBig", "(I)V", h_pause_big},
    {PKG "GLMediaPlayer", "resumeSound", "(II)V", h_resume},
    {PKG "GLMediaPlayer", "resumeSoundBig", "(I)V", h_resume_big},
    {PKG "GLMediaPlayer", "stopSound", "(II)V", h_stop},
    {PKG "GLMediaPlayer", "stopSoundBig", NULL, h_stop_big},
    {PKG "GLMediaPlayer", "setVolume", "(IIF)V", h_set_volume},
    {PKG "GLMediaPlayer", "setVolumeBig", "(IF)V", h_set_volume_big},
    {PKG "GLMediaPlayer", "getVolumeBig", "(I)F", h_get_volume_big},
    {PKG "GLMediaPlayer", "resetSound", "(I)V", h_reset_sound},
    {PKG "GLMediaPlayer", "setPitch", "(IIF)V", h_set_pitch},
    {PKG "GLMediaPlayer", "stopAllSounds", "()V", h_void_logged},
    {PKG "GLMediaPlayer", "updateSoundVolume", "()V", h_void_logged},
    {PKG "GLMediaPlayer", "resumeAllSoundBig", "()V", h_void_logged},
    {PKG "GLMediaPlayer", "pauseAllSoundBig", "()V", h_void_logged},
    {PKG "GLMediaPlayer", "stopAllPool", "(I)V", h_stop_all_pool},
    {PKG "GLMediaPlayer", "stopAllBig", "(I)V", h_stop_all_big},
    {PKG "GLMediaPlayer", "stopAllSfx", "()V", h_void_logged},
    {PKG "GLMediaPlayer", "stopAllMusic", "()V", h_void_logged},
    {PKG "GLMediaPlayer", "stopAllVoice", "()V", h_void_logged},
    {PKG "GLMediaPlayer", "destroySoundPool", "()V", h_void_logged},
    {PKG "GLMediaPlayer", "releaseSoundPool", "()V", h_void_logged},
    {PKG "GLMediaPlayer", "initSoundPoolArray", "()V", h_void_logged},
    {PKG "GLMediaPlayer", "refreshSoundPool", "()V", h_void_logged},
    /* ---- GLMediaPlayer: video */
    {PKG "GLMediaPlayer", "loadMovie", "(Ljava/lang/String;)V", h_load_movie},
    {PKG "GLMediaPlayer", "isMediaPlaying", "(I)I", h_is_media_playing},
    {PKG "GLMediaPlayer", "isVideoCompleted", "()I", h_video_completed},
    {PKG "GLMediaPlayer", "resetVideo", "()V", h_reset_video},
    /* ---- GLMediaPlayer: the device/market queries */
    {PKG "GLMediaPlayer", "detectPhoneLang", "()I", h_phone_lang},
    {PKG "GLMediaPlayer", "detectPhoneManufacturer", "()I", h_phone_manufacturer},
    {PKG "GLMediaPlayer", "Paused", "()V", h_void_logged},
    {PKG "GLMediaPlayer", "OpenGLive", "(I)V", h_void_logged},
    {PKG "GLMediaPlayer", "openBrowser", "(Ljava/lang/String;)V", h_open_browser},

    /* ---- SCHP: the activity */
    {PKG "SCHP", "sendAppToBackground", "()V", h_void_logged},
    {PKG "SCHP", "Exit", "()V", h_exit},
    {PKG "SCHP", "DebugLog", "(Ljava/lang/String;)V", h_debug_log},
    {PKG "SCHP", "SetIGPLanguage", "(I)V", h_set_igp_language},
    {PKG "SCHP", "launchGetGames", "()V", h_void_logged},
    {PKG "SCHP", "GetCurrentTime", "()J", h_current_time},
    {PKG "SCHP", "Pause", "()V", h_void_logged},
    {PKG "SCHP", "sendTrackingInfo", "()V", h_void_logged},
    {PKG "SCHP", "isWifiEnabled", "()I", jni_h_zero},
    {PKG "SCHP", "nativeCanInterrupt", "()I", jni_h_zero},

    /* ---- GameRenderer: the device profile */
    {PKG "GameRenderer", "isMotoPhone", "()I", h_device_profile},

    /* ---- the hidden framework class the engine pokes reflectively */
    {"android/view/ViewRoot", "setProcessPositionEvents", "(Z)V", jni_h_void},

    {NULL, NULL, NULL, NULL},
};

const JFieldDef jni_field_defs[] = {
    {NULL, NULL, NULL, 0, NULL},
};

/* The engine calls static methods on independent classes; no inheritance is
 * involved. */
const char *const jni_class_supers[][2] = {
    {NULL, NULL},
};

/* No fallback list: the runtime writes classes.txt out of the APK and the
 * engine only calls methods on class objects the port handed it. */
const char *const jni_missing_classes[] = {
    NULL,
};

/* ------------------------------------------------------- creating the classes
 * The engine caches each jmethodID against the jclass its native was handed.
 * It never calls FindClass (except for ViewRoot), so these objects are what
 * every GetStaticMethodID below resolves against. */
void schp_jni_classes(void) {
  char cls[192];
#define CLS(suffix) (snprintf(cls, sizeof cls, "%s%s", PKG, suffix), jni_class(cls)->obj)
  g_schp_cls_schp = CLS("SCHP");
  g_schp_cls_renderer = CLS("GameRenderer");
  g_schp_cls_view = CLS("GameGLSurfaceView");
  g_schp_cls_media = CLS("GLMediaPlayer");
  g_schp_cls_pool = CLS("GLSoundPool");
  g_schp_cls_res = CLS("GLResLoader");
  g_schp_cls_device = CLS("GLUtils/Device");
  g_schp_cls_su = CLS("GLUtils/SUtils");
#undef CLS
  if (!g_schp_cls_schp || !g_schp_cls_renderer || !g_schp_cls_view || !g_schp_cls_media ||
      !g_schp_cls_pool)
    fatal_error("The game's JNI classes could not be created.");
}

/* ------------------------------------------------ answers by method name
 * The engine caches each method id against the jclass its native was handed.
 * Answering by name as well as by class makes a wrong guess about which class
 * a method sits on harmless. This runs before the table's own lookup, so it
 * only fills in what the table has no answer for (m->def == NULL). */
int port_jni_invoke(JObj *self, JMethod *m, const jvalue *args, jvalue *out) {
  if (!m || !m->name[0] || !out || m->def)
    return 0;
  for (int i = 0; jni_method_defs[i].name; i++) {
    if (strcmp(jni_method_defs[i].name, m->name) == 0) {
      *out = jni_method_defs[i].fn(self, args, m);
      return 1;
    }
  }
  return 0;
}
