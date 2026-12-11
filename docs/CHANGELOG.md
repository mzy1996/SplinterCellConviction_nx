# Changelog

## 0.0.1

First version. The port is written; it has not been through a hardware run yet
(see [PORT_STATUS.md](PORT_STATUS.md)).

* The engine (`lib/armeabi-v7a/libschp.so`, Android 3.2.2) runs as an AArch32
  process on libnx32 + Mesa 20.1 (nouveau), with the android32/dcr32 runtime
  underneath.
* The Java layer is answered in C by name: `GLMediaPlayer` (the whole audio
  layer and the video controls), `SCHP` (background, exit, log, market),
  `GameRenderer.isMotoPhone`, and `android/view/ViewRoot`.
* OpenGL ES 1.1 context, with `glViewport`/`glScissor` scaled from the engine's
  854×480 to the window, and the OES framebuffer entry points aliased onto their
  core equivalents.
* PVRTC 4 bpp decoded to RGBA8 (`source/schp_pvrtc.c`): the 589 textures in the
  `location_*.pack` files are PVRTC, which the console's GPU cannot sample.
* Audio: the 681 `data/sound/raw_%03d.ogg` files decoded with stb_vorbis, cached
  and mixed onto audout at 48 kHz stereo, with the Java layer's own volume model.
* Simplified Chinese by default: the engine's string loader has eight language
  slots and index 7 is the Chinese one the game ships; the Java layer could
  never reach it.
* Video: none of the port's. The engine's GameIntro state plays its own logo
  splash from `sprites.pack`, and the two MP4s it can ask about
  (`nativeLoadMovie`) are answered as already finished, so nothing waits for
  a MediaPlayer this console does not have.
* Touch: the engine's `appOnTouch()` builds its mouse event *the other way
  round* (action 0 lands in `EMIE_LMOUSE_LEFT_UP`, 1 in
  `EMIE_LMOUSE_PRESSED_DOWN`), so a port that passed the natural order sent
  every touch as a button-*up* and the menus ignored them. The input layer
  now sends 1 for a press and 0 for a release, which is a real click. The Y flip the Java layer applied (height - y) is now
  [controls] touch_flip, off by default: the engine hit-tests its menu from
  the top left, and flipping put every tap on the opposite side of the
  screen (the log showed a press at engine y=446 arriving as 34).
* The launcher's HOME-menu icon is the game's own APK drawable (tools/make_icon.py).
* The 64-bit launcher NRO installs the 32-bit program as an ExeFS override.
* Fixes from the first hardware run: the `glTexEnvi` wrapper no longer
  re-resolves itself (that recursion was the black screen after the first
  intro frame), the APK's real package name (`...GloftSCHP.ML`), and the render
  size is the Xperia Play's 854x480 with the GPU scaling the picture to
  1280x720.
* The synthetic touches follow the render size: the `[controls]` layout is
  written in the reference 854x480 and converted to whatever the engine was
  told, and the panel's touches are scaled from the window.
* Checks that run as part of the build: the NSO's segments and hashes, the
  NPDM's program id and bitness, and that every engine symbol and Java method
  the port reaches for exists in the player's own APK.

## Unreleased -- android32 runtime v2.0.0

The shared runtime under 
untime/ is updated from v1 to v2.0.0 (upstream tag
2.0.0, commit 77d96dc5518c62f7e0de3f5a7c4f2c193799d6e2). The way the port is
built and installed does not change: the 64-bit launcher NRO installs the
32-bit ExeFS, the game folder and config.ini stay where they are.

* dcr32.ld: the unwind table's bounds are inside .ARM.exidx again, so C++
  exceptions thrown by the engine are caught instead of aborting.
* SaltyNX status reporting (
t_saltynx.c): with SaltyNX running, Status
  Monitor shows the port's FPS and resolution. Without it, nothing happens.
* The log reaches the SD card while playing (RT_LOG_FLUSH_SECONDS), not only
  at exit, so a crash still leaves the lines that led to it.
* 
t_exit_requested() is what ends the frame loop; the check was already in
  it and now carries a comment saying so.
* PORT_GL stays Mesa, and the runtime's new deko3d renderer (gl_dkgl.c) is
  not used: it needs a library that is not public yet.
