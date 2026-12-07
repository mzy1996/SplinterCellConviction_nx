# Changelog

## 1.0.0

First version. The port is written; it has not been through a hardware run yet
(see [PORT_STATUS.md](PORT_STATUS.md)).

* The engine (`lib/armeabi-v7a/libschp.so`, Android 3.2.2) runs as an AArch32
  process on libnx32 + Mesa 20.1 (nouveau), with the android32/dcr32 runtime
  underneath.
* The Java layer is answered in C by name: `GLMediaPlayer` (the whole audio
  layer and the video controls), `SCHP` (background, exit, log, market),
  `GameRenderer.isMotoPhone`, and `android/view/ViewRoot`.
* OpenGL ES 1.1 context, with `glViewport`/`glScissor` scaled from the engine's
  960×540 to the window, and the OES framebuffer entry points aliased onto their
  core equivalents.
* PVRTC 4 bpp decoded to RGBA8 (`source/schp_pvrtc.c`): the 589 textures in the
  `location_*.pack` files are PVRTC, which the console's GPU cannot sample.
* Audio: the 681 `data/sound/raw_%03d.ogg` files decoded with stb_vorbis, cached
  and mixed onto audout at 48 kHz stereo, with the Java layer's own volume model.
* Simplified Chinese by default: the engine's string loader has eight language
  slots and index 7 is the Chinese one the game ships; the Java layer could
  never reach it.
* The MJPEG intro player from `nova_nx` / `MC2BP_NX`, reading `Intro.mjpeg`.
* The launcher's HOME-menu icon is the game's own APK drawable (tools/make_icon.py).
* The 64-bit launcher NRO installs the 32-bit program as an ExeFS override.
* Checks that run as part of the build: the NSO's segments and hashes, the
  NPDM's program id and bitness, and that every engine symbol and Java method
  the port reaches for exists in the player's own APK.
