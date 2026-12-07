# `libschp.so` — JNI surface and entry-point behaviour

**Target:** `work/apk/lib/armeabi-v7a/libschp.so`
ELF32 ARM, EABI5, 4 371 571 bytes, GCC 4.4.0, **not stripped**
(`.symtab` present: 33 056 entries; `.dynsym`: 12 597 defined). SONAME **`libscc.so`**.
`.text` = `0x131f38`..`0x29703c` (1 462 532 B); `.rodata` = `0x29703c`..`0x2b0210`;
`.bss` = `0x2ef81c`..`0x316ae4`; `.got` = `0x2ebe08`..`0x2ed270`.

Toolchain used: `arm-none-eabi-{objdump,readelf,nm}` from `C:\devkitPro\devkitARM\bin`.
Full disassembly dumped once to `work\schp_disasm.txt` (543 381 lines).
All strings below were verified by reading raw bytes out of the `.so`
(file offset == VA for `.text`/`.rodata`; for VA ≥ `0x2ca24c` file offset = VA − `0x1000`).

> **Address convention.** `nm` prints even addresses (e.g. `00133380`); the Thumb
> entry point is that address with bit 0 set (`0x133381`). `objdump` prints the even
> form, so this report uses objdump's numbering. Every "small" export is a 2–44 byte
> thunk into the real static function; the real work is in `0x131f38`–`0x1336b0`
> (`_jni_app.cpp`) plus the engine proper.

---

## 0. Cross-cutting facts (read this first)

### 0.1 There is **no EGL** — the Java `GLSurfaceView` owns and swaps the surface

`DT_NEEDED` of the `.so` (readelf `-d`):

```
NEEDED  libc.so   libstdc++.so   libm.so   libGLESv1_CM.so   libdl.so   liblog.so
SONAME  libscc.so
```

`libEGL.so` is **absent**, and a scan of all 188 undefined (`UND`) dynamic symbols
finds no `egl*` symbol at all — not `eglSwapBuffers`, not `eglGetDisplay`. The only
buffer-related GL imports are `glClear`, `glClearColor`, `glClearDepthf`,
`glFlush`. There is **no `glFinish`** either.

```
$ nm -D --undefined-only libschp.so | grep -i 'egl|swap|finish'
(no matches)
$ grep -i 'egl' work/schp_imports.txt
(no matches)
```

**Conclusion: the engine never presents a frame.** It renders into the current
EGL context supplied by `GameRenderer.onDrawFrame` (GLSurfaceView) and the Java side
(`GLSurfaceView`'s own EGL thread) does `eglSwapBuffers`. The port must do the same:
call `GameRenderer_nativeRender` from inside its own frame callback and present
outside the library.

### 0.2 The engine is an Irrlicht fork (GLES1 fixed-function)

Symbol names are Irrlicht's (`irr::video::CCommonGLDriver`,
`irr::video::CCommonGLTexture`, `irr::video::CTextureManager`,
`irr::scene::CMeshSceneNode`, `irr::core::dimension2d<int>`, `irr::io::IReadFile`,
`irr::createDevice`, …) with Gameloft additions (`GApplication`, `Game`,
`CSpriteManager`, `CStrings`, `ASpriteFont`). Only GLES1 + `GL_OES_framebuffer_object`
is used — no shader entry points are imported.

**OES FBO entry points actually imported** (the port must supply these ten):
`glGenFramebuffersOES`, `glBindFramebufferOES`, `glDeleteFramebuffersOES`,
`glFramebufferTexture2DOES`, `glFramebufferRenderbufferOES`,
`glCheckFramebufferStatusOES`, `glGenRenderbuffersOES`, `glBindRenderbufferOES`,
`glDeleteRenderbuffersOES`, `glRenderbufferStorageOES`.
They are used from `CCommonGLTexture`'s render-target constructor
(`0x210120`, calls at `0x210248/0x21026e/0x210278/0x210312/0x210328/0x21033c/0x210350`)
and from `CCommonGLTexture::unbindRTT` (`0x20ef78`).

### 0.3 Global-variable access idiom (needed to read the excerpts)

GCC emits `ldr rB,[pc,#..]` + `adr rT,.` + `add rB,rT` to materialise the **GOT base
`0x2ebe08`**, then indexes it with a small literal. So in every listing:

```
ldr  r3, [pc, #224]  @ (13347c)
ldr  r3, [r5, r3]                    ; r3 = *(GOT + 0xc8c)  = &g_JavaVM
```

means `g_JavaVM` lives at `GOT+0x0c8c` → **VA `0x316adc`**. This report gives both the
GOT offset and the resolved VA. For `.rodata` strings the literal is a *negative*
offset (`0xfffab2ae` ⇒ `0x2ebe08 − 0x54d52 = 0x2970b6`).

### 0.4 Global map (all resolved from GOT + `.rel.dyn`, zero-initialised `.bss` unless stated)

| VA | type | meaning | written by |
|---|---|---|---|
| `0x2ef990` | `JNIEnv*` | cached JNI env | `SCHP_nativeInit`, `GameRenderer_nativeInit` (GOT+0x0c5c) |
| `0x316adc` | `JavaVM*` | cached JavaVM | `JNI_OnLoad` (GOT+0x0c8c) |
| `0x2ef984` | `int` | "engine inited" | `GameRenderer_nativeInit` (GOT+0x12bc) |
| `0x2ef988` | `int` | "paused" | `GameRenderer_nativeInit`, `appPause` (GOT+0x09e8) |
| `0x2ef98c` | `int` | "renderer reinit pending" (0 on first init, 1 on a repeat init) | `GameRenderer_nativeInit` (GOT+0x100c) |
| `0x316ad8` | `int` | **screen width** (GOT+0x0acc) | `GameRenderer_nativeInit`, `nativeResize` |
| `0x316ae0` | `int` | **screen height** (GOT+0x0e3c) | `GameRenderer_nativeInit`, `nativeResize` |
| `0x2ed278` | `int` | width handed to `irr::createDevice` / `setViewPort` (GOT+0x138c) | `appInit` |
| `0x2ed27c` | `int` | height for the same (GOT+0x0c80) | `appInit` |
| `0x2ed270` | `int` | "navigation bar hidden" (GOT+0x0838) | `setNavigationHidden` |
| `0x2ed274` | `int` | **last touch action** (GOT+0x0b44) | `GameGLSurfaceView_nativeOnTouch` |
| `0x2ef890` | `int` | resume delay counter, set to **10** | `appResume` (GOT+0x0a10) |
| `0x2ef88d` | `char` | "suspend already sent" | `appPause` (GOT+0x0a34) |
| `0x2ed284` | `int` | per-frame "drawn" flag (GOT+0x0ef8) | `appUpdate` |
| `0x2ef898/9c/8a0` | `float` | accelerometer X/Y/Z, divided by 20.0 | `appOnAccelerator` |
| `0x2ef8a4/a8/ac` | `float` | orientation triple (Java passes `(FFF)V`) | `appOnOrientation` |
| `0x2ef8b4` | `IrrlichtDevice*` | `g_device` (GOT+0x03a0) | `appInit` |
| `0x2ef8b0` | `GApplication*` | `g_app` (GOT+0x0840) | `appInit` |
| `0x2ef86c` | `int` | key-routing guard (GOT+0x0b18) | — |
| `0x2ef83c/40/44/48` | `int` | **D-pad direction flags** UP/DOWN/LEFT/RIGHT | `Game::keyPressed/keyReleased` |
| `0x2ef964` | struct | `SCHP_nativeInit`'s cached class-ref + 7 static method IDs | `SCHP_nativeInit` |
| `0x2ef968` | struct | `GLMediaPlayer_nativeInit`'s cache (class-ref + 41 IDs, 0xa8 bytes) | `GLMediaPlayer_nativeInit` |

`0x2ef964` is reached as `GOT+0x3b5c` — that offset is *past* the end of `.got`
(0x1468 bytes) and lands in `.bss`; that is how the two method-id caches are located.
Both caches are the *same* struct layout: `+0x00 = jclass global ref`, `+0x04, +0x08, … = jmethodID`.

---

## 1. Native entry points

Exported names are `Java_com_gameloft_android_GAND_GloftSCHP_ML_<Class>_<method>`
(Java package `com.gameloft.android.GAND.GloftSCHP.ML`), confirmed from `.dynsym`:

```
$ nm -D --defined-only libschp.so | grep Java_
001335a8 T Java_..._GameGLSurfaceView_nativeOnTouch
001335d8 T Java_..._GameGLSurfaceView_nativePause
001335d0 T Java_..._GameGLSurfaceView_nativeResume
00133604 T Java_..._GameRenderer_nativeDone
00133640 T Java_..._GameRenderer_nativeInit
0013360c T Java_..._GameRenderer_nativeRender
00133614 T Java_..._GameRenderer_nativeResize
001327f0 T Java_..._GLMediaPlayer_nativeGetTotalSounds
001327f8 T Java_..._GLMediaPlayer_nativeGetTotalSoundsOfSameInstance
001327fc T Java_..._GLMediaPlayer_nativeSetStopOnMusic
001322e8 T Java_..._GLMediaPlayer_nativeInit
001334b0 T Java_..._SCHP_nativeAccelerator
0013314c T Java_..._SCHP_nativeCanInterrupt
00133310 T Java_..._SCHP_nativeGetInfo
00133380 T Java_..._SCHP_nativeInit
00133374 T Java_..._SCHP_nativeOnConfigurationChanged
0013359c T Java_..._SCHP_nativeOnKeyDown
00133590 T Java_..._SCHP_nativeOnKeyUp
001334c0 T Java_..._SCHP_nativeOrientation
00133504 T Java_..._SCHP_nativeProcessTouchpadAsPointer
```

There is also an exported **`JNI_OnLoad` at `0x1334d0`**.

### `JNI_OnLoad` (0x1334d0) — not in the given list but essential

```asm
1334d0  ldr  r3, [pc,#36]        @ 0x1b8930
1334d4  add  r2, pc, #0          @ r2 = 0x1334d8
1334d6  adds r3, r3, r2          @ r3 = GOT base 0x2ebe08
1334d8  ldr  r2, [pc,#32]        @ 0x00000c8c
1334dc  ldr  r3, [r3, r2]        @ &g_JavaVM
1334e0  str  r0, [r3, #0]        @ g_JavaVM = vm          <-- 0x316adc
1334e2  ldr  r3, [r0, #0]        @ vm->functions
1334e4  ldr  r3, [r3, #24]       @ JNIInvokeInterface.GetEnv
1334e6  blx  r3                  @ vm->GetEnv(&local, JNI_VERSION_1_4)
1334e8  cmp  r0, #0
1334ee  moveq r0, #0x00010004    @ JNI_VERSION_1_4  on success
1334f0  movne r0, #-1            @ JNI_ERR          on failure
```

Caches the `JavaVM*` in `0x316adc` and returns `JNI_VERSION_1_4` / `JNI_ERR`.
It does **not** register natives (`RegisterNatives` is never imported) — the exports
are resolved by name.

### 1.1 `SCHP_nativeInit` — `0x133380`, 304 B

Java: `SCHP.nativeInit(int)` (one int param; see `setNavigationHidden`).

Behaviour:

1. `g_env = env` (`0x2ef990`).
2. `setNavigationHidden(arg2)` — stores `arg2` into `0x2ed270`.
3. `g_JavaVM->AttachCurrentThread(&g_env, NULL)` (`functions[16]`, i.e. `AttachCurrentThread`).
4. `jclass global = env->NewGlobalRef(env, arg1)` (`functions[84]`), stored at
   `0x2ef964` — **the class comes from the `jclass` argument**, there is no `FindClass`.
5. Seven `env->GetStaticMethodID(env, cls, name, sig)` (`functions[452]`) calls, results
   stored in the cache at `0x2ef964`.

```asm
133388  ldr  r1, [pc,#232]     @ 0x00000c5c
13338e  ldr  r6, [r5, r1]      @ r6 = &g_env  (0x2ef990)
133390  str  r0, [r6, #0]
133392  mov  r0, r2
133394  bl   13203c <setNavigationHidden>
133398  ldr  r3, [pc,#224]     @ 0x00000c8c
13339e  ldr  r3, [r5, r3]      @ &g_JavaVM
1333a0  ldr  r0, [r3, #0]
1333a4  ldr  r3, [r3, #16]     @ AttachCurrentThread
1333a6  blx  r3
1333a8  ldr  r0, [r6, #0]      @ g_env
1333aa  mov  r1, r4            @ r4 = jclass arg
1333ae  ldr  r3, [r3, #84]     @ NewGlobalRef
1333b0  blx  r3
...
1333c8  ldr.w r4, [r3, #452]   @ GetStaticMethodID
1333cc  mov  r3, ip            @ sig  = 0x29717c = "()V"
1333d2  blx  r4
1333dc  str  r0, [r3, #4]      @ cache[0x04]
```

**Complete `GetStaticMethodID` list (all resolved against the `jclass` argument,
all IDs stored in the struct at `0x2ef964`).** `FindClass` is never called.

| cache off | name | signature | sig literal VA | call site |
|---|---|---|---|---|
| `+0x00` | *(NewGlobalRef of the `jclass` arg)* | — | — | `0x1333b0` |
| `+0x04` | `sendAppToBackground` | `()V` | `0x29717c` | `0x1333d2` |
| `+0x08` | `Exit` | `()V` *(shared)* | `0x29717c` | `0x1333ec` |
| `+0x0c` | `DebugLog` | `(Ljava/lang/String;)V` | `0x297241` | `0x133404` |
| `+0x14` | `GetCurrentTime` | `()J` | `0x2972fc` | `0x13341c` |
| `+0x1c` | `isWifiEnabled` | `()I` | `0x297277` | `0x133434` |
| `+0x18` | `Pause` | `()V` *(shared)* | `0x29717c` | `0x13344e` |
| `+0x10` | `LaunchGetGames` | `(I)V` | `0x2970b6` | `0x133466` |

`(shared)` = the compiler merged the identical literal; the operand is
`mov r3, ip` where `ip` was loaded once from `0xfffab374` (`0x29717c`).
Verified by hexdump: `0x29717c` = `28 29 56 00` = `"()V"`.

Note the **out-of-order store offsets** (4, 8, 12, 20, 28, 24, 16) — this is the
compiler's scheduling, and the table above is the mapping that the stores actually
produce, not the source order.

Returns `void`.

### 1.2 `GameRenderer_nativeInit` — `0x133640`, 112 B

Java: `GameRenderer.nativeInit(int, int, int, int)` (4 ints — see §3/§11).

It registers **no** method IDs and calls **no** `FindClass`. It only stashes
arguments and calls `appInit`:

```asm
133644  ldr  r4, [pc,#76]       @ 0x1b87bc
13364a  ldr.w ip, [sp, #24]     @ ip  = arg4  (after stmdb of 6 regs: [sp+24] = arg4)
13364e  adds r4, r4, r1         @ r4 = GOT base 0x2ebe08
133650  ldr  r1, [pc,#68]       @ 0x00000acc
133652  ldr  r7, [pc,#72]       @ 0x0000100c
133654  ldr  r1, [r4, r1]       @ &0x316ad8
133656  str  r3, [r1, #0]       @ g_width  = arg3
133658  ldr  r1, [pc,#68]       @ 0x00000e3c
13365a  ldr  r1, [r4, r1]       @ &0x316ae0
13365c  str.w ip, [r1]          @ g_height = arg4
133660  ldr  r1, [pc,#64]       @ 0x00000c5c
133662  ldr  r1, [r4, r1]       @ &g_env
133664  str  r0, [r1, #0]       @ g_env = env
133666  ldr  r1, [pc,#64]       @ 0x000012bc
133668  ldr  r6, [r4, r1]       @ &0x2ef984
13366a  ldr  r5, [r6, #0]       @ already-inited flag
13366c  cbnz r5, 13368a        @ if (inited) { *0x2ef98c = 1; return; }
13366e  ldr  r1, [pc,#60]       @ 0x000009e8
133670  mov  r0, r2             @ appInit(arg2, arg3, arg4, arg5)
133672  mov  r2, ip
133676  str  r5, [r1, #0]       @ g_paused = 0
133678  mov  r1, r3
13367a  ldr  r3, [sp, #28]      @ arg5
13367c  bl   1321d4 <appInit>
133680  movs r3, #1
133682  str  r3, [r6, #0]       @ g_inited = 1
133686  str  r5, [r3, #0]       @ *0x2ef98c = 0
```

So: `appInit(arg2, arg3, arg4, arg5)`; `arg3` → **screen width `0x316ad8`**,
`arg4` → **screen height `0x316ae0`**. Returns `void`. Re-entrant calls only set
`0x2ef98c = 1` and return.

### 1.3 `GameRenderer_nativeResize` — `0x133614`, 44 B

```asm
13361c  adds r1, r1, r0        @ GOT base
13361e  ldr  r0, [pc,#24]      @ 0x00000acc
133620  ldr  r0, [r1, r0]      @ &0x316ad8
133622  str  r2, [r0, #0]      @ g_width  = w  (arg2)
133624  ldr  r0, [pc,#20]      @ 0x00000e3c
133626  ldr  r1, [r1, r0]      @ &0x316ae0
133628  movs r0, #0
13362a  str  r3, [r1, #0]      @ g_height = h  (arg3)
13362c  mov  r1, r0
13362e  blx  131e24 <glViewport@plt>   @ glViewport(0, 0, w, h)
```

`nativeResize(int w, int h)`: stores `w` → `0x316ad8`, `h` → `0x316ae0`, then
`glViewport(0,0,w,h)`. **This is the only `glViewport` call in the whole library**
(it is the only import reference). Returns `void`.

### 1.4 `GameRenderer_nativeRender` — `0x13360c`, 8 B

```asm
13360c  push {r4, lr}
13360e  bl   13210c <appUpdate>
133612  pop  {r4, pc}
```

Pure forward to **`appUpdate()`** (see §10). Returns `appUpdate`'s `int`.

### 1.5 `GameRenderer_nativeDone` — `0x133604`, 8 B

`→ appDestroy()` → `GApplication::SelfDestroy()` (`0x1dd114`). Returns `void`.

### 1.6 `GameGLSurfaceView_nativePause` — `0x1335d8`, 44 B

```asm
1335e4  ldr  r3, [r3, r2]      @ &g_JavaVM   (0x316adc)
1335e6  movs r2, #0
1335ec  ldr  r0, [r3, #0]      @ vm
1335ee  ldr  r3, [r0, #0]      @ vm->functions
1335f0  ldr  r3, [r3, #16]     @ AttachCurrentThread
1335f2  blx  r3
1335f4  bl   132070 <appPause>
```

`vm->AttachCurrentThread(&g_env, NULL)` then `appPause()`:

```asm
132070  appPause:
132078  adds r4, r4, r3
13207c  ldr  r3, [r4, r3]  (GOT+0x09e8)   @ &0x2ef988
13207e  str  r6, [r3, #0]                 @ g_paused = 1
132082  ldr  r5, [r4, r3]  (GOT+0x0a34)   @ &0x2ef88d
132084  ldrb r3, [r5, #0]
132086  cbnz r3, 1320a0                   @ already suspended -> return
132088  bl   1dbcec <GApplication::GetInstance()>
13208c  bl   1dc8f4 <GApplication::Suspend()>
132092  strb r6, [r5, #0]                 @ g_suspendSent = 1
132096  ldr  r3, [r4, r3]  (GOT+0x10a0)
132098  ldr  r3, [r3, #0]
132098  cmp  r3, #13                      @ some state == 13 ?
13209c  bl   133168 <nativeSendAppBackground>   @ -> Java sendAppToBackground()
```

**No `glClear`, no `glFlush`, no swap here** — pause only suspends the app.

### 1.7 `GameGLSurfaceView_nativeResume` — `0x1335d0`, 8 B

```asm
1335d0  push {r4, lr}
1335d2  bl   131f88 <appResume>
1335d6  pop  {r4, pc}
```

```asm
131f88  appResume:
131f96  str  r1, [r2, #0]        @ 0x2ef988 = 0     (g_paused = 0)
131f9c  movs r2, #10
131f9e  str  r2, [r3, #0]        @ 0x2ef890 = 10    (resume delay)
```

Returns `void`. Note the **10-frame delay**: `appUpdate` decrements `0x2ef890`
and only calls `GApplication::Resume()` when it reaches 0 (see §10).

### 1.8 `GameGLSurfaceView_nativeOnTouch` — `0x1335a8`, 40 B

Java: `GameGLSurfaceView.nativeOnTouch(IIIII)V` — **5 ints** (verified in
`work\dex_dump.txt`). See §6.

```asm
1335b4  ldr  r1, [r1, r0]      @ GOT+0x0b44 -> 0x2ed274
1335b6  mov  r0, r3            @ appOnTouch arg0 = arg3
1335b8  ldr  r3, [sp, #16]     @ arg6
1335ba  str  r2, [r1, #0]      @ *0x2ed274 = arg2      (last raw action)
1335bc  ldr  r1, [sp, #8]      @ arg4
1335be  ldr  r2, [sp, #12]     @ arg5
1335c0  bl   131f38 <appOnTouch>
```

Returns `void`.

### 1.9 `SCHP_nativeOnKeyDown` / `nativeOnKeyUp` — `0x13359c` / `0x133590`, 12 B each

```asm
13359c  push {r4, lr}
13359e  mov  r0, r2        @ key code
1335a0  mov  r1, r3        @ (unused second int / repeat count)
1335a2  bl   1320e0 <appOnKeyDown>
```

`appOnKeyDown(int key, int x)` → `GApplication::GetGame()->keyPressed(key, x)`:
`key` → `Game+0x2a8`, `x` → `Game+0x2ac`. See §5. Returns `void`.

### 1.10 `SCHP_nativeAccelerator` — `0x1334b0`, 14 B

`appOnAccelerator(x, y, z)`; each value is converted `float` and **divided by 20.0**
(`0x41a00000`) then stored to `0x2ef89c`, `0x2ef8a0`, `0x2ef898`.

```asm
131fb0  vmov.f32 s15, #52      @ 20.0
131fce  vdiv.f32 s12, s12, s15
131fd6  vstr s12, [r2]         @ 0x2ef89c + 0
```
Argument order as materialised: `s12 = r0 → 0x2ef89c`, `s13 = r1 → 0x2ef8a0`,
`s14 = r2 → 0x2ef898`. Returns `void`.

### 1.11 `SCHP_nativeOrientation` — `0x1334c0`, 14 B

Java: **`SCHP.nativeOrientation(FFF)V`** — three *floats* (verified in
`work\dex_dump.txt`), so these arrive in `s0/s1/s2`-style register lanes and are stored
as `float`:

```asm
1334c0  push {r4, lr}
1334c2  mov  r0, r2
1334c4  mov  r1, r3
1334c6  ldr  r2, [sp, #8]
1334c8  bl   132000 <appOnOrientation>
```

`appOnOrientation` stores `r0 → 0x2ef8a4`, `r1 → 0x2ef8a8`, `r2 → 0x2ef8ac`
(GOT+0x13f8, +0x0d58, +0x0958) verbatim — no conversion, no range check. Pure setters,
returns `void`. (`0x1334b0 nativeAccelerator` has the identical 3-float shape and is
likewise `(FFF)V`; it additionally divides each component by `20.0f`.)

### 1.12 `SCHP_nativeCanInterrupt` — `0x13314c`, 24 B

```asm
13314c  ldr r3, [pc,#12]     @ GOT base
133154  ldr r2, [pc,#8]      @ 0x00000ef8
133156  ldr r3, [r3, r2]     @ &0x2ed284
133158  ldr r0, [r3, #0]     @ return *0x2ed284
13315a  bx  lr
```

**Returns the "has drawn a frame" flag at `0x2ed284`** (set to 1 by `appUpdate` after
each `GApplication::Update()`). It writes nothing. This is the Java side's
"is the engine far enough to accept an interrupt" query.

### 1.13 `SCHP_nativeOnConfigurationChanged` — `0x133374`, 10 B

```asm
133374  push {r4, lr}
133376  mov  r0, r2
133378  bl   13203c <setNavigationHidden>
```

Stores `arg2` into `0x2ed270` (the "nav bar hidden" flag) and returns `void`.

### 1.14 `SCHP_nativeGetInfo` — `0x133310`, 100 B

```asm
133310  stmdb sp!, {r4,r5,r6,r7,r8,lr}
133314  mov  r5, r3
13331a  movs r2, #0
13331e  ldr.w r3, [r3, #676]     @ JNINativeInterface[169] = GetStringUTFChars
133322  blx  r3                  @ GetStringUTFChars(env, arg2, 0)
133324  blx  131ec0 <strdup@plt>
...
13336c  bl   278ae0 <get_info>
```

Takes **four `jstring`s** (`arg2, arg3, arg4, arg5`), converts each to a
`strdup`'d C string, calls `get_info(a,b,c,d)` at **`0x278ae0`** and returns its
`int`. Writes no globals.

### 1.15 `SCHP_nativeProcessTouchpadAsPointer` — `0x133504`, 140 B

Not a thunk — it does its own work (see §6). Java-side name implies
`(int, int, int, int)`.

```asm
13351a  adds r1, r4, r1
13351c  ldr  r3, [r3, #24]      @ JNINativeInterface[6] = FindClass
13351e  blx  r3                 @ env->FindClass("android/view/ViewRoot")   @0x297323
133526  ldr  r0, [r5, #0]
133530  ldr.w r4, [r0, #132]    @ JNINativeInterface[33] = GetMethodID
133536  blx  r4                 @ GetMethodID(cls, "setProcessPositionEvents", "(Z)V")
...
13353e  ldr.w r3, [r3, #912]    @ JNIEnv slot 228
133544  blx  r3                 @ CallStaticVoidMethod(cls, mid, true)
13354c  ldr  r3, [r3, #68]      @ DeleteLocalRef
13354e  blx  r3
133554  ldr.w ip, [r3, #244]    @ JNIEnv slot 61
133560  blx  ip                 @ CallVoidMethod(env, arg1(obj), arg2, arg3, arg4)
```

This is the **only** place in the library that calls `FindClass`. The strings used
are `0x297323` = `"android/view/ViewRoot"`, `0x297339` = `"setProcessPositionEvents"`,
`0x297352` = `"(Z)V"` (all byte-verified). Returns `0` on the no-class path, `1`/`0`
on the final branch.

### 1.16 `GLMediaPlayer_nativeGetTotalSounds` / `...OfSameInstance` / `...SetStopOnMusic`

```asm
1327f0  movw r0, #681        @ 681 = 0x2A9
1327f4  bx   lr
1327f8  movs r0, #0
1327fa  bx   lr
1327fc  bx   lr
```

* **`nativeGetTotalSounds()` ≡ 681**
* **`nativeGetTotalSoundsOfSameInstance()` ≡ 0**
* **`nativeSetStopOnMusic(int)` is a no-op**

### 1.17 `GLMediaPlayer_nativeInit` — see §7.

---

## 2. The cached-method table

Two separate `struct { jclass cls; jmethodID mid[N]; }` caches exist, both in `.bss`:

* `0x2ef964` — `SCHP_nativeInit`, **7** static IDs, offsets `0x04…0x1c`.
* `0x2ef968`…`0x2efa10` — `GLMediaPlayer_nativeInit`, **41** static IDs,
  offsets `0x04…0xa4`. (`0x2ef964 + 4 = 0x2ef968`; the two caches are adjacent and
  the SCHP class-ref slot is `0x2ef964`, so the GLMediaPlayer struct starts at
  `0x2ef968` with its class-ref at `0x2ef968` and IDs from `0x2ef96c`.)

> Caveat: `SCHP_nativeInit` writes its class ref with `str r0,[r5,r7]` at `0x1333c0`
> where `r7 = 0x3b5c`, i.e. to `0x2ef964`. `GLMediaPlayer_nativeInit` uses the same
> `0x3b5c` base (`0x13232c: str r0,[r5,r7]`). So **both caches alias the same base
> `0x2ef964`** and the second `nativeInit` overwrites the first. `SCHP_nativeInit`
> runs first in the normal flow; treat the cache as single-instance and note the
> aliasing as an observed quirk (both `nativeInit`s are exported and both write
> `0x2ef964`).

### 2.1 `SCHP.nativeInit`'s 7 entries

| off | class resolved against | name | sig |
|---|---|---|---|
| +0x04 | the `jclass` argument | `sendAppToBackground` | `()V` |
| +0x08 | " | `Exit` | `()V` |
| +0x0c | " | `DebugLog` | `(Ljava/lang/String;)V` |
| +0x10 | " | `LaunchGetGames` | `(I)V` |
| +0x14 | " | `GetCurrentTime` | `()J` |
| +0x18 | " | `Pause` | `()V` |
| +0x1c | " | `isWifiEnabled` | `()I` |

### 2.2 `GLMediaPlayer.nativeInit`'s 41 entries

All are `GetStaticMethodID` (`functions[452]`) on **the `jclass` argument**
(`0x13231e` = `NewGlobalRef`, `0x13232c` = store to `0x2ef964`), no `FindClass`.

| off | name | sig | evidence |
|---|---|---|---|
| +0x04 | `isSoundLoaded` | `(II)I` | direct literal `0x132724` |
| +0x08 | `isSoundLoadedBig` | `(I)I` | direct `0x132728` |
| +0x0c | `unloadSound` | `(II)V` | direct `0x132730` |
| +0x10 | `unloadSoundBig` | `(I)V` | direct `0x132738` |
| +0x14 | `loadSound` | `(II)V` | spill `[sp,#8]` = `(II)V` |
| +0x18 | `loadSoundBig` | `(I)V` | spill `[sp,#12]` = `(I)V` |
| +0x1c | `playSound` | `(IIF)V` | direct `0x132748` |
| +0x20 | `playSoundBig` | `(IFZ)V` | direct `0x132754` |
| +0x24 | `pauseSound` | `(II)V` | spill |
| +0x28 | `pauseSoundBig` | `(I)V` | spill |
| +0x2c | `resumeSound` | `(II)V` | spill |
| +0x30 | `resumeSoundBig` | `(I)V` | spill |
| +0x34 | `stopSound` | `(II)V` | spill |
| +0x38 | `stopSoundBig` | `(II)V` | spill |
| +0x3c | `setVolume` | `(IIF)V` | spill |
| +0x40 | `setVolumeBig` | `(IF)V` | direct `0x132778` |
| +0x44 | `getVolumeBig` | `(I)F` | direct `0x132780` |
| +0x48 | `resetSound` | `(I)V` | spill |
| +0x4c | `setPitch` | `(IIF)V` | spill |
| +0x50 | `stopAllSounds` | `()V` | direct `0x13278c` |
| +0x54 | `updateSoundVolume` | `()V` | spill |
| +0x58 | `resumeAllSoundBig` | `()V` | spill |
| +0x5c | `pauseAllSoundBig` | `()V` | spill |
| +0x60 | `stopAllPool` | `(I)V` | spill |
| +0x64 | `stopAllBig` | `(I)V` | spill |
| +0x68 | `stopAllSfx` | `()V` | spill |
| +0x6c | `stopAllMusic` | `()V` | spill |
| +0x70 | `stopAllVoice` | `()V` | spill |
| +0x74 | `destroySoundPool` | `()V` | spill |
| +0x78 | `releaseSoundPool` | `()V` | spill |
| +0x7c | `initSoundPoolArray` | `()V` | spill |
| +0x80 | `refreshSoundPool` | `()V` | spill |
| +0x84 | `loadMovie` | `(Ljava/lang/String;)V` | direct `0x1327c4` |
| +0x88 | `isMediaPlaying` | `(I)I` | spill |
| +0x8c | `isVideoCompleted` | `()I` | direct `0x1327d0` |
| +0x90 | `resetVideo` | `()V` | spill |
| +0x94 | `Paused` | `()V` | spill |
| +0x98 | `detectPhoneLang` | `()I` | spill |
| +0x9c | `detectPhoneManufacturer` | `()I` | spill |
| +0xa0 | `OpenGLive` | `(I)V` | spill |
| +0xa4 | `openBrowser` | `(Ljava/lang/String;)V` | spill |

**"direct"** = the signature literal is loaded immediately before the call and I read
it byte-for-byte out of `.rodata`. **"spill"** = the compiler materialised the pointer
once and kept it in a stack slot (`[sp,#4]…[sp,#28]`), reloading it per call; I resolved
those through the spill slots. **These 33 are one inference step further from the
bytes than the 8 "direct" rows — treat them as high-confidence but verify against the
Java class if a signature is load-bearing.** Only 13 distinct signature literals exist
in the whole GLMediaPlayer region:

```
0x297079 (II)I   0x297090 (I)I   0x2970a1 (II)V   0x2970b6 (I)V
0x2970c5 (IIF)V  0x2970d9 (IFZ)V 0x297142 (IF)V   0x297155 (I)F
0x29717c ()V     0x297241 (Ljava/lang/String;)V    0x297277 ()I
0x2972fc ()J     0x297352 (Z)V
```

### 2.3 Other Java call-ins (not method-id caches)

| target | how | strings |
|---|---|---|
| `android/view/ViewRoot.setProcessPositionEvents(Z)V` | `FindClass` + `GetMethodID` + `CallStaticVoidMethod`, inside `nativeProcessTouchpadAsPointer` | `0x297323`, `0x297339`, `0x297352` |
| `SCHP.sendAppToBackground()` | `CallStaticVoidMethod` via cache `+0x04` | `nativeSendAppBackground` `0x133168` |
| `SCHP.Exit()` | via `+0x08` | `nativeExit` `0x13319c` |
| `SCHP.DebugLog(String)` | via `+0x0c`, `NewStringUTF` (`functions[668]`) | `nativeDebugLog` `0x1331d0` |
| `SCHP.LaunchGetGames(int)` | via `+0x10` | `nativeLaunchGetGames` `0x133238` |
| `SCHP.GetCurrentTime()` | via `+0x14` | `nativeGetCurrentTime` `0x133270` |
| `SCHP.Pause()` | via `+0x18` | `nativePause` `0x1332a8` |
| `SCHP.isWifiEnabled()` | via `+0x1c` | `nativeIsWifiEnabled` `0x1332dc` |

---

## 3. `GameRenderer_nativeInit` / `nativeResize` — size handling

* **`nativeInit` takes `(int, int, int, int)`.**
  `arg3` = **width** → `0x316ad8`; `arg4` = **height** → `0x316ae0`;
  `arg2` and `arg5` are forwarded to `appInit` as its first and last parameters
  (`arg5` is the **language index**, see §11).
* **`nativeResize` takes `(int w, int h)`** → stores `0x316ad8 = w`,
  `0x316ae0 = h`, then `glViewport(0, 0, w, h)`.

**Yes — there is an internal screen-size pair, and it is used for the projection:**

| global | VA | initial value |
|---|---|---|
| `g_width` | **`0x316ad8`** | `0` (`.bss`, NOBITS) — set by `nativeInit`/`nativeResize` |
| `g_height` | **`0x316ae0`** | `0` (`.bss`) — set by `nativeInit`/`nativeResize` |

Both start at 0 because they live in `.bss` (`0x2ef81c`..`0x316ae4`), which is
`NOBITS`; nothing in `.init_array` (1616 B, 404 pointers) initialises them.

A second pair holds the *device-creation* size, used to build the Irrlicht
`dimension2d` and the `setViewPort` rect, written by `appInit`:

```asm
1321f2  ldr  r3, [pc,#148]     @ 0x0000138c
1321fa  ldr  r6, [r4, r3]      @ &0x2ed278
1321fe  str  r5, [r6, #0]      @ 0x2ed278 = appInit arg1 = nativeInit's arg3 = W
1321f8  ldr  r3, [pc,#140]     @ 0x00000c80
13220c  movs r2, #16
13220e  ...
132214  bl   234d38 <irr::createDevice>   @ createDevice(9, dim(W,H), 16, false,false,false, 0)
...
132232  str.w ip, [sp, #32]    @ rect.UpperLeftCorner = (0,0)
13223a  ldr  r1, [r7, #0]
13223e  blx  r2                @ driver->setViewPort(rect(0,0,W,H))   [vtable +164]
```

So `0x2ed278` / `0x2ed27c` = the width/height used for `createDevice` +
`setViewPort`, and `0x316ad8` / `0x316ae0` = the window size the JNI layer was told
about (updated **without** an Irrlicht resize). **For the port, `0x316ad8`/`0x316ae0`
are the authoritative screen size** — they are written by both `nativeInit` and
`nativeResize`, and `nativeResize` re-issues `glViewport` from them.

The Irrlicht projection matrices themselves are built later from the driver's
viewport, so nothing else needs patching.

---

## 4. Render entry, pause/resume — who swaps?

| function | `glClear`? | `glFlush`? | `eglSwapBuffers`? |
|---|---|---|---|
| `GameRenderer_nativeRender` → `appUpdate` | no (directly) | no | **no** |
| `CCommonGLDriver::clearBuffers(int)` `0x20a19c` | **yes**, `blx glClear@plt` @ `0x20a248` | — | — |
| `CCommonGLDriver::endScene()` `0x20a2d8` | — | **yes**, `blx glFlush@plt` @ `0x20a2e8` | **no** |
| `GameGLSurfaceView_nativePause` | no | no | **no** |
| `GameGLSurfaceView_nativeResume` | no | no | **no** |

The only two GL "presentation-ish" call sites in the library:

```asm
0013171c <glClear@plt>   used at 0x20a248 (CCommonGLDriver::clearBuffers)
                         used at 0x23af4e (COpenGLESDriver::drawStencilShadow)
                         used at 0x293340 (Graphics2D::ClearScreen)
00131d88 <glFlush@plt>   used at 0x20a2e8 (CCommonGLDriver::endScene)
```

`eglSwapBuffers` is **not imported and not present anywhere in `.text`** — proven by
(a) no `libEGL.so` in `DT_NEEDED` (§0.1) and (b) `nm -D --undefined-only` contains no
symbol containing `egl`/`Swap`/`Finish`.

`glFinish` is likewise not imported.

**Answer: the Java `GLSurfaceView` swaps.** `nativeRender` just updates and draws into
the bound EGL surface; `endScene()` ends with `glFlush()` only. The port must present
the frame itself after calling `GameRenderer_nativeRender`.

---

## 5. `nativeOnKeyDown` / `nativeOnKeyUp` — key-code mapping

`appOnKeyDown` → `GApplication::GetGame()` → `Game::keyPressed(int,int)` at
`0x1339a0` (560 bytes of logic is not here; the whole function is 0x70 bytes):

```asm
1339a0 <_ZN4Game10keyPressedEii>:
1339a0  ldr  r3, [pc,#84]       @ 0x1b8460
1339a4  addw ip, pc, #0         @ ip = 0x1339a8
1339a8  push {r4, r5, lr}
1339aa  add  r3, ip             @ GOT base
1339ac  ldr.w ip, [pc,#76]      @ 0x00000b18
1339b0  ldr.w ip, [r3, ip]      @ &0x2ef86c
1339b4  ldr.w r4, [ip]          @ *0x2ef86c
1339b8  cbnz r4, 1339ee         @ if (guard) skip the direction handling
1339ba  sub.w ip, r1, #19       @ ip = key - 19
1339be  cmp.w ip, #3
1339c2  bhi.n 1339ee            @ if (key-19 > 3) skip
1339c4  tbb  [pc, ip]           @ 4-way jump table
1339c8  .word 0x0b080502        @ byte offsets 02 05 08 0b
1339cc  ldr.w ip, [pc,#48]      @ 0x00000c60
1339d0  b.n  1339e2
1339d2  ldr.w ip, [pc,#48]      @ 0x00000bc4
1339d6  b.n  1339e2
1339d8  ldr.w ip, [pc,#44]      @ 0x000012d8
1339dc  b.n  1339e2
1339de  ldr.w ip, [pc,#44]      @ 0x0000112c
1339e2  ldr.w r3, [r3, ip]      @ &flag
1339e6  mov.w ip, #1
1339ea  str.w ip, [r3]          @ *flag = 1
1339ee  str.w r1, [r0, #680]    @ Game+0x2a8 = key
1339f2  str.w r2, [r0, #684]    @ Game+0x2ac = state/param
1339f6  pop  {r4, r5, lr}
```

**Only four Android key codes are handled — the D-pad:**

| Android key code | constant | jump-table slot | global set to 1 | VA |
|---|---|---|---|---|
| **19** | `KEYCODE_DPAD_UP` | `tbb[0]` → `0x1339cc` | `0x2ef83c` | GOT+0x0c60 |
| **20** | `KEYCODE_DPAD_DOWN` | `tbb[1]` → `0x1339d2` | `0x2ef840` | GOT+0x0bc4 |
| **21** | `KEYCODE_DPAD_LEFT` | `tbb[2]` → `0x1339d8` | `0x2ef844` | GOT+0x12d8 |
| **22** | `KEYCODE_DPAD_RIGHT` | `tbb[3]` → `0x1339de` | `0x2ef848` | GOT+0x112c |

Everything else (including BACK, MENU, VOLUME) falls through to the two unconditional
stores `Game+0x2a8 = key`, `Game+0x2ac = arg2` and does nothing else. The
`tbb` byte table is `02 05 08 0b` at `0x1339c8`, i.e. four 3-byte-spaced blocks —
consistent.

`Game::keyReleased(int,int)` at `0x133a10` is the mirror image (same `key-19` test,
same four globals) — 0x50-byte function; it clears rather than sets (same GOT offsets
reused at `0x133a1c`ff.).

Note `0x2ef86c` acts as a **routing gate**: when non-zero, the D-pad flags are not
touched but the key is still latched into `Game+0x2a8`.

---

## 6. Touch handling

### 6.1 `GameGLSurfaceView_nativeOnTouch` — `(IIIII)V`

Register trace (see §1.8): `arg2 → 0x2ed274`; then
`appOnTouch(arg3, arg4, arg5, arg6)`.

`appOnTouch` at `0x131f38` builds an `irr::SEvent` on the stack and posts it:

```asm
131f3a  cmp  r0, #1
131f48  beq  131f58          @ action == 1
131f4a  cmp  r0, #2
131f4c  beq  131f5e          @ action == 2
131f4e  cbnz r0, 131f7a      @ action != 0 -> drop the event
131f50  adds r0, r0, #1
131f52  str  r0, [sp, #0]    @ ev+0x00 (EventType) = 1
131f54  adds r0, r0, #2      @ r0 = 3
131f56  b    131f64
131f58  str  r0, [sp, #0]    @ ev+0x00 = 1
131f5a  movs r0, #0          @ r0 = 0
131f5c  b    131f64
131f5e  movs r0, #1
131f60  str  r0, [sp, #0]    @ ev+0x00 = 1
131f62  adds r0, r0, #5      @ r0 = 6
131f64  str  r3, [sp, #4]    @ ev+0x04 = arg6
131f66  ldr  r3, [pc,#28]    @ 0x000003a0  -> &g_device
131f68  str  r0, [sp, #20]   @ ev+0x14 = 0 / 3 / 6   (EMOUSE_INPUT_EVENT)
131f6a  str  r1, [sp, #8]    @ ev+0x08 = arg4
131f6c  mov  r1, sp
131f6e  ldr  r3, [r4, r3]    @ g_device (0x2ef8b4)
131f70  str  r2, [sp, #12]   @ ev+0x0c = arg5
131f72  ldr  r0, [r3, #0]
131f74  ldr  r3, [r0, #0]
131f76  ldr  r3, [r3, #100]  @ IrrlichtDevice vtable + 100 = postEventFromUser
131f78  blx  r3
```

**Event encoding** (`SEvent`, 24-byte stack frame):

| offset | value |
|---|---|
| `+0x00` | `1` = `EET_MOUSE_INPUT_EVENT` (Irrlicht: `EET_GUI_EVENT=0`, `EET_MOUSE_INPUT_EVENT=1`) |
| `+0x04` | `arg6` |
| `+0x08` | `arg4` |
| `+0x0c` | `arg5` |
| `+0x10` | **never written** (uninitialised — the button/shift bitfield word; the engine only reads `Event` and `X`/`Y`, so this is benign but is a real latent bug) |
| `+0x14` | action → **0 / 3 / 6** |

**Action mapping** (Java `MotionEvent` action → Irrlicht event):

| input `arg3` | `ev+0x14` | meaning |
|---|---|---|
| `0` (`ACTION_DOWN`) | **3** | (`EMIE_LMOUSE_LEFT_UP` in stock Irrlicht 1.7 numbering — this fork's enum is shifted; treat `0/3/6` as "down/up/move" **by slot**, not by stock name) |
| `1` (`ACTION_UP`) | **0** | |
| `2` (`ACTION_MOVE`) | **6** | |
| anything else | — | event dropped entirely |

So the observable contract is: **`arg3` is the action, and only 0/1/2 are accepted.
`arg6` lands in the field the engine reads as the pointer's first coordinate,
`arg4`/`arg5` in the second/third.** Because neither the native code nor the
`SEvent` field names are recoverable with certainty, map the port as:
`nativeOnTouch(a, action, c, d, b)` where `a→0x2ed274`, `action→EMIE`, `b→X`,
`c→Y`, `d→wheel` — that is the only assignment consistent with the six stores.

**Coordinate space:** the values are used **verbatim** — there is no multiplication,
division, or scaling by any screen-size global anywhere on the touch path. `appOnTouch`
copies `arg4/arg5/arg6` straight into the event and posts it. `g_width`/`g_height`
(`0x316ad8`/`0x316ae0`) are **not** referenced. So the coordinates are whatever the
Java `GLSurfaceView` supplied: **screen pixels** (the values the Java side gets from
`MotionEvent.getX()/getY()`), not normalised. Any letterboxing/scaling done by
`GLSurfaceView`'s viewport is *not* compensated in native code — the engine receives
raw surface pixels.

`0x2ed274` keeps the raw action of the last touch (a one-deep "previous action" cell,
also read by `appResume`, which zeroes it).

### 6.2 `SCHP_nativeProcessTouchpadAsPointer` — `0x133504`, 140 B

```asm
13351c  ldr  r3, [r3, #24]      @ FindClass
13351e  blx  r3                 @ FindClass("android/view/ViewRoot")  0x297323
133522  cmp  r0, #0
133524  beq  13357a             @ class missing -> return 0
133530  ldr.w r4, [r0, #132]    @ GetMethodID
133536  blx  r4                 @ GetMethodID(cls, "setProcessPositionEvents", "(Z)V")
13353c  cbnz r0, 133554          @ if (mid != 0) skip the "disable" branch
13353e  ldr.w r3, [r3, #912]    @ JNIEnv slot 228 (CallStaticVoidMethod family)
133544  blx  r3                  @ mid == 0 -> call with 0 and return
133546  cbz  r0, 13357a
13354c  ldr  r3, [r3, #68]      @ DeleteLocalRef
13354e  blx  r3                 @ drop the class ref
133550  mov  r0, r4
133552  b    13357c
133554  ldr.w ip, [r3, #244]    @ JNIEnv slot 61 = CallVoidMethod(env, obj, mid, ...)
133558  mov  r0, r5              @ env
13355a  mov  r3, r7              @ arg3
13355c  mov  r1, r6              @ arg1 = the Java object (this)
13355e  mov  r2, r4              @ the mid
133560  blx  ip
133562  ldr  r3, [r5, #0]
133566  ldr.w r3, [r3, #912]
13356a  blx  r3
13356c  cbnz r0, 133572
13356e  adds r0, #1              @ return 1
133572  ldr  r3, [r3, #68]
133574  mov  r0, r5
133576  ldr  r3, [r3, #68]       @ DeleteLocalRef
133578  blx  r3
13357a  movs r0, #0              @ return 0
```

Returns **1** if the `ViewRoot` route succeeded and the follow-up call returned 0,
**0** otherwise. It writes **no** engine global and does **not** generate a touch event
— it only toggles Android's `ViewRoot.setProcessPositionEvents(boolean)`. This is the
"route the touchpad as a mouse pointer" switch, implemented entirely on the Java side.

The three strings are byte-verified at `0x297323` (`android/view/ViewRoot`),
`0x297339` (`setProcessPositionEvents`), `0x297352` (`(Z)V`).

---

## 7. `GLMediaPlayer_nativeInit` — `0x1322e8`, 1288 B

Java: `GLMediaPlayer.nativeInit(int)` — verified in `work\dex_dump.txt`
(`invoke-static {v4}, …GLMediaPlayer;->nativeInit(I)V`).

What it does — **and does not do**:

1. `g_env = env` (`0x13230a`, `str r0,[r6,#0]`, `r6 = &0x2ef990`).
2. `g_JavaVM->AttachCurrentThread(&g_env, NULL)` (`0x132312`, `functions[16]`).
3. `cls = env->NewGlobalRef(env, arg1)` (`0x13231e`, `functions[84]`) → stored at
   `0x2ef964` (`0x13232c: str r0,[r5,r7]`).
4. **41 × `GetStaticMethodID(env, cls, name, sig)`** on that class, stored at
   `+0x04 … +0xa4` of the same struct.
5. Returns `void`.

It does **NOT**:
* `FindClass` anything,
* allocate a sound-table array,
* create an audio thread,
* call any `new`/`malloc`/`pthread_create` (no such imports appear in the function,
  and `pthread_*` is not imported by the library at all),
* use its single `int` parameter at all (the argument is ignored — `arg2` is never
  read in the 1288 bytes).

It is purely a **JNI cache-population** function. The sound table lives on the Java
side; the native side only keeps method IDs.

### `nativeGetTotalSounds()` = **681**

```asm
1327f0 <..._GLMediaPlayer_nativeGetTotalSounds>:
1327f0  movw r0, #681        @ 0x2A9
1327f4  bx   lr
1327f8 <..._nativeGetTotalSoundsOfSameInstance>:
1327f8  movs r0, #0
1327fa  bx   lr
1327fc <..._nativeSetStopOnMusic>:
1327fc  bx   lr
```

The port must reproduce: **`nativeGetTotalSounds() → 681`**,
**`nativeGetTotalSoundsOfSameInstance() → 0`**, **`nativeSetStopOnMusic(int)` → no-op**.
The Java `GLMediaPlayer` uses 681 to size its `SoundPool`/voice array; the C++ side
never allocates from it (`appGetTotalSounds` at `0x132034` separately returns `1`,
and `appGetTotalMusics` at `0x132038` also returns `1`).

---

## 8. Texture upload path

### 8.1 Result: **compressed textures are unreachable for this game's data**

`glCompressedTexImage2D` has exactly **three** call sites, all inside two static
helpers in `CCommonGLTexture.cpp`:

| call site | enclosing function |
|---|---|
| `0x20f790` | `irr::video::(anonymous)::loadATCTexture` `0x20fa64` |
| `0x20fb88` | `irr::video::(anonymous)::loadPVRTexture` `0x21043c` |
| `0x210736` | `irr::video::(anonymous)::loadPVRTexture` (software-decompress path) |

Those helpers are reached from **only one** place: the file-based constructor
`CCommonGLTexture::CCommonGLTexture(IReadFile*, const char*, CCommonGLDriver*)`
at `0x210868` (C2) / `0x210b08` (C1):

```asm
210978  cmp  r5, #0
21097a  beq.w 210ace            @ no file -> nothing
21097e  (file->getSize, file->read(hdr, 8))
2109a0  ldr  r1, [pc,#344] @ 0x210afc   @ 0xfffb6cd6 -> 0x2a2ade
2109a2  movs r2, #3
2109aa  blx  strncmp            @ strncmp(hdr, "DDS", 3)
2109b2  bne.w 210ae4            @ not DDS -> try BTEX/pvr
2109e6  bl   20fa64 <loadATCTexture>        @  <=== ATC path, only if "DDS"
...
210ae4  ldr  r3, [sp, #28]      @ file size
210ae6  cmp  r3, #8
210ae8  bne.n 210a7c            @ must be exactly 8 bytes
210a1e  ldr  r1, [pc,#224] @ 0x210b00  @ 0xfffb6cd1 -> 0x2a2ad9
210a26  adds r1, r7, r1         @ "BTEX"
210a2a  blx  strncmp            @ strncmp(hdr, "BTEX", 4)
210a30  cbnz r0, 210a7c
210a32  ldr  r1, [pc,#208] @ 0x210b04  @ 0xfffb94ec -> 0x2a52f4
210a34  adds r0, r3, #4         @ hdr+4
210a38  adds r1, r7, r1         @ "pvr"
210a3a  blx  strncmp            @ strncmp(hdr+4, "pvr", 4)
210a3e  cbnz r0, 210a7c
210a62  bl   21043c <loadPVRTexture>        @  <=== PVR path
```

Byte-verified magics (hexdump of `.rodata`):

```
0x2a2ad9  42 54 45 58 00   "BTEX"
0x2a2ade  44 44 53 00      "DDS"
0x2a52f4  70 76 72 00      "pvr"
```

and the dispatcher `CTextureManager::loadTextureFromFile(IReadFile*, const char*, bool)`
at `0x204578` uses the *same* two magics to decide whether to take the file-based
constructor or the image-decoder path:

```asm
2045b0  ldr  r1, [pc,#192] @ 0x204674  @ 0xfffb6cd1 -> "BTEX"
2045b2  movs r2, #4
2045b8  blx  strncmp
2045c0  bne.n 20464a                   @ not BTEX -> check DDS
2045c2  (seek to EOF)                  @ BTEX -> CCommonGLTexture(IReadFile*,…)
...
20464a  ldr  r1, [pc,#44]  @ 0x204678  @ 0xfffb6cd6 -> "DDS"
204650  adds r1, r5, r1
204652  blx  strncmp            @ 3 bytes
20465a  beq.n 2045d2            @ DDS  -> CCommonGLTexture(IReadFile*,…)
20465c  (seek 0, driver->vtable[336] = createImageFromFile)   @ everything else
204602  → driver->vtable[612] = createTexture(image, name, flags)
```

**Empirical check against the shipped data** — the `.pack` files are ZIP archives and
their entry census is decisive:

```
$ (ZIP central-directory scan of gameloft/games/SCHP/data/*.pack)
.cff  1511   .tga  1070   .bdae 913   .bin 118   .off 104
.bsprite 46  .xml 23     .irr 17     .ica 14    .bmap 12  .rlm 12
```

**1070 `.tga`, and zero `.dds`, `.pvr`, `.pkm`, `.atc`.** A sampled `.tga`
(`editor.pack::textures_bin/editor_blue.tga`) begins
`00 00 02 00 00 00 00 00 00 00 00 00 40 00 40 00` — TGA type 2 (uncompressed
true-colour), 64×64, length 12332 = 18 (header) + 64·64·3 + 26 (TGA 2.0 footer).
That matches the lead's note of a 44-byte total overhead, and it can never match
`"DDS"` or `"BTEX"`.

**Conclusion for the port: `glCompressedTexImage2D` is dead code for this title.
Support only the uncompressed `glTexImage2D` path.** Do not implement ATC/PVRTC.
(State it explicitly in the port: the compressed branches exist but the data never
selects them.)

### 8.2 `glTexImage2D` call sites and constants

Eleven call sites. The main texture path is
`CCommonGLTexture::CCommonGLTexture(const dimension2d<int>&, const char*,
CCommonGLDriver*, bool, bool, bool)` at `0x210120`, plus its C1 twin at `0x20fe2c`:

```asm
2102bc  ldr  r3, [r4, #64]      @ height
2102be  movs r1, #0             @ level = 0
2102c0  str  r1, [sp, #4]       @ border = 0
2102c2  movw r0, #3553          @ target      = GL_TEXTURE_2D (0x0de1)
2102c6  str  r3, [sp, #0]       @ height
2102c8  ldr  r3, [r4, #88]      @ format
2102ca  str  r3, [sp, #8]       @ format
2102cc  ldr  r3, [r4, #92]      @ type
2102ce  str  r1, [sp, #16]      @ pixels = NULL   (allocation-only upload)
2102d0  str  r3, [sp, #12]      @ type
2102d2  ldr  r3, [r4, #60]      @ width
2102d4  ldr  r2, [r4, #84]      @ internalformat
2102d6  blx  131c74 <glTexImage2D@plt>
```

and the field initialisation in the *file*-based constructor `0x2108ac`ff:

```asm
2108ac  movw r2, #6408          @ 0x1908 = GL_RGBA
2108ba  str  r2, [r4, #84]      @ tex->InternalFormat = GL_RGBA
2108bc  str  r2, [r4, #88]      @ tex->PixelFormat    = GL_RGBA
2108be  movw r2, #5121          @ 0x1401 = GL_UNSIGNED_BYTE
2108d4  str  r2, [r4, #92]      @ tex->PixelType      = GL_UNSIGNED_BYTE
```

Identical defaults appear in `CCommonGLTexture(IImage*, …)` at `0x20fc16`
(`movw r3,#6408` → `GL_RGBA`) and `0x20fc24` (`movw r3,#5121` → `GL_UNSIGNED_BYTE`).

**So on the path the game actually takes:**

| argument | value | constant |
|---|---|---|
| `target` | `0x0de1` | `GL_TEXTURE_2D` |
| `level` | `0` | — |
| **`internalformat`** | **`0x1908`** | **`GL_RGBA`** |
| width / height | `tex+0x3c` / `tex+0x40` | from the TGA header |
| `border` | `0` | — |
| **`format`** | **`0x1908`** | **`GL_RGBA`** |
| **`type`** | **`0x1401`** | **`GL_UNSIGNED_BYTE`** |
| `pixels` | image data (or `NULL` in the allocate-only ctor) | — |

`GL_BGRA (0x80e1)` is **never** used — the Irrlicht image loaders convert TGA/BMP to
`ECF_A8R8G8B8`/`ECF_A1R5G5B5` in software first. `GL_UNSIGNED_SHORT_4_4_4_4 (0x8033)`
appears only in the PVR path (`0x210520`), which is dead here.

`glTexParameteri` after upload (`0x2102f0`):

```asm
2102f0  movw r0, #3553      @ GL_TEXTURE_2D
2102f4  movw r1, #10241     @ GL_TEXTURE_MIN_FILTER (0x2801)
2102f8  movw r2, #9729      @ GL_LINEAR (0x2601)
2102fe  blx  glTexParameteri
```

i.e. **`GL_TEXTURE_MIN_FILTER = GL_LINEAR`**. In `loadATCTexture` the wrap mode is set
explicitly to `GL_REPEAT`:

```asm
20fb38  movw r1, #10242     @ GL_TEXTURE_WRAP_S (0x2802)
20fb3c  movw r2, #10497     @ GL_REPEAT (0x2901)
20fb4c  movw r1, #10243     @ GL_TEXTURE_WRAP_T (0x2803)
20fb50  movw r2, #10497     @ GL_REPEAT
```

**`GL_CLAMP_TO_EDGE` is nowhere in the library** (grep for `0x812f` / `33071` finds no
`glTexParameteri` argument). The wrap mode comes from
`CCommonGLTexture::updateParameters` (`0x20f00c`) driven by the material's
`SMaterial::TextureWrap` — the default is `GL_REPEAT`. If the port's fixed-function
emulation cares, replicate `GL_REPEAT` + `GL_LINEAR`/`GL_LINEAR_MIPMAP_LINEAR`, but do
**not** rely on `GL_CLAMP_TO_EDGE`.

Other `glTexImage2D` sites, for completeness (all reachable in normal play):
`0x20f3c8` (`regenerateMipMapLevels`), `0x20f822`+`0x20f852`
(`copyTexture` — `glTexImage2D` + `glTexSubImage2D`), `0x20ff5c/0x20fff6/0x210106/
0x21023c/0x2102d6/0x2103e4` (the two `CCommonGLTexture` constructors),
`0x27aef8/0x27afc8/0x27b0d2/0x27b1cc` (`loadImage`, `loadDemoIcon`,
`loadImageFromFile` — the splash/loading art), and `0x210762` (PVR software fallback).
`glCopyTexImage2D` is used at `0x20ef70`/`0x20efcc`
(`copyPixelsFromColorBuffer`, `unbindRTT`).

### 8.3 The compressed constants, for the record

`loadATCTexture` (`0x20fa64`) — a 128-byte custom header, fourCC at `+0x54`:

```asm
20faa2  ldr  r3, [sp, #112]     @ hdr+84 = fourCC
20faa4  ldr  r2, [pc,#244] @ 0x20fb9c  @ 0x41435441 = "ATCA"
20faa8  cmp  r3, r2
20faac  beq.n 20fadc            @ "ATCA" -> 0x8C93
20faae  add.w r2, r2, #0x08000000   @ 0x49435441 = "ATCI"
20fab4  beq.n 20fac0                @ "ATCI" -> 0x87EE
20fab6  add.w r2, r2, #0xd7000000   @ 0x20435441 = "ATC "
20fabc  bne.n 20faee                @ unknown  -> no format set
20faca  (puts "ATC Texture")
20fad2  movs r2, #8                 @ 8 bytes / 4x4 block
20fad4  movw r3, #35986 @ 0x8c92    @ GL_ATC_RGB_AMD
20fadc  (puts "ATCA Texture")
20fae4  movw r3, #35987 @ 0x8c93    @ GL_ATC_RGBA_EXPLICIT_ALPHA_AMD
20fae8  movs r2, #16
20fac0  movs r2, #16
20fac2  movw r3, #34798 @ 0x87ee    @ GL_ATC_RGBA_INTERPOLATED_ALPHA_AMD
```

| fourCC | `internalformat` | constant | block size |
|---|---|---|---|
| `"ATC "` (`0x20435441`) | **`0x8C92`** | `GL_ATC_RGB_AMD` | 8 B |
| `"ATCA"` (`0x41435441`) | **`0x8C93`** | `GL_ATC_RGBA_EXPLICIT_ALPHA_AMD` | 16 B |
| `"ATCI"` (`0x49435441`) | **`0x87EE`** | `GL_ATC_RGBA_INTERPOLATED_ALPHA_AMD` | 16 B |

then

```asm
20fb62  movw r0, #3553          @ GL_TEXTURE_2D
20fb54  movs r1, #0             @ level = 0
20fb68  str  r1, [sp, #4]       @ border = 0
20fb76  ldr  r2, [sp, #20]      @ internalformat (0x8C92/0x8C93/0x87EE)
20fb7a  mul.w r5, r5, r3        @ imageSize = ceil(h/4)*blocksize*ceil(w/4)
20fb82  str  r3, [sp, #12]      @ data = buf + 128
20fb84  mov  r3, r4             @ width
20fb86  str  r5, [sp, #8]       @ imageSize
20fb88  blx  1318fc <glCompressedTexImage2D@plt>
```

`loadPVRTexture` (`0x21043c`) — the 8-byte `"BTEX"+"pvr"` prefix is stripped
(`sub r6, r0, #8`), then a PVR-v3 header (`+0` = 52, `+0x2c` = `"PVR!"`,
`+0x14` = dataLength, `+0x0c` = mip count):

```asm
210488  cmp  r0, #51            @ file must be > 51 bytes
21048e  ldr  r3, [r4, #0]
210490  cmp  r3, #52
210492  bne.w 2107fc            @ hdr[0] must be 52
2104a2  blx  strncmp            @ strncmp(hdr+44, "PVR!", 4)
2104ac  ldr  r3, [r4, #20]
2104ae  subs r7, #60
2104b0  cmp  r3, r7             @ hdr[20] == filesize-60
2104be  ldr  r2, [r4, #12]
2104c0  adds r2, #1
2104c2  str  r2, [r3, #0]       @ *levels = numMipmaps + 1
2104c8  movw r2, #5121          @ default type = GL_UNSIGNED_BYTE
2104cc  ldrb r3, [r4, #16]      @ pixel-format selector = hdr[16]
2104ce  subs r3, #1
2104d4  cmp  r3, #24
2104d6  bhi.w 2107fc
2104da  tbh  [pc, r3, lsl #1]   @ 25-way switch
```

with per-case `format`/`type` constants:

| `hdr[16]` case | format | type |
|---|---|---|
| PVRTC 2bpp RGB | — | `0x8C01` (compressed) |
| PVRTC 2bpp RGBA | — | `0x8C03` |
| PVRTC 4bpp RGBA | — | `0x8C02` |
| 16-bit 4-4-4-4 | `0x1908` `GL_RGBA` | `0x8033` `GL_UNSIGNED_SHORT_4_4_4_4` |
| 16-bit 5-5-5-1 | `0x1908` `GL_RGBA` | `0x8034` `GL_UNSIGNED_SHORT_5_5_5_1` |
| 16-bit 5-6-5 | `0x1907` `GL_RGB` | `0x8363` `GL_UNSIGNED_SHORT_5_6_5` |
| 24-bit RGB | `0x1907` `GL_RGB` | `0x1401` `GL_UNSIGNED_BYTE` |
| 32-bit RGBA | `0x1908` `GL_RGBA` | `0x1401` |
| L / LA | `0x1909` / `0x190a` | `0x1401` |

Note `movw r2, #35841` (`0x8c01`), `movw r3, #35843` (`0x8c03`), `movw r3, #35842`
(`0x8c02`) at `0x210804/0x210810/0x210838`. `0x8C00`
(`GL_COMPRESSED_RGB_PVRTC_4BPPV1_IMG`) does **not** appear; `0x8C01` is
`GL_COMPRESSED_RGB_PVRTC_2BPPV1_IMG`.
The engine also carries `PVRTCDecompress(const void*, int, int, int, unsigned char*)`
at `0x235a24` (`bl 235a24 <_Z15PVRTCDecompressPKviiiPh>` at `0x210662`) — a full
software PVRTC decoder used when the GPU reports no compressed formats
(`glGetIntegerv(0x0cf5)` = `GL_NUM_COMPRESSED_TEXTURE_FORMATS` at `0x2106a6`).

None of this is reachable for this title's assets (§8.1).

---

## 9. Surface size / orientation / misc setters

| entry point | stores | returns |
|---|---|---|
| `SCHP_nativeOrientation(FFF)` | 3 floats verbatim → `0x2ef8a4`, `0x2ef8a8`, `0x2ef8ac` | void |
| `SCHP_nativeAccelerator(FFF)` | `x/20.0→0x2ef89c`, `y/20.0→0x2ef8a0`, `z/20.0→0x2ef898` | void |
| `SCHP_nativeCanInterrupt()` | nothing | `*(int*)0x2ed284` (the "drawn a frame" flag) |
| `SCHP_nativeOnConfigurationChanged(v)` | `v→0x2ed270` (nav-bar hidden) | void |
| `SCHP_nativeGetInfo(s1..s4)` | nothing | `get_info(a,b,c,d)` @ `0x278ae0` |
| `SCHP_nativeProcessTouchpadAsPointer(...)` | nothing | 1 on success, 0 otherwise |

All globals are zero-initialised `.bss`. Note `nativeAccelerator` expects the Java
side to pass **milli-g** values (it divides by 20.0f, i.e. it wants
`SensorManager` units ÷ 20 — the Java layer evidently pre-divides by ~9.81/20).

---

## 10. The engine's own main loop

`appUpdate()` at `0x13210c` is the per-frame driver, called by
`GameRenderer_nativeRender`:

```asm
13210c  push {r4, r5, r6, lr}
132110  add  r3, pc, #0
132112  adds r4, r4, r3        @ GOT base
132114  ldr  r3, [pc,#96]      @ 0x000012bc
132118  ldr  r3, [r4, r3]      @ &0x2ef984
13211a  ldr  r3, [r3, #0]
13211a  cmp  r3, #0
13211c  beq.n 132170           @ if (!g_inited) return 0
13211e  ldr  r3, [pc,#92]      @ 0x000009e8
132122  ldr  r3, [r4, r3]      @ &0x2ef988
132124  ldr  r3, [r3, #0]
132124  cbnz r3, 132170        @ if (g_paused)  return 0
132126  ldr  r2, [pc,#88]      @ 0x00000a10
13212a  ldr  r5, [r2, #0]      @ resumeDelay
13212c  cmp  r5, #0
13212e  ble.n 132148           @ not counting down -> draw
132130  subs r5, #1
132132  str  r5, [r2, #0]      @ --resumeDelay
132136  bl   1dbcec <GApplication::GetInstance()>
13213a  bl   1dc944 <GApplication::Resume()>          @ when it hits 0
132144  movs r0, #1
132146  b    132172            @ return 1
132148  ldr  r2, [pc,#60]      @ 0x00000ef8
13214c  str  r3, [r2, #0]      @ *0x2ed284 = 0
13214e  ldr  r3, [pc,#60]      @ 0x000003a0
132152  ldr  r0, [r3, #0]      @ g_device
132154  ldr  r3, [r0, #0]
132156  ldr  r3, [r3, #16]     @ IrrlichtDevice::run()
132158  blx  r3
13215a  cbz  r0, 132166
13215c  ldr  r3, [pc,#48]      @ 0x00000840
132160  ldr  r0, [r3, #0]      @ g_app
132162  bl   1dcb40 <GApplication::Update()>
132166  ldr  r3, [pc,#32]      @ 0x00000ef8
13216a  movs r0, #1
13216c  ldr  r3, [r4, r3]
13216e  str  r0, [r3, #0]      @ *0x2ed284 = 1
132170  ...
132172  pop {r4, r5, r6, pc}
```

So the chain is:

```
GameRenderer_nativeRender → appUpdate
  → g_device->run()                 (IrrlichtDevice vtable + 16)
  → GApplication::Update()          (0x1dcb40)
        → Game::paint()/run() ... → driver->beginScene/…/endScene()
                                    endScene() → glFlush()      <-- no swap
  → *0x2ed284 = 1                   (frame counter / "drawn" flag)
```

* **Frame driver: `GApplication::Update()` at `0x1dcb40`**, gated by
  `g_device->run()`.
* **`glFinish` is never called; `glFlush` is called exactly once per frame**, at the
  end of `CCommonGLDriver::endScene()` (`0x20a2e8`). `glClear` is called from
  `CCommonGLDriver::clearBuffers(int)` (`0x20a19c` → `0x20a248`) which `beginScene`
  invokes.
* **Fixed timestep?** No. There is no accumulator, no `getTimerTime`-based step, and
  no `clock_gettime`/`gettimeofday` in `appUpdate` or `GApplication::Update` — the
  frame simply advances by whatever the timer reports to Irrlicht's `ITimer`. There is
  one *frame-count* delay loop (the `resumeDelay = 10` counter) but that is a
  post-resume grace period, not a timestep.
* `appUpdate` returns **1** when it ran a frame (including the delay-countdown case)
  and **0** when the engine is not initialised or is paused. Java likely ignores it.

---

## 11. Language index (extra question)

### 11.1 The table is **not** indexed with a stride — it is expanded to 8 literals

`CStrings::InitStringPack(char* /*unused*/, char* packName, int lang)` at
**`0x1e2970`**:

```asm
1e2994  movs r2, #10
1e2996  mov  r0, r5             @ r5 = sp+72 = 10-byte suffix buffer
1e299a  blx  memset             @ suffix[0..9] = 0
1e299e  cmp  r6, #7             @ r6 = lang
1e29a0  bhi.n 1e29d4            @ lang > 7 (unsigned) -> leave suffix empty
1e29a2  tbb  [pc, r6]           @ 8-way jump table
1e29a6  (byte table: 04 06 08 0a 0c 0e 10 12)
1e29ae  ldr r1, [pc,#252] @ 0x1e2aac   1e29b0  b.n 1e29cc
1e29b2  ldr r1, [pc,#252] @ 0x1e2ab0   1e29b4  b.n 1e29cc
1e29b6  ldr r1, [pc,#252] @ 0x1e2ab4   1e29b8  b.n 1e29cc
1e29ba  ldr r1, [pc,#252] @ 0x1e2ab8   1e29bc  b.n 1e29cc
1e29be  ldr r1, [pc,#252] @ 0x1e2abc   1e29c0  b.n 1e29cc
1e29c2  ldr r1, [pc,#252] @ 0x1e2ac0   1e29c4  b.n 1e29cc
1e29c6  ldr r1, [pc,#252] @ 0x1e2ac4   1e29c8  b.n 1e29cc
1e29ca  ldr r1, [pc,#252] @ 0x1e2ac8
1e29cc  adds r1, r4, r1         @ r1 = GOT + lit  -> the 2-char suffix
1e29ce  mov  r0, r5
1e29d0  blx  strcpy             @ suffix = "XX"
```

Literal pool (each entry resolved to `.rodata`, byte-verified):

| jump-table slot | pool entry | GOT+lit | string |
|---|---|---|---|
| 0 | `0x1e2aac` = `0xfffb622e` | `0x2a2036` | **`EN`** |
| 1 | `0x1e2ab0` = `0xfffb6231` | `0x2a2039` | **`FR`** |
| 2 | `0x1e2ab4` = `0xfffb6234` | `0x2a203c` | **`DE`** |
| 3 | `0x1e2ab8` = `0xfffb6237` | `0x2a203f` | **`SP`** |
| 4 | `0x1e2abc` = **`0xfffbf3d5`** | **`0x2ab1dd`** | **`IT`** |
| 5 | `0x1e2ac0` = `0xfffb623a` | `0x2a2042` | **`JP`** |
| 6 | `0x1e2ac4` = `0xfffb623d` | `0x2a2045` | **`KR`** |
| 7 | `0x1e2ac8` = `0xfffb6240` | `0x2a2048` | **`CH`** |

**The 5th literal is the answer to the "no IT entry" puzzle.** It does not live in the
`EN/FR/DE/SP/JP/KR/CH` block at all — the compiler merged it into the tail of an
unrelated `.rodata` string:

```
0x2ab1d0  48 44 52 20 62 65 66 6f 72 65 20 73 42 49 54 00
          "HDR before sBIT\0"                     ^^ ^
0x2ab1dd = 'I', 0x2ab1de = 'T', 0x2ab1df = 0x00   ->  "IT"
```

So the 3-byte-stride table at `0x2a2036` is a **coincidence of how the compiler laid
out 7 of the 8 literals**; the eighth (`IT`) was merged elsewhere. **The table is never
used as `table + lang*3` — there is no code that does that.** All accesses are the 8
individual `GOT+<negative offset>` literals above.

Hence the real index map is:

```
0 = EN   1 = FR   2 = DE   3 = SP   4 = IT   5 = JP   6 = KR   7 = CH
```

which matches the Java layer exactly (`GetDeviceLanguage()`: 0 EN, 1 FR, 2 DE, 3 SP,
4 IT, 5 JP). **The Java mapping is NOT stale/buggy** — an earlier reading of the
`EN…CH` block as a 3-byte array made 4 look like JP, but 4 is Italian.

**Out-of-range behaviour:** `cmp r6,#7; bhi` is an *unsigned* comparison, so:
* `lang ≥ 8` → the switch is skipped, the suffix buffer stays all-zero (`memset` at
  `0x1e2994`), so the file name becomes `"<pack>_.bin"` — the load fails and
  `InitStringPack` reports via `debug_out(" File not found !")` (`0x2a2055`).
* **negative `lang`** → also caught by `bhi` (unsigned), same empty suffix.
* There is **no clamp and no wrap** — just a graceful failure.

### 11.2 Is the loader's language exactly `GameRenderer_nativeInit`'s 4th argument?

**Yes — no transformation at all.** Full chain, all three steps byte-verified:

**(a) `GameRenderer_nativeInit`'s 5th JNI argument (= the Java method's 4th `int`) is
handed to `appInit` untouched** (`0x13367a`):

```asm
13367a  ldr  r3, [sp, #28]      @ arg5  (after stmdb of 6 regs: [sp+28] = arg5)
13367c  bl   1321d4 <appInit>   @ appInit(arg2, arg3, arg4, arg5)
```

**(b) `appInit` stores it in `Game+0x96c`** (`0x132276`):

```asm
132270  ldr  r0, [r5, #0]       @ g_app
132272  bl   1db544 <GApplication::GetGame()>
132276  ldr  r3, [sp, #20]      @ sp[20] was r3 on entry = appInit's 4th param = arg5
132278  str.w r3, [r0, #2412]   @ Game[0x96c] = lang
```

(The store is guarded by the preceding `cbnz r0, 13227c` at `0x13226e`: it is skipped
when `g_app->…->Open("_settings.dat")` — literal `0x29705d` — returned non-zero, i.e.
**when a saved settings file exists the Java language is ignored** and the saved one
wins. Uncertain: I am inferring the `Open` vtable slot; the literal and the guard are
certain.)

**(c) `GApplication::Init` reads `Game[0x96c]` and passes it straight to
`InitStringPack`** (`0x1dce32`):

```asm
1dce32  ldr  r3, [r7, #52]      @ Game*
1dce36  ldr.w r2, [r3, #2412]   @ r2 = Game->m_language   <-- no transform
1dce3a  bl   1e2970 <CStrings::InitStringPack(char*, char*, int)>
```

and the string loader then does (`0x1e29d4`ff):

```asm
1e29d4  ldr  r1, [pc,#244] @ 0x1e2acc  @ 0xfffb6243 -> 0x2a204b  "%s_%s.bin"
1e29e2  blx  sprintf            @ "<pack>_<XX>.bin"
1e29e6  (filesystem->createAndOpenFile)
...
1e2a00  ldr  r1, [pc,#208] @ 0x1e2ad4  @ 0xfffb625f -> 0x2a2067  "%s_%s.off"
1e2a0a  blx  sprintf            @ "<pack>_<XX>.off"
1e2a32  ldr  r1, [pc,#168] @ 0x1e2adc  @ 0xfffb6280 -> 0x2a2088  "%s_map.bin"
1e2a3a  blx  sprintf            @ "<pack>_map.bin"
```

`LoadMenuFonts(int lang)` at `0x1dc3c8` (`0x1dc874`) and
`Game::State_LoadWorld(int,int)` at `0x1b82a0` (`0x1b83f2`, which also loads
`Game[0x96c]` into `r2`) use the same value.

**Global: `Game+0x96c`** — `Game` is a heap object (`Game::Instance()`), so this is a
member, not an absolute global. Absolute globals: none on this path.

### 11.3 What is `table+12` (the `"JP"` literal at `0x2a2042`) used for?

Two completely different things:

1. **As the language suffix for index 5** in `InitStringPack` (the block at
   `0x1e29c2`), i.e. `<pack>_JP.bin` / `<pack>_JP.off`.
2. **As a language *test*** — `"JP"` is loaded as a literal at **12 independent code
   sites** and compared against the language index. They are all in the font/glyph and
   text layer:

```
0x291404  ASpriteFont::getHeight(wchar_t const*)
0x29150c  ASpriteFont::GetCharacterFModule(unsigned int)
0x291514  ASpriteFont::GetCharacterFModule(unsigned int)     ("KR")
0x291bc4  ASpriteFont::AlignText(wchar_t const*, CGRect)
0x292004  ASpriteFont::DrawString(...)
0x28d570  IGPcStr::LoadTexts(int)                            ("KR")
0x28a9cc  cIGP::state_alloc(int)                             ("JP","KR")
0x28bae0  cGameInformation::setGame(...)
0x28c500  cGameInformation::cGameInformation()               ("KR")
0x28cbf0  cGameInformation::cGameInformation()               ("KR")
0x294f94  CatalogViewController::setGameList()                ("FR","SP")
```

So it is **both**: a filename suffix and the "is this a CJK language?" predicate that
selects the double-byte glyph path. The font selection itself is a separate 3-way
branch right after `InitStringPack` in `GApplication::Init`:

```asm
1dce4c  cmp  r4, #6
1dce4e  beq.n 1dceca            @ lang 6  -> font_message_kr.bsprite/.tga
1dce50  cmp  r4, #7
1dce52  beq.n 1dce90            @ lang 7  -> font_message_ch.bsprite/.tga
1dce54  cmp  r4, #5
1dce56  bne.n 1dcf00            @ otherwise -> default latin path
1dce58  (lang 5)
1dce6c  bl   1e229c <CSpriteManager::LoadSprite(int, char*, char*, bool,bool,bool)>
1dce7a  bl   1e2048 <CSpriteManager::GetFont(int)>
1dce80  strh.w r6, [r0, #222]   @ font+0xde = 0
1dce8a  mov.w r3, #-1
1dcec4  strh.w r3, [r0, #220]   @ font+0xdc = 0xffff  (per-font flag)
```

with the sprite names resolved from the pool:

| literal | VA | string |
|---|---|---|
| `0x1dcfd0` `0xfffb44a7` | `0x2a02af` | `font_message_jp.bsprite` |
| `0x1dcfd4` `0xfffb44bf` | `0x2a02c7` | `font_message_jp.tga` |
| `0x1dcfe0` `0xfffb44d3` | `0x2a02db` | `font_message_kr.bsprite` |
| `0x1dcfe4` `0xfffb44eb` | `0x2a02f3` | `font_message_kr.tga` |
| `0x1dcfd8` `0xfffb44ff` | `0x2a0307` | `font_message_ch.bsprite` |
| `0x1dcfdc` `0xfffb4517` | `0x2a031f` | `font_message_ch.tga` |

**`font_message_ch.bsprite` / `font_message_ch.tga` exist in `.rodata` and are loaded
for language index 7.** So the engine has first-class Chinese support keyed on index
**7**, with per-font fields `font+0xdc` and `font+0xde` deciding the glyph encoding.

### 11.4 Which index opens `*_CH.bin` / `*_CH.off`?

**Index 7.**

```
lang == 7  ->  "<pack>_CH.bin", "<pack>_CH.off", "<pack>_map.bin"
           ->  font_message_ch.bsprite / font_message_ch.tga
           ->  all the "is JP/KR" glyph tests fail -> latin/CJK-generic path
```

**Recommendation for the port: pass 7, not 6, to `GameRenderer_nativeInit`'s 4th int
to default to Chinese.** Index 6 is **Korean** (`font_message_kr.*`, `_KR.bin`).

⚠ **The Java layer cannot produce 7.** `SCHP.GetDeviceLanguage()` returns 0–5 only
(EN..JP), so with the shipped Java code Chinese is *unreachable* — index 7 is only
reachable through the saved `_settings.dat` language field. A port that passes its own
language index to `nativeInit` (or writes `Game[0x96c]`, or the settings file) can use
7 directly. Note also that `SCHP.GetDeviceLanguage()` returning **4 = IT** is
consistent, not stale (§11.1).

⚠ Uncertainty: the `tbb` byte-offset arithmetic (`04 06 08 0a 0c 0e 10 12`) does not
reproduce 4-byte-spaced case blocks under the standard "PC = insn+4" rule, which I
could not reconcile. The index→suffix mapping above is nevertheless established by
(a) the *address order* of the eight `ldr`/`b.n` case blocks and their pool entries,
(b) the `cmp r6,#7` bound, and (c) the independent consistency check that the font
branch at `0x1dce4c` maps 5/6/7 to `font_message_{jp,kr,ch}`, i.e. JP=5, KR=6, CH=7.

---

## 12. Summary of the numbers a port must reproduce

| item | value |
|---|---|
| JNI package | `com.gameloft.android.GAND.GloftSCHP.ML` |
| classes with natives | `SCHP`, `GameRenderer`, `GameGLSurfaceView`, `GLMediaPlayer` |
| `GLMediaPlayer.nativeGetTotalSounds()` | **681** |
| `GLMediaPlayer.nativeGetTotalSoundsOfSameInstance()` | **0** |
| `GLMediaPlayer.nativeSetStopOnMusic(int)` | no-op |
| `appGetTotalSounds()` / `appGetTotalMusics()` (internal) | 1 / 1 |
| `JNI_OnLoad` return | `JNI_VERSION_1_4` (`0x00010004`), `-1` on failure |
| screen size globals | width `0x316ad8`, height `0x316ae0` (both `0` initially) |
| `nativeResize` → | `glViewport(0,0,w,h)` (only `glViewport` in the lib) |
| buffer swap | **Java `GLSurfaceView`** (no EGL linked); lib does `glFlush` only |
| `glFinish` | not imported |
| texture `internalformat`/`format`/`type` | `0x1908` / `0x1908` / `0x1401` |
| `glTexParameteri` | `MIN_FILTER=GL_LINEAR (0x2601)`, wrap = `GL_REPEAT (0x2901)`; **never `GL_CLAMP_TO_EDGE`** |
| compressed texture support needed | **none** (0 `.dds`/`.pvr` in 1070 textures) |
| ATC constants (dead) | `0x8C92`, `0x8C93`, `0x87EE` |
| PVRTC constants (dead) | `0x8C01`, `0x8C02`, `0x8C03` |
| keys handled | `19/20/21/22` → flags `0x2ef83c/40/44/48` |
| touch actions accepted | `0/1/2` → event enum `3/0/6` |
| touch coordinates | raw screen pixels, no scaling |
| language index | `0=EN 1=FR 2=DE 3=SP 4=IT 5=JP 6=KR 7=CH`; **7 ⇒ `_CH.bin`** |
| language storage | `Game->[0x96c]`, passed through unchanged |

---

## Appendix A — Java-side declarations (verified in `work\dex_dump.txt`)

```
Lcom/gameloft/android/GAND/GloftSCHP/ML/SCHP;->nativeInit(I)V
Lcom/gameloft/android/GAND/GloftSCHP/ML/SCHP;->nativeCanInterrupt()I
Lcom/gameloft/android/GAND/GloftSCHP/ML/SCHP;->nativeOrientation(FFF)V
Lcom/gameloft/android/GAND/GloftSCHP/ML/SCHP;->nativeOnKeyDown(II)V
Lcom/gameloft/android/GAND/GloftSCHP/ML/SCHP;->nativeAccelerator(FFF)V
Lcom/gameloft/android/GAND/GloftSCHP/ML/SCHP;->nativeProcessTouchpadAsPointer(IIII)V
Lcom/gameloft/android/GAND/GloftSCHP/ML/GameRenderer;->nativeInit(IIII)V
Lcom/gameloft/android/GAND/GloftSCHP/ML/GameRenderer;->nativeResize(II)V
Lcom/gameloft/android/GAND/GloftSCHP/ML/GameGLSurfaceView;->nativeOnTouch(IIIII)V
Lcom/gameloft/android/GAND/GloftSCHP/ML/GameGLSurfaceView;->nativePause()V
Lcom/gameloft/android/GAND/GloftSCHP/ML/GameGLSurfaceView;->nativeResume()V
Lcom/gameloft/android/GAND/GloftSCHP/ML/GLMediaPlayer;->nativeInit(I)V
Lcom/gameloft/android/GAND/GloftSCHP/ML/GLMediaPlayer;->nativeGetTotalSounds()I
Lcom/gameloft/android/GAND/GloftSCHP/ML/GLMediaPlayer;->nativeSetStopOnMusic(I)V
```

Consequences for the port's `Java_*` table:

* `GameRenderer.nativeInit(IIII)` — 4 ints. `arg3`=W, `arg4`=H, `arg5`=**language**.
* `GameGLSurfaceView.nativeOnTouch(IIIII)` — 5 ints; only `arg3` is the action (§6.1).
* `SCHP.nativeOrientation(FFF)` / `nativeAccelerator(FFF)` — **floats**, so the JNI
  stubs move `s0..s2`, and the engine globals are `float`.
* `SCHP.nativeInit(I)V` — the single int is the "navigation hidden" flag.
* `GameRenderer.nativeResize(II)V` — 2 ints.
