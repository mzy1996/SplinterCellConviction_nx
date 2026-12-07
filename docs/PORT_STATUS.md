# Port status — Splinter Cell Conviction for Nintendo Switch

Version 0.0.1. This port was written without a console, from the game's own
APK. What that means, honestly:

## Proven here

| | evidence |
|---|---|
| The 32-bit program builds and links | `./build.sh` → `SplinterCellConviction_nx.nsp` |
| Its NSO is well formed | `tools/check_nso.py`: 3 segments, hashes, sizes match the ELF |
| The NSP is installable and retargetable | `tools/check_npdm.py`: program id `0x01000000000010D6`, `is_64_bit=0` |
| The 64-bit launcher builds | `./launcher/build.sh` → `launcher/SplinterCellConviction_nx.nro` |
| Every engine import has a landing place | 214 imports, **119 bound, 0 missing**; the 95 `gl*` are served by the GL layer |
| Every engine symbol the port calls exists | `tools/check_port.py`: 18/18 natives |
| Every Java method the port answers exists | `tools/check_port.py`: 48/48 methods |
| The boot order | reconstructed from `classes.dex`, quoted in `docs/analysis/B_java_layer.md` |
| The texture formats | proven byte by byte in `docs/analysis/C_data_formats.md` |
| The language switch | disassembled: `cmp r6,#7` + 8-way `tbb`, index 7 = Chinese |
| the PVRTC decoder | `schp_pvrtc.c` is the decoder the sibling ports validated on hardware |

## First hardware run (recorded here)

The debug.log of the first run on a console, in order:

* boot, setup from the APK, `classlib` list, `libschp.so` mapped, the data
  folder found, the guest cwd set -- all as designed;
* the OES aliases resolved (`glGenFramebuffersOES -> glGenFramebuffers`, ...);
* `[egl] GLES 1 context, window 1280x720, engine 854x480`, nouveau NV120,
  `OpenGL ES-CM 1.1 Mesa 20.1.0-rc3`;
* the port's MJPEG intro's file opened (3697 frames, 1024x768 at 30/1), its
  texture allocated, the audio pump started, the viewport set -- **and then the
  log stopped, with a black screen.** (That player has since been removed: the
  engine plays its own videos.)

That last line was the whole bug: the first `glTexEnvi` call (the intro's
`GL_REPLACE` texture setup) went into the `GL_COMBINE` wrapper in
`schp_gl_oes.c`, which re-resolved `glTexEnvi` through `dcr_gl_lookup` -- and
that answers the wrapper itself, so it called itself forever and overflowed the
stack. The fix is to keep the driver's own pointer handed in by
`port_gl_wrap` and never look it up again. The same run also showed the APK's
package is `...GloftSCHP.ML` (fixed) and the engine being told 854x480 (kept:
it is the size this data set was authored for).

**The base package was later switched** from the Xperia Play build (3.2.2,
`lib/armeabi-v7a/libschp.so`, 4 371 571 bytes) to the universal/HD one (3.0.4,
`lib/armeabi/libschp.so`, 7 940 271 bytes): same package, same JNI prefix, same
`GameRenderer.nativeInit(IIII)`, and 18 of the 20 natives (the configuration
and touchpad ones are gone). Two signatures did change shape:
`GameGLSurfaceView.nativeOnTouch` no longer takes the leading `source` int, and
`SCHP.nativeInit`/`nativeOnKeyDown`/`nativeOnKeyUp` take one int less -- so the
port's touch call still sends `source` where the new engine reads the action
and has to be shifted before the HUD can work. The universal engine is
soft-float, which is why 21 `__aeabi_*` helpers joined the import table as
passthroughs. The comparison is in `docs/analysis/E_universal_build.md`.

## Not proven yet

1. **The first frame.** Nothing here has drawn a picture. The three things to
   watch in `debug.log`, in order:
   * `[egl] GLES 1 context, window 1280x720, engine 854x480` — if instead there
     is a `no usable window config` line, the EGL config list in `schp_gl.c` is
     what to widen;
   * `[schp] GameRenderer.nativeInit(14, 854, 480, 7)`, then the first
     `[gl] glViewport(...)` lines (the engine's own size, then the scaled one);
   * `frame 1 presented`.
2. **The HUD positions.** Every synthetic touch lands at a coordinate in
   `config.ini`'s `[controls]` block. They are this engine family's usual layout,
   not measurements of this game's HUD. If a button does nothing, that is the
   tuning: `[debug] show_buttons = true` draws a cross where each touch lands.
3. **Textures.** The PVRTC decode is the one path with real risk: if the location
   levels come out in coloured blocks, `[debug] gl_log = true` will show the
   `[gl] PVRTC WxH level N format 0x8C0x -> RGBA` lines, and the 2/4 bpp
   decision is the first thing to question.
4. **Audio.** The Ogg files decode with `stb_vorbis` on the host side too, so the
   mix should work; the volume model is Java's own (0.1 / 0.8 × group), which is
   quiet by design — `[audio] master` lifts it.
5. **The device profile.** 14 (Xperia Play R800) is what the data set was built
   for; `[game] device_profile` switches it if the engine's quality choices look
   wrong for another profile.

## Deliberately absent

* Nothing of the game ships here. No APK, no data, no textures, no intro.
* The market/GLLive/IGP integrations answer as "not available", the way a
  decommissioned phone would.
* The DRM path is not implemented because it is dead: `GloftDRM` is never
  instantiated anywhere in the dex.
