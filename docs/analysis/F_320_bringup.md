# 3.2.0 bring-up: the startup crash after `SCHP.nativeGetInfo`

**Target:** `work/apk320/lib/armeabi/libschp.so`, 4 381 827 bytes,
`com.gameloft.android.GAND.GloftSCHP` 3.2.0 (versionCode 320), package path
without the `.ML` suffix. `source/port_config.h` carries the image size and
version; `tools/check_port.py` now checks this APK (`work/apk2` is 3.0.4).

This file is the evidence for the fix in `source/schp_main.c` and the JNI
robustness work in `runtime/source/jni_core.c`.

## 1. `crash.log` holds two reports, from two different runs

`crash.log` is opened with `FsOpenMode_Append` (runtime/source/exc_handler.c),
so it accumulates. The file on the player's SD card has two blocks:

| | block 1 | block 2 |
|---|---|---|
| thread | 1147 | 1274 |
| `pc` | `11818f68` = `SplinterCellConviction_nx+0x18f68` | `20bd7820` = `libschp.so+0x132820` (`SCHP_nativeInit+0x10`) |
| `far` | `0d8df160` | `00000000` |
| registers | `r2=0d3d8000 r4=00507160 r0=11edb698` | `r0=00000000` |
| stack | `#0 0d3d8000 libschp.so+0x0`, `#1 11816954 NRO+0x16954` | `#1 20bd7ab1 libschp.so+0x132ab0 (SCHP_nativeGetInfo)` |

The two runs had different guest ASLR bases (`libschp.so` at `0x0d3d8000` in
block 1, `0x20aa5000` in the run that wrote `debug.log`), so block 1 is not
the same run as block 2. `debug.log` also contains the guard line

```
[2d] the 2D probes are addresses in the 3.0.4 image; skipped for this one (4381827 bytes)
```

i.e. the run that ended at `SCHP.nativeGetInfo done` already had commit
`e74f3b4` ("3.2.0: do not touch the 3.0.4 probe slots"). Block 1 predates that
commit; block 2 is what is left.

### 1.1 What block 1 is (already fixed)

`far - libschp base = 0x0d8df160 - 0x0d3d8000 = 0x507160`. In the 3.0.4 image
(`work/apk2/lib/armeabi/libschp.so`) that address is

```
00507158 D vtable for Game
```

`0x507160` is `_ZTV4Game+8`, the first vtable slot the 2D probe reads:
`source/schp_ui2d.c` defines `VA_GAME_DISPATCH_SLOT 0x507160u` (line 72), and
`slot_holds()` (line 153) dereferences exactly `base + slot`.

The pc is matched exactly by rebuilding the pre-fix `schp_ui2d.c`
(`git show e74f3b4^:source/schp_ui2d.c`) with the same compiler flags. Its
`.text.schp_ui2d_hooks` is 0x9c0 bytes and comes after 0x9ec bytes of `hk_*`
functions in the object; from the object's current link position (0x184f4)
`schp_ui2d_hooks` therefore starts at `0x18ee0` and contains, at +0x88:

```
18f68  e7921004  ldr r1, [r2, r4]
```

with `r4` loaded with `0x507160` at +0x24..+0x28 (`movw r4, #0x7160;
movt r4, #0x50`). The report's `pc = 0x18f68`, `lr = 0x18f5c` (which is
`schp_ui2d_hooks+0x7c`, the return address of the `bl debugPrintf` at
`+0x78`), `r2 = base`, `r4 = 0x507160` and `far = base + 0x507160` all agree.
Stack frame `#1 11816954` is the return address in `port_load` right after its
`schp_ui2d_hooks(&g_schp_mod)` call (`source/schp_main.c`, `port_load`). The
3.2.0 image is 4 381 827 bytes (`0x42dc83`), so `base + 0x507160` is outside
its mapping; the abort is the expected result.

Commit `e74f3b4` makes `schp_ui2d_hooks()` return before touching any probe
when `SCHP_LIB_SIZE < 7000000`, which is the case for 3.2.0. The line quoted
above in `debug.log` is that guard working. Nothing further is needed for
block 1.

## 2. `NRO+0x18f68` in the reproducible build

Rebuilt from the current tree (`./package.sh`), the offset resolves to
`source/stb_vorbis.c`:

```
$ arm-none-eabi-addr2line -f -C -i -e SplinterCellConviction_nx.elf 0x18f68
compute_samples
.../source/stb_vorbis.c:5332
convert_samples_short
.../source/stb_vorbis.c:5387
```

The symbol is `convert_samples_short` (`0x18d54`, so `+0x214`); the inlined
body `addr2line` names is `compute_samples`, line 5332. In the build that
actually wrote block 1 the same address was `schp_ui2d_hooks+0x88`
(`slot_holds`, `source/schp_ui2d.c:154`, proved in 1.1) -- the two are
different code because `e74f3b4` removed the probe body in between. The
rebuilt address is **not** the block-1 crash site: at `0x18f68` the current
ELF contains `e3a06000 mov r6, #0`, not `e7921004 ldr r1, [r2, r4]`, and an
exhaustive byte/instruction search of the ELF finds no `e7921004` anywhere.
The 2D probe code that the old `pc` pointed into is compiled out (the guard's
condition is a compile-time constant), which moved every later symbol. The
block-1 fault is identified by its data and by the pre-fix object, above,
which are stable across builds.

The task's two facts come from the two blocks: `pc 11818f68` is block 1,
`libschp.so+0x132ab0` is block 2. They cannot both be the same abort.

## 3. The JNIEnv/JavaVM table

The guest sees `g_jni_env = &g_env_ptr`, with `g_env_ptr` pointing at 233
function slots. The layout is the Android `JNINativeInterface` the engine was
compiled against, not the stock order the words "JNI slot 169" suggest: the
port's enum puts the string functions at the same offsets the engine uses,
which is why 3.0.4 worked. The offsets 3.2.0 actually reads:

| offset | index | function | where |
|---|---|---|---|
| `0x54` | 21 | `NewGlobalRef` | `SCHP_nativeInit` (`0x132824`, argument is the `jclass`) |
| `0x1c4` | 113 | `GetStaticMethodID` | `SCHP_nativeInit` (`0x132846`, seven times) and `GLMediaPlayer_nativeInit` (`0x1319fe` onwards) |
| `0x29c` | 167 | `NewStringUTF` | `nativeDebugLog` (`0x1329de`) |
| `0x2a4` | 169 | `GetStringUTFChars` | `nativeGetInfo` (`0x132abe` etc.) |
| `0x234` | 141 | `CallStaticVoidMethod` | `nativeDebugLog` (`0x1329ee`) |
| `0x210` | 132 | `CallStaticLongMethod` | `nativeGetCurrentTime` (`0x132a34`) |
| `0x204` | 129 | `CallStaticIntMethod` | `nativeIsWifiEnabled` (`0x132a9c`) |
| `0x5c` | 23 | `DeleteLocalRef` | `nativeDebugLog` (`0x1329fc`) |

`jni_init` implements all of them; the run logs
`[jni] JNIEnv ready: 233 slots, 0 unimplemented`. `SCHP.nativeGetInfo` calls
slot 169 on each of its four arguments and `strdup`s the result, and
`debug.log` records `[schp] SCHP.nativeGetInfo done`: the four arguments are
the port's own `jni_str` objects, so **the fault is not `GetStringUTFChars`
receiving a non-jstring**. That hypothesis is ruled out by the log, not just
by reading the source.

The table is nevertheless hardened for the next build:

* every unimplemented slot now has its own entry point, logs
  `[jni] unimplemented env[%u] called (<name>)` once and returns 0 in both
  `r0` and `r1` (a defined answer for every JNI return type) instead of the
  old shared stub that logged the caller and returned an undefined register;
* slot 169 (and `jni_utf`) recognises a pointer that is not one of the
  runtime's `JObj`s and returns it unchanged; previously such an argument
  produced NULL, and the engine's `strdup(NULL)` would have been the crash.
  The port still passes real `jni_str` objects, so this is a guard, not the
  fix for this crash;
* the slot names are recorded by the implementation table itself, so a future
  hole names itself without a separate list.

The JavaVM table has the four documented entries (`DestroyJavaVM`,
`AttachCurrentThread`, `DetachCurrentThread`, `GetEnv`, plus
`AttachCurrentThreadAsDaemon`); its reserved words stay NULL, as the ABI
requires, and are never called.

## 4. The live crash: `SCHP_nativeInit+0x10`

`SCHP_nativeInit` (`0x132810`) starts:

```
13281c  ldr   r6, [r5, #0xc20]    ; &g_env (GOT slot -> 0x2f1060)
13281e  ldr   r0, [r6]            ; g_env
132820  ldr   r3, [r0]            ; pc here: functions table of g_env
132822  ldr   r3, [r3, #0x54]     ; JNIEnv[21] NewGlobalRef
132824  blx   r3                  ; NewGlobalRef(env, jclass)
...
132840  ldr.w r4, [r3, #0x1c4]    ; JNIEnv[113] GetStaticMethodID
132846  blx   r4                  ; seven of these, into 0x2f1034+4*i
```

The report has `r0 = 0` at `0x132820`, i.e. `[0x2f1060]` was still NULL. That
global is filled by `GameRenderer_nativeInit` (`0x132ba8`):

```
132bc8  ldr   r1, [r4, #0xc20]    ; &g_env
132bcc  str   r0, [r1, #0]        ; g_env = env  (its first argument)
```

3.2.0's Java does the same ordering in `GameRenderer.onSurfaceCreated`
(`work/dex320.txt`, lines 496-500):

```
0023  invoke-static {v1,v2,v3,v4}, GameRenderer;->nativeInit(IIII)V
0026  invoke-static {}, GLMediaPlayer;->init()V        ; -> nativeInit(0), getTotalSounds
0029  ... GLSoundPool.init(context)
002e  invoke-static {}, SCHP;->nativeInit()V           ; no int in 3.2.0
```

`SCHP.nativeInit` now only caches its class ref and seven static method IDs
(`sendAppToBackground`, `Exit`, `DebugLog`, `GetCurrentTime`, `isWifiEnabled`,
`Pause`, `sendTrackingInfo`); it no longer takes the navigation-bar int and no
longer stores its own `env`. The port called it **before**
`GameRenderer.nativeInit`, so the global was still NULL. The JNI slots involved
are 21 and 113, both implemented; no unimplemented slot is involved.

## 5. The fix

`source/schp_main.c` now calls the natives in the order Java 3.2.0 calls them:

```
SCHP.nativeGetInfo(...)
GameRenderer.nativeInit(profile, w, h, lang)   <- stores g_env, then appInit
GLMediaPlayer.nativeInit(0), nativeGetTotalSounds(), ...SameInstance()
SCHP.nativeInit()
GLResLoader.nativeInit(0), GLUtils$Device.nativeInit()
```

`source/schp_jni.c` uses 3.2.0's package (`.../GloftSCHP/`, no `.ML`) and adds
the seventh cached method, `SCHP.sendTrackingInfo()V` (the Java method posts
analytics; the port answers a no-op like the other SCHP notifications).
`tools/check_port.py` checks the 3.2.0 APK and symbol prefix and still reports
18/18 natives and 49/49 Java methods. No guest code is patched.

## 6. What the next run's log should show

The old abort line `pc 11818f68` must not appear at all (that run's probe code
is gone). The run should pass the two points the previous one did not:

```
[2d] the 2D probes are addresses in the 3.0.4 image; skipped for this one (4381827 bytes)
...
[jni] JNIEnv ready: 233 slots, 0 unimplemented
...
[schp] SCHP.nativeGetInfo done
[schp] GameRenderer.nativeInit(14, 1280, 720, 7)
[schp] engine started
[schp] sounds: N ids, M instances each
[schp] SCHP.nativeInit done
[schp] GLResLoader.nativeInit done
[schp] frame 1 presented
```

`[schp] engine started` means `GameRenderer.nativeInit` (and therefore
`appInit`/`irr::createDevice`) returned. `[schp] SCHP.nativeInit done` means
the cached `env` path and the seven `GetStaticMethodID` lookups worked. If the
run stops before `[schp] engine started`, the next suspect is inside
`appInit` (renderer/device creation), not JNI; if it stops between
`engine started` and `SCHP.nativeInit done`, the log will name the slot or
method from `schp_jni.c`.

`[jni] unimplemented env[%u] called (...)` should not appear in a healthy run;
if a new 3.2.0 entry point does reach a slot nothing implements, that line now
gives its index and name and the call returns 0.
