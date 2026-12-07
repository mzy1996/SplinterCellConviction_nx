# Splinter Cell Conviction — Nintendo Switch

**English** | [中文](README.zh-CN.md) · [Reverse-engineering notes](docs/RE_NOTES.md) · [Port status](docs/PORT_STATUS.md)

An unofficial port of Gameloft's *Tom Clancy's Splinter Cell: Conviction*
(the Android 3.0.4 universal release, `com.gameloft.android.GAND.GloftSCHP`) to the
Nintendo Switch. The game's own 32-bit ARM engine (`libschp.so`) runs as an
AArch32 process on the console, with libnx32 underneath and Mesa's nouveau
driver for graphics. No emulator, no Java VM: this is the game's own code,
running natively.

```
64-bit launcher NRO  ──installs──▶  32-bit game program (ExeFS override)
      (libnx)                          libnx32 + Mesa 32-bit (nouveau)
```

The engine is Gameloft's in-house Irrlicht fork — the same family as *N.O.V.A.*
and *Modern Combat: Sandstorm*. It is **OpenGL ES 1.1 fixed function**: 95
`gl*` imports and not one shader call. The Java layer it expects is answered in
C: its JNI callbacks are served by a table of handlers, which is what makes its
resource loader, audio and device queries work.

## Status

Version **0.0.1**. What is proven here, and what is not:

| | |
|---|---|
| 32-bit game program (NSO + NPDM + NSP) | builds; `check_nso.py` / `check_npdm.py` pass |
| 64-bit launcher NRO | builds, icon embedded |
| Import binding | 214 imports, **119 bound, 0 missing** (95 `gl*` left to the GL layer) |
| Engine names, Java names | **18/18 natives and 48/48 Java methods** found (`tools/check_port.py`) |
| Boot sequence | **reconstructed from the dex**, byte for byte (see `docs/analysis/B_java_layer.md`) |
| First hardware run | **not yet** — no console was used to write this |

Read [docs/PORT_STATUS.md](docs/PORT_STATUS.md) before reporting a bug: it says
exactly which parts were read out of the game and which are a port decision.

## What you need

* The game's APK — the **universal (HD) 3.0.4** build carrying
  `lib/armeabi/libschp.so` (7 940 271 bytes).
* The game's data, about **420 MB**, keeping the phone's own folder name:
  `gameloft/games/SCHP/`.
* A Switch with Atmosphère (32-bit homebrew support) and a launcher that can
  install a forwarder for an NRO (sphaira, or any equivalent).

Nothing of the game is in this repository: no APK, no data, no textures.

## Install

1. Unpack the release zip at the root of your SD card, so that
   `sdmc:/switch/SplinterCellConviction_nx/` holds the NRO.
2. Copy **your own** game files in, next to the NRO:
   - the APK (any file name — it only has to contain `lib/armeabi/libschp.so`);
   - the data folder, as it sits on the phone:
     `gameloft/games/SCHP/data/{entities.pack, sprites.pack, menus.pack,
     strings.pack, particles.pack, location_01_malta.pack, ..., sound/, igp/,
     intro/}`.
3. Start `SplinterCellConviction_nx.nro` from the Homebrew Menu. On the first
   start it installs the 32-bit program as its own HOME-menu icon (an
   Atmosphère ExeFS override) and starts it. From then on the icon is the way
   in.

```
sdmc:/switch/SplinterCellConviction_nx/
    SplinterCellConviction_nx.nro
    <your game>.apk
    gameloft/games/SCHP/
        data/entities.pack  data/sprites.pack  data/menus.pack
        data/strings.pack   data/particles.pack  data/editor.pack
        data/location_01_malta.pack  ... location_06_Whitehouse_interior.pack
        data/sound/raw_000.ogg ... raw_680.ogg     (681 files)
        data/igp/  data/intro/  data/_save.dat  data/_settings.dat
```

The engine reads its data by the phone's own path
(`/sdcard/gameloft/games/SCHP/data/...`); the runtime maps that prefix into the
game folder, and `source/schp_path.c` covers the shapes that match neither rule.

## Language: Simplified Chinese by default

This data set ships **Simplified Chinese** text (`*_CH.bin` / `*_CH.off` in
`strings.pack`, plus `font_message_ch.bsprite` and the `font_3D_ch_SPACE_PVRTC`
atlas), and the engine's string loader has eight language slots:

```
0 en  1 fr  2 de  3 es  4 it  5 jp  6 kr  7 ch
```

The Android Java layer could only ever produce 0–5, so Chinese was unreachable
on a phone. The port passes **7** and the game comes up in Chinese; the seven
other slots are one line away in `config.ini` (`[game] language`), and `auto`
follows the console. Nothing is translated or patched: it is the game's own
Chinese text.

## Controls

The game is played entirely on its own **on-screen HUD**, so every Switch
button is a touch (or a key) at the control it stands for, in the engine's own
854×480 space — the same thing the phone's `onTouchEvent` forwarded
(`nativeOnTouch(source, type, x, 540-y, pointerId)`).

| Switch | Action | The HUD control |
|---|---|---|
| **left stick** | move | the movement stick, centre (110, 370) |
| **right stick** | look | drag across empty screen, centre (427, 240) |
| **ZR** | fire | (742, 380) |
| **ZL** | aim | (800, 300) |
| **B** | crouch / take cover | (700, 430) |
| **A** | contextual action | (790, 430) |
| **X** | jump / climb | (640, 440) |
| **Y** | reload | the weapon widget, (795, 24) |
| **+** | pause | (30, 24) |
| **−** | Android BACK | key code 4 |
| **D-pad** | Android D-pad | key codes 19/20/21/22 |
| **touch screen** | menus | passed through |

The HUD positions are a first guess from this engine family's layout: they were
not measured on hardware. Every one of them is in `config.ini` under
`[controls]`, so a control that sits a few pixels off is corrected there,
without rebuilding.

## Icon

The launcher NRO's icon is the game's own APK drawable — Sam Fisher's face with
the "Tom Clancy's / HD / Splinter Cell Conviction" lettering,
`res/drawable/icon.png` (170×170 RGBA, corners punched out). The transparent
corners are composited onto black, which is what a HOME-menu icon looks like on
the other ports, and the upscale to 512×512 is sharpened a little, because
170 px is small for the job.

```sh
python3 tools/make_icon.py          # needs Pillow; reads the APK in work/apk
./launcher/build.sh                 # puts it into launcher/SplinterCellConviction_nx.nro
```

`launcher/icon.jpg` is checked in, so a build works without Pillow; only
regenerating it needs the module (`--apk`, `--size`, `--background`, `--quality`).
## config.ini

Written on the first start, next to the NRO.

| option | |
|---|---|
| `[display] resolution` | `720`, `1080` or `auto` |
| `[display] fps` | `60` or `30` |
| `[display] engine_width` / `engine_height` | the surface the engine is told it has (854×480, the Xperia Play's) |
| `[game] language` | `ch` (default), `en fr de es it jp kr`, or `auto` |
| `[game] device_profile` | what `GameRenderer.isMotoPhone()` answers: **14** = Xperia Play R800 |
| `[controls]` | the HUD positions, `look_sensitivity`, `invert_y`, `deadzone` |
| `[debug] log_java_calls`, `show_buttons`, `boot_log_on_screen` | diagnosis |

## Building

Requires devkitPro with devkitARM and devkitA64, MSYS2, `libnx32` at
`$(DEVKITPRO)/libnx32`, and Mesa 20.1 cross-built for AArch32 in `portlibs32/`
(the sibling ports' `deps/` and `portlibs32/` provide both).

```sh
./build.sh              # the 32-bit game program → SplinterCellConviction_nx.nsp
./launcher/build.sh     # the 64-bit launcher NRO → launcher/SplinterCellConviction_nx.nro
./package.sh            # both, plus dist/SplinterCellConviction_nx_sd_v<version>.zip
```

`build.sh` ends with the port's own artifact checks (`tools/check_nso.py`,
`tools/check_npdm.py`) and, when the APK has been extracted into `work/apk`,
`tools/check_port.py`, so a broken NSO or a misspelt engine symbol fails the
build instead of the console.

The import table is generated: `tools/gen_needed.py` refreshes
`tools/imports_needed.txt` from the APK's library, and
`tools/gen_imports_local.py` writes `source/imports.c`.

## How it works

| path | |
|---|---|
| `source/` | the port: boot sequence, JNI answers, GL, PVRTC, audio, input, config |
| `launcher/` | the 64-bit NRO that installs and starts the 32-bit program |
| `runtime/` | the android32/dcr32 runtime this port is built on (vendored) |
| `portlibs32/` | Mesa 20.1 (nouveau) cross-built for AArch32 |
| `tools/` | build, packaging, checking and the analysis aids |
| `docs/` | what was read out of the APK and the engine, and the port's status |

The engine is told its surface is the Xperia Play's 854×480 (the size this
data set was authored for) and the port scales `glViewport`/`glScissor` on the window by 1.333
to fill 1280×720 — both are 16:9.

**Textures.** The `.pack` files are ordinary ZIP archives that the engine reads
itself (its own `CZipReader`). Two texture shapes come out of them:

* plain TGA (menus, sprites, particles): 18-byte header, 24 or 32 bpp, uploaded
  through `glTexImage2D` as `GL_RGBA`/`GL_UNSIGNED_BYTE`;
* **PVRTC 4 bpp** (all 589 textures inside the `location_*.pack` files), behind
  a `BTEXpvr` wrapper: the Switch's GPU cannot sample PVRTC, and Mesa has no
  `GL_IMG_texture_compression_pvrtc`, so `source/schp_pvrtc.c` decodes them to
  RGBA8 and uploads those (`source/schp_gl.c`).

**Video.** Two layers, in this order:

* the port plays **`Intro.mjpeg`** before the engine's first frame
  (`source/schp_intro.c`), from the video you own:

  ```sh
  python3 tools/make_intro.py Intro.mp4 Intro.mjpeg
  ```

  Any button or a touch skips it; `[video] skip_intro = true` skips it whole.
  Without the file the engine starts straight away.
* the engine then plays **its own logo sequence**, the `logo_splash` /
  `ubisoft` sprites inside `sprites.pack` (the GameIntro state draws them), so
  the Gameloft/Ubisoft splash comes right after the film. The two MP4s the
  engine can also ask about (`loadMovie` / `isVideoCompleted`) are answered as
  already finished, since decoding them needs the MediaPlayer this console does
  not have.

**Audio.** The Java layer loaded `data/sound/raw_%03d.ogg` with a SoundPool and
one MediaPlayer per id; the port decodes the Ogg files it is asked for
(`stb_vorbis`), keeps them in an LRU cache and mixes them onto audout at 48 kHz
stereo (`source/schp_audio.c`). The Java volume model is kept: `playSoundBig`'s
volume collapses to 0.8 above 512 and 0.1 otherwise, times the group volume
(1 = music, 2 = sfx). `[audio] master` in `config.ini` lifts the whole mix.

`docs/RE_NOTES.md` has the rest: the boot sequence recovered from
`classes.dex`, the JNI method table found in the engine's disassembly, the pack
and texture formats, and the controls.

## Credits

* [android32 / dcr32](https://github.com/aks796/android32) — the 32-bit runtime
  this port is built on.
* The sibling ports this one follows: `RainbowSixVanguard_nx` for the port
  layer's shape and its GL/input/config conventions, `nova_nx` and `MC2BP_NX`
  for the MJPEG intro player, the PVRTC decoder and the GLES 1.1 handling of
  this same engine family.
* Mesa (nouveau), libnx32, libnx, devkitPro.
* `stb_vorbis` and `stb_image` (public domain).

*Tom Clancy's Splinter Cell: Conviction* and all of its assets are
© Gameloft / Ubisoft. This repository contains none of them; the port's own
code is MIT — see [LICENSE](LICENSE).
