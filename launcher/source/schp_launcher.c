/* schp_launcher.c -- the launcher's pre-flight check for Splinter Cell
 * Conviction, and what it says about the APK.
 *
 * The launcher (64-bit) runs before the 32-bit game program is installed, so
 * it is the only place a player can read what is wrong before anything is
 * written to the SD card. There is one build this port runs (the 3.2.2
 * armeabi-v7a release), so there is no build chooser -- only the data check,
 * the library check and the instructions.
 * MIT.
 */
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <switch.h>

#include "launcher.h"
#include "port_config.h"
#include "rt_apkfind.h"

#define SCHP_LIB_ENTRY "lib/armeabi-v7a/" SCHP_LIB

static int in_game_dir(const char *rel, unsigned long *size) {
  char path[512];
  snprintf(path, sizeof path, "/switch/" PORT_NAME "/%s", rel);
  struct stat st;
  if (stat(path, &st) != 0 || st.st_size <= 0)
    return 0;
  if (size)
    *size = (unsigned long)st.st_size;
  return 1;
}

/* Any installed override: the one piece of evidence a failed start cannot
 * fake (the 32-bit program writes debug.log, but the launcher does not, so
 * before the first successful install there is no log anywhere). */
static int find_override(char *out, size_t cap) {
  DIR *d = opendir("/atmosphere/contents");
  if (!d)
    return 0;
  int n = 0;
  struct dirent *e;
  while ((e = readdir(d))) {
    if (strncmp(e->d_name, "05", 2))
      continue;
    char path[512];
    snprintf(path, sizeof path, "/atmosphere/contents/%s/exefs.nsp", e->d_name);
    struct stat st;
    if (stat(path, &st) == 0 && st.st_size > 0) {
      n++;
      if (out && cap)
        snprintf(out, cap, "%s", e->d_name);
    }
  }
  closedir(d);
  return n;
}

int port_launcher_prepare(void) { return 0; }

int port_launcher_check(char *status, size_t scap, char *help, size_t hcap) {
  static const char *const need[] = {
      "data/entities.pack", "data/sprites.pack", "data/menus.pack",
      "data/strings.pack",  "data/particles.pack"};
  int have = 1;
  for (unsigned i = 0; i < sizeof need / sizeof need[0] && have; i++) {
    char rel[256];
    snprintf(rel, sizeof rel, "gameloft/games/SCHP/%s", need[i]);
    have = in_game_dir(rel, NULL);
  }
  if (have) {
    char ov[256] = "";
    int n = find_override(ov, sizeof ov);
    if (n)
      snprintf(status, scap, "game data: gameloft/games/SCHP | installed: %s", ov);
    else
      snprintf(status, scap, "game data: gameloft/games/SCHP | installed: none yet");
    return 0;
  }
  snprintf(status, scap, "game data: MISSING");
  snprintf(help, hcap,
           "Copy the game's data folder to:\n"
           "  sdmc:/switch/" PORT_NAME "/gameloft/games/SCHP/\n"
           "    data/entities.pack, data/sprites.pack, data/menus.pack,\n"
           "    data/strings.pack, data/particles.pack, data/location_*.pack,\n"
           "    data/sound/, data/igp/, data/intro/ ...");
  return -1;
}

static int find_lib_entry(const RtZipEntry *e, void *ctx) {
  if (!strcmp(e->name, SCHP_LIB_ENTRY)) {
    *(unsigned long *)ctx = e->size;
    return 1; /* stop */
  }
  return 0;
}

void port_launcher_apk_note(const char *apk_path) {
  if (launcher_bar_on() || !apk_path || !apk_path[0])
    return;
  unsigned long size = 0;
  if (rt_zip_walk_path(apk_path, find_lib_entry, &size) != 0 || !size) {
    printf("  engine: no " SCHP_LIB_ENTRY " in this APK\n");
    return;
  }
  printf("  engine: " SCHP_LIB " %lu bytes -- %s\n", size,
         size == SCHP_LIB_SIZE ? "the 3.2.2 armeabi-v7a build" : "an unknown build");
}

void port_launcher_instructions(void) {
  printf("  1. put your Splinter Cell Conviction APK in /switch/" PORT_NAME "\n"
         "     (any file name; it just has to contain\n"
         "     lib/armeabi-v7a/" SCHP_LIB "; the \"engine:\" line above says\n"
         "     whether the one found is the build this port runs)\n");
}

void port_launcher_apk_help(void) {
  printf("\nNo APK with lib/armeabi-v7a/" SCHP_LIB " in /switch/" PORT_NAME ".\n"
         "Copy the game's APK there (any name).\n");
}
