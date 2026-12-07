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
