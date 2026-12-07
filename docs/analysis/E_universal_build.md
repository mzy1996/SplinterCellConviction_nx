# The universal (HD) 3.0.4 build — what differs from the Xperia Play 3.2.2 build

**Targets:**
`work/apk/lib/armeabi-v7a/libschp.so` — ELF32 ARM, 4 371 571 bytes (Xperia Play, 3.2.2);
`work/apk2/lib/armeabi/libschp.so` — ELF32 ARM, 7 940 271 bytes (universal/HD, 3.0.4);
`work/apk2/lib/armeabi/libStormGLOFT.so` — ELF32 ARM, 895 968 bytes (new, shipped beside it).

Tools: `arm-none-eabi-{nm,readelf,objdump}` from `C:\devkitPro\devkitARM\bin`; the dex
with `tools/dex.py` (dumped to `work/dex2_dump.txt`, 21 391 lines); the imports with
`tools/gen_needed.py` + `tools/gen_imports_local.py`. Both engines are unstripped, so
every name below is read from `.dynsym`/`.symtab`, not inferred.

This is the evidence for switching the base package. `docs/analysis/D_engine_disassembly.md`
and `docs/analysis/B_java_layer.md` still describe the 3.2.2 build.

## 1. The ELF headers

| | 3.2.2 `armeabi-v7a` | 3.0.4 `armeabi` |
|---|---|---|
| `SONAME` | `libscc.so` | `libscc.so` |
| `DT_NEEDED` | libc, libstdc++, libm, libGLESv1_CM, libdl, liblog | the same six, same order |
| `e_flags` | `0x5000002` | `0x5000002` (soft-float is not flagged; the imports show it) |
| `LOAD` R E | `0x2c924c` (2 921 036 B) | `0x4eb118` (5 157 144 B) |
| `LOAD` RW | `0x255d0` file / `0x4c898` mem | `0x108870` file / `0x13ac10` mem (205 728 B `.bss`) |
| defined `.dynsym` | 12 597 | 12 473 |
| undefined imports | 187 | 214 |

The same SONAME and the same six dependencies mean the loader's import story is
unchanged: nothing new has to be unpacked from the APK except the bigger `libschp.so`.

## 2. The `Java_*` exports: 20 -> 18

Same namespace, same five classes, no new names. Two are gone, and the port never
called either:

| export | 3.2.2 | 3.0.4 |
|---|---|---|
| `Java_..._SCHP_nativeOnConfigurationChanged` | yes | **gone** |
| `Java_..._SCHP_nativeProcessTouchpadAsPointer` | yes | **gone** |
| the other 18 (`SCHP_*`, `GameRenderer_*`, `GameGLSurfaceView_*`, `GLMediaPlayer_*`) | yes | yes, unchanged names |

Both libraries also export `JNI_OnLoad` (`0x1334d0` / `0x2cd53c`), and neither imports
`RegisterNatives` — the natives registered there are reached through the `JNIEnv` table,
so `run_jni_onload()` in `schp_main.c` keeps working as before.

## 3. `libStormGLOFT.so`

1 958 defined `.dynsym` entries, SONAME `libStormGLOFT.so`, `DT_NEEDED` `liblog`,
`libz`, `libm`, `libdl`, `libEGL`, `libGLESv1_CM`, `libGLESv2`, `libandroid`, `libc`,
`libstdc++`. It exports **no `Java_*` names at all** and one `JNI_OnLoad`; its exports
are C++ engine/platform code plus the statically linked zlib.

`libschp.so` does not list it in `DT_NEEDED` and does not `dlopen` it (no `"StormGLOFT"`
string anywhere in the engine). The 11 names the engine imports that only this library
defines inside the APK are `__aeabi_idiv`, `__aeabi_idivmod`, `__aeabi_ldivmod`,
`__aeabi_uidiv`, `__aeabi_uidivmod`, `__aeabi_unwind_cpp_pr0`, `__aeabi_unwind_cpp_pr1`,
`_ZdaPv`, `_ZdlPv`, `_Znaj`, `_Znwj` — libgcc/libstdc++ runtime, all of which the 3.2.2
engine imported too and the port already serves. **The port does not need to load
`libStormGLOFT.so`**, even though the new `SCHP.<clinit>` calls
`System.loadLibrary("StormGLOFT")` before `System.loadLibrary("schp")` on Android.

## 4. Undefined imports: 187 -> 214

27 added, 0 removed. 26 are the soft-float helpers of an `armeabi` (no VFP) build, and
`fputs`; the engine's float arithmetic is now libgcc calls instead of `vmov`/`vadd`:

```
__aeabi_d2f __aeabi_d2iz __aeabi_dadd __aeabi_dcmpeq __aeabi_dcmpge __aeabi_dcmpgt
__aeabi_dcmple __aeabi_dcmplt __aeabi_ddiv __aeabi_dmul __aeabi_dsub __aeabi_f2d
__aeabi_f2iz __aeabi_fadd __aeabi_fcmpeq __aeabi_fcmpge __aeabi_fcmpgt __aeabi_fcmple
__aeabi_fcmplt __aeabi_fdiv __aeabi_fmul __aeabi_fsub __aeabi_i2d __aeabi_i2f
__aeabi_ui2d __aeabi_ui2f   + fputs
```

gen_imports found 5 of those already covered by the runtime's own list (`__aeabi_dcmpgt`,
`__aeabi_dcmplt`, `__aeabi_f2d`, `__aeabi_fcmpgt`, `__aeabi_fcmplt`), leaving 21 with no
landing place:

```
119 imports: 98 bound, 0 weak->NULL, 21 MISSING
MISSING: __aeabi_d2f __aeabi_d2iz __aeabi_dadd __aeabi_dcmpeq __aeabi_dcmpge
         __aeabi_dcmple __aeabi_ddiv __aeabi_dmul __aeabi_dsub __aeabi_f2iz
         __aeabi_fadd __aeabi_fcmpeq __aeabi_fcmpge __aeabi_fcmple __aeabi_fdiv
         __aeabi_fmul __aeabi_fsub __aeabi_i2d __aeabi_i2f __aeabi_ui2d __aeabi_ui2f
```

No C shim was invented: they are declared `PASSTHROUGH` in `tools/imports.cfg`, the same
way `mc1_nx`, `MC2BP_NX`, `nova_nx` and `nova2_nx` declare the identical set, and libgcc
provides every one of them by name. The table then regenerates clean:

```
119 imports: 119 bound, 0 weak->NULL, 0 MISSING
```

(214 imports total; the 95 `gl*` are the GL layer's, as before.)

## 5. The dex

`work/apk2/classes.dex`, 172 924 bytes: **96 classes, 1 112 methods, 2 578 strings**
(3.2.2: 102 / 1 301 / 1 690, 181 460 bytes). Package and version are unchanged except
for the number: `com.gameloft.android.GAND.GloftSCHP.ML`, versionName **3.0.4**,
versionCode 23; the dex carries `"3.0.4"` as the `GAME_VERSION` value in `IGPActivity`.

All five classes the port creates are still there, in the same package, with the same
`GameRenderer.isMotoPhone()` hook: `SCHP` (32 methods), `GameRenderer` (10),
`GameGLSurfaceView` (8), `GLMediaPlayer` (53), `GLSoundPool` (45), plus `GLResLoader`,
`GLiveMain`, `MyVideoView`, `IGPActivity`, `SplashActivity` and `installer/`.

Gone: the whole `ML/GLUtils/` package (`Config`, `ConnectionTimer`, `Device`, `HTTP`,
`SUtils`, `XPlayer`, `ZipFile`) and `ML/DRM/Gloft/`; `ML/installer/utils/` replaces the
former with install-time helpers (`Device`, `SUtils`, `HTTP`, `XPlayer`, …), but
`installer/utils/SUtils` is not `ML/GLUtils/SUtils`. `schp_jni_classes()` still creates
its `GLUtils/Device` and `GLUtils/SUtils` class objects by name — both lookups are
optional there, so their absence costs nothing.

### 5.1 The native declarations

18 of them, matching the 18 exports; `GLResLoader.nativeInit(I)V` and
`GLiveMain.nativeInit()V` are declared but registered from `JNI_OnLoad`, as before.

| class | 3.0.4 declaration | 3.2.2 declaration |
|---|---|---|
| `SCHP` | `nativeInit()V` | `nativeInit(I)V` |
| `SCHP` | `nativeOnKeyDown(I)V`, `nativeOnKeyUp(I)V` | `nativeOnKeyDown(II)V`, `nativeOnKeyUp(II)V` |
| `SCHP` | `nativeGetInfo(String,String,String,String)V` | same |
| `SCHP` | `nativeAccelerator(FFF)V`, `nativeOrientation(FFF)V`, `nativeCanInterrupt()I` | same |
| `SCHP` | — | `nativeOnConfigurationChanged(I)V`, `nativeProcessTouchpadAsPointer(ViewParent,Z)Z` |
| `GameRenderer` | `nativeInit(IIII)V`, `nativeRender()V`, `nativeResize(II)V`, `nativeDone()V` | same |
| `GameGLSurfaceView` | `nativeOnTouch(IIII)V` | `nativeOnTouch(IIIII)V` |
| `GameGLSurfaceView` | `nativePause()V`, `nativeResume()V` | same |
| `GLMediaPlayer` | `nativeInit(I)V`, `nativeGetTotalSounds()I`, `nativeGetTotalSoundsOfSameInstance()I`, `nativeSetStopOnMusic(I)V` | same |
| `GLResLoader` | `nativeInit(I)V` | same |
| `GLiveMain` | `nativeInit()V` | same |

So `GameRenderer.nativeInit` is still the four ints (`profile, w, h, lang`) the port
passes — the main entry point did not move. `nativeOnTouch` is now **four** ints, not
five: the leading `source` argument of the 3.2.2 Java layer is gone. The two thunks say
it plainly (the Java arguments are `r2`, `r3`, `[sp+8]`, `[sp+12]` after `env`/`jclass`):

```
3.2.2  0x1335ae: push {r4, lr}
       0x1335b6: mov  r0, r3         ; arg2 -> appOnTouch action
       0x1335b8: ldr  r3, [sp, #16]  ; arg5 -> pointerId
       0x1335ba: str  r2, [r1]       ; arg1 (source = 0x100008) stashed in a global
       0x1335bc: ldr  r1, [sp, #8]   ; arg3 -> x
       0x1335be: ldr  r2, [sp, #12]  ; arg4 -> y
       0x1335c0: bl   appOnTouch
3.0.4  0x2cd644: push {r4, lr}
       0x2cd646: adds r0, r2, #0     ; arg1 -> appOnTouch action
       0x2cd648: adds r1, r3, #0     ; arg2 -> x
       0x2cd64a: ldr  r2, [sp, #8]   ; arg3 -> y
       0x2cd64c: ldr  r3, [sp, #12]  ; arg4 -> pointerId
       0x2cd64e: bl   appOnTouch
```

`appOnTouch` itself is byte-for-byte equivalent in what it builds (action 0/1/2 ->
event type 3/0/6, `[sp+0]=1`, the pointer id, x, y), only laid out with different
instruction scheduling. The consequence for the port: `schp_input.c` still calls
`nativeOnTouch(TOUCH_SOURCE, action, x, y, id)`, so the engine would read
`0x100008` as the action and drop every touch — that call has to lose its first
argument before the HUD works on this build. The key calls
(`nativeOnKeyDown/Up(code, code)`) and `SCHP.nativeInit(0)` only pass trailing
arguments the new engine ignores, so they are harmless as they stand.

`SCHP` also renamed `LaunchGetGames(I)V` to `launchGetGames()V`; `schp_jni.c` still
answers the old name, which the engine will simply never ask for.

## 6. Input and textures

Two live bugs on the switched base package. The texture one is proved and fixed; the
input one is *not* the action mapping (that is byte-identical to 3.2.2) and is still
open — the evidence is below so the next run does not re-derive it.

Aids used: `work/schp2_disasm.txt` (`arm-none-eabi-objdump -d`) and
`work/schp2_nm.txt` (`nm -C --defined-only`) of `work/apk2/lib/armeabi/libschp.so`;
the pack contents with `python -c "import zipfile; ..."`; the runtime log
`debug.log`.

### 6.1 Textures: the data set is DDS/DXT5, and Mesa has no S3TC

The last run's log says, 32 times (the error logger's cap):

```
[gl] error 1 (context 1): GL_INVALID_ENUM in glCompressedTexImage2D(internalFormat=GL_COMPRESSED_RGBA_S3TC_DXT5_EXT)
```

and not one `[gl] BGRA` or `[gl] PVRTC ... -> RGBA` line, i.e. the uncompressed-TGA path
and the PVRTC path both went unused on this data set. The reason is in the packs:

```
$ python work/scan_dds.py            # every .tga entry of every .pack
total texture entries: 1070
=== pixel format ===
  DXT5 (0x35545844)        1070
=== mip count ===  3:1  4:5  5:5  6:9  7:104  8:322  9:348  10:221  11:55
=== top dimensions === 256x256:336  128x128:321  512x512:210  64x64:103  1024x1024:42 ...
```

Every file still *named* `.tga` is a **DDS**: magic `44 44 53 20` (`"DDS "`), `dwSize`
`0x7c`, `DDS_PIXELFORMAT.dwFlags = 0x4` (`DDPF_FOURCC`), `dwFourCC = 0x35545844` =
`"DXT5"`. So the universal build's data set is S3TC throughout; the TGA/PVRTC census in
`C_data_formats.md` §0/§2 describes the **3.2.2** assets and no longer applies.

The engine's DDS path is `LoadTextureFromDDSData(unsigned, int, NVHHDDSImage const*,
unsigned char)` at `0x406630` (also seen as
`_ZL22LoadTextureFromDDSDatajiPK12NVHHDDSImageh`), reached from `NVHHDDSLoad` — which
the engine prints itself: `DEBUG(Log): NVHHDDSLoad - NVHHDDSLoad file:
loading_background_pvrtc.tga`. It uploads **one level per call**, in a loop
(`0x406696..0x406694`: `r7 = width`, `r8 = height`, both halved at `0x406682`/`0x40668a`;
`r4` = level, `r5 += 4` walking the per-level arrays):

```
406664  movs r1, #0xd6 ; lsls r1, #1              ; 0x1ac = &image->levelSize[0]
406666  ldr  r2, [r6, #32]                        ; internalformat = image->[0x20]
40666c  adds r3, r5, r1 ; ldr r3, [r3]            ; arg7 imageSize = image->[0x1ac + 4*i]
406674  ldr  r3, [r5, #44] ; str r3, [sp, #12]     ; arg8 data       = image->[0x2c  + 4*i]
40667a  blx  glCompressedTexImage2D@plt           ; (target, level, ifmt, w, h, 0, size, data)
```

so the call is `glCompressedTexImage2D(target, level, internalformat, w, h, 0,
levelSize, levelData)` with `internalformat` taken straight from the DDS header. The
four values that field can hold are the literals at `0x406bf8`/`0x406c0c`/`0x406c10`
(and again at `0x406fe0`, `0x407188`, `0x407964..0x40796c`, `0x407cb8`):

| literal | GL name | where |
|---|---|---|
| `0x83f0` | `GL_COMPRESSED_RGB_S3TC_DXT1_EXT` | `0x405730` |
| `0x83f1` | `GL_COMPRESSED_RGBA_S3TC_DXT1_EXT` | `0x405734`, `0x406bf8` |
| `0x83f2` | `GL_COMPRESSED_RGBA_S3TC_DXT3_EXT` | `0x405738`, `0x406c0c` |
| `0x83f3` | `GL_COMPRESSED_RGBA_S3TC_DXT5_EXT` | `0x405714`, `0x406c10` |

`0x83f3` is the one this data set produces (all 1070 are DXT5). PVRTC is still compiled
in (`0x8c00..0x8c03` literals; `irr::video::(anonymous namespace)::loadPVRTexture` at
`0x405ffc`) but never reached.

**Why the models were white.** `source/schp_gl.c`'s `glCompressedTexImage2D` wrapper
only decoded PVRTC (`0x8C00..0x8C03`) and forwarded everything else to the driver. Mesa's
`OpenGL ES-CM 1.1` front end (log: `nouveau | NV120 | OpenGL ES-CM 1.1 Mesa 20.1.0-rc3`)
has no S3TC in ES 1, so each upload raised `GL_INVALID_ENUM` and **the texture object was
never allocated**; sampling it returns `(1,1,1,1)`, which is white geometry. 32 of them
were logged before the logger capped itself, i.e. it is not a handful of textures — it is
the whole model set.

**Fix.** `source/schp_dxt.c` decodes `0x83F0..0x83F3` (DXT1 3- and 4-colour modes, DXT3
explicit alpha, DXT5 interpolated alpha) to RGBA8; `my_glCompressedTexImage2D` routes
those four formats through it and uploads the result with `glTexImage2D`, exactly as the
PVRTC branch already did, and logs the first four
(`[gl] DXT 0x83f3 256x256 level 0 -> RGBA (...)`). Checked on the host against a real
texture -- `textures_bin/0998_smoke.tga` of `entities.pack` (128x128, 21 872 B, DXT5)
decodes to a smoke puff with soft alpha: mean 35.3/34.6/31.3, alpha 0..191, 14 626 of
16 384 pixels differing (a white texture would be 255/255/255 and one colour).

What the port does **not** need to add for this path (the engine's own import list,
`nm -D --undefined-only`, answers the question directly): `glTexEnvx` and `glTexEnviv`
are **not imported at all** (only `glTexEnvi`, `glTexEnvf`, `glTexEnvfv`), so the missing
ES 1 fixed-point variants cannot matter here; `glActiveTexture` (39 call sites) and
`glClientActiveTexture` (10) are ES 1 core and Mesa serves them; `glTexSubImage2D` is
imported with exactly one call site (`0x405920`) and is never reached on this data set
(the log has no `GL_BGRA` upload at all), so its missing BGRA swizzle is latent, not live.

### 6.2 Input: `appOnTouch` did *not* change, so the action mapping is not the bug

`appOnTouch` is at `0x2cc014` in the new build and `0x131f38` in the old one. Both write
the same SEvent fields and map the same way; the 3.0.4 body is (comments are the field
each store lands in):

```
2cc014  push {r4, r5, lr}
2cc018  sub  sp, #28                     ; SEvent on the stack
2cc01c  cmp  r0, #1 ; beq 2cc054         ; action 1 -> the PRESSED_DOWN arm
2cc020  cmp  r0, #2 ; beq 2cc04a         ; action 2 -> the MOUSE_MOVED arm
2cc024  cmp  r0, #0 ; bne 2cc046         ; anything else: return, no event
2cc028  movs r0, #1
2cc02c  str  r0, [sp, #0]                ; [0x00] EventType = 1 (EET_MOUSE_INPUT_EVENT)
2cc02e  movs r0, #3
2cc030  str  r0, [r5, #20]               ; [0x14] mouse   = 3 (EMIE_LMOUSE_LEFT_UP)
2cc032  str  r1, [r5, #8]                ; [0x08] X       = arg2
2cc034  str  r3, [r5, #4]                ; [0x04] pointer = arg4
2cc036  str  r2, [r5, #12]               ; [0x0c] Y       = arg3
2cc038  ldr  r3, [pc, #36]               ; GOT slot 0x408 -> the IrrlichtDevice*
2cc03c  ldr  r3, [r4, r3] ; ldr r0, [r3]
2cc040  ldr  r3, [r0] ; ldr r3, [r3, #100]
2cc044  blx  r3                          ; device->vtable[0x64](device, &event)
```

| action | 3.2.2 `appOnTouch` | 3.0.4 `appOnTouch` | SEvent `[+0x14]` |
|---|---|---|---|
| 0 | `131f50: add r0,#1 ; add r0,#2` -> 3 | `2cc02e: movs r0,#3` | `3` = `EMIE_LMOUSE_LEFT_UP` |
| 1 | `131f5a: movs r0,#0` | `2cc058: movs r0,#0` | `0` = `EMIE_LMOUSE_PRESSED_DOWN` |
| 2 | `131f62: add r0,#5` (1+5) | `2cc050: movs r0,#6` | `6` = `EMIE_MOUSE_MOVED` |

**Identical.** `engine_action()` in `source/schp_input.c` already compensates correctly
(press -> 1 -> `PRESSED_DOWN`, release -> 0 -> `LEFT_UP`); inverting it for 3.0.4 would
break a working pair. The field layout is confirmed by the consumer,
`TouchScreenWin32::OnEvent` (`0x3b95b0`), which requires `[+0] == 1`
(`0x3b95e0`), stores `[+8]`/`[+12]` as the pixel (`0x3b95bc`/`0x3b95da`), reads the mouse
code from `[+0x14]` (`0x3b95fc`: `cmp #3`, `cmp #6`, `cmp #0`) and uses `[+4]` as the
pointer id (`0x3b960a`, `0x3b969c`).

The event goes to the right object. `g_device`'s class is `irr::CIrrDeviceIPhoneOS`
(vtable at `0x519e70` in the file, `00519e70 D vtable for irr::CIrrDeviceIPhoneOS` in
`nm`), and its slot `+0x64` is `irr::CIrrDeviceStub::postEventFromUser`
(`0x432074`, entry `0x00432075` at file offset `0x519edc`), with `setEventReceiver`
(`0x4320c4`) at `+0x5c`:

```
 519ed0 911f4300   getVersion            (0x431f90)
 519ed4 c5204300   setEventReceiver      (0x4320c4)
 519ed8 e9204300   getEventReceiver      (0x4320e8)
 519edc 75204300   postEventFromUser     (0x432074)   <- appOnTouch's [0x64]
```

`CIrrDeviceStub`'s fields, from its own getters (`0x431f7c..`): `+0x10` videoDriver,
`+0x14` guiEnvironment, `+0x18` sceneManager, `+0x1c` timer, `+0x24` userReceiver,
`+0x28` logger, `+0x2c` operator, `+0x30` fileSystem, `+0x34` inputReceivingSceneManager.

Who receives it, in the order the engine sets it up:

1. `appInit` (`0x2cb…`) makes the device with `createDevice(..., receiver = 0)`
   (`0x2cbee8`) and then calls `GApplication::InitWin32` (`0x2cbf1e`) — the log prints the
   engine's own `[game] GApplication::InitWin32`.
2. `GApplication::InitWin32` (`0x3b6598`) news a `TouchScreenWin32` (`0x3b65ea`) and
   registers it as an `IEventReceiver` (`0x3b65fc`, `GApplication::RegisterForIrrlichtEvents`,
   which prepends to the list at `GApplication+4`).
3. `GApplication::Init` (`0x3b5b48`) calls `device->setEventReceiver(this)` —
   `0x3b5bd2: adds r0,r7 ; ldr r3,[r7] ; ldr r3,[r3,#92] ; blx r3` (slot `0x5c`).
4. `postEventFromUser` (`0x432074`) then reaches `GApplication::OnEvent` (`0x3b68dc`),
   which walks that list and calls each receiver's `OnEvent` at vtable `+8`.
5. `TouchScreenWin32::OnEvent` -> `TouchScreenBase::touchBegan/touchMoved/touchEnded`
   -> `TouchPad::setTouchPadState(x, y, down, id)` (`0x38dd68`), which writes
   `m_pad[id] = {x, y, down}` as a 12-byte entry (`id*12`: `str r0`, `str r1,[+4]`,
   `strb r2,[+8]`). `m_pad` is at `TouchPad+0x1E0`, the previous frame's copy
   `m_touchPad` at `+0x2D0` (`0x1E0 + 0xf0`); `TouchScreenBase::update` (`0x3b9048`) is
   what carries one to the other, and `GApplication::Update` (`0x3b66a0`) calls it
   (`0x3b6754`, `r0 = [app+0x10]`) **before** `Game::update` (`0x3b675e`).
6. `Game::update` (`0x2ce80c`) calls `CTouchInterfaceManager::Update` (`0x2ce838`,
   `r0 = game + 0x780`), and `Game::Init` (`0x2cdfb8`) still calls
   `CTouchInterfaceManager::SetEnabled(true)` (`0x2ce064`) — the log's
   `[game] Game::Init(), m_touchInterfMgr.SetEnabled(true);` is that call, printed by the
   engine itself. So **nothing in 3.0.4 is gated off** and the manager is enabled.

Verdict on the three hypotheses in the brief: the action mapping is unchanged (so
"invert `engine_action`" is *wrong* for this build); the event is posted to the same
device and the same method; and the manager is enabled and updated. The handler is
`Menu2DItem::OnTouchDown/OnTouchUp(int,int,int)` / `Menu2DItem::OnTouchDragging(int,int,
int,int)` (`0x3a0b74`/`0x3a0ba4`/`0x3a0bd4`) behind `MenuItemManager::CheckTouchPadEvent`
(`0x37bfe4`), which scans `m_pad[0..19]` for `down && !m_touchPad[i].down` and then hit
tests the raw `x`/`y` against each item's `{x, y, w, h}` at `+4/+8/+12/+16` — no flip and
no scaling, i.e. the same 854x480 space the port sends.

**Still open.** With the chain intact end to end from the disassembly, the remaining
hypothesis is inside `CIrrDeviceStub::postEventFromUser` itself, the one link that cannot
be settled statically: `0x43207a` loads `[this+0x14]` (the **guiEnvironment**), calls
`its vtable[+0x24]` with no arguments (`0x432084`) and, if that returns non-zero,
**returns without ever calling the user receiver** (`0x432086: cmp r0,#0 ; beq
0x4320a8` skips the `UserReceiver->OnEvent` at `0x4320b8`). If
`irr::gui::CGUIEnvironment::isUserEventReceiverEnabled()` is true at run time, every
`nativeOnTouch` event is swallowed there and `GApplication::OnEvent` /
`TouchScreenWin32::OnEvent` are never entered — which matches "104 events in, no reaction
at all" exactly. The next run should test it rather than guess: either hook
`TouchScreenWin32::OnEvent` (0x3b95b0) or `TouchPad::setTouchPadState` (0x38dd68) and log
one line, or read the guiEnvironment's flag. If the hook fires, the loss is downstream in
the menu; if it does not, the loss is that branch.

Two defects were found and fixed on the way, both provable from the same disassembly:

* **Pointer ids.** The port handed out `slot + 1`, so ids started at 1 and **id 0 was
  never used**. `TouchScreenWin32::OnEvent` keeps `isDown0`/`isDown1`, set only from
  `[event+4] == 0` (`0x3b96ea`) and `== 1` (`0x3b96f4`), and its `EMIE_MOUSE_MOVED` arm
  drops the event when neither is set (`0x3b964e..0x3b9660`). The sticks are slots 1 and
  2, i.e. ids 2 and 3, so **every synthetic stick drag was discarded** while its press
  landed. Ids are now the slot itself (Android's 0-based pointer id, which is what the
  Java layer passed through).
* **`s_finger[8]` overflow.** The button table numbers slots `3 + i` for six buttons,
  i.e. 3..8, so `finger_down(8, ...)` wrote 16 bytes past an 8-element array. The array
  is now 10 and `finger_down/move/up` bound-check the slot.

### 6.3 The sprite/UI textures: the DDS loader uploads one level past its own size table

The 6.1 fix decoded DXT correctly but did not make the UI appear, and the next log showed
why: **every** DDS texture creation still failed, sprite sheet or model alike --

```
[game] if(GetSprMgr()->LoadSprite()
[stdout] DEBUG(Log): NVHHDDSLoad - NVHHDDSLoad file: font_message.tga
[gl] DXT 0x83f3 256x256 level 0 -> RGBA (65536 bytes)      # levels 0..3 decode
...                                                         # (the log caps at 4)
[gl] error 1 (context 1): GL_INVALID_ENUM in glCompressedTexImage2D(internalFormat=GL_COMPRESSED_RGBA_S3TC_DXT5_EXT)
[stdout] ERROR(Log): NvCreateTextureFromDDSEx error -
```

One GL error and one `NvCreateTextureFromDDSEx error` per texture, then the next texture:
`font_message.tga`, `loading_background_pvrtc.tga`, `loading_lines.tga`, `ubisoft.tga`,
`buttons_interface.tga`, ... and 32+ more, including the models' `malta_*`, `weapon_*` and
`guard_*` textures. So it was never sprite-specific: the last upload of *every* DDS in this
data set bypassed the decoder.

**The call.** `LoadTextureFromDDSData` (`0x406630`) is the only DDS upload site (the other
two `glCompressedTexImage2D@plt` callers, `0x4059ea` in `CCommonGLTexture::copyTexture` and
`0x406160` in `loadPVRTexture`, are the copy and PVRTC paths). At `0x40665c..0x40667a` it
sets up exactly:

| arg | register | value | source |
|---|---|---|---|
| target | r0 | `0x0de1` `GL_TEXTURE_2D` | literal `0x40671c` |
| level | r1 | `i` | `r4` |
| internalformat | r2 | `image[0x20]` | DDS FourCC: `0x83f0..0x83f3` |
| width | r3 | `image[0]` | DDS `dwWidth`, halved per level |
| height | [sp] | `image[4]` | DDS `dwHeight`, halved per level |
| border | [sp+4] | 0 | `r9` |
| imageSize | [sp+8] | `image[0x1ac + 4*i]` | the per-level size table |
| data | [sp+12] | `image[0x2c + 4*i]` | the per-level pointer table |

The image is `NVHHDDSAlloc` (`0x407018`): `operator new(0x62c)` then `memset(0, 0x62c)`,
i.e. **1580 zeroed bytes**. `NVHHDDSAllocData` (`0x407038`) then fills exactly
`image[0x18]` entries -- the loop count is `ldr r1,[r5,#24]; mov ip,r1` at `0x407070` --
three parallel 96-entry arrays: sizes at `+0x1ac`, widths at `+0x32c`, heights at `+0x4ac`,
a data pointer per entry at `+0x2c` (each `ptr[i+1] = ptr[i] + size[i]`, `0x407126`), and
the size itself is the block count of the format:

```
40709c  adds r5, r1, #3 ; asrs r6, r7, #2      ; blocks_y = (h+3)/4
4070a4  adds r5, r2, #3 ; asrs r5, r5, #2      ; blocks_x = (w+3)/4
4070b4  muls r5, r6                            ; blocks
4070b8  ldr  r6, [r8, #32]                    ; internalformat
4070bc  cmp  fp, r9 (0x83f1)                   ; 8 B/block if DXT1, else 16
4070c2  muls r7, r5                            ; size = blocks * block
4070c6  str  r7, [r3]                          ; sizes[i]
```

`LoadTextureFromDDSData` then uploads `image[0x18] + 1` levels: `ldr r3,[r6,#24]; adds
r3,#1; mov sl,r3` at `0x4066c6..0x4066ca`, loop bound at `0x406692` (`cmp r4,sl`). One more
than the table holds. So for `font_message.tga` (256x256, `dwMipMapCount` 9, payload 87 408 B
= exactly 9 levels) the ten uploads are

```
level 0..8   256x256 .. 1x1   imageSize 65536..16   data = real level
level 9          1x1          imageSize 0            data = NULL      <- the failing one
```

`image[0x18]` is `dwMipMapCount` straight from the DDS header (`0x406a44: ldr r5,[r5,#24];
str r5,[r4,#24]`), so the extra level is systematic: `NVHHDDSAllocData` only built `mipCount`
entries and the memset left entry `mipCount` as size 0 / pointer NULL. On a phone driver that
upload is a legal "allocate this level, no payload" and the texture is fine; on Mesa the S3TC
internal format is checked first.

**Why it bypassed the decoder.** The DXT branch's guard was
`ifmt in 0x83F0..0x83F3 && data && w > 0 && h > 0 && real_teximage2d`. `data == NULL` fails
it, so the call fell through to `real_compressed(...)` with `internalformat = 0x83f3`; Mesa's
GLES 1 front end raised `GL_INVALID_ENUM`. `NvCreateTextureFromDDSEx` checks
`glGetError()` *after* the uploads (`0x4064f4`) and takes its error path (`0x4064ba`:
`Log("NvCreateTextureFromDDSEx error - ")`, `NVHHDDSFree`) for any error, so each texture was
reported failed even though levels 0..N-1 had uploaded.

**Host proof** (`work/spr_proof.c`, built with the host gcc against the real
`source/schp_dxt.c`; entries extracted from `gameloft/games/SCHP/data/sprites.pack` with
`zipfile`). The entry used for the record is **`font_message.tga`** (256x256, DXT5, mips 9,
87 536 B). The program rebuilds the engine's table exactly as above and runs the decoder over
every upload:

```
font_message.tga: 87536 bytes, 256x256, mips=9, fourcc=DXT5 -> ifmt 0x83f3
engine table: 9 level(s), 87408 bytes used of 87408 payload (exact)
  level  0  256x256  imageSize=65536  data=ptr  decode=0 bytes=65536  fnv=a989b5b13f42abac
  level  4   16x16   imageSize=256    data=ptr  decode=0 bytes=256    fnv=45f3a8491eb85e0f
  ...
  level  8    1x1    imageSize=16     data=ptr  decode=0 bytes=16     fnv=4458bf6428566f54
  level  9    1x1    imageSize=0      data=NULL  no payload  | old: MESA (0x83f3!)  new: empty RGBA level
summary: 9 decoded, 0 decoded-empty, 1 without payload (uploads=10, levels in file=9)
         uploads the OLD wrapper forwarded to Mesa with an S3TC format: 1
         uploads the NEW wrapper sends to Mesa with an S3TC format:    0 (1 empty RGBA levels)
```

The decode is not empty and not a placeholder: `work/dxt5_check.py` is a second, independent
DXT5 decoder (written from the format, not a port of the C), and it reproduces the C decoder's
FNV-1a hash of the RGBA output exactly -- level 0 `a989b5b13f42abac`, level 4
`45f3a8491eb85e0f` (and `loading_lines.tga` level 0 `00e064c2e80e0558`, 256x32 DXT5). The
other sprite sheets show the same shape: `loading_lines.tga` 256x32/9 mips, `font_3D.tga`
1024x128/11, `buttons_interface.tga`, `ubisoft.tga` and `logo_main_menu_PVRTC.tga`
1024x1024/1024x256 at 11 mips -- full chains, so a normal mip filter wants the level the
engine leaves empty.

**Fix** (`source/schp_gl.c`, `source/schp_dxt.c`):

* `my_glCompressedTexImage2D` treats the two families it serves (S3TC `0x83F0..0x83F3`,
  PVRTC `0x8C00..0x8C03`) by *format*, not by whether a payload came with the call. The byte
  count of a level is computed from the format and the dimensions
  (`compressed_level_bytes`), so `imageSize == 0` with a real pointer decodes too.
* When there is no payload (`data == NULL`) or the size is short, the level is uploaded as a
  zeroed RGBA image of the same dimensions (`upload_empty_level`): the mip chain stays
  complete, the sample is transparent black, and -- the point -- **no compressed internal
  format is ever handed to Mesa**. A pending `GL_INVALID_ENUM` cannot leak into the engine's
  own `glGetError` checks either.
* `schp_dxt_decode` now reads `src_len == 0` as "the caller has no size" and decodes the
  level's own size (`schp_dxt_level_bytes`), while any short *non-zero* length is still an
  error.
* Anything still unserved is logged once with every argument, so the next log names it:
  `[gl] <what>: fmt 0x.. level .. WxH border .. imageSize .. data ..`; a level that becomes an
  empty RGBA image is logged as `[gl] fmt 0x.. level ..: no payload -> empty RGBA level`
  (first 8).

**The 2D path, if it still does not show.** The port transforms nothing the UI pass does
except viewport/scissor scaling and `GL_COMBINE` -> `GL_MODULATE`; the UI draws itself with
ES 1 fixed function, all through entry points the port does not wrap
(`work/schp2_disasm.txt`): `Graphics2D::BeginRendering` `0x49ddb0` (glMatrixMode,
glPushMatrix, glLoadIdentity, glViewport, **glOrthox**, glTranslatef, glRotatef, glDisable,
glEnable, glEnableClientState, glBlendFunc), `Graphics2D::DrawTexture` `0x49d554`
(glEnableClientState, glColor4f, glBindTexture, glTexCoordPointer, glVertexPointer,
glDrawArrays) and `Graphics2D::Flush` `0x49da58` (glVertexPointer, glColorPointer,
glTexCoordPointer, glDrawElements); `CSprite::PaintFrame`/`PaintModule`
(`0x3be4a8`/`0x3be92c`) only build the quad. So the next run measures instead of guessing:
`glOrthox` and `glDrawArrays` are now wrapped for one diagnostic only, and the first two draws
after a 2D ortho log `[ui]` lines with the matrices, viewport, fbo, blend, depth/scissor/
texture state, texenv mode, client arrays and bound texture. Those lines, plus whether the
`[gl] DXT` counter now runs without a single `GL_INVALID_ENUM`, are the measurement that
separates "textures" from "draw state" -- neither is claimed here: this build was verified by
compiling and packaging it, not by running it on hardware.

### 6.4 The 2D (menu/HUD) pass: what it really calls, and why nothing showed

After 6.1-6.3 the textures were provably good -- the player's log showed `0` `GL_INVALID_ENUM`
and `0` `NvCreateTextureFromDDSEx error`, 60 fps, working touch, menu sound effects on taps
(`[audio] sound 68`, `sound 70`) and the state machine reaching `State::MainMenu` -- but the 2D
UI was still invisible. The `[ui]` probe added in 6.3 **never printed a single line**, and
neither did its `[gl] glOrthox(...)` line. That is the whole clue: the probe was keyed on
`glOrthox`, and `glOrthox` is not called at all in that run.

**The entry points, from `work/schp2_disasm.txt`.** `glOrthox` is imported (`@plt 0x2cb680`)
and called from exactly **two** places in the 7.9 MB binary:

| function | address | the 2D setup it performs |
|---|---|---|
| `Graphics2D::BeginRendering()` | `0x49ddb0` | `glGetIntegerv(GL_VIEWPORT)` `0x49ddc4`; `glMatrixMode(GL_PROJECTION)` `0x49ddca`; `glPushMatrix` `0x49ddce`; `glMatrixMode(GL_MODELVIEW)` `0x49ddd6`; `glPushMatrix` `0x49ddda`; `glMatrixMode(GL_PROJECTION)` `0x49dde0`; `glLoadIdentity` `0x49dde4`; `glViewport(0,0,w,h)` `0x49ddfa`; **`glOrthox(0, 480<<16, 320<<16, 0, -100<<16, 1000<<16)` `0x49de14`**; `glTranslatef(0,320,0)` `0x49de1e`; `glRotatef(-90,0,0,1)` `0x49de2c`; `glMatrixMode(GL_MODELVIEW)` `0x49de34`; `glLoadIdentity` `0x49de38`; `glDisable(GL_DEPTH_TEST)` `0x49de40`; `glEnable(GL_ALPHA_TEST)` `0x49de48`; `glEnableClientState(GL_VERTEX_ARRAY)` `0x49de50`; `glEnable(GL_BLEND)` `0x49de58`; `glBlendFunc(SRC_ALPHA, ONE_MINUS_SRC_ALPHA)` `0x49de64` |
| `cIGP::setOrientationOrtho()` | `0x492cc0` | `glMatrixMode`/`glLoadIdentity` on both matrices `0x492ccc..0x492cdc`; `glViewport(0,0,w,h)` `0x492cf0`; **`glOrthox(0, w<<16, h<<16, 0, -100<<16, 1000<<16)` `0x492d0a`** |

The translate and the rotate are post-multiplied onto the *projection* matrix (the modelview is
then loaded with identity): the engine's UI space is the iPhone's 320x480 portrait, mapped onto
a 480x320 landscape screen. There is **no `glOrthof` import at all** (the engine's 95 `gl*`
imports carry `glOrthox` only), and the only `glLoadMatrixf`/`glMultMatrixf` users are
irrlicht's `CCommonGLDriver::applyMatricesChanges` and `::setupArrays` -- the 3D pass.
`glFrustumf` is called from `cIGP::setOrientation` (the IGP's own 3D). So the 2D projection is
`glOrthox` and nothing else.

> **Corrected in 6.5:** that is true of `Graphics2D`/`cIGP` only. The *game's* menus and HUD are
> not drawn by either of those two functions; their projection is installed by
> `CCommonGLDriver::beginScene2D` through `setTransform`/`glLoadMatrixf`. A run without
> `glOrthox` is the normal state of the main menu, so 6.3/6.4's probe could not have fired.

The submission:

| function | address | call |
|---|---|---|
| `Graphics2D::Flush()` | `0x49da58` | `glEnableClientState(GL_VERTEX_ARRAY)` `0x49da86`, `(GL_TEXTURE_COORD_ARRAY)` `0x49da8e`, `glEnable(GL_TEXTURE_2D)` `0x49da96`, `glVertexPointer(3, GL_FIXED, 0, buf)` `0x49daac`, `glColorPointer(4, GL_FLOAT, 0, buf)` `0x49daba`, `glTexCoordPointer(2, GL_FIXED, 0, buf)` `0x49dacc`, `glEnable(GL_BLEND)` `0x49dadc`, per texture batch `glBindTexture` `0x49db04`, `glColor4f` `0x49dc56`, `glEnableClientState(GL_COLOR_ARRAY)` `0x49dd0a`, **`glDrawElements(GL_TRIANGLES, n, GL_UNSIGNED_SHORT, idx)` `0x49dd1c`** |
| `Graphics2D::DrawTexture()` | `0x49d554` | `glColor4f` `0x49d63a`, `glBindTexture` `0x49d644`, `glTexCoordPointer(2, GL_FLOAT)` `0x49d652`, `glVertexPointer(2, GL_FLOAT)` `0x49d660`, **`glDrawArrays(GL_TRIANGLE_STRIP, 0, 4)` `0x49d66a`** |
| `Graphics2D::DrawCircle()` | `0x49d860` | `glVertexPointer(2, GL_FIXED)` `0x49d9e2`, **`glDrawArrays` `0x49d9f0`** |
| `IGPTexture::paint()` | `0x4842f8` | `glMatrixMode(GL_MODELVIEW)` `0x484504`, `glPushMatrix`, `glTranslatef`, `glScalef`, `glRotatef`, `glEnableClientState` x3 `0x48453a..0x48454a`, `glEnable(GL_TEXTURE_2D)` `0x484552`, `glBindTexture` `0x48455c`, `glVertexPointer(4, GL_FLOAT)` `0x48456a`, `glTexCoordPointer(2, GL_FLOAT)` `0x484578`, `glColorPointer(4, GL_FLOAT)` `0x484586`, **`glDrawArrays(GL_TRIANGLE_STRIP, 0, 4)` `0x484590`**, `glPopMatrix` `0x4845e4` |

`GL_FIXED` client arrays are the Lib2D marker: **only** `Graphics2D::Flush` (`0x49daac`) and
`Graphics2D::DrawCircle` (`0x49d9e2`) ask for them. Every irrlicht path uses `GL_FLOAT`
(`glVertexPointer@plt` call sites `0x3fac76`, `0x3fc198`, `0x3fd6f4`, `0x403f8c`, `0x403fbe`,
`0x439bf8`, `0x439f36`) and so does the IGP texture path. A `GL_FIXED` vertex array is
therefore unambiguously the 2D pass, and that is what the port keys on.

**What the 2D pass sets and what it leaves alone.** `GLStateIGP::Set()` (`0x482e74`) is the
IGP's whole 2D state block: `glAlphaFunc` `0x482e7c`, `glEnable/Disable(GL_ALPHA_TEST)`
`0x482e88`/`0x482e92`, `(GL_BLEND)` `0x482e9e`/`0x482ea8`, `glTexEnvf(GL_TEXTURE_ENV,
GL_TEXTURE_ENV_MODE)` `0x482ec0`, `(GL_CULL_FACE)` `0x482ecc`/`0x482ed6`, the client arrays
`0x482ee2..0x482f02`, `(GL_TEXTURE_2D)` `0x482f0e`/`0x482f18`, `glViewport` `0x482f24`. It never
touches `GL_DEPTH_TEST`, `GL_DEPTH_WRITEMASK`, `GL_SCISSOR_TEST`, `glBlendFunc` or the texture
unit; `BeginRendering` does not touch `GL_CULL_FACE`, `GL_SCISSOR_TEST`, `GL_DEPTH_WRITEMASK`
or the texture unit either. Anything the 3D pass of the same frame left enabled still applies
when the 2D sprites are submitted, and the 2D pass is submitted *after* the 3D one in the same
scene (`Game::State_MainMenu` `0x383244`, paint mode at `0x3832a8`).

**Why the old probe could not see it.** It logged only inside `my_glOrthox` and inside
`my_glDrawArrays` *after* an ortho had been seen. If the 2D pass draws without ever reaching
`glOrthox` -- which is what the log says -- both conditions stay false forever, and the log
shows nothing at all rather than showing something unexpected. (The other half of the puzzle:
`Menu3DItemManager::DrawItems2D()` `0x39a344`, which `State_MainMenu` calls first, is an empty
stub in this build -- it only checks the stack canary and returns -- so the menu's *items* are
3D and only the sprites/text are 2D.)

**The probe now** (`source/schp_gl.c`, `[ui2d]` lines, replacing `[ui]`):

* the projection is classified at **draw time** from `glGetFloatv(GL_PROJECTION_MATRIX)` (no
  perspective divide, no z shear, `m[15] == 1`), so it cannot be missed by keying on one entry
  point, and `glMatrixMode`/`glLoadIdentity`/`glLoadMatrixf`/`glMultMatrixf`/`glOrthox`/
  `glFrustumf`/`glPushMatrix`/`glPopMatrix` are wrapped to log the transitions
  (`[ui2d] the projection is orthographic now: glOrthox(0..480, 320..0, -100..1000) in 16.16
  fixed point`);
* the first four draws of the engine's 2D pass log one line each **whatever the projection is**
  -- `[ui2d] draw #1 glDrawElements(mode 0x4, count 96) vertex array type 0x1402 (GL_FIXED: the
  Lib2D 2D path), projection perspective, fbo 0 -> 2D` -- which is exactly the case the old
  probe hid;
* the first two draws while the projection is orthographic log the full state: viewport,
  bound framebuffer, blend + src/dst, depth test + mask, cull face + mode, scissor test + box,
  alpha test + func + ref, `GL_TEXTURE_2D` + binding, active and client-active texture unit,
  texenv mode, the three client arrays with size/type/stride/pointer, the count/mode/type, and
  both matrices;
* `glVertexPointer` is wrapped to log each new array shape (`[ui2d] glVertexPointer(size 3,
  type 0x1402 GL_FIXED, stride 0, ptr ...)`) -- the marker itself;
* three frame summaries (`[ui2d] frame 700: N draws, M 2D draws, K 2D segments, J 2D draws into
  a non-zero fbo, ortho projection seen yes/NO`), so "the 2D pass never draws" is a statement
  the log makes, not an absence to interpret.

The probe arms only on the engine's own 2D pass -- a `glOrthox` call, a `GL_FIXED` client array,
or an ortho projection that is not clip-space `-1..1` -- because the port's own intro also draws
with `glOrthof(-1,1,-1,1)` (`source/schp_intro.c:288`) and would otherwise consume the two dumps.

**The framebuffer question.** The engine imports the ten OES FBO entry points and the port
aliases them to core; the previous log could not say whether the UI rendered into one, because
nothing logged it. Now `source/schp_gl_oes.c` wraps each of them and logs the first 32 of each:

```
[fbo] glGenFramebuffersOES(1) -> 1
[fbo] glBindFramebuffer(target 0x8d40, 1)                      (schp_gl.c, first 32)
[fbo] glRenderbufferStorageOES(target 0x8d41, fmt 0x81a5, 480x320)
[fbo] glFramebufferTexture2DOES(target 0x8d40, att 0x8ce0, textarget 0xde1, texture 7, level 0)
[fbo] glCheckFramebufferStatusOES(target 0x8d40) -> 0x8cd5 (COMPLETE), bound 1
```

plus the draw probe's `fbo N` on every logged 2D draw and the `2D draws into a non-zero fbo`
counter in the frame summary. If the UI goes into an off-screen framebuffer, that is now
readable straight off the log; if it does not, every 2D draw says `fbo 0`.

**The fix, and why it is this one.** The evidence indicts the projection, not the state: the
engine's own 2D setup never ran in the last build (`glOrthox` never called, `[ui2d]` would have
said so), so a 2D draw would have been transformed by the 3D camera and landed off screen --
invisible, with no GL error to show for it, exactly what the player saw. The port therefore
supplies what `BeginRendering` would have supplied, and only when it is missing:

* **When.** At the first 2D draw of a segment, if the projection is not orthographic. A segment
  ends at the first 3D draw that follows.
* **What.** The projection from `0x49de14..0x49de2c`: `glOrthox(0, 480<<16, 320<<16, 0,
  -100<<16, 1000<<16)`, `glTranslatef(0,320,0)`, `glRotatef(-90,0,0,1)`, and identity in the
  modelview -- the engine's own constants, in the engine's own 480x320 UI space.
* **The state the 2D pass needs and does not always set**: `GL_DEPTH_TEST` off (a 2D sprite at
  z=0 under a perspective 3D projection is behind the menu's own 3D backdrop),
  `glDepthMask(0)`, `GL_CULL_FACE` off (a quad wound the other way than the 3D meshes is culled
  outright), `GL_SCISSOR_TEST` off (an old box clips it), `GL_BLEND` on with
  `SRC_ALPHA`/`ONE_MINUS_SRC_ALPHA`, and texture unit 0 (the 2D path binds `GL_TEXTURE_2D`
  without ever calling `glActiveTexture`, so a unit left selected by the 3D pass would take the
  bind).
* **Restored.** All of those enable states and the texture unit are put back *after* the first 3D
  draw that follows the segment -- never before it: the driver sets its material state
  (`setBasicRenderStates`) immediately before it calls `glDrawArrays`/`glDrawElements`, so a
  restore placed ahead of the draw would undo the very state that draw was given. The matrices
  are *not* restored: the 3D pass loads its own every frame
  (`CCommonGLDriver::applyMatricesChanges`).
* **Gated so it cannot touch the 3D pass**: a segment only starts on a `GL_FIXED` client array
  or an orthographic projection. No irrlicht path uses either, and the port's intro is excluded
  by the clip-space test above.

Nothing in this depends on the engine size. The rescue's numbers are the engine's own UI-space
constants (480x320) and the viewport that scales them is the engine's (`glViewport(0,0,w,h)` at
`0x49ddfa`/`0x492cf0`, already the full window in the log). The port's viewport/scissor scaling
is a no-op when `engine_width/height` equals the window (the player's run had 1280x720 for
both), and it scales the engine's own rectangles when they differ, so 854x480 and 1280x720 take
the same path.

`SCHP.SetIGPLanguage(I)V`, the one unhandled Java answer left in the log, is now answered
(`source/schp_jni.c`: logged, value remembered; the port's language still comes from
`config.ini`).

**What the next run should show.** In the menu, within a few hundred frames:

```
[ui2d] the engine's 2D pass is drawing: a GL_FIXED client array arrived
[ui2d] draw #1 glDrawElements(mode 0x4, count N) vertex array type 0x1402 (GL_FIXED: the Lib2D
        2D path), projection perspective, fbo 0 -> 2D (the port supplied the 2D projection)
[ui2d] the 2D pass arrived with no ortho projection: installed the engine's own (...)
[ui2d] 2D draw #1 glDrawElements(...): fbo 0, viewport 0,0 1280x720
[ui2d]   blend 1 src 0x302 dst 0x303 | depth test 0 mask 0 | cull 0 (mode 0x405) | scissor test 0
[ui2d] frame 700: ... 2D draws, ... 2D segments, 0 2D draws into a non-zero fbo, ortho seen yes
```

and the menu visible. Two things to read carefully if it is not:

* `frame 700: 0 draws` or no `[ui2d]` line at all -- the engine's 2D pass is not being submitted
  in this build at all (then the sprite/text draw is upstream of GL and the next step is the
  `State_MainMenu` call at `0x3832a8`, not the GL layer);
* `2D draws into a non-zero fbo` greater than zero -- the UI renders into an off-screen
  framebuffer that nothing composites, and the `[fbo]` lines name it and say whether it was
  complete.

### 6.5 The 2D pass measured inside the engine: there are *two* 2D renderers, and the one 6.4 measured is dead code

Everything in 6.4 is correct about *what Graphics2D does*, but it drew one conclusion too many.
`glOrthox` is called from exactly two places (`Graphics2D::BeginRendering` `0x49de14` and
`cIGP::setOrientationOrtho` `0x492d0a`, both re-checked in the disassembly) -- however
**neither of those is the game's UI.** The engine has two unrelated 2D renderers, and only one
of them is the menus/HUD:

| | renderer | who uses it | 2D projection comes from |
|---|---|---|---|
| 1 | `Graphics2D` (lib2D, 480x320 fixed-point) | `cIGP` only -- the Gameloft store/"IGP" overlay behind `Game::State_IGP` | `glOrthox` (`BeginRendering`) |
| 2 | irrlicht's video driver 2D mode | the game's menus and HUD | `setTransform` + `glLoadMatrixf` (inside `beginScene2D`) |

So "`glOrthox` never ran" says nothing about the menus: in the main menu it is *expected*.
That is why the `[ui2d]` probe in 6.4 never printed -- not because it was keyed badly, but
because the 2D pass it was waiting for (`GL_FIXED` client arrays, `glOrthox`) cannot happen
while the IGP is closed.

#### 6.5.1 The call graph of the 2D path

Every 2D entry point is **vtable-only** in this build: a full `.text` scan of
`work/schp2_disasm.txt` finds no `bl`/`blx` to `Graphics2D::BeginRendering` (`0x49ddb0`),
`EndRendering` (`0x49dd8c`), `Flush` (`0x49da58`), `DrawTexture` (`0x49d554`),
`CCommonGLDriver::beginScene2D` (`0x3f9f44`) or `endScene2D` (`0x3fa184`). Their addresses
appear in `.data.rel.ro` only, in the vtables below.

`_ZTV10Graphics2D` = `0x523d20`, so the object's vptr is its address point `0x523d28`
(`_ZTV` + 8: two words of RTTI header, then the virtual functions; identical for every class
here):

| slot | address | function | notes |
|---|---|---|---|
| `[0]` | `0x523d28` | `Graphics2D::BeginRendering` `0x49ddb0` | the only `glOrthox` caller of the pair (`0x49de14`) |
| `[1]` | `0x523d2c` | `Graphics2D::EndRendering` `0x49dd8c` | |
| `[2]` | `0x523d30` | `Graphics2D::Flush` `0x49da58` | `glDrawElements`, `GL_FIXED` arrays, `0x49dd1c` |
| `[3]` | `0x523d34` | `Graphics2D::paintModule` `0x49d41c` | what `ASpriteIGP` calls |

* **The only instance is made in `cIGP::cIGP`** (`bl Graphics2D::Graphics2D` at `0x495d5a`,
  the C1/C2 pair at `0x495e02`), destroyed in `cIGP::release` (`0x49573e`), and the only code
  that touches it is `cIGP::paint` (`Graphics2D::ClearScreen` at `0x495896/0x495900/0x495908`)
  and `cIGP::state_alloc` (`ASpriteIGP::setGraphics(GraphicsXD*)` x5, `0x494dd2..0x494fe0`).
  `cIGP` is the store overlay; `Game::State_IGP` `0x3807b4` is its state.
* **`Graphics2D::DrawTexture` `0x49d554` appears nowhere at all** -- not in a vtable slot
  (`0x49d555` is not a word in any section) and not in a call. It is dead code in this build.
  The `glDrawArrays(GL_TRIANGLE_STRIP,0,4)` 2D path that 6.4 documented therefore cannot run.

The menu's own path, on the other hand, is irrlicht's, and it is reached like this:

```
Game::paint                                    0x2ce354
  StateMachine::UpdateState(this, state, 4)    0x37c8f0     <- the 3D pass
    vtable[0] of Game = Game::DispatchState    0x507160 -> 0x2ced2c
      state & 0x1f -> jump table (24 states)
        Game::State_MainMenu(this, state, 4)   0x383244
          +0x53c  Menu3DItemManager::DrawItems3D   0x39a36c
                  MenuWorld::Draw                  0x39d4f8
  <driver>->beginScene()  (virtual)
  StateMachine::UpdateState(this, state, 3)    0x37c8f0     <- the 2D pass
    Game::DispatchState(state, 3)
      CScreenEffect::Draw                      0x391a84
      Game::State_MainMenu(this, state, 3)     0x383244
        +0x64   Menu3DItemManager::DrawItems2D 0x39a344   *** EMPTY STUB ***
        +0x108  sprite draw via GApplication   0x383302..0x383332
        +0x1d4  CSprite::PaintFrame            0x38343c (slot +52)
        +0x748  CFont::DrawPage                0x38398c
        +0x7be  CFont::DrawPage                0x383a02
                  -> CFont's vtable +0x58 = CFont::DrawString 0x3baa5c
                     (_ZTV5CFont 0x50be98, slot 0x50bef8)
  <driver>->endScene()    (virtual)
```

The menu's sprite and text draws both end in `irr::video::CCommonGLDriver::draw2DImage`
(`0x3fb9e0`, slot `0x51ae08` in the live `COpenGLESDriver` vtable / `0x50e740` in
`CCommonGLDriver`'s) -> `drawQuads` (`0x3fb884`) -> `drawVertexPrimitiveList` (`0x3fb3d0`) ->
`setRenderStates2DMode` (`0x3fc750`), which switches the material **but sets no matrix**.
`Game::State_MainMenu`'s mode-3 pass calls `CSprite::PaintFrame(13, x, y, 0, 0, 0, colour)`
through `[sprite vtable + 52]` (`CSprite`'s vtable is `_ZTV7CSprite` `0x50c018`, address point
`0x50c020`, `PaintFrame` at `0x50c054`); `CFont` is a `CSprite` subclass with its own copy of
that slot (`0x50bed4`).

#### 6.5.2 The gate

Three facts, all from the code above:

1. **The engine's 2D menu-item pass is gone.** `Menu3DItemManager::DrawItems2D` `0x39a344`,
   called by `State_MainMenu` at `0x3832ca`, is, in full:
   `push {lr}; sub sp,#12; ldr r2,[canary_slot]; str; ldr; cmp; bne __stack_chk_fail; add sp,#12;
   pop {pc}`. It contains no call of any kind. The menu's items are drawn as 3D `Menu3DItem`
   scene nodes on the mode-4 pass instead, which is why 3D content works and the *items* are
   not what is missing.
2. **`Graphics2D`/`glOrthox` cannot run in the main menu** (only `cIGP` builds one), so a log
   without `glOrthox` is the normal, healthy state of the main menu, not evidence of a missing
   pass.
3. **The 2D projection for the game's UI is installed by exactly one function,
   `CCommonGLDriver::beginScene2D` `0x3f9f44`**, and it has no callers except its vtable slot
   (offset `+44` from the driver's address point: `0x51ad6c` in `_ZTV COpenGLESDriver`,
   `0x50e6a4` in `_ZTV CCommonGLDriver`, `0x51b094` in the construction vtable). It saves the
   3D world/view/projection transforms (`getTransform` `0x3fa1f0`), installs a
   `SMaterial` built for 2D, then calls `setTransform` (`0x3fa200`) for transformation states
   0, 1, 3, 4 with the matrix `m[0] = 2/w`, `m[5] = -2/h`, `m[10] = -2/1000`-style built at
   `0x3fa066..0x3fa132`. `endScene2D` `0x3fa184` puts the 3D matrices back.

   **If that pair never runs, every 2D sprite and glyph is multiplied by the 3D camera's
   projection and lands outside the viewport** -- invisible, at the right pixel coordinates, with
   no GL error and no draw missing. That is exactly the reported symptom, and it is the only
   single-point explanation the code offers.

The measurement in 6.5.3 exists to decide between that and its alternatives with one hardware
run instead of a guess.

#### 6.5.3 What the port now instruments (`source/schp_ui2d.c`)

Called from `port_load` in the module's writable phase (`so_map_writable` .. `so_finalize`,
which is the phase `so_util.h` documents as "the phase in which another module hooks it"), so
the patches are in the pages the kernel then seals RX.

**Mechanism: vtable slots, not function prologues.** Every one of these functions is reachable
only through a vtable, so replacing the slot needs no instruction copying, nothing to relocate,
and no PC-relative literal to fix up: the host wrapper logs and then calls the original at its
own first instruction, with the arguments it was handed. Guest and host are both AArch32 AAPCS
(softfp, `-mfloat-abi=softfp` in `runtime/runtime.mk`), so the pass-through is exact -- float
arguments are treated as raw bits so the wrapper cannot depend on the float ABI. Each slot is
verified first (it must hold `load_virtbase + <original>`); a mismatch logs `... left alone`
and changes nothing, so another build cannot be silently patched.

| slot (module offset) | was | now |
|---|---|---|
| `0x507160` `_ZTV4Game`+8, vfn0 | `Game::DispatchState` `0x2ced2c` | host logger -> original |
| `0x523d28` `_ZTV10Graphics2D`+8, vfn0 | `Graphics2D::BeginRendering` `0x49ddb0` | host logger -> original |
| `0x523d2c` vfn1 | `Graphics2D::EndRendering` `0x49dd8c` | host logger -> original |
| `0x523d30` vfn2 | `Graphics2D::Flush` `0x49da58` | host logger -> original |
| `0x50bef8` `_ZTV5CFont`+8+0x58 | `CFont::DrawString` `0x3baa5c` | host logger -> original |
| `0x50c054` `_ZTV7CSprite`+8+52 | `CSprite::PaintFrame` `0x3be4a8` | host logger -> original |
| `0x50bed4` `_ZTV5CFont`+8+52 | `CSprite::PaintFrame` (font's copy) | host logger -> original |
| `0x51ae08` / `0x50e740` / `0x51b130` | `CCommonGLDriver::draw2DImage` `0x3fb9e0` | host logger -> original |
| `0x51ad6c` / `0x50e6a4` / `0x51b094` | `CCommonGLDriver::beginScene2D` `0x3f9f44` | host logger -> original |
| `0x51ad70` / `0x50e6a8` / `0x51b098` | `CCommonGLDriver::endScene2D` `0x3fa184` | host logger -> original |

`Game::DispatchState` is the state machine's whole dispatch (`StateMachine::UpdateState`
`0x37c8f0` calls `vtable[0]` for every pass of every state, and there is no direct call to
`DispatchState` anywhere), so mode 3 = "the 2D pass of `Game::paint`" and mode 4 = "the 3D one"
come out of the log directly, for every state.

**The one code patch.** `Menu3DItemManager::DrawItems2D` `0x39a344` is reached by a direct `bl`
(`0x3832ca`), so there is no slot to swap -- but its body draws nothing, which makes it the one
function that can be reproduced in full in C. Its first 20 bytes are replaced with

```
2D E9 3F 50   push.w {r0,r1,r2,r3,r4,r5,r12,lr}   8 registers: SP stays 8-byte aligned
4B 02         ldr    r3,[pc,#8]                   -> the address at +0x10
98 47         blx    r3                           schp_ui2d_drawitems2d()
BD E8 3F 90   pop.w  {r0,r1,r2,r3,r4,r5,r12,pc}   restore and return to the caller
00 BF 00 BF   nop; nop                            padding to the literal
<word>        the host function
```

(assembled and byte-compared with `arm-none-eabi-as`), written with `so_patch_code`
(`runtime/source/so_util.c`), which in the writable phase is a plain `memcpy` into the pages
`so_finalize` then seals; the kernel's permission change provides the cache maintenance the
port cannot do from EL0. What is lost is the stack-canary check and `push {lr}`, nothing else.

Log tags: `[2d]` (all of the above) and the per-frame summary
`[2d] frame N: begin=X flush=Y draws=Z font=F b2d=B/E sprite=S/T img=I states=K`, printed on
the mode-3 dispatch (once per frame) for the first 8 frames and then at frame 300, and every
3600 frames.

**The state ids**, from the 24-entry jump table `Game::DispatchState` uses (`0x4a80e4`, each
entry a byte offset from that base; case bodies `0x2ceda0..0x2cee4e`):

| id | state | id | state | id | state |
|---|---|---|---|---|---|
| 0 | `State_MovieTrailer` | 8 | `State_MenuDead` | 16 | `State_SateliteIntro` |
| 1 | `State_GameIntro` | 9 | -- (the "not found" path) | 17 | `State_MinigamesMenu` |
| 2 | `State_GameSplash` | 10 | `State_MenuSound` | 18 | `State_LaptopMessage` |
| **3** | **`State_MainMenu`** (`bl 0x383244` at `0x2cee32`) | 11 | `State_CheatsMenu` | 19 | `State_MinigameLockpicking` |
| 4 | `State_LoadMenuWorld` | 12 | `State_IGMenu` | 20 | -- |
| 5 | `State_MenuOptions` | 13 | `State_GamePlay` | 21 | `State_IGP` |
| 6 | `State_MenuConfirmMM` | 14 | `State_LoadWorld` | 22 | `State_EquipMenu` |
| 7 | `State_MenuConfirmRestart` | 15 | `State_LoadNextLevel` | 23 | `State_Help` |

so the dispatcher logs, once per distinct (state, mode) pair,
`[2d] State_MainMenu entered (mode 3)`.

#### 6.5.4 Reading the next run

| in `debug.log` | meaning | next step |
|---|---|---|
| `[2d] State_MainMenu entered (mode 3)` and `(mode 4)` | the state machine is dispatching both passes | expected |
| `[2d] DrawItems2D entered` | `State_MainMenu`'s 2D pass really runs and really draws nothing itself | expected |
| `b2d=0/0` with `sprite`/`img` > 0 | **`beginScene2D` is never called**: the 2D draws are transformed by the 3D camera. This is the gate | fix below |
| `b2d=1/1` and `img=0` | the 2D bracket runs but the sprites never reach the driver | the gate is in `CSprite`/`CFont` |
| `sprite=0 font=0 img=0` | the mode-3 pass runs and draws nothing at all | the gate is upstream, in `State_MainMenu`'s own branch at `0x383302` |
| `begin=1` / `flush=1` | the IGP store overlay is drawing | unrelated to the menus |
| every `patched: ... =1` and no `left alone` | the build is the one this document describes | -- |

If the `b2d=0/0` case is what the log shows, the fix is the one the engine itself would have
applied: install a screen-space ortho projection (`glOrtho(0, w, h, 0, -1, 1)` in float, identity
modelview, `GL_DEPTH_TEST` off) for the duration of each 2D submission, and restore the 3D
matrices after it. The port can key that precisely now, because `source/schp_ui2d.c` already
marks the exact entry and exit of the 2D draws (`draw2DImage` and `CSprite::PaintFrame`
wrappers) -- a `ui2d_depth` counter that the GL layer's draw wrapper consults, rather than the
heuristic `GL_FIXED`/`glOrthox` classification of 6.4, which cannot fire on this path at all.

### 6.6 The three fixes (menu projection, loading-screen scale, language)

This section records *why* each change was made, the exact instructions it rests on, and what
the next run's `debug.log` must show. All addresses are link-time VAs in
`work/apk2/lib/armeabi/libschp.so` (7940271 B, universal 3.0.4).

#### 6.6.1 The `b2d` value the first run produced: 0/0, and why it was meaningless

The player's `debug.log` (the one this section was written against) has **no `[2d] frame` line
at all**, so `b2d` never printed. The reason is in the same log:

```
[2d] driver beginScene2D: slot 0x50e6a4 holds 0x38377f45, not 0x38377f44 -- left alone
[2d] driver endScene2D:   slot 0x50e6a8 holds 0x38378185, not 0x38378184 -- left alone
[2d] patched: dispatch=0 begin=0 flush=0 font=0 begin2d=0 drawitems2d=1
```

Every vtable entry in this engine is a **Thumb** function pointer: its low bit is set
(`0x38377f45 = 0x38377f44 | 1`). `hook_slot()` compared the raw word with `gva(expected)` (even),
so all seven probes were skipped, `hk_dispatch_frames` was never installed, and `frame_summary()`
-- the only place `b2d` is printed -- never ran. The GL-side `[ui2d] frame ... 0 2D segments`
counter is a different counter (the old GL "rescue", disabled) and says nothing about `b2d`.
So the honest reading is **b2d = 0/0 by construction**: the number was never measured. The
instrumentation bug is fixed by comparing `word & ~1` and saving the original as `|1`
(`va_code` / `va_thumb` in `source/schp_ui2d.c`); the same fix was applied to the five manual
slot patches (`Game::DispatchState`, `CFont::DrawString`, both `PaintFrame` slots, `draw2DImage`).

One more correction to 6.5.2: `beginScene2D`/`endScene2D` are not caller-less. `Game::paint`
`0x2ce354` obtains the driver from the device (`device->getVideoDriver()`, device vtable
`+0x1c`, established from `appInit` `0x2cbef4..0x2cbf0e`, which calls `setViewPort` on the
returned object), then calls:

```
2ce372: ldr r0,[r3,#0]        ; device
2ce374: ldr r3,[r0,#0]
2ce376: ldr r3,[r3,#28]       ; device->getVideoDriver()
2ce378: blx r3
2ce37a: ldr r3,[r0,#0]        ; driver vptr
2ce37c: ldr r3,[r3,#40]       ; +0x28
2ce380: blx r3                ; driver->beginScene2D()
2ce382: ... UpdateState(state, 3)   ; the 2D pass (DrawItems2D)
2ce38c: ldr r3,[r4,#0]
2ce390: ldr r3,[r3,#44]       ; +0x2c
2ce392: blx r3                ; driver->endScene2D()
```

The driver's vptr is `0x50e67c`: this ELF's vtables carry a **12-byte header** (`vtable for
CCommonGLDriver` at `0x50e670` = offset-to-top `0x87c`, typeinfo `0`, one zero word), and the
first virtual (`beginScene`) is at `0x50e67c` -- the same layout as `vtable for COpenGLESDriver`
`0x51ad38` (first virtual at `0x51ad44`) and `vtable for CNullDriver` `0x51a700`. Therefore
`vptr+0x28 = 0x50e6a4 = beginScene2D` and `vptr+0x2c = 0x50e6a8 = endScene2D`, i.e. the engine
**does** bracket the mode-3 UI pass with the 2D pair every frame. The port must therefore
observe that pair, not duplicate it.

#### 6.6.2 Fix 1 -- supply the engine's own `beginScene2D`/`endScene2D` when the pass is not in them

`source/schp_ui2d.c` now runs a segment manager around the engine's own functions:

* the driver pointer is taken from the hook's `self` (`beginScene2D`/`endScene2D`/
  `draw2DImage` are `CCommonGLDriver` methods, so `self` is `this`);
* `s_engine_2d` counts the engine's own `beginScene2D`/`endScene2D` (the vtable hooks forward
  to the saved originals, which are the exact slot values with the Thumb bit set);
* when a 2D submission arrives (`CSprite::PaintFrame`, `CFont::PaintFrame`, `CFont::DrawString`,
  `draw2DImage`) and `s_engine_2d == 0`, the port calls the **original `beginScene2D`**
  (`0x3f9f44`) through the saved pointer; the matching **original `endScene2D`** (`0x3fa184`)
  is called before the first 3D draw or at the frame boundary (`schp_gl_swap`). A supplied
  segment is never opened while the engine is inside its own bracket, and `s_in_transition`
  stops the `flush()` inside `beginScene2D`/`endScene2D` from re-entering the manager. The GL
  layer only *reports* draws to the manager; it never writes a matrix.

Because the calls go through the engine's functions, `setTransform` (`0x3fa200`) updates the
driver's cached matrices and its dirty bits exactly as the engine expects, and `endScene2D`
restores the saved 3D matrices -- which is precisely the property the two reverted GL-layer
attempts (push/`glOrthof`/pop) destroyed.

Log lines (once each, then counted in the per-frame summary):

```
[2d] beginScene2D supplied by the port (draw2DImage)
[2d] endScene2D supplied by the port (3D draw)      -- or (frame end)
[2d] frame N: ... b2d=<engine beg>/<engine end> ... supplied=<port beg>/<port end> engine2d=<depth>
```

If the engine's own bracket is what runs (the expected case, per 6.6.1), `b2d` will be `1/1`
for a menu frame, `supplied=0/0`, and the port has changed nothing.

#### 6.6.3 Fix 2 -- the 960x540 loading screen: scale the 2D modelview through `setTransform`

The engine's 2D projection is built by `beginScene2D` from
`getCurrentRenderTargetSize()` (`CCommonGLDriver::getCurrentRenderTargetSize` `0x3fd910`,
called through `vptr+0x108` at `0x3fa06e..0x3fa074`), and the render target is the window: the
engine's `createDevice` is handed the width/height the port passes to `GameRenderer.nativeInit`
(`appInit` `0x2cbede..0x2cbee8` passes the dimension at `sp+32`, filled from the nativeInit
width/height). The window is 1280x720, so the ortho is 1280x720 even for a pass the engine
laid out as 960x540 -- the loading screen then occupies a 960x540 rectangle in the top-left.

The port now records the last **design-space** viewport the engine asked for
(`glViewport` with 960x540 / 854x480 / 480x320, the same set `schp_gl_is_design_space` already
knew) and, after `beginScene2D` (supplied or the engine's own), reads the projection the engine
cached (`getTransform` `0x3fa1f0`; state 2 returns `this+0x210`, which is where `setTransform`
state 2 wrote the ortho) and compares its extents (`2/m[0]`, `-2/m[5]`) with the design space.
Only when the projection covers a larger space does it scale, by
`proj_w/design_w` and `proj_h/design_h`, through the engine's **own `setTransform`
(`0x3fa200`) on `ETS_VIEW` (0)**: state 0 is stored at `this+0x188` and `applyMatricesChanges`
(`0x3fc814`) uploads `view * world` as the modelview. The cache interaction is therefore the
normal one -- the engine knows the view matrix changed and re-uploads it -- and `endScene2D`
restores the saved 3D view. No `glScalef`/`glOrthof` is issued from the port.

Log line:

```
[2d] design space 960x540 under a 1280x720 2D projection: the 2D pass is scaled by 1.333x (engine setTransform ETS_VIEW)
```

#### 6.6.4 Fix 3 -- `_settings.dat` overrides the language; rewrite its u32 field

The engine's save wins over the `language` argument the port passes (`config.ini` `language=ch`
-> 7, `GameRenderer.nativeInit(..., 7)`), because:

* `appInit` `0x2cbea8` checks the file first and only writes the argument when it is absent:
  `existFile("_settings.dat")` at `0x2cbf34..0x2cbf3e` (string `0x4a75ac`, filesystem vtable
  `+0x34`), then `game+0x95c = <language argument>` at `0x2cbf42..0x2cbf4c` only on the
  false branch. The player's log shows the file is present.
* `Game::Init` `0x2cdfb8` calls `m_gameProfile.LoadProfile()` `0x2cfaf0` with
  `this+0x954` (`0x2cdfd2..0x2cdfd8`), i.e. the profile object is inline at `game+0x954`.
* `CGamePofile::LoadProfile` `0x2cfaf0` reads a u32 version and rejects anything but
  `0x3FC` = 1020 (`0x2cfb58..0x2cfb60`), then five one-byte flags (each normalised to 0/1,
  `0x2cfb6c..0x2cfbd0`), then `ReadS32` into `this+8` (`0x2cfbd2..0x2cfbda`) -- **file offset
  9**. `this+8 == game+0x95c`.
* `CGamePofile::SaveProfile` `0x2cf624` proves the layout by writing it: 4 (version) +
  5x1 (flags) + 7x4 + 24 + 24 + 5x4 = **105 bytes**, the size of the file on disk.
* `GApplication::Init` `0x3b5b48` loads `game+0x95c` (`0x3b5c6c..0x3b5c7a`, literal `0x95c` at
  `0x3b5e40`) into `CStrings::InitStringPack(..., lang)` and switches on it for the language
  sprite packs (`0x3b5c8a..0x3b5c98`).

`port_load` calls `fix_settings_language()` right after `pick_data_dir()`, before the engine's
`Game::Init`, and rewrites the little-endian u32 at file offset 9 to
`g_schp_cfg.language`; if the file is not 105 bytes / version 1020 it is removed so the engine
regenerates it (and `appInit` falls back to the argument). Log lines:

```
[schp] _settings.dat language 1 -> 7
[schp] _settings.dat language already 7
[schp] _settings.dat: none, the engine keeps the language it is told (7)
[schp] _settings.dat is not version 1020 (got N, M bytes): removed, the engine will write a fresh one
```

#### 6.6.5 What the next run must show

| line | proves |
|---|---|
| `[2d] patched: dispatch=1 begin=1 flush=1 font=1 begin2d=1 drawitems2d=1` and no `left alone` | the Thumb-bit fix installed the probes |
| `b2d=1/1` on a `State_MainMenu` frame | the engine's own `beginScene2D`/`endScene2D` ran (Game::paint `0x2ce37c`/`0x2ce392`) |
| `sprite`/`font`/`img` > 0 on that frame | the menu's sprite and text submissions really reach the driver |
| `[2d] beginScene2D supplied by the port` only if `b2d=0/0` | the port supplied the pair because the engine did not |
| `[2d] design space ... scaled by 1.333x` on the loading screen | the 960x540 pass is stretched to the window |
| `[schp] _settings.dat language 1 -> 7` then `[game] switch( lang )` and Chinese text | the save no longer overrides `config.ini` |
