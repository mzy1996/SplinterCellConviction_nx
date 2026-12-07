/* schp_audio.c -- the game's Java audio layer, answered in C.
 *
 * libschp.so has no mixer of its own: it calls into the Java GLMediaPlayer
 * class, which (per the dex) builds
 *
 *   "/sdcard/gameloft/games/SCHP//data/sound/" + "raw_%03d.ogg"
 *
 * and plays it through a SoundPool and one MediaPlayer per id. This port
 * implements the loader and the mixer: every call the engine makes
 * (playSoundBig, stopSoundBig, stopAllSfx, isSoundLoadedBig, ...) is answered
 * here, and the voices are mixed into audout's 48 kHz stereo s16 buffers by a
 * pump thread.
 *
 * The id space is the engine's own sound table (681 ids on this build):
 *   0..281    sound effects
 *   282..394  music
 *   276..281, 395..680   voice
 * The Java volume model is kept: `playSoundBig(id, vol, loop)` collapses vol
 * to 0.8 when it is above 512 and to 0.1 otherwise, then scales by the group
 * volume (1 = music, 2 = sfx). Some sounds are quiet because the game shipped
 * that way; [audio] master is there to lift the whole mix.
 *
 * A sound is decoded whole on first use (stb_vorbis, in stb_vorbis.c), kept in
 * an LRU cache, and resampled with linear interpolation in the mixer, so a
 * 22.05 kHz voice and a 44.1 kHz effect both play at the device's rate.
 * MIT.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "dcr_path.h"
#include "rt_audout.h"
#include "rt_settings.h"
#include "schp.h"
#include "util.h"

/* stb_vorbis.c is compiled as its own object (it sits in source/), so only
 * the one entry point this file needs is declared here. */
extern int stb_vorbis_decode_filename(const char *filename, int *channels, int *sample_rate,
                                      short **output);

#define OUT_RATE 48000
#define MAX_POOL_VOICES 24
#define MAX_BIG_VOICES 16
#define MAX_IDS 1024
#define CACHE_BYTES (64u * 1024u * 1024u) /* decoded PCM kept resident */
#define CACHE_ENTRIES 128

#define ID_SFX_END 281
#define ID_MUSIC_END 394
#define ID_COUNT_DEFAULT 681

typedef struct {
  int id;       /* the engine's sound id */
  int big;      /* 1: a "Big" stream, 0: a pool sound */
  int used;     /* LRU stamp */
  int refs;     /* voices playing it */
  int16_t *pcm; /* interleaved stereo (mono is doubled at decode time) */
  int frames;
  int rate;
  int bytes;
} Sound;

typedef struct {
  int on, paused, big, id, inst;
  float pos;  /* in source frames */
  float step; /* source frames per output frame */
  float vol;
  int loop;
  Sound *snd;
} Voice;

static struct {
  int total, per_instance;
  Sound cache[CACHE_ENTRIES];
  Voice pool[MAX_POOL_VOICES];
  Voice big[MAX_BIG_VOICES];
  float group[3]; /* Java's group volumes: 1 = music, 2 = sfx */
  float master;
  unsigned stamp;
  unsigned bytes;
  int open, pump, decoded, missing;
  u64 lock;
} s_audio = {.master = 2.0f, .total = ID_COUNT_DEFAULT, .per_instance = 1};

/* A tiny spinlock: the critical sections touch a few voice fields, so nothing
 * here holds the mixer for long (the engine calls in from its own thread
 * while the pump thread reads). */
static inline void lock(void) {
  while (__sync_lock_test_and_set(&s_audio.lock, 1))
    svcSleepThread(20000);
}
static inline void unlock(void) { __sync_lock_release(&s_audio.lock); }

/* --------------------------------------------------------------- decoding */
static void sound_free(Sound *s) {
  if (s->pcm) {
    free(s->pcm);
    s->pcm = NULL;
  }
  if (s->bytes) {
    s_audio.bytes -= (unsigned)s->bytes;
    s->bytes = 0;
  }
  s->frames = s->rate = 0;
}

/* Drop the least recently used sounds that no voice is playing. */
static void cache_trim(unsigned want_free) {
  while (s_audio.bytes + want_free > CACHE_BYTES) {
    Sound *old = NULL;
    for (int i = 0; i < CACHE_ENTRIES; i++) {
      Sound *s = &s_audio.cache[i];
      if (!s->pcm || s->refs > 0)
        continue;
      if (!old || s->used < old->used)
        old = s;
    }
    if (!old)
      return;
    sound_free(old);
  }
}

/* The cache slot of (id, big); with `want`, decode it first. -1 when absent
 * (or not decodable). Called with the lock held. */
static int sound_open(int id, int big, int want) {
  for (int i = 0; i < CACHE_ENTRIES; i++) {
    Sound *s = &s_audio.cache[i];
    if (s->pcm && s->id == id && s->big == big) {
      s->used = ++s_audio.stamp;
      return i;
    }
  }
  if (!want)
    return -1;

  /* The Java loader's exact name: raw_%03d.ogg, id 7 -> raw_007.ogg. */
  char path[DCR_PATH_MAX];
  snprintf(path, sizeof path, "%s/%s/data/sound/raw_%03d.ogg", dcr_game_root(), g_schp_data_dir,
           id);
  int ch = 0, rate = 0;
  short *pcm = NULL;
  const int frames = stb_vorbis_decode_filename(path, &ch, &rate, &pcm);
  if (frames <= 0 || !pcm || ch <= 0 || rate <= 0) {
    if (s_audio.missing++ < 12)
      debugPrintf("[audio] no sound %d (%s)\n", id, path);
    if (pcm)
      free(pcm);
    return -1;
  }

  /* Straight to stereo: a mono file is doubled, so the mixer has one layout
   * to read. */
  int16_t *stereo = malloc((size_t)frames * 2u * sizeof(int16_t));
  if (!stereo) {
    free(pcm);
    return -1;
  }
  if (ch >= 2) {
    for (int i = 0; i < frames; i++) {
      stereo[i * 2 + 0] = pcm[i * ch + 0];
      stereo[i * 2 + 1] = pcm[i * ch + 1];
    }
  } else {
    for (int i = 0; i < frames; i++) {
      stereo[i * 2 + 0] = pcm[i];
      stereo[i * 2 + 1] = pcm[i];
    }
  }
  free(pcm);

  const unsigned bytes = (unsigned)frames * 4u;
  cache_trim(bytes);
  int slot = -1;
  for (int i = 0; i < CACHE_ENTRIES; i++)
    if (!s_audio.cache[i].pcm) {
      slot = i;
      break;
    }
  if (slot < 0) {
    Sound *old = NULL;
    for (int i = 0; i < CACHE_ENTRIES; i++)
      if (s_audio.cache[i].refs == 0 && (!old || s_audio.cache[i].used < old->used))
        old = &s_audio.cache[i];
    if (!old) {
      free(stereo);
      return -1;
    }
    sound_free(old);
    slot = (int)(old - s_audio.cache);
  }
  Sound *s = &s_audio.cache[slot];
  s->id = id;
  s->big = big;
  s->pcm = stereo;
  s->frames = frames;
  s->rate = rate;
  s->bytes = (int)bytes;
  s->refs = 0;
  s->used = ++s_audio.stamp;
  s_audio.bytes += bytes;
  if (s_audio.decoded++ < 6)
    debugPrintf("[audio] sound %d: %d frames at %d Hz, %d channel(s)\n", id, frames, rate, ch);
  return slot;
}

/* ---------------------------------------------------------------- the mix */
static void voice_start(Voice *v, Sound *snd, int big, int id, int inst, float vol, int loop) {
  v->on = 1;
  v->paused = 0;
  v->big = big;
  v->id = id;
  v->inst = inst;
  v->pos = 0.0f;
  v->vol = vol;
  v->loop = loop;
  v->snd = snd;
  v->step = (float)snd->rate / (float)OUT_RATE;
  snd->refs++;
}

static void voice_stop(Voice *v) {
  if (v->snd && v->snd->refs > 0)
    v->snd->refs--;
  v->on = 0;
  v->snd = NULL;
}

static Voice *find_voice(int big, int id, int inst) {
  Voice *arr = big ? s_audio.big : s_audio.pool;
  const int n = big ? MAX_BIG_VOICES : MAX_POOL_VOICES;
  for (int i = 0; i < n; i++)
    if (arr[i].on && arr[i].id == id && (big || arr[i].inst == inst))
      return &arr[i];
  return NULL;
}

static Voice *alloc_voice(int big) {
  Voice *arr = big ? s_audio.big : s_audio.pool;
  const int n = big ? MAX_BIG_VOICES : MAX_POOL_VOICES;
  for (int i = 0; i < n; i++)
    if (!arr[i].on)
      return &arr[i];
  Voice *old = &arr[0];
  for (int i = 1; i < n; i++)
    if (arr[i].pos < old->pos)
      old = &arr[i];
  voice_stop(old);
  return old;
}

/* Java's group volume for an id: music 282..394, everything else sfx. */
static float id_gain(int id) {
  const int g = (id > ID_SFX_END && id <= ID_MUSIC_END) ? 1 : 2;
  return s_audio.group[g] != 0.0f ? s_audio.group[g] : 1.0f;
}

static inline int16_t clamp16(int32_t v) {
  return (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
}

/* One output buffer: RT_AUDOUT_FRAMES stereo frames. The lock is taken once
 * for the whole buffer; a voice that ends during it is retired in place. */
static void mix(int16_t *out, int frames, void *ud) {
  (void)ud;
  memset(out, 0, (size_t)frames * 4u);
  if (!s_audio.open)
    return;
  lock();
  for (int pass = 0; pass < 2; pass++) {
    Voice *arr = pass ? s_audio.big : s_audio.pool;
    const int n = pass ? MAX_BIG_VOICES : MAX_POOL_VOICES;
    for (int vi = 0; vi < n; vi++) {
      Voice *v = &arr[vi];
      if (!v->on || v->paused || !v->snd)
        continue;
      Sound *snd = v->snd;
      const float gain = v->vol * s_audio.master;
      float pos = v->pos;
      int i;
      for (i = 0; i < frames; i++) {
        if (pos >= (float)snd->frames) {
          if (v->loop && snd->frames > 0)
            pos = 0.0f;
          else
            break;
        }
        const int i0 = (int)pos;
        const int i1 = i0 + 1 < snd->frames ? i0 + 1 : i0;
        const float t = pos - (float)i0;
        const float l0 = (float)snd->pcm[i0 * 2];
        const float l1 = (float)snd->pcm[i1 * 2];
        const float r0 = (float)snd->pcm[i0 * 2 + 1];
        const float r1 = (float)snd->pcm[i1 * 2 + 1];
        out[i * 2] = clamp16((int32_t)out[i * 2] + (int32_t)((l0 + (l1 - l0) * t) * gain));
        out[i * 2 + 1] = clamp16((int32_t)out[i * 2 + 1] + (int32_t)((r0 + (r1 - r0) * t) * gain));
        pos += v->step;
      }
      v->pos = pos;
      if (i < frames)
        voice_stop(v); /* the sound ended inside this buffer */
    }
  }
  unlock();
}

/* ------------------------------------------------------------------- API */
void schp_audio_init(void) {
  s_audio.group[1] = 1.0f;
  s_audio.group[2] = 1.0f;
  if (rt_audout_open() != 0) {
    debugPrintf("[audio] audout did not open: the game runs silent\n");
    return;
  }
  s_audio.open = 1;
  if (rt_audout_pump_start(mix, NULL, 0x2A, -2) == 0) {
    s_audio.pump = 1;
    debugPrintf("[audio] mixer running at %u Hz\n", rt_audout_rate());
  } else {
    debugPrintf("[audio] the mixer thread did not start\n");
  }
}

void schp_audio_frame(void) {}

void schp_audio_shutdown(void) {
  if (s_audio.pump) {
    rt_audout_pump_stop();
    s_audio.pump = 0;
  }
  lock();
  for (int i = 0; i < CACHE_ENTRIES; i++) {
    sound_free(&s_audio.cache[i]);
    s_audio.cache[i].id = 0;
  }
  for (int i = 0; i < MAX_POOL_VOICES; i++) {
    s_audio.pool[i].on = 0;
    s_audio.pool[i].snd = NULL;
  }
  for (int i = 0; i < MAX_BIG_VOICES; i++) {
    s_audio.big[i].on = 0;
    s_audio.big[i].snd = NULL;
  }
  s_audio.open = 0;
  unlock();
}

void schp_audio_set_sound_count(int total, int per_instance) {
  if (total > 0)
    s_audio.total = total;
  s_audio.per_instance = per_instance > 0 ? per_instance : 1;
  debugPrintf("[audio] %d sound ids, %d instances\n", s_audio.total, s_audio.per_instance);
}

int schp_audio_total_sounds(void) { return s_audio.total; }
int schp_audio_sounds_per_instance(void) { return s_audio.per_instance; }

/* Java answers 0 for "loaded" and -1 for "not"; the wrappers below answer the
 * engine's own convention. */
int schp_audio_is_loaded(int id, int inst) {
  (void)inst;
  lock();
  const int slot = sound_open(id, 0, 0);
  unlock();
  return slot >= 0;
}

int schp_audio_is_loaded_big(int id) {
  lock();
  const int slot = sound_open(id, 1, 0);
  unlock();
  return slot >= 0;
}

int schp_audio_is_playing(int id) {
  int on = 0;
  lock();
  Voice *v = find_voice(1, id, 0);
  if (v && !v->paused)
    on = 1;
  if (!on) {
    Voice *p = find_voice(0, id, 0);
    /* The pool set has one voice per (id, instance), so scan the ids. */
    for (int i = 0; i < MAX_POOL_VOICES && !on; i++)
      if (s_audio.pool[i].on && s_audio.pool[i].id == id && !s_audio.pool[i].paused)
        on = 1;
    (void)p;
  }
  unlock();
  return on;
}

/* Java's playSoundBig(id, vol, loop): the volume collapses to 0.8 above 512
 * and 0.1 otherwise, then scales by the id's group volume. */
static float java_volume(float vol) { return (vol > 512.0f ? 0.8f : 0.1f); }

int schp_audio_play(int id, int inst, float vol) {
  if (!s_audio.open || id < 0 || id >= s_audio.total)
    return 0;
  lock();
  const int slot = sound_open(id, 0, 1);
  unlock();
  if (slot < 0)
    return 0;
  lock();
  Voice *v = find_voice(0, id, inst);
  if (!v)
    v = alloc_voice(0);
  voice_start(v, &s_audio.cache[slot], 0, id, inst, java_volume(vol) * id_gain(id), 0);
  unlock();
  return 1;
}

int schp_audio_play_big(int id, float vol, int loop) {
  if (!s_audio.open || id < 0 || id >= s_audio.total)
    return 0;
  lock();
  const int slot = sound_open(id, 1, 1);
  unlock();
  if (slot < 0)
    return 0;
  lock();
  Voice *v = find_voice(1, id, 0);
  if (!v)
    v = alloc_voice(1);
  voice_start(v, &s_audio.cache[slot], 1, id, 0, java_volume(vol) * id_gain(id), loop);
  unlock();
  return 1;
}

void schp_audio_stop(int id, int inst) {
  lock();
  Voice *v = find_voice(0, id, inst);
  if (v)
    voice_stop(v);
  unlock();
}

void schp_audio_stop_big(int id) {
  lock();
  Voice *v = find_voice(1, id, 0);
  if (v)
    voice_stop(v);
  unlock();
}

void schp_audio_pause(int id, int inst) {
  lock();
  Voice *v = find_voice(0, id, inst);
  if (v)
    v->paused = 1;
  unlock();
}

void schp_audio_pause_big(int id) {
  lock();
  Voice *v = find_voice(1, id, 0);
  if (v)
    v->paused = 1;
  unlock();
}

void schp_audio_resume(int id, int inst) {
  lock();
  Voice *v = find_voice(0, id, inst);
  if (v)
    v->paused = 0;
  unlock();
}

void schp_audio_resume_big(int id) {
  lock();
  Voice *v = find_voice(1, id, 0);
  if (v)
    v->paused = 0;
  unlock();
}

/* setVolume(IIF) is empty in Java too: the mix has no per-id volume there. */
void schp_audio_set_volume(int id, int inst, float v) {
  (void)id, (void)inst, (void)v;
}

/* setVolumeBig(group, v): 1 = music (ids 282..394), 2 = sfx (the rest). */
void schp_audio_set_volume_big(int group, float v) {
  if (group < 0 || group > 2)
    return;
  lock();
  s_audio.group[group] = v;
  unlock();
}

float schp_audio_get_volume_big(int group) {
  if (group < 0 || group > 2)
    return 0.0f;
  return s_audio.group[group];
}

void schp_audio_set_pitch(int id, int inst, float v) {
  lock();
  Voice *voice = find_voice(0, id, inst);
  if (voice && voice->snd) {
    const float base = (float)voice->snd->rate / (float)OUT_RATE;
    voice->step = base * (v > 0.01f ? (v > 512.0f ? 2.0f : v) : 0.01f);
  }
  unlock();
}

/* resetSound(I) is empty in Java; the port stops the id, which is what the
 * engine expects to happen after a video. */
void schp_audio_reset(int id) {
  schp_audio_stop_big(id);
  lock();
  for (int i = 0; i < MAX_POOL_VOICES; i++)
    if (s_audio.pool[i].on && s_audio.pool[i].id == id)
      voice_stop(&s_audio.pool[i]);
  unlock();
}

void schp_audio_stop_all(void) {
  lock();
  for (int i = 0; i < MAX_POOL_VOICES; i++)
    if (s_audio.pool[i].on)
      voice_stop(&s_audio.pool[i]);
  for (int i = 0; i < MAX_BIG_VOICES; i++)
    if (s_audio.big[i].on)
      voice_stop(&s_audio.big[i]);
  unlock();
}

/* stopAllPool(int keep): stop every pool voice except `keep`. */
void schp_audio_stop_all_pool(int keep) {
  lock();
  for (int i = 0; i < MAX_POOL_VOICES; i++)
    if (s_audio.pool[i].on && s_audio.pool[i].id != keep)
      voice_stop(&s_audio.pool[i]);
  unlock();
}

/* stopAllBig(int keep): the same for the Big streams. */
void schp_audio_stop_all_big(int keep) {
  lock();
  for (int i = 0; i < MAX_BIG_VOICES; i++)
    if (s_audio.big[i].on && s_audio.big[i].id != keep)
      voice_stop(&s_audio.big[i]);
  unlock();
}

/* The three ranges the Java layer stops by (see GLMediaPlayer.stopAllSfx). */
void schp_audio_stop_all_sfx(void) {
  lock();
  for (int i = 0; i < MAX_BIG_VOICES; i++)
    if (s_audio.big[i].on && s_audio.big[i].id <= ID_SFX_END)
      voice_stop(&s_audio.big[i]);
  for (int i = 0; i < MAX_POOL_VOICES; i++)
    if (s_audio.pool[i].on)
      voice_stop(&s_audio.pool[i]);
  unlock();
}

void schp_audio_stop_all_music(void) {
  lock();
  for (int i = 0; i < MAX_BIG_VOICES; i++)
    if (s_audio.big[i].on && s_audio.big[i].id > ID_SFX_END &&
        s_audio.big[i].id <= ID_MUSIC_END)
      voice_stop(&s_audio.big[i]);
  unlock();
}

void schp_audio_stop_all_voice(void) {
  lock();
  for (int i = 0; i < MAX_BIG_VOICES; i++)
    if (s_audio.big[i].on && (s_audio.big[i].id >= 276 && s_audio.big[i].id <= ID_SFX_END))
      voice_stop(&s_audio.big[i]);
    else if (s_audio.big[i].on && s_audio.big[i].id > ID_MUSIC_END)
      voice_stop(&s_audio.big[i]);
  unlock();
}

void schp_audio_destroy_pools(void) {
  schp_audio_stop_all();
  lock();
  for (int i = 0; i < CACHE_ENTRIES; i++)
    if (s_audio.cache[i].refs == 0) {
      sound_free(&s_audio.cache[i]);
      s_audio.cache[i].id = 0;
    }
  unlock();
}

void schp_audio_init_pool_array(void) {}

void schp_audio_refresh_pools(void) {}

/* The engine asks Java to re-apply the volumes it set; they already are. */
void schp_audio_update_volume(void) {}

void schp_audio_set_master(float v) { s_audio.master = v > 0.0f ? v : 0.0f; }
