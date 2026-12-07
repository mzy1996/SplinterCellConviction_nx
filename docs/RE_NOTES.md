# Reverse-engineering notes — Splinter Cell Conviction (Android 3.2.2)

Everything here was read out of the APK and its engine library. The three
full-length reports the port was written from are in [`analysis/`](analysis/):

| report | what it covers |
|---|---|
| [`analysis/B_java_layer.md`](analysis/B_java_layer.md) | the dex: every native declaration, the boot sequence, GLMediaPlayer/GLSoundPool, the video flow, the JNI callback map, device/language queries |
| [`analysis/C_data_formats.md`](analysis/C_data_formats.md) | the data: `.pack` ZIP census, the TGA and `BTEXpvr`/PVRTC texture layouts, `.bsprite`, the `igp/` module, Ogg sounds, the MP4s, every path the engine opens |
| [`analysis/D_engine_disassembly.md`](analysis/D_engine_disassembly.md) | the engine binary: the cached jmethodIDs, who swaps buffers, the texture constants, key codes, the touch encoding, `nativeGetTotalSounds`, the screen-size globals, the language switch |

## The APK

`Splinter Cell Conviction [3.2.2].apk` — package
`com.gameloft.android.GAND.GloftSCHP`, version 3.2.2 (`res/raw/infoversion.txt`).

| entry | |
|---|---|
| `lib/armeabi-v7a/libschp.so` | 4 371 571 bytes — the engine (SONAME `libscc.so`) |
| `classes.dex` | 102 classes; the Java layer the engine talks to |
| `res/raw/{data.txt,pack.info,serialkey.txt}` | the pack URLs and the (never-used) DRM key |

The engine's imports are the shape of the port: `libc`, `libstdc++`, `libm`,
**`libGLESv1_CM`**, `libdl`, `liblog` — no EGL, no shaders, no OpenSL ES.

## The boot sequence (from the dex)

```
System.loadLibrary("schp")

SCHP.onCreate             nativeGetInfo(country, deviceId,
                                       manufacturer + "_" + model, release)
                          nativeInit(navBarHidden)
                          -> new GameGLSurfaceView (the surface, later)

GameRenderer.onSurfaceCreated
                          nativeInit(profile, displayWidth, displayHeight, language)
                            profile  = GameRenderer.isMotoPhone()  (14 = Xperia Play R800)
                            language = SCHP.GetDeviceLanguage()    (0..5 in Java)
                          GLMediaPlayer.init() -> nativeInit(0)
                                                -> nativeGetTotalSounds()          = 681
                                                -> nativeGetTotalSoundsOfSameInstance() = 0
                          GLSoundPool.init(context)      (Java-side only)

GameRenderer.onSurfaceChanged   nativeResize(w, h)     (the library's only glViewport)
GameRenderer.onDrawFrame        nativeRender()         (glFlush only; the Java side swapped)
GameGLSurfaceView.onTouchEvent  nativeOnTouch(source, type, x, 540 - y, pointerId)
SCHP.onKeyDown / onKeyUp        nativeOnKeyDown/Up(keyCode, scanCode)
```

`GLResLoader.init()`, `GLUtils$Device.init()` and `GLiveMain.init()` are declared
native but never called and never exported — the port must not call them.

## The JNI surface (from the disassembly)

There is no `FindClass` in the engine: it caches its jmethodIDs against the
`jclass` argument of its own static natives. Two caches:

* `SCHP_nativeInit` → `sendAppToBackground()V`, `Exit()V`,
  `DebugLog(String)V`, `LaunchGetGames(I)V`, `GetCurrentTime()J`, `Pause()V`,
  `isWifiEnabled()I`;
* `GLMediaPlayer_nativeInit` → 41 ids: the whole sound layer (`isSoundLoaded(II)I`,
  `playSoundBig(IFZ)V`, `setVolumeBig(IF)V`, `stopAllSfx()V`, …), the video
  (`loadMovie(String)V`, `isVideoCompleted()I`, `resetVideo()V`, `Paused()V`)
  and the market/device queries.

Plus `android/view/ViewRoot.setProcessPositionEvents(Z)V` (the one FindClass)
and `GameRenderer.isMotoPhone()I`.

## The language index

`CStrings::InitStringPack` switches on **eight** slots, from the fifth argument
of `GameRenderer.nativeInit`:

```
0 en  1 fr  2 de  3 es  4 it  5 jp  6 kr  7 ch
```

The Java layer only ever produced 0–5 (its `GetDeviceLanguage()` has no Chinese
case), so index 7 is the port's door to the game's own Simplified Chinese text:
`strings.pack` ships `*_CH.bin`/`*_CH.off`, and the engine loads
`font_message_ch.bsprite` and the `font_3D_ch_SPACE_PVRTC` atlas for it.

## The data

`gameloft/games/SCHP/data/`:

* `*.pack` are **ordinary ZIP archives** the engine reads through its own
  Irrlicht `CZipReader` (stored, except `strings.pack` which is deflated).
  3 840 entries, 416 MB uncompressed.
* textures are either plain 18-byte-header TGA (24/32 bpp, `glTexImage2D`
  `GL_RGBA`) or **`BTEXpvr` + PVRTC 4 bpp** — all 589 textures in the
  `location_*.pack` files. `glCompressedTexImage2D` with `0x8C02`/`0x8C03` is
  the path that carries them, so the port decodes PVRTC itself.
* text: `strings.pack` holds `*_<LANG>.bin` (UTF-16LE strings, NUL-separated,
  with `\x04`/`\x02` emphasis markers) and `*_<LANG>.off` (a u16 offset table).
* sound: `data/sound/raw_%03d.ogg`, 681 bare Ogg Vorbis files (44.1 kHz mostly;
  22.05, 24, 32 and 48 kHz too; 201 stereo, 480 mono).
* `data/igp/` is Gameloft's cross-promotion module ("IGP"): its `*.mp3` files
  are PNG images behind the engine's `%s/%s_image.mp3` name pattern.
* video: `data/intro/logo.mp4` (854×480, MPEG-4 Part 2, 30 fps, 7.3 s) and
  `SC5_intro_854.mp4` (854×480, 25 fps, 115 s).

## The screen and the touch space

`GameRenderer.nativeInit` stores its width/height at `0x316ad8`/`0x316ae0` and
`nativeResize` is the only `glViewport` call in the library. The Java touch path
flips Y against the hard-coded **540**. The port renders at the Xperia Play's
**854×480** -- the size this data set was authored for -- and the GL layer
scales the viewport to the window (both are 16:9).

## What the port answers

`source/schp_jni.c` is the table: every method above is answered in C.
`source/schp_audio.c` loads and mixes the Ogg files the engine asks for,
`source/schp_gl.c` makes the ES 1.1 context and scales the viewport,
`source/schp_pvrtc.c` decodes the PVRTC textures, and `source/schp_input.c`
turns the pad into the touches and key codes the engine's own HUD expects. The
videos are the engine's own (`data/intro/*.mp4`): the port carries no player.
