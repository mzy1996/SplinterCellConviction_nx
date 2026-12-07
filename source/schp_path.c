/* schp_path.c -- where the engine looks for its data vs. where the SD card
 * puts it.
 *
 * The engine builds its paths from the phone's data folder and never
 * chdir()s (libschp.so imports getcwd but not chdir), so on the phone every
 * open looked like one of:
 *
 *   /sdcard/gameloft/games/SCHP/data/entities.pack
 *   sdcard/gameloft/games/SCHP/data/intro/logo.mp4
 *   entities.pack                      (relative, after its own base is set)
 *   igp/font_hud_image.mp3
 *
 * The runtime maps the <shared storage>/gameloft/... prefix into the game
 * folder (RT_PATH_SD_SUBDIRS "gameloft"), and port_load points the guest
 * working directory at /sdcard/gameloft/games/SCHP/data, which the runtime
 * resolves the same way. What is left for this hook is the shapes that match
 * neither rule -- the ones that carry the whole "sdcard/gameloft/..." prefix
 * without a leading slash, and a data-relative name that arrives while the
 * guest cwd is elsewhere. Each is rewritten only when the rewrite is a file
 * that exists, so a legitimate path is never changed.
 *
 * MIT.
 */
#include <stdio.h>
#include <string.h>

#include "dcr_path.h"
#include "dcr_setup.h"
#include "rt_settings.h"
#include "schp.h"
#include "util.h"

/* The folder name the data keeps on the phone; it is also the name the SD
 * card must use, because the engine's own strings carry it. */
#define GAME_DIR "gameloft/games/SCHP"

static int exists(const char *p) { return p && rt_file_size(p) > 0; }

static unsigned g_fixups;

static int try_candidate(const char *real, const char *cand, char *out, size_t cap) {
  if (!exists(cand))
    return 0;
  if (g_fixups < 16) {
    g_fixups++;
    debugPrintf("[path] fixup %s -> %s\n", real, cand);
  }
  snprintf(out, cap, "%s", cand);
  return 1;
}

const char *port_path_fixup(const char *real, char *out, size_t cap) {
  if (!real || !out || !cap)
    return real;
  const char *root = dcr_game_root();
  char cand[DCR_PATH_MAX];

  /* "/sdcard/gameloft/..." "storage/emulated/0/gameloft/..." and friends:
   * anything that still carries a shared-storage prefix in front of the game
   * folder becomes <root>/gameloft/... . */
  static const char *const marks[] = {"/sdcard/", "sdcard/", "/storage/emulated/0/",
                                      "storage/emulated/0/", "/mnt/sdcard/", "mnt/sdcard/",
                                      "/storage/sdcard0/", "storage/sdcard0/"};
  for (unsigned i = 0; i < sizeof marks / sizeof marks[0]; i++) {
    const char *hit = strstr(real, marks[i]);
    if (!hit)
      continue;
    const char *tail = hit + strlen(marks[i]);
    if (strncmp(tail, "gameloft/", 9) != 0)
      continue;
    snprintf(cand, sizeof cand, "%s/%s", root, tail);
    if (try_candidate(real, cand, out, cap))
      return out;
  }

  /* The game folder itself, under any other prefix ("/data/gameloft/..."). */
  {
    const char *hit = strstr(real, GAME_DIR);
    if (hit && (hit == real || hit[-1] == '/' || hit[-1] == '\\')) {
      snprintf(cand, sizeof cand, "%s/%s", root, hit);
      if (try_candidate(real, cand, out, cap))
        return out;
    }
  }

  /* A name relative to the engine's data folder ("entities.pack",
   * "strings.pack", "data/...", "igp/...", "sound/..."), arriving while the
   * guest cwd is not the data folder. */
  if (real[0] != '/' && real[0] != '\\') {
    snprintf(cand, sizeof cand, "%s/%s/data/%s", root, GAME_DIR, real);
    if (try_candidate(real, cand, out, cap))
      return out;
    snprintf(cand, sizeof cand, "%s/%s/%s", root, GAME_DIR, real);
    if (try_candidate(real, cand, out, cap))
      return out;
  } else if (!strncmp(real, "/data/", 6)) {
    snprintf(cand, sizeof cand, "%s/%s/%s", root, GAME_DIR, real + 1);
    if (try_candidate(real, cand, out, cap))
      return out;
  }
  return real;
}

/* The three packs the engine opens before its first frame, plus the sound
 * folder its audio thread starts reading immediately. `dir` is relative to
 * the game root ("gameloft/games/SCHP"). */
int schp_data_files_present(const char *dir) {
  static const char *const need[] = {"data/entities.pack", "data/sprites.pack",
                                     "data/menus.pack", "data/strings.pack"};
  char path[DCR_PATH_MAX];
  for (unsigned i = 0; i < sizeof need / sizeof need[0]; i++) {
    snprintf(path, sizeof path, "%s/%s/%s", dcr_game_root(), dir, need[i]);
    if (!exists(path))
      return 0;
  }
  return 1;
}
