/* schp.h -- what the port's files share. MIT. */
#ifndef SCHP_H
#define SCHP_H

#include <stddef.h>
#include <stdint.h>

#include "jni.h"
#include "so_util.h"

extern so_module g_schp_mod;

/* schp_main.c: the data folder the engine reads, relative to the game root
 * ("gameloft/games/SCHP"). NULL before port_load picks it. schp_audio.c and
 * schp_jni.c resolve file names against it. */
extern const char *g_schp_data_dir;

/* The size the engine is told its surface is: the Xperia Play's FWVGA, which
 * is what the data set was authored for (the APK ships the 854-wide intro
 * video). It is the space every engine coordinate lives in; the GL layer
 * lifts the finished picture to the window, and schp_input.c works in these
 * pixels, exactly like the Java layer's onTouchEvent did. */
#define SCHP_ENGINE_W 1280
#define SCHP_ENGINE_H 720

/* The reference screen the [controls] layout is written in: the Xperia Play's,
 * which is also the default render size. The input layer scales the HUD
 * coordinates from this to whatever the engine was actually told, so
 * [display] engine_width/height may change without moving a control. */
#define SCHP_REF_W 1280
#define SCHP_REF_H 720

/* The device profile GameRenderer.isMotoPhone() would answer for the phone
 * the data set came from: 14 is the Sony Ericsson R800 (Xperia Play), which
 * the engine uses to pick its quality/skin set. -1 is "unknown device". */
#define SCHP_DEVICE_PROFILE 14

extern int g_schp_screen_w, g_schp_screen_h; /* what the engine was told */
extern int g_schp_frame_no;
extern int g_schp_engine_ready;
extern int g_schp_total_sounds;        /* GLMediaPlayer nativeGetTotalSounds() */
extern int g_schp_sounds_per_instance; /* ... nativeGetTotalSoundsOfSameInstance() */

/* The Java classes the engine's natives belong to (schp_main.c creates them,
 * schp_jni.c answers their methods). */
extern JObj *g_schp_cls_schp;
extern JObj *g_schp_cls_renderer;
extern JObj *g_schp_cls_view;
extern JObj *g_schp_cls_media;
extern JObj *g_schp_cls_pool;
extern JObj *g_schp_cls_res;
extern JObj *g_schp_cls_device;
extern JObj *g_schp_cls_su;

/* --------------------------------------------------------------- the config
 * config.ini (schp_config.c). Every value can be changed without a rebuild;
 * the [controls] block moves the synthetic touches if the HUD is a few pixels
 * off on a player's screen. */
typedef struct SchpConfig {
  int fps60;        /* 60 or 30 Hz present */
  int engine_w;     /* the size the engine believes it renders at (854x480) */
  int engine_h;
  int language;     /* the engine's own index: 0 en, 1 de, 2 fr, 3 it, 4 es, 5 jp */
  int device_profile; /* GameRenderer.isMotoPhone()'s answer; 14 = Xperia Play */
  int swap_interval;
  int log_jni;
  int touch;        /* pass the panel's own touches to the game */
  int skip_intro;   /* 1: straight to the engine, no Intro.mjpeg */
  int touch_flip;   /* 1: send (height - y), the Java layer's old convention */
  int touch_height; /* the height that flip uses (0: the engine's) */
  int log_touch;    /* log every touch sent to the engine */
  int show_buttons; /* draw where every synthetic touch lands */

  float audio_master; /* the Java mix is quiet: this lifts all of it */
  float look_sensitivity;
  int invert_y;
  float deadzone;

  /* The on-screen HUD, in engine pixels (854x480). Every Switch button is a
   * touch at the control it stands for. */
  int stick_x, stick_y, stick_r;    /* the movement stick */
  int camera_x, camera_y, camera_r; /* the camera drag area */
  int fire_x, fire_y;               /* ZR: fire */
  int aim_x, aim_y;                 /* ZL: aim */
  int crouch_x, crouch_y;           /* B: crouch/cover */
  int action_x, action_y;           /* A: contextual action / interact */
  int jump_x, jump_y;               /* X: jump/climb */
  int reload_x, reload_y;           /* Y: reload */
  int pause_x, pause_y;             /* +: the pause/menu button */
} SchpConfig;

extern SchpConfig g_schp_cfg;

/* ------------------------------------------------------------------ the GL
 * schp_gl.c: the EGL window + GLES 1.1 context the game's GLSurfaceView would
 * make (libschp.so links no EGL at all). */
int schp_gl_init(void);
void schp_gl_swap(void);
void schp_gl_present(void);
void schp_gl_set_interval(int interval);
void schp_gl_size(int *w, int *h);
const char *schp_gl_error(void);
/* schp_gl_oes.c: the OES aliases and the ES 1 gaps, called by port_gl_wrap. */
uintptr_t schp_gl_wrap_es1(const char *name, uintptr_t real);

/* schp_audio.c: the Java audio layer (GLMediaPlayer + GLSoundPool) answered in
 * C. The engine's sounds are loose Ogg Vorbis files -- data/sound/raw_<id>.ogg,
 * the name the Java loader built -- decoded with stb_vorbis and mixed onto
 * audout at 48 kHz stereo.
 *
 * Two sets: the "pool" voices (the SFX ids, several at a time) and the "Big"
 * streams (music and voice, one per id). */
void schp_audio_init(void);
void schp_audio_frame(void);
void schp_audio_shutdown(void);
/* After GameRenderer.nativeInit: how many ids the engine's own table has. */
void schp_audio_set_sound_count(int total, int per_instance);
int schp_audio_total_sounds(void);
int schp_audio_sounds_per_instance(void);

int schp_audio_is_loaded(int id, int inst);
int schp_audio_is_loaded_big(int id);
int schp_audio_is_playing(int id);
int schp_audio_play(int id, int inst, float vol);
int schp_audio_play_big(int id, float vol, int loop);
void schp_audio_stop(int id, int inst);
void schp_audio_stop_big(int id);
void schp_audio_pause(int id, int inst);
void schp_audio_pause_big(int id);
void schp_audio_resume(int id, int inst);
void schp_audio_resume_big(int id);
void schp_audio_set_volume(int id, int inst, float v);
void schp_audio_set_volume_big(int group, float v);
float schp_audio_get_volume_big(int group);
void schp_audio_set_master(float v);
void schp_audio_set_pitch(int id, int inst, float v);
void schp_audio_reset(int id);
void schp_audio_stop_all(void);
void schp_audio_stop_all_pool(int keep);
void schp_audio_stop_all_sfx(void);
void schp_audio_stop_all_music(void);
void schp_audio_stop_all_big(int keep);
void schp_audio_stop_all_voice(void);
void schp_audio_destroy_pools(void);
void schp_audio_init_pool_array(void);
void schp_audio_refresh_pools(void);
void schp_audio_update_volume(void);

/* schp_intro.c: the intro film, played by the port before the engine's first
 * frame (the engine has no decoder; on the phone the Java MyVideoView played
 * it). It reads Intro.mjpeg from the game folder. */
int schp_intro_play(void);

/* schp_input.c: controllers and the touch panel -> the engine's touch
 * natives. */
void schp_input_init(void);
void schp_input_poll(void);
void schp_input_shutdown(void);

/* schp_jni.c: the Java classes the engine's natives belong to. */
void schp_jni_classes(void);
void schp_jni_log_missing(void);

/* schp_main.c: called by the JNI handlers when the game's Quit is chosen. */
void schp_request_exit(void);

/* schp_ui2d.c: measure the engine's 2D (menu/HUD) pass inside the guest --
 * which state and mode run, whether Graphics2D (the IGP store renderer) is
 * entered at all, whether CFont's text reaches the driver, and whether the
 * driver's own beginScene2D/endScene2D bracket runs. Called from port_load
 * during the module's writable phase, before so_finalize. */
void schp_ui2d_hooks(so_module *mod);

/* The 2D segment manager (schp_ui2d.c), driven from the GL layer:
 *   begin_if_needed  -- called before a 2D submission; supplies the engine's
 *                       own beginScene2D only when it did not run itself.
 *   end_if_supplied  -- closes a supplied segment at the first 3D draw and at
 *                       the frame boundary; never closes the engine's own.
 *   note_viewport    -- records a design-space (960x540/854x480/480x320)
 *                       viewport request; 0,0 means "not a design space".
 *   frame_boundary   -- expires a design-space note that was not refreshed in
 *                       the current frame. */
void schp_ui2d_begin_if_needed(const char *why);
void schp_ui2d_end_if_supplied(const char *why);
void schp_ui2d_note_viewport(int design_w, int design_h);
void schp_ui2d_frame_boundary(unsigned frame);

#endif /* SCHP_H */
