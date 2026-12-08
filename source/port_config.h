/* port_config.h -- Splinter Cell Conviction (Android 3.0.4) for Switch.
 *
 * MACROS ONLY: the runtime's exc32.S includes this header through
 * rt_settings.h, so nothing here may be C code.
 *
 * The build this port runs is the Gameloft Android universal (HD) release:
 *
 *   com.gameloft.android.GAND.GloftSCHP.ML  3.0.4
 *   lib/armeabi/libschp.so                  7940271 bytes (SONAME libscc.so)
 *
 * The engine is Gameloft's in-house Irrlicht fork -- the same family as
 * N.O.V.A. 1 and Modern Combat: Sandstorm -- OpenGL ES 1.1 fixed function
 * with no shader entry point at all. Its data lives in
 * <shared storage>/gameloft/games/SCHP/data: the .pack files are ZIP archives
 * (its own CZipReader), the sounds are loose Ogg Vorbis files.
 * MIT.
 */
#ifndef PORT_CONFIG_H
#define PORT_CONFIG_H

#define PORT_TITLE "Splinter Cell Conviction"
#define PORT_NAME  "SplinterCellConviction_nx"

/* The package the APK declares. The runtime's Android path translation
 * (/data/data/<pkg>/files, /data/app/<pkg>-1/base.apk) is built around it. */
#define PORT_PACKAGE "com.gameloft.android.GAND.GloftSCHP"

/* The engine library, as the APK's lib/armeabi entry is named. */
#define SCHP_LIB      "libschp.so"
#define SCHP_LIB_SIZE 4381827UL
#define SCHP_VERSION  "3.2.0"

/* The universal build's ABI directory: the runtime's default is the Xperia
 * Play build's lib/armeabi-v7a/. */
#define PORT_ABI_DIR "lib/armeabi/"

/* The Java namespace the engine exports its natives under. */
#define SCHP_PFX "Java_com_gameloft_android_GAND_GloftSCHP_"
/* 3.2.0's Java package has no .ML suffix, and the engine names its
 * natives after the package: keeping the .ML prefix made every lookup
 * fail ("libschp.so has no GameRenderer_nativeInit: not a Splinter Cell
 * Conviction 3.2.0 engine build?"). */

/* <shared storage>/gameloft/... -> <game folder>/gameloft/...  The engine
 * builds its paths from the phone's data folder
 * (/sdcard/gameloft/games/SCHP/data) and never chdir()s (it does not import
 * chdir), so the folder has to keep its Android name. */
#define RT_PATH_SD_SUBDIRS "gameloft"

/* Folders the engine expects Android to have made for it. */
#define RT_PATH_EXTRA_DIRS                                                               \
  "gameloft", "gameloft/games", "gameloft/games/SCHP", "gameloft/games/SCHP/data"

/* Any APK that carries the engine library is the game's, whatever it is
 * called; the manifest package is checked by the runtime. */
#define PORT_APK_ROLES                                                                   \
  {.what = "the game",                                                                   \
   .name = "Splinter Cell Conviction.apk",                                               \
   .need = (const char *const[]){"lib/armeabi/" SCHP_LIB, NULL},                         \
   .package = "com.gameloft.android.GAND.GloftSCHP",                                     \
   .flags = RT_APK_PACKAGE_PREFIX | RT_APK_PACKAGE_BONUS}

/* The engine's audio is Java-side (GLMediaPlayer/GLSoundPool), not OpenSL ES:
 * slCreateEngine refuses and nothing asks again. */
#define RT_OPENSLES 0

/* The engine's image is 6.1 MiB of code + data and ~200 KiB of .bss; 32 MiB
 * is the runtime default and leaves room for the loader's own structures. */
#define PORT_SO_REGION_BYTES (32u * 1024 * 1024)

#endif /* PORT_CONFIG_H */
