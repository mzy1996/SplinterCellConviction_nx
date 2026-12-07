# Splinter Cell Conviction (GloftSCHP 3.2.2) — Java-layer reverse-engineering report

Target: `work\apk\classes.dex` (181 460 bytes, 102 classes, 1 301 methods, 1 690 strings),
package **`com.gameloft.android.GAND.GloftSCHP.ML`**, versionCode 322 / versionName 3.2.2,
native library `lib/armeabi-v7a/libschp.so` (exports `Java_..._SCHP_*`, `..._GameRenderer_*`,
`..._GameGLSurfaceView_*`, `..._GLMediaPlayer_*`).

Everything below is recovered from the DEX disassembly plus the `.so` string/ID tables.
Statements that are inferred rather than read directly are marked **[inferred]**.
Anything I could not determine is marked **[uncertain]**.

---

## 0. Method / tooling note (for whoever repeats this)

* `tools\dex.py` has two bugs that corrupt its output (branch targets are printed as raw
  `+offset` and opcodes `0x02/0x05/0x08` are given the wrong instruction length, so the
  linear sweep desynchronises after the first `move/from16`). **Do not trust
  `work\dex_dump.txt` instruction listings** — its class/method/field *headers* are fine,
  the instruction bodies are not.
* The report below was produced with androguard 4.1.4 (installed for
  `Python313`) via two small scripts written for this task:
  * `work\aldump.py <dex> <out> [class-substring]` — accurate per-class dump
    (fields + access flags, every method with registers/ins/outs, every instruction with
    its real code-unit offset, mnemonic, operands and resolved branch target `@xxxx`).
  * `work\dex_accurate.txt` — full dump of all 102 classes (26 162 lines); the per-class
    extracts are `work\cl_*.txt` (`cl_ML_SCHP_.txt`, `cl_GLMediaPlayer.txt`,
    `cl_GLSoundPool.txt`, `cl_GameGLSurfaceView.txt`, `cl_MyVideoView.txt`,
    `cl_GLResLoader.txt`, `cl_GLUtils_Device.txt`, `cl_GLUtils_SUtils.txt`,
    `cl_GloftDRM.txt`, `cl_installer_GameInstaller.txt`, …).
* `.so` string evidence comes from `work\schp_strings.txt` (offset + string dump) and from
  direct byte scans of `libschp.so`.

---

## 1. Native method declarations (exactly as declared in the DEX)

`javap`-style signatures. "static native" vs "native" is the DEX access flag; it matters,
because a *static* native receives the `jclass` as its 2nd JNI argument (which is how the
engine obtains the class objects it later calls back into — see §6).

### `Lcom/gameloft/android/GAND/GloftSCHP/ML/SCHP;` (extends `android.app.Activity`)

| Java signature | DEX descriptor | flags |
|---|---|---|
| `public static native void nativeInit(int)` | `nativeInit(I)V` | public static native |
| `public static native void nativeGetInfo(String, String, String, String)` | `nativeGetInfo(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V` | public static native |
| `private static native int nativeCanInterrupt()` | `nativeCanInterrupt()I` | private static native |
| `private static native void nativeAccelerator(float, float, float)` | `nativeAccelerator(FFF)V` | private static native |
| `private static native void nativeOrientation(float, float, float)` | `nativeOrientation(FFF)V` | private static native |
| `private static native void nativeOnKeyDown(int, int)` | `nativeOnKeyDown(II)V` | private static native |
| `private static native void nativeOnKeyUp(int, int)` | `nativeOnKeyUp(II)V` | private static native |
| `private native void nativeOnConfigurationChanged(int)` | `nativeOnConfigurationChanged(I)V` | private native (instance) |
| `private native boolean nativeProcessTouchpadAsPointer(android.view.ViewParent, boolean)` | `nativeProcessTouchpadAsPointer(Landroid/view/ViewParent;Z)Z` | private native (instance) |

### `Lcom/gameloft/android/GAND/GloftSCHP/ML/GameRenderer;` (implements `GLSurfaceView.Renderer`)

| Java signature | DEX descriptor | flags |
|---|---|---|
| `private static native void nativeInit(int, int, int, int)` | `nativeInit(IIII)V` | private static native |
| `private static native void nativeResize(int, int)` | `nativeResize(II)V` | private static native |
| `private static native void nativeRender()` | `nativeRender()V` | private static native |
| `private static native void nativeDone()` | `nativeDone()V` | private static native |

**Note:** the real `GameRenderer.nativeInit` takes **four ints**, not zero — this differs from
what a quick look at the export name suggests. Order is
`(isMotoPhone(), displayWidth, displayHeight, deviceLanguage)` (§2/§7).
`nativeDone()` is **declared but never called from Java** (no call site in the whole DEX).

### `Lcom/gameloft/android/GAND/GloftSCHP/ML/GameGLSurfaceView;` (extends `android.opengl.GLSurfaceView`)

| Java signature | DEX descriptor | flags |
|---|---|---|
| `public static native void nativeOnTouch(int, int, int, int, int)` | `nativeOnTouch(IIIII)V` | public static native |
| `private static native void nativeResume()` | `nativeResume()V` | private static native |
| `private static native void nativePause()` | `nativePause()V` | private static native |

### `Lcom/gameloft/android/GAND/GloftSCHP/ML/GLMediaPlayer;`

| Java signature | DEX descriptor | flags |
|---|---|---|
| `private static native void nativeInit(int)` | `nativeInit(I)V` | private static native |
| `private static native int nativeGetTotalSounds()` | `nativeGetTotalSounds()I` | private static native |
| `private static native int nativeGetTotalSoundsOfSameInstance()` | `nativeGetTotalSoundsOfSameInstance()I` | private static native |
| `private static native void nativeSetStopOnMusic(int)` | `nativeSetStopOnMusic(I)V` | private static native |

### `Lcom/gameloft/android/GAND/GloftSCHP/ML/GLResLoader;`

| Java signature | DEX descriptor | flags |
|---|---|---|
| `private static native void nativeInit(int)` | `nativeInit(I)V` | private static native |

`GLResLoader.init()` (the only caller) is **never invoked** by anything in the DEX, and the
`.so` contains no `GLResLoader` string at all → **not implemented/exported in this build**.

### `Lcom/gameloft/android/GAND/GloftSCHP/ML/MyVideoView;`

**No native methods.** (It is an `Activity` that plays a video with `android.widget.VideoView`.)

### Bonus natives that exist in the DEX but are not in the export list

| Class | Method | Status |
|---|---|---|
| `GLUtils/Device` | `public static native void nativeInit()` — `nativeInit()V` | never called, not exported by `libschp.so` |
| `GLiveMain` | `public static native void nativeInit()` — `nativeInit()V` | never called, not exported by `libschp.so` |

A C port that keeps the Java shim must therefore **not** call `GLResLoader.init()`,
`Device.init()` or `GLiveMain.nativeInit()` (they would throw `UnsatisfiedLinkError`).

---

## 2. Boot sequence

`System.loadLibrary("schp")` happens in `SCHP.<clinit>` (i.e. at class-load, before any
`Activity` code): `const-string v0, "schp"` → `System.loadLibrary`.

### 2.1 `SCHP` static state (all resolved from `<clinit>`/`<init>`)

| Field | Type | Init | Meaning |
|---|---|---|---|
| `a` | `boolean` static | false | "was ringing while game was in background" latch (set in `i.onCallStateChanged`) |
| `b` | `public static boolean` | false | window-focus flag; written by `GameGLSurfaceView.onWindowFocusChanged` |
| `c` | `int` static | 0 | phone call state (0 idle, 1 ringing, 2 offhook), written by the `PhoneStateListener` |
| `d` | `public static SCHP` | null | the singleton Activity (`SCHP.d = this` in `onCreate`) |
| `e` | `boolean` private | false | "touchpad-as-pointer already applied" latch |
| `f` | `boolean` static | false | "MotionEvent.getSource() works on this device" probe result |
| `g` | `PhoneStateListener` (final) | `new i(this)` | call-state listener |
| `h` | `TelephonyManager` static | – | |
| `i` | `GLSurfaceView` static | – | the `GameGLSurfaceView` instance |
| `j` | `boolean` private | false | accelerometer accuracy OK |
| `k` | `SensorManager` private | – | |
| `l` | `WifiManager` static | – | |

### 2.2 `SCHP.onCreate(Bundle)` — exact order

```
; --- dead installer branch -----------------------------------------------------------------
0x0007  sget-boolean  GameInstaller.sbStarted        ; always false in this build (activity disabled)
0x0009  if-nez -> 0x0045                            ; sbStarted==false  =>  normal start
        ; (only if sbStarted==true)
0x000b  new File("/sdcard/gameloft/games/SCHP//checkInst.dat")
0x0012  exists()
0x0016  if (!exists) -> 0x0042              ; file absent: File.delete() (no-op) then normal start
0x0018  (file present) startActivity(Intent().setClassName(getPackageName(),
                                     getPackageName()+".installer.GameInstaller"))
0x003e  finish(); return
; --- real start ----------------------------------------------------------------------------
0x0045  getWindow().setFlags(1152, 1152)     ; 1152 = 0x480 = FLAG_FULLSCREEN|FLAG_KEEP_SCREEN_ON
0x004c  requestWindowFeature(1)              ; FEATURE_NO_TITLE
0x004f  SCHP.d = this
0x0051  new GameGLSurfaceView(this)          ; -> new GameRenderer(this); setRenderer(renderer)
0x0056  SCHP.i = that view
0x005a  setContentView(SCHP.i)
0x005d  v1 = Locale.getDefault().getCountry()
0x0065  v0 = ((TelephonyManager)getSystemService("phone")).getDeviceId()
0x0076  v2 = Build.MANUFACTURER + "_" + Build.MODEL
0x008c  v3 = Build.VERSION.RELEASE
0x008e  nativeGetInfo(v1 /*country*/, v0 /*deviceId*/, v2 /*"MANUFACTURER_MODEL"*/, v3 /*osVersion*/)
0x0095  v0 = getResources().getConfiguration()
0x0099  v0 = getNavigationHidden(v0)
0x009d  nativeInit(v0)                        ; navigation-hidden flag 0..2
0x00a0  setVolumeControlStream(3)             ; AudioManager.STREAM_MUSIC
0x00a4  SCHP.h = (TelephonyManager)getSystemService("phone")
0x00b0  SCHP.h.listen(SCHP.g, 32)             ; 32 = PhoneStateListener.LISTEN_CALL_STATE
0x00b5  probe: MotionEvent.obtain(1L,1L,0,0f,0f,0).getSource()  inside try/catch
        success -> SCHP.f = true,  println("--------------- motionEventHasSource : TRUE")
        failure -> SCHP.f = false, println("--------------- motionEventHasSource : FALSE")
```

`getNavigationHidden(Configuration)`:
```
n = Integer.parseInt(Build.ID.substring(Build.ID.length()-3))   ; last 3 chars of ro.build.id
if (n == 181 || n == 182) return cfg.hardKeyboardHidden;
if (n == 183)             return cfg.navigationHidden;
(default / exception)     return cfg.navigationHidden;
```
Both fields are Android's `1 = NO`, `2 = YES`, `0 = UNDEFINED`.

### 2.3 The GL thread: `GameRenderer.onSurfaceCreated(GL10, EGLConfig)`

```
b = true                                   ; GameRenderer.b == "rendering suspended"
do {                                        ; ---- wait for the View to have been laid out
    if (GameGLSurfaceView.a == -1 || GameGLSurfaceView.b == -1) { Thread.sleep(50); repeat }
} while (...)
try { ... } catch (Exception e) { e.printStackTrace(); retry; }

nativeInit( isMotoPhone(),                 ; int   (0..14, see §7)
            GameRenderer.c,                ; int   Display.getWidth()  (captured in <init>)
            GameRenderer.d,                ; int   Display.getHeight() (captured in <init>)
            SCHP.GetDeviceLanguage() );    ; int   0..5 (see §7)
GLMediaPlayer.init();                      ; -> nativeInit(0); e=nativeGetTotalSounds();
                                           ;    f=nativeGetTotalSoundsOfSameInstance(); alloc arrays
GLSoundPool.init(GameRenderer.a);           ; GameRenderer.a == the application Context
b = false;                                 ; rendering enabled
```

`GameRenderer.c/d` are captured in `GameRenderer.<init>` **before** `setContentView`:
`((WindowManager)getSystemService(WINDOW_SERVICE)).getDefaultDisplay().getWidth()/getHeight()`.
So `nativeInit` receives the *physical display* size in its own natural orientation.

`GameGLSurfaceView` static fields seen here: `a` = view width, `b` = view height, both `-1`
initially and both set by `onSizeChanged(w,h,oldw,oldh)`. `c=0`, `d=1`, `e=2` are state
constants; instance field `f` holds the current state (0 = shown, 1 = hidden), `g` is the
`GameRenderer`.

### 2.4 `GameRenderer.onSurfaceChanged(GL10, w, h)`

```
nativeResize(w, h)          ; the *surface* size, called after onSurfaceCreated by GLSurfaceView
```

### 2.5 `GameRenderer.onDrawFrame(GL10)`

```
0000  const-wide/16 v4, 66                 ; 66 ms budget
0002  t0 = System.currentTimeMillis()
0008  if (this.b == false) nativeRender()
000f  t1 = System.currentTimeMillis(); this.f = t1 - t0
0018  if (this.f < 66) Thread.sleep(66 - this.f)
```
=> the engine is rendered at **≤ ~15 fps** (66 ms budget), and is *not* rendered while
`b == true` (i.e. while paused / hidden / a video is in front).

### 2.6 `GameGLSurfaceView` methods

`<init>(Context)`:
```
super(context);
this.g = new GameRenderer(context);
setRenderer(this.g);
this.f = GameGLSurfaceView.c (= 0)
```

`onSizeChanged(int w, int h, int oldw, int oldh)`: `a = w; b = h;`

`onWindowFocusChanged(boolean hasFocus)`:
```
SCHP.b = hasFocus
if (!hasFocus) goto HIDE
    if (GLiveMain.aM) GLMediaPlayer.OpenGLive(GLiveMain.aK)   ; "Gameloft Live is open" -> reopen it
    try {
        if (this.f != 1) {                                    ; not already hidden
            Log.w("GameGLSurfaceView", "\n **************** onWindowFocusChanged: showNotify **************\n")
            renderer.b = false                                ; resume rendering
            nativeResume()
            this.f = 0
        }
        postInvalidate()
    } catch (Exception e) { e.printStackTrace(); retry }
    return
HIDE:
    if (this.f != 0) {                                        ; was visible
        Log.w("Canvas", "\n ****************** onWindowFocusChanged: hideNotify **************** \n")
        renderer.b = true                                     ; suspend rendering
        this.f = 1
    }
    GLMediaPlayer.pauseAllSoundBig()
    nativePause()
    System.gc()
```

### 2.7 `SCHP.onResume` / `onPause` / `onStop` / `onUserInteraction`

```
onResume:
    super.onResume()
    if (SCHP.c == 2) { SCHP.d.moveTaskToBack(true); return; }     ; don't resume during a call
    if (this.k == null) {
        this.k = (SensorManager)getSystemService("sensor");
        if (!this.k.registerListener(this, 2 /*ACCELEROMETER*/, 1 /*SENSOR_DELAY_GAME*/))
            this.k.unregisterListener(this, 2);
    }
    if (SCHP.l == null) SCHP.l = (WifiManager)getSystemService("wifi");
    SCHP.i.onResume()
    System.gc()

onPause:
    while (nativeCanInterrupt() != 0) Thread.sleep(20)      ; spin until engine allows pausing
    super.onPause()
    SCHP.i.onPause()

onStop:
    if (this.k != null) { this.k.unregisterListener(this); this.k = null; }
    SCHP.l = null
    super.onStop()

onUserInteraction:                     ; called once per touch by the framework
    if (this.e) return
    ViewParent p = getWindow().getDecorView().getRootView().getParent()
    if (p == null) { this.e = true; return; }
    try {
        if (nativeProcessTouchpadAsPointer(p, true))
            println("success processTouchpadAsPointer")
        else
            println("failure processTouchpadAsPointer")
    } catch (Exception e) { println("Unable to set processTouchpadAsPointer: " + e.toString()); }
    this.e = true

onConfigurationChanged(cfg):
    super.onConfigurationChanged(cfg)
    nativeOnConfigurationChanged(getNavigationHidden(cfg))

onKeyDown(keyCode, ev):  nativeOnKeyDown(keyCode, ev.getScanCode());
                         return !(keyCode==24 || keyCode==25 || keyCode==27)   ; VOL_UP/VOL_DOWN/CAMERA
onKeyUp  (keyCode, ev):  nativeOnKeyUp(keyCode, ev.getScanCode()); same return rule
onKeyLongPress(keyCode, ev): return keyCode == 82 (MENU)
surfaceCreated/Changed/Destroyed: empty (interface stubs)
onGlobalLayout(): empty
onSensorChanged(type, values):       ; SENSOR_ACCELEROMETER(2) -> nativeAccelerator(x,y,z)
    if (type == 2 && this.j)  nativeAccelerator(v[0], v[1], v[2]);
    if (type == 1 && this.j)  nativeOrientation(v[0], v[1], v[2]);
onAccuracyChanged(sensor, accuracy): this.j = (accuracy == 3 || accuracy == 2) ? true : false
```

### 2.8 Ordered native-call timeline (what a C port must reproduce)

| # | Trigger | Call into native | Argument values |
|---|---|---|---|
| 0 | class load | `System.loadLibrary("schp")` | – |
| 1 | `SCHP.onCreate` | `nativeGetInfo` | `(Locale.getCountry(), TelephonyManager.getDeviceId(), Build.MANUFACTURER+"_"+Build.MODEL, Build.VERSION.RELEASE)` |
| 2 | `SCHP.onCreate` | `nativeInit(int)` | `getNavigationHidden(Configuration)` → 0/1/2 |
| 3 | GL thread, `onSurfaceCreated` | `nativeInit(int,int,int,int)` | `(isMotoPhone(), Display.getWidth(), Display.getHeight(), GetDeviceLanguage())` |
| 4 | `onSurfaceCreated` (Java) | `GLMediaPlayer.nativeInit(0)` | 0 |
| 5 | `onSurfaceCreated` (Java) | `GLMediaPlayer.nativeGetTotalSounds()` | returns #sound slots (→ array size, = 681 on this build, see §4) |
| 6 | `onSurfaceCreated` (Java) | `GLMediaPlayer.nativeGetTotalSoundsOfSameInstance()` | returns #same-instance sounds |
| 7 | `onSurfaceChanged` | `nativeResize(w,h)` | surface size |
| 8 | every frame (~66 ms) | `nativeRender()` (unless paused) | – |
| 9 | focus gain | `nativeResume()` | – |
| 10 | focus loss | `nativePause()` | – |
| 11 | touch | `nativeOnTouch(source, type, x, 540-y, pointerId)` | see §2.9 |
| 12 | keys | `nativeOnKeyDown/Up(keyCode, scanCode)` | |
| 13 | sensors | `nativeAccelerator(x,y,z)` / `nativeOrientation(x,y,z)` | floats, `SENSOR_DELAY_GAME` (20 ms) |
| 14 | `onPause` | `nativeCanInterrupt()` polled every 20 ms until 0 | |
| 15 | config change | `nativeOnConfigurationChanged(navHidden)` | |
| 16 | first user touch | `nativeProcessTouchpadAsPointer(rootParent, true)` | returns boolean |
| 17 | Activity finish | *(nothing — `nativeDone()` is never called)* | |

Then, driven by the engine (see §6): `loadMovie`, `isVideoCompleted`, `resetVideo`,
`playSoundBig`/`stopSoundBig`/…, `Paused`, `Pause`, `Exit`, `DebugLog`, `GetCurrentTime`,
`isWifiEnabled`, `sendAppToBackground`, `LaunchGetGames`, `detectPhoneLang`,
`detectPhoneManufacturer`, `OpenGLive`, `openBrowser`, `isMotoPhone`.

### 2.9 Touch event translation (`.onTouchEvent`)

Two paths, selected by whether the device reports a usable `MotionEvent.getSource()`:

```
boolean pathA = SCHP.f /*getSource() works*/ && ev.getSource() == 1048584 (0x100008);
```
* **Path A** (`getSource()==0x100008`): source argument = `0x100008`, y is flipped
  (`y' = 540 - y`), `type` derived from the raw action:
  * `ACTION_DOWN (0)` → for every pointer: `nativeOnTouch(0x100008, 0, x, 540-y, pointerId)`
  * `ACTION_UP (1)`   → `nativeOnTouch(0x100008, 1, x, 540-y, 1)`
  * `ACTION_MOVE (2)` → for every pointer: `nativeOnTouch(0x100008, 2, x, 540-y, pointerId)`
  * `ACTION_POINTER_DOWN (5)` → `nativeOnTouch(0x100008, 1, x[actionIndex], 540-y, pointerId)`
  * `ACTION_POINTER_UP (6)`   → `nativeOnTouch(0x100008, 0, x[actionIndex], 540-y, pointerId)`
  * then `Thread.sleep(16)` before returning `true`.
* **Path B** (fallback, `SCHP.f==false` or source != 0x100008): source argument is the
  hard-coded `4098 (0x1002)`, **no y flip** (raw `getY()`), and the type mapping is
  0/1/2 for DOWN/UP/MOVE with the same 6→0, 5→1 pointer swap.

So the contract is `nativeOnTouch(int source, int type, int x, int y_from_bottom, int pointerId)`,
type **0 = press, 1 = release, 2 = drag**, and the fixed virtual height **540** is baked into
the Java (`const/16 v12, 540`, used as `540 - y`). The `0x100008` literal and the
pointer-down/up swap look like device-specific bugs; a port should treat type as
"down/up/move" and keep the 540 flip. **[inferred: the 0/1/2 labels; the raw constants are exact.]**

---

## 3. GL context / surface setup

**Everything is `GLSurfaceView` default. The Java layer never touches EGL or the surface
format.** Evidence: the *only* `android/opengl/GLSurfaceView` call sites in the whole DEX are

```
GameGLSurfaceView.<init>   -> GLSurfaceView.<init>(Context)
SCHP.onPause               -> GLSurfaceView.onPause()
SCHP.onResume              -> GLSurfaceView.onResume()
```

There is **no** `setEGLContextClientVersion`, **no** `setEGLConfigChooser`, **no**
`setEGLWindowSurfaceFactory`, **no** `setEGLContextFactory`, **no** `setRenderer` mode call,
**no** `setPreserveEGLContextOnPause`, **no** `getHolder().setFormat(...)`,
**no** `setFixedSize(...)` anywhere in the DEX (verified by grepping the full dump for
`setEGL|setFormat|setFixedSize|setRenderMode|setPreserveEGL|EGLConfigChooser|getHolder`).

Consequences (these are Android `GLSurfaceView` defaults, not game choices):

| Property | Value |
|---|---|
| GL version | **OpenGL ES 1.x** — `setEGLContextClientVersion` never called (default 1), the renderer is `GLSurfaceView.Renderer` with `GL10`, and `libschp.so` imports **`libGLESv1_CM.so`** (string in `.so`) |
| EGL config | default `BaseConfigChooser` (RGB_565, 16-bit colour, 16-bit depth, no stencil, no MSAA) |
| Surface pixel format | default = `RGB_565`, **16-bit** |
| Render mode | default `RENDERMODE_CONTINUOUSLY` (never changed); the frame pacing is done in Java with the 66 ms `Thread.sleep` |
| Size | no fixed size; full-screen `setContentView(GLSurfaceView)`, size comes from layout → `onSizeChanged` / `onSurfaceChanged` |
| Depth buffer | default (16-bit), requested implicitly by `BaseConfigChooser` |
| Manifest | `uses-feature android:glEsVersion="0x00020000"` (advertises ES2 availability) and the activity is `screenOrientation="0"` = **landscape** |
| Extras | `Window.setFlags(1152,1152)` = `FLAG_FULLSCREEN(1024)|FLAG_KEEP_SCREEN_ON(128)`; `FEATURE_NO_TITLE`; `setVolumeControlStream(STREAM_MUSIC=3)` |

Virtual coordinate space used by the touch path is **960×540** (height 540 hard-coded; the
854 in `SC5_intro_854.mp4` and the 960×540 assumption agree with a 16:9 landscape phone).
`GameRenderer.nativeInit` receives the *real* display size, so the engine itself decides how
to scale. **[inferred: 960 from 540×16/9 — the 540 is exact, 960 is not literally in the DEX.]**

---

## 4. `GLMediaPlayer` (and `GLSoundPool` / `ax`)

### 4.1 Backends

There is **no AudioTrack, no Java mixer, no PCM thread**. Audio is:
* `android.media.SoundPool` (`GLSoundPool.e`) for a hard-coded subset of sound ids, and
* one `android.media.MediaPlayer` subclass instance per sound id (`class ax extends MediaPlayer`,
  which carries `public int a` = the sound id) for everything else.

Verified: no `AudioTrack`, `AudioFormat`, `getSampleRate`, `getChannelCount` reference exists
in the DEX; the only `SoundPool` constructor calls are `new SoundPool(20, 3, 0)`
(`maxStreams=20`, `streamType=AudioManager.STREAM_MUSIC(3)`, `srcQuality=0`). Therefore
**no sample rate / channel count / buffer size is ever specified by Java** — they come from
the `.ogg` files and from Android's own audio stack. A C port that decodes `raw_NNN.ogg`
itself is free to choose 44.1 kHz stereo, but nothing in the Java layer constrains it.

> **Important simplification:** `GLMediaPlayer.j` (declared `private static SoundPool`) is
> **never assigned** — it is only ever read (`sget-object`) by the *legacy, non-`Big`* API
> (`playSound(IIF)`, `pauseSound(II)`, `resumeSound(II)`, `stopSound(II)`,
> `unloadSound(II)`, `setPitch(IIF)`, `isSoundLoaded(II)`). Every one of those calls
> therefore throws `NullPointerException` (caught locally + `printStackTrace`), and
> `k[id]` is never set, so `isSoundLoaded(II)` always returns `-1`. **Only the `*Big`
> API and `GLSoundPool` actually do anything.** The engine must be using the `Big` API
> (its `.so` does cache `loadSoundID`/`playSoundID`/…, but those calls are harmless no-ops
> in this build).

### 4.2 Static state of `GLMediaPlayer`

| Field | Type | Init | Meaning |
|---|---|---|---|
| `e` | `int` | `nativeGetTotalSounds()` | number of sound slots; **all arrays are sized with it**; equals 681 on this build (matches `GLSoundPool.d`, §4.4) |
| `f` | `int` | `nativeGetTotalSoundsOfSameInstance()` | number of "same instance" sounds — stored but **never used** anywhere else in Java |
| `a` | `ax[]` | `new ax[e]` | MediaPlayer per sound id (lazy) |
| `b` | `int[]` | 0 | per-id MediaPlayer state: 0=new, 1=idle/released, 4=setDataSource done, 5=prepared, 6=started, 7=stopped+released, 8=paused |
| `k` | `int[]` | 0 | per-id SoundPool `soundId` (-1 = not loaded) |
| `l` | `Vector[]` | null | per-id list of `Integer` SoundPool `streamId`s (the "same instance" feature) |
| `d` | `boolean[]` | false | per-id "currently playing" (returned by `isMediaPlaying`) |
| `h` | `float[]` | **-1.0f** | per-id current volume (fade start / -1 = idle) |
| `i` | `float[]` | 0.0f | per-id fade delta per `updateSoundVolume()` call |
| `n` | `long[]` | 0 | per-id last `playSoundBig` timestamp |
| `c` | `float` | 1.0f | **music volume group (=1)** |
| `g` | `float` | 1.0f | **sfx volume group (=2)** |
| `m` | `int` | 0 | id of the last sound `loadSoundBig`ed |
| `o` | `boolean` | false → true | "initialised" flag; every public entry point returns early while false |
| `p` | `boolean` | true | unused |
| `q` | `String` | "" | scratch buffer for the generated file name |
| `r` | `String` | null | unused |
| `j` | `SoundPool` | – | **never assigned** (dead field; the real pool lives in `GLSoundPool.e`) |

### 4.3 File-name generation (exact)

`loadSoundBig(int id)`, MediaPlayer branch (`GLMediaPlayer`):

```
001c  if (id < 10)  name = "raw_00" + id + ".ogg"
009b  else if (id < 100) name = "raw_0"  + id + ".ogg"
00b9  else          name = "raw_"   + id + ".ogg"
0042  q = name
004d  path = "/sdcard/gameloft/games/SCHP//data/sound/" + name        <-- note the DOUBLE slash
005d  a[id].setDataSource(path)
0063  b[id] = 4
006b  m = id
       a[id].setOnCompletionListener(new h())
       a[id].setOnPreparedListener(new g())
       a[id].setOnErrorListener(new f())
```

`GLSoundPool.getSoundName(int)` produces the same names with the same padding rule, and
`GLSoundPool.loadSoundBig` builds the same path and calls
`SoundPool.load(path, 1)` (priority 1).

So the complete rule is: **`/sdcard/gameloft/games/SCHP//data/sound/raw_%03d.ogg`**
(`%03d` = the sound id, zero padded to 3 digits: ids 0-9 → `raw_007.ogg`, 10-99 → `raw_042.ogg`,
100+ → `raw_123.ogg`). Nothing else is ever loaded from disk by the audio code.

### 4.4 Which ids use SoundPool — `useSoundPool(int)` (exact ranges)

`true` (SoundPool / `GLSoundPool`) for ids in:

```
3 .. 22, 68, 70, 74 .. 85, 100, 101, 117 .. 119, 139 .. 144, 149,
151 .. 165, 168 .. 175, 210, 224
```

`false` (per-id `MediaPlayer`) for everything else. `GLMediaPlayer.useSoundPool` and
`GLSoundPool.useSoundPool` (which just delegates) are the single source of truth.

### 4.5 `GLSoundPool` (the SoundPool wrapper)

| Field | Init | Meaning |
|---|---|---|
| `a` | **20** | `maxStreams` |
| `d` | **681** | number of sound slots (= `nativeGetTotalSounds()`) |
| `e` | null | `SoundPool` |
| `b` | – | `AudioManager` (obtained, never used) |
| `c` | – | `Context` |
| `f` | `new int[681]` filled with **-1** | per-id `soundId` |
| `g` | `new int[681]` filled with 0 | per-id `streamId` |
| `h` | `new int[681]` filled with 0 | per-id volume group (1 = music, 2 = sfx) |

* `init(Context c)`: `c=ctx`; `e = new SoundPool(20, 3, 0)`; `b = (AudioManager)getSystemService("audio")`;
  allocate + init the three arrays. (No loading.)
* `initSoundPoolArray()`: if `e == null` create the pool; then for `i = 0 .. 680`:
  `if (useSoundPool(i)) loadSoundBig(i)` → loads **every** pool-backed sound up-front.
* `loadSoundBig(id)`: `if (!useSoundPool(id) || e==null || f[id] >= 0) return;`
  `f[id] = e.load(path, 1); h[id] = 2;`
* `playSoundBig(id, float vol, boolean loop)`: `if (!useSoundPool(id) || e == null) return;`
  `if (isSoundLoadedBig(id) < 0) return;`
  `g[id] = e.play(f[id], getVolumeBig(h[id]), getVolumeBig(h[id]), 1 /*prio*/, loop ? -1 : 0, 1.0f /*rate*/)`
  → **the `vol` argument is ignored**; volume always comes from the group volume.
* `pauseSoundBig(id)` → `e.pause(g[id])`; `resumeSoundBig(id)` → `e.resume(g[id])`;
  `stopSoundBig(id, _)` → `e.stop(g[id]); g[id] = 0;`
* `unloadSoundBig(id)` → `e.unload(f[id]); f[id] = -1; h[id] = 0;`
* `releaseSoundPool()`: `if (e == null) return; for i in 0..680 { if (useSoundPool(i)) unloadSoundBig(i); f[i]=-1; g[i]=0; h[i]=0; } e.release(); e = null;`
* `destroySoundPool()`: **empty** (no-op).
* `isSoundLoadedBig(id)`: returns **-1 if NOT loaded**, **0 if loaded**
  (bytecode: `if (e==null || h[id]==0 || f[id]<0) return -1; else return 0`). Same 0/-1
  convention as `GLMediaPlayer.isSoundLoaded`.
* `isSoundLoaded(II)`: always 0. `isMediaPlaying(I)`: always `true`.
* `getVolumeBig(int group)`: `group==2 → GLMediaPlayer.c`, `group==1 → GLMediaPlayer.c`,
  else `0.0f` — **both groups read the *music* volume `c`** (looks like a copy/paste bug;
  `g`/sfx volume is never consulted here). A faithful port should reproduce the *audible*
  result of `c`, not the intent.

### 4.6 `GLMediaPlayer` full method list (53 methods)

| Method | Descriptor | Access | Behaviour |
|---|---|---|---|
| `<clinit>` | `()V` | static ctor | `g=c=1.0f; m=0; o=false; p=true; q=""; r=null` |
| `<init>` | `()V` | ctor | empty (never used) |
| `init` | `()V` | static | `nativeInit(0)`; `e=nativeGetTotalSounds()`; `f=nativeGetTotalSoundsOfSameInstance()`; `k,l = new [e]`; `if(!o){ a,b,h,i,n,d = new [e]; for i: h=-1.0f,i=0,d=false,n=0; o=true }` |
| `init` | `(II)V` | public static | same as above but `e,f` from the arguments; **never called** |
| `initSoundPoolArray` | `()V` | static | → `GLSoundPool.initSoundPoolArray()` |
| `refreshSoundPool` | `()V` | static | → `GLSoundPool.releaseSoundPool(); GLSoundPool.initSoundPoolArray()` |
| `releaseSoundPool` | `()V` | static | → `GLSoundPool.releaseSoundPool()` |
| `destroySoundPool` | `()V` | public static | for `i in 0..e-1`: `if (a[i] != null) { d[i]=false; a[i].stop(); b[i]=7; a[i].release(); a[i]=null; b[i]=1; }` |
| `loadSound` | `(II)V` | private static | → `loadSound(id, idx, null)` |
| `loadSound` | `(IILandroid/content/Context;)V` | public static | **empty body** (only `if (!o) return;`) — the engine does not actually use it |
| `loadSoundBig` | `(I)V` | private static | bounds check; if `useSoundPool(id)` → `GLSoundPool.loadSoundBig(id)`; else create `ax(id)`, `b[id]=0`, build the name/path (§4.3), `setDataSource`, `b[id]=4`, set the 3 listeners |
| `unloadSound` | `(II)V` | private static | `if (k[id] >= 0) { j.unload(k[id]); k[id] = -1; }` (uses the **null** field `j`; wrapped in try/catch) |
| `unloadSoundBig` | `(I)V` | private static | pool → `GLSoundPool.unloadSoundBig`; else `if (a[id]!=null) a[id].release(); a[id]=null; d[id]=false; b[id]=1;` |
| `isSoundLoaded` | `(II)I` | private static | `if (!o) -1; if (k[id] < 0) -1; else 0` (0 = loaded) |
| `isSoundLoadedBig` | `(I)I` | private static | pool → `GLSoundPool.isSoundLoadedBig`; else `-1` if `b[id] ∈ {0,1,2,4,7}`, else `0` |
| `playSound` | `(IIF)V` | public static | SoundPool-only path: lazily `loadSound`, then `Vector l[id]` of stream ids: append (`play`) or `setElementAt` around index `idx`; `play(soundId, vol, vol, 0, 0, 1.0f)`; `stopSound` + restart if `idx >= size` |
| `playSoundBig` | `(IFZ)V` | public static | see §4.7 |
| `pauseSound` | `(II)V` | private static | `d[id]=false; j.pause(l[id].elementAt(idx))` (**null** `j` again, try/catch) |
| `pauseSoundBig` | `(I)V` | private static | pool → `GLSoundPool.pauseSoundBig`; else `if (a[id]!=null && a[id].isPlaying()) { d[id]=false; a[id].pause(); b[id]=8; }` |
| `resumeSound` | `(II)V` | private static | `j.resume(stream); d[id]=true` (null `j`) |
| `resumeSoundBig` | `(I)V` | private static | pool → `GLSoundPool.resumeSoundBig`; else `if (b[id]==8) { a[id].start(); b[id]=6; d[id]=true; }` |
| `stopSound` | `(II)V` | private static | `d[id]=false; j.stop(stream)` (null `j`) |
| `stopSoundBig` | `(II)V` | private static | pool → `GLSoundPool.stopSoundBig(id, x)`; else: if the sound is playing **and** the 2nd argument (`fadeMs`) is `> 0` **and** `h[id] < 0` and `i[id] < 0` → start a software fade instead of stopping: `h[id] = (id in 282..394 ? g : c); i[id] = h[id] * 1000 / (fadeMs * 10)` (the actual stop then happens later in `updateSoundVolume`); otherwise `d[id]=false; a[id].stop(); b[id]=7; a[id].release(); a[id]=null; b[id]=1` |
| `stopAllSounds` | `()V` | public static | `for i in 0..e-1: if (b[i]!=0 && b[i]!=7) stopSoundBig(i, 0)` |
| `stopAllBig` | `(I)V` | private static | same loop but `if (i != arg && b[i]!=0 && b[i]!=7) stopSoundBig(i, 0)` |
| `stopAllPool` | `(I)V` | private static | `for i: if (i != arg && k[i] >= 0 && l[i]!=null) for j in 0..l[i].size()-1: stopSound(i, j)` |
| `stopAllSfx` | `()V` | public static | `for i in 0..281: stopSoundBig(i, 0)` |
| `stopAllMusic` | `()V` | public static | `for i in 282..394: stopSoundBig(i, 0)` |
| `stopAllVoice` | `()V` | public static | `for i in 276..281` **and** `395..680: stopSoundBig(i, 0)` |
| `updateSoundVolume` | `()V` | public static | per-id software fade: if `h[i] > 0 && i[i] > 0` → `setVolume(h,h); h -= i`; if fade finished (`h<=0 && i>0`) or start needed → `h=-1.0f; i=0.0f; stopSoundBig(i,0)` |
| `setVolume` | `(IIF)V` | private static | **empty body** |
| `setVolumeBig` | `(IF)V` | private static | `if (group==1) { c = v; apply c to ids 0..281 and 395..e-1 } else if (group==2) { g = v; apply g to ids 282..394 }`; per id only if `a[id]!=null && h[id] < 0 && i[id] < 0` (i.e. `setVolume` is effectively **never** called, because `i[]` starts at 0) |
| `getVolumeBig` | `(I)F` | private static | `1 → c`, `2 → g`, else `0.0f` |
| `resetSound` | `(I)V` | private static | **empty body** |
| `setPitch` | `(IIF)V` | private static | `j.setRate(stream, rate)` (null `j`) |
| `isMediaPlaying` | `(I)I` | public static | `0` if `id<0 || id>=e`; if `a[id]==null` → `d[id]=false`; returns `d[id] ? 1 : 0` |
| `useSoundPool` | `(I)Z` | public static | §4.4 |
| `Paused` | `()V` | public static | `SCHP.d.moveTaskToBack(true)` — **sends the app to the background** |
| `PausedVideo` | `()V` | public static | empty |
| `OpenGLive` | `(I)V` | public static | `startActivity(new Intent(ctx, GLiveMain).putExtra("language", lang).putExtra("gginame","24415").addFlags(0x10000000))` |
| `openBrowser` | `(Ljava/lang/String;)V` | public static | `if (url != null && url.length() > 0) startActivity(ACTION_VIEW, Uri.parse(url))` |
| `detectPhoneLang` | `()I` | public static | **always -1** |
| `detectPhoneManufacturer` | `()I` | public static | `2` if `Build.MANUFACTURER == "HTC"`, `1` if `== "Motorola"`, else `0` (compared with `if-ne` = **reference** compare, so in practice it returns 0) |
| `loadMovie` | `(Ljava/lang/String;)V` | public static | §5 |
| `isVideoCompleted` | `()I` | public static | `MyVideoView.a ? 1 : 0` |
| `resetVideo` | `()V` | public static | `MyVideoView.b = 0; MyVideoView.a = false` |
| `access$000` | `(I)V` | synthetic | → `nativeSetStopOnMusic(id)` (called from the MediaPlayer completion listener) |

`access$000` is the only place `nativeSetStopOnMusic(int)` is called: when a one-shot sound
finishes, Java tells the engine which sound ended.

### 4.7 `playSoundBig(int id, float vol, boolean loop)` — the main playback entry

```
if (id > e || id < 0) return;
now = System.currentTimeMillis();
if (now < n[id]) { if (now - n[id] < 100) { n[id] = now; goto PLAY } else return; }
n[id] = now; n[id] = now;
PLAY:
if (useSoundPool(id)) { GLSoundPool.playSoundBig(id, vol, loop); return; }
/* --- volume mapping, exactly as compiled (constants are float bit patterns) --- */
v = (vol > 3376.0f) ? 0.0f : 1.0f;        /* 0x45530000 / 0.0f / 0x3F800000 */
if (vol > 512.0f) {                       /* 0x44000000 */
    if (vol > 124.0f) {                   /* 0x42F80000 - always true here */
        if (vol > 8.0f) {                 /* 0x41000000 - always true here */
            if (vol > 1.0f) { /* keep v */ } else v = 0.8f;   /* 0x3F4CCCCD */
        } else v = 0.6f;                  /* 0x3F19999A - unreachable */
    } else v = 0.3f;                      /* 0x3E99999A - unreachable */
} else v = 0.1f;                          /* 0x3DCCCCCD */
/* effective result:  vol > 512  ->  0.8f ;  vol <= 512  ->  0.1f            */
if (id < 282) v *= GLMediaPlayer.c;               /* 0..281  -> group-1 volume c */
else if (id < 395) v *= GLMediaPlayer.g;          /* 282..394 -> group-2 volume g */
else v *= GLMediaPlayer.c;                        /* 395..680 -> group-1 volume c */
if (id >= 35 && id <= 42) v *= 0.8f;              /* 0x3F4CCCCD */
loadSoundBig(id);
a[id].setVolume(v, v);
if (id == 147) a[id].setVolume(1.0f, 1.0f);       /* forced full volume */
h[id] = -1.0f; i[id] = 0.0f;
if (isMediaPlaying(id) > 0 || id == 223 || id == 130) goto RESTART;
if (isMotoPhone() == 11) { a[id].seekTo(0); a[id].setLooping(loop); return; }   /* never start()s ! */
a[id].stop(); a[id].prepare(); a[id].setLooping(loop); a[id].start(); d[id]=true; b[id]=6;
goto END
RESTART:
if (b[id] == 4) a[id].prepare();
a[id].setLooping(loop); a[id].start(); d[id]=true; b[id]=6;
END:
```
Notes for the port:
* the `vol` argument is **not** a 0..1 volume: after the compiler's branch nest only two
  values survive — **`0.8` when `vol > 512`, `0.1` otherwise** (the `124`/`8`/`1.0` buckets
  are unreachable because they sit inside the `> 512` arm). Treat it as a distance-like
  quantity: everything within 512 units plays at 10 % and everything beyond at 80 %.
* the 100 ms "same sound" rate limiter is **dead code** (the comparison is inverted), so
  repeated `playSoundBig` on the same id always restarts it.
* `isMotoPhone() == 11` (HTC ACE / HTC LEXIKON) makes `playSoundBig` seek instead of start —
  an upstream bug; a port should probably ignore it.

---

## 5. Video

### 5.1 Flow

```
engine -> GLMediaPlayer.loadMovie(String name)                [public static, (Ljava/lang/String;)V]
            if (SCHP.d == null) return;                        ; game Activity must be alive
            startActivity(new Intent(SCHP.d, MyVideoView.class).putExtra("video_name", name));
```
`MyVideoView` is an `Activity` (`screenOrientation="0"`, `clearTaskOnLaunch`,
`finishOnTaskLaunch`, `configChanges=0x400001FF`) that shows `res/layout/videoview.xml`
(`VideoView` id `0x7F090034` filling the screen + an `ImageButton` id `0x7F090035` in a
bottom-gravity bar).

`MyVideoView.onCreate`:
```
a = false                                     ; "video completed" flag
getWindow().setFlags(1152,1152); requestWindowFeature(1); setContentView(0x7F030018 /*videoview*/)
g = (ImageButton) findViewById(0x7F090035); g.setVisibility(GONE);
h = getIntent().getStringExtra("video_name")  ; the path the engine passed
g.setOnClickListener(...)
k = (TelephonyManager)getSystemService("phone"); k.listen(o, 32)
if (SCHP.d == null) { startActivity(new Intent(this, SCHP.class)); finish(); return; }
m = ((AudioManager)getSystemService("audio")).getStreamVolume(3)     ; remembered volume
f = (VideoView) findViewById(0x7F090034)
f.setOnCompletionListener(new d(this))
f.setVideoPath(h)
f.start()
f.requestFocus()
if (b > 0) { println("pausedPos  === " + b); f.seekTo(b); }         ; resume position
```

* **Playing state is signalled only through `MyVideoView.a`.** The engine polls
  `isVideoCompleted()` (native wrapper `nativeIsVideoCompleted`) — most likely once per
  frame — and calls `resetVideo()` to clear it. `resetVideo()` = `b = 0; a = false`.
* **Completion** (`class d implements MediaPlayer.OnCompletionListener`):
  ```
  if (SCHP.d != null) {
      am.setStreamMute(3, false);
      am.setStreamVolume(3, MyVideoView.m, 0);      ; restore the volume captured in onCreate
  }
  startActivity(new Intent(view, SCHP.class));       ; back to the game
  view.finish();
  MyVideoView.a = true;                              ; <-- the flag the engine sees
  ```
* **Losing window focus while the video plays** (`onWindowFocusChanged(false)`):
  ```
  if (f.canPause()) {
      b = f.getCurrentPosition();      ; remember position
      f.pause(); finish();
      if (b >= f.getDuration()) {      ; played to the end
          if (h.equals("sdcard/gameloft/games/SCHP/data/intro/logo.mp4"))
              new File("/sdcard/gameloft/games/SCHP//checkInst.dat").createNewFile();
          b = 0; a = true; f.stopPlayback();
      }
  } else { finish(); b = 0; }
  ```
  So the **logo video** is the one that creates `/sdcard/gameloft/games/SCHP//checkInst.dat`
  (the "already installed / intro seen" marker that `SCHP.onCreate` tests).
* **Back key** (`onKeyUp`, keyCode 4): if the current video is the logo, the game refuses to
  skip (`GLMediaPlayer.PausedVideo(); moveTaskToBack(true); SCHP.d.moveTaskToBack(true)`).
  For other videos, BACK just finishes.
* **Skip**: `onKeyUp` with keyCode 23 (`DPAD_CENTER`) **and** scanCode 304 →
  `l = true; startActivity(SCHP); finish(); a = true;` (video treated as completed).
  Additionally `onTouchEvent` toggles the skip `ImageButton` after 8 s of playback
  (`if (f.getCurrentPosition() > j /*8000*/ && ev.getAction() == ACTION_DOWN) toggle
  g.setVisibility(VISIBLE/GONE)`); tapping that button (`class e`) runs the same
  "finish + a = true" path.
* While a video plays, the game's `GLSurfaceView` loses focus → `renderer.b = true`,
  `nativePause()`; when the video activity finishes, `nativeResume()` and `b = false`.
  So the engine sees a pause/resume pair around every movie.
* `isMediaPlaying(int id)` has **nothing** to do with video — it is the per-sound flag.

### 5.2 The two file names (exact strings)

| Where | String | Notes |
|---|---|---|
| DEX (Java) | `sdcard/gameloft/games/SCHP/data/intro/logo.mp4` | **no leading `/`**; used by `MyVideoView` for the "cannot be skipped" test |
| `libschp.so` @0x2a0180 | `sdcard/gameloft/games/SCHP/data/intro/logo.mp4` | passed to `loadMovie` by the engine |
| `libschp.so` @0x2a0b58 | `sdcard/gameloft/games/SCHP/data/intro/SC5_intro_854.mp4` | the story intro (854-wide encoding); passed to `loadMovie` |
| workspace | `Intro.mp4` (144 MB), `SC5_intro.mov` (94 MB), `LOGO.mov` (3.5 MB) | the port's source material |

`loadMovie` is a plain `String` passthrough, so the engine chooses which of the two (or any
other path) to play; there is no Java-side table of movie names.

**[inferred]** the logo movie is played once at startup (it is the one that writes
`checkInst.dat` and cannot be skipped with BACK), `SC5_intro_854.mp4` is the campaign intro
(it sits next to the `SateliteIntro_*` level assets in `.so` rodata).

---

## 6. The JNI callback table (the class/method map the C port needs)

### 6.1 How the classes are obtained

`libschp.so` contains **no** `com/gameloft/...` class-descriptor string at all (byte-scanned
for `com/gameloft`, `GloftSCHP/ML`, `GLMediaPlayer`, `GLSoundPool`, `GLUtils`, `GLiveMain`:
the only hits are the `Java_*` export names and two *variable* names). It does contain
`mClassGLMediaPlayer` + `jni_GLMediaPlayer.c` and `mClassGLSCHP` + `jni_SCHP.c`.

Therefore the classes are taken from the `jclass` argument of the *static* native methods
(the second JNI parameter) and cached in those globals — **[inferred, high confidence]**:
`mClassGLMediaPlayer` comes from `GLMediaPlayer.nativeInit(I)` / `nativeGetTotalSounds()`,
`mClassGLSCHP` from `SCHP.nativeInit(I)` / `nativeGetInfo(...)`.

The only class looked up by name is `android/view/ViewRoot` (string @0x297323), used for
`setProcessPositionEvents(Z)V`.

The `.so` stores name + descriptor as adjacent C strings; the descriptors I could read
directly are `(II)I`, `(I)I`, `(II)V`, `(I)V`, `(IIF)V`, `(IFZ)V`, `(IF)V`, `(I)F`,
`(Ljava/lang/String;)V`, `(Z)V` — all of which match the DEX declarations below.

### 6.2 Sound / media callbacks — class `Lcom/gameloft/android/GAND/GloftSCHP/ML/GLMediaPlayer;`

(the `.so` wrapper function names are in parentheses; the `*ID` globals are the cached
`jmethodID`s, in `.so` order)

| Java method (exact descriptor) | `.so` ID global | wrapper | Behaviour in Java |
|---|---|---|---|
| `isSoundLoaded(II)I` | `isSoundLoadedID` | `nativeIsSoundLoaded` | 0 = loaded, -1 = not |
| `isSoundLoadedBig(I)I` | `isSoundLoadedBigID` | `nativeIsSoundLoadedBig` | 0 = loaded, -1 = not |
| `unloadSound(II)V` | `unloadSoundID` | `nativeUnloadSound` | SoundPool unload |
| `unloadSoundBig(I)V` | `unloadSoundBigID` | `nativeUnloadSoundBig` | pool unload or MediaPlayer release |
| `loadSound(II)V` | `loadSoundID` | `nativeLoadSound` | (empty in practice) |
| `loadSoundBig(I)V` | `loadSoundBigID` | `nativeLoadSoundBig` | create MediaPlayer / SoundPool load |
| `playSound(IIF)V` | `playSoundID` | `nativePlaySound` | legacy SoundPool instance path |
| `playSoundBig(IFZ)V` | `playSoundBigID` | `nativePlaySoundBig` | main play entry (§4.7) |
| `pauseSound(II)V` | `pauseSoundID` | `nativePauseSound` | legacy |
| `pauseSoundBig(I)V` | `pauseSoundBigID` | `nativePauseSoundBig` | |
| `resumeSound(II)V` | `resumeSoundID` | `nativeResumeSound` | legacy |
| `resumeSoundBig(I)V` | `resumeSoundBigID` | `nativeResumeSoundBig` | |
| `stopSound(II)V` | `stopSoundID` | `nativeStopSound` | legacy |
| `stopSoundBig(II)V` | `stopSoundBigID` | `nativeStopSoundBig` | |
| `setVolume(IIF)V` | `setVolID` | `nativeSetVolume` | **empty** |
| `setVolumeBig(IF)V` | `setVolumeBigID` | `nativeSetVolumeBig` | group volume 1=music, 2=sfx |
| `getVolumeBig(I)F` | `getVolumeBigID` | `nativeGetVolumeBig` | 1→`c`, 2→`g` |
| `resetSound(I)V` | `resetSoundID` | `nativeResetSound` | **empty** |
| `setPitch(IIF)V` | `setPitchID` | `nativeSetPitch` | `SoundPool.setRate` (null pool) |
| `stopAllSounds()V` | `stopAllID` | `nativeStopAllSounds` | |
| `updateSoundVolume()V` | `updateSoundVolumeID` | `nativeUpdateSoundVolume` | software fade step |
| `resumeAllSoundBig()V` | `resumeAllSoundBigID` | `nativeResumeAllSoundBig` | loop over all ids |
| `pauseAllSoundBig()V` | `pauseAllSoundBigID` | `nativePauseAllSoundBig` | loop over all ids |
| `stopAllPool(I)V` | `stopAllPoolID` | `nativeStopAllSoundPool` | stop all pool streams except arg |
| `stopAllBig(I)V` | `stopAllBigID` | `nativeStopAllBigSound` | stop all except arg |
| `stopAllSfx()V` | `stopAllSfxID` | `nativeStopAllSfx` | ids 0..281 |
| `stopAllMusic()V` | `stopAllMusicID` | `nativeStopAllMusic` | ids 282..394 |
| `stopAllVoice()V` | `stopAllVoiceID` | `nativeStopAllVoice` | ids 276..281 + 395..680 |
| `destroySoundPool()V` | `destroySoundPoolID` | `nativeDestroySoundPool` | release all MediaPlayers |
| `releaseSoundPool()V` | `releaseSoundPoolID` | `nativeReleaseSoundPool` | release the SoundPool |
| `initSoundPoolArray()V` | `initSoundPoolArrayID` | `nativeInitSoundPoolArray` | create pool + load all pool sounds |
| `refreshSoundPool()V` | `refreshSoundPoolID` | `nativeRefreshSoundPool` | release + re-init |
| `isMediaPlaying(I)I` | *(inline)* | `nativeIsMediaPlaying` | 1/0 |
| `loadMovie(Ljava/lang/String;)V` | *(inline)* | `nativeLoadMovie` | start `MyVideoView` |
| `isVideoCompleted()I` | *(inline)* | `nativeIsVideoCompleted` | reads `MyVideoView.a` |
| `resetVideo()V` | *(inline)* | `nativeResetVideo` | clears `a`,`b` |
| `Paused()V` | *(inline)* | `nativePaused` | `moveTaskToBack(true)` |
| `detectPhoneLang()I` | `DetectPhoneLangID` | `nativeDetectPhoneLang` | **always -1** |
| `detectPhoneManufacturer()I` | `DetectPhoneManufacturer` | `nativeDetectPhoneManufacturer` | 0/1/2 |
| `OpenGLive(I)V` | `mMethodOpenGLive` | `nativeOpenGLive` | open the Gameloft-Live WebView |
| `openBrowser(Ljava/lang/String;)V` | `mMethodOpenBrowser` | `nativeOpenBrowser` | `ACTION_VIEW` |

> Note: `getVolumeBig`, `resetSound`, `setVolume`, `setPitch`, `pauseSound`, `resumeSound`,
> `stopSound`, `unloadSound`, `loadSound`, `isSoundLoaded` are `private static` in the DEX —
> a JNI `GetStaticMethodID` works regardless of access flags, so this is fine (do **not**
> "fix" them to public when porting the shim).

### 6.3 Application callbacks — class `Lcom/gameloft/android/GAND/GloftSCHP/ML/SCHP;`

| Java method (exact descriptor) | `.so` global | wrapper | Behaviour |
|---|---|---|---|
| `sendAppToBackground()V` | `mMethodSendAppToBackground` | `nativeSendAppToBackground` | `SCHP.d.moveTaskToBack(true)` |
| `Exit()V` | `mMethodExit` | `nativeExit` | `SCHP.i = null; SCHP.d = null; System.exit(0)` |
| `DebugLog(Ljava/lang/String;)V` | `mMethodDebugLog` | `nativeDebugLog` | `Log.w("Gameloft", msg)` |
| `LaunchGetGames(I)V` | `mMethodLaunchGetGames` | `nativeLaunchGetGames` | `startActivity(Intent(this, IGPActivity).putExtra("language", lang))` |
| `GetCurrentTime()J` | `mMethodGetCurrentTime` | `nativeGetCurrentTime` | `System.currentTimeMillis()` |
| `Pause()V` | `mMethodPause` | *(inline)* | `startActivity(ACTION_MAIN / CATEGORY_HOME)` → **goes to the launcher** |
| `isWifiEnabled()I` | `mMethodIsWifiEnabled` | `nativeIsWifiEnabled` | `WifiManager.isWifiEnabled() ? 1 : 0` |
| `setProcessPositionEvents(Z)V` | *(inline)* | — | **not on SCHP** — see 6.4 |

### 6.4 `setProcessPositionEvents(Z)V` — class `android/view/ViewRoot`

`libschp.so` @0x297323: `android/view/ViewRoot` → `setProcessPositionEvents` → `(Z)V`.
This is a **reflective call into a hidden framework class** (it existed on Android 2.x/4.x
`ViewRoot`; on modern Android the class is `ViewRootImpl` and the method does not exist).
A C port must simply make this call a no-op if the lookup fails. Java-side declaration: none
in this APK.

### 6.5 Other Java methods the engine calls (found as `.so` strings)

| Java method | Class | Descriptor | Evidence |
|---|---|---|---|
| `isMotoPhone()I` | `GameRenderer` | `()I` | string `isMotoPhone` @0x469ac next to the other app-level JNI helper names (`appOnTouch`, `appResume`, `appPause`, `appUpdate`, …) — the engine caches `GameRenderer`'s class from `nativeInit(IIII)` and calls it |
| `nativeSetStopOnMusic(I)V` | `GLMediaPlayer` | (native, the other direction) | called by Java from `access$000` |

No other Java→native-callable method names exist in the `.so` (the remaining strings in that
area — `appOnTouch`, `appOnKeyDown`, `appOnAccelerator`, `appGetTotalSounds`,
`appGetTotalMusics`, `setNavigationHidden`, `appInit`, `appUpdate`, `appDestroy`,
`nativeRegisterEnterMainMenu` — are C++ symbols / internal wrappers, not Java methods).

### 6.6 Per-frame getters / pollers

There is **no** per-frame "getter" method; the engine polls only
`isVideoCompleted()I` (and, per sound, `isMediaPlaying(I)I`, `isSoundLoaded(II)I`,
`isSoundLoadedBig(I)I`).

---

## 7. Device / config queries

### 7.1 Language index — `SCHP.GetDeviceLanguage()I` (public static)

Called by `GameRenderer.onSurfaceCreated` and passed as the 4th `nativeInit` argument.

```
s = Locale.getDefault().getLanguage().toUpperCase()
if (s.indexOf("FR") != -1) return 1
if (s.indexOf("GE") != -1 || s.indexOf("DE") != -1) return 2
if (s.indexOf("SP") != -1 || s.indexOf("ES") != -1) return 3
if (s.indexOf("IT") != -1) return 4
if (s.indexOf("JP") != -1 || s.indexOf("JA") != -1) return 5
return 0
```
=> **language index 0..5**: `0 = default/English`, `1 = French`, `2 = German`,
`3 = Spanish`, `4 = Italian`, `5 = Japanese`. The port can hard-code e.g. `0`.

Related: `IGPActivity` has its own language-code table
`{"EN","FR","DE","IT","SP","JP","KR","CN","BR"}` (index = the `language` extra of
`LaunchGetGames`), and `GLUtils/Device.a[9][2]` maps 3-letter to 2-letter codes:
`{eng,en},{fra,fr},{deu,de},{esl,es},{spa,es},{ita,it},{jpn,jp},{por,br},{por,pt}`
(`getLanguage()` falls back to `"en"`). The engine's *asset* language folders found in
`libschp.so` rodata are `"" (default)`, `fr`, `ja`, `ko`, `zh-Hans`.

### 7.2 `GLMediaPlayer.detectPhoneLang()I` — **always returns -1** (unknown).

`GLMediaPlayer.detectPhoneManufacturer()I` — `2` for `"HTC"`, `1` for `"Motorola"`, else `0`,
implemented with `if-ne` on `String` **references** (so realistically always 0).

### 7.3 `GameRenderer.isMotoPhone()I` (public static) — device fingerprint, ids 0..14

Returns an int used both by `nativeInit` and by `playSoundBig` (which special-cases `11`).
Every test is `Build.MANUFACTURER / MODEL / PRODUCT .toUpperCase().indexOf(NAME) != -1`;
the blocks are evaluated **in this order, first hit wins**:

| # | Return | Condition |
|---|---|---|
| 1 | 1 | `MANUFACTURER`~`"HTC"` **AND** `PRODUCT`~`"INC"` (HTC Incredible) |
| 2 | 3 | `MANUFACTURER`~`"MOTOROLA"` AND (`MODEL`~`"DROIDX"` **OR** `"MB810"` **OR** `"DROID2"`) |
| 3 | 2 | `MANUFACTURER`~`"MOTOROLA"` AND `MODEL`~`"DROID"` |
| 4 | 4 | `MANUFACTURER`~`"SAMSUNG"` AND `MODEL`~(`"GT-I9000"` OR `"SCH-I500"` OR `"SCH-I400"` OR `"SHW-M110S"`) |
| 5 | 5 | `MANUFACTURER`~`"SAMSUNG"` AND `MODEL`~(`"SEC_SUPERSONIC"` OR `"SGH-T959"`) |
| 6 | 6 | `MANUFACTURER`~`"SAMSUNG"` AND `MODEL`~`"SPH-D700"` |
| 7 | 7 | `MANUFACTURER`~`"MOTOROLA"` AND `MODEL`~`"MILESTONE"` |
| 8 | 8 | `MANUFACTURER`~`"HTC"` AND `PRODUCT`~`"HTC_SUPERSONIC"` |
| 9 | 9 | `MANUFACTURER`~`"MOTOROLA"` AND (`PRODUCT`~`"UMTS_JORDAN"` OR `MODEL`~`"MB525"` = Defy) |
| 10 | 13 | `MANUFACTURER`~`"HTC"` **AND** `MODEL`~`"T-MOBILE G2"` **AND** `PRODUCT`~`"HTC_VISION"` |
| 11 | 10 | `MANUFACTURER`~`"HTC"` AND (`PRODUCT`~`"HTC_BRAVO"` OR `"HTC_VISION"`) |
| 12 | 11 | `MANUFACTURER`~`"HTC"` AND (`PRODUCT`~`"HTC_ACE"` OR `"HTC_LEXIKON"`) |
| 13 | 12 | `MANUFACTURER`~`"HTC"` AND `PRODUCT`~`"HTC_GLACIER"` |
| 14 | 14 | `MANUFACTURER`~`"SONY ERICSSON"` AND `MODEL`~`"R800"` (Xperia Play) |
| 15 | 0 | otherwise |

The returned value ends up as the 1st argument of `GameRenderer.nativeInit`. Block 10 really
is a triple AND (all three strings) while blocks 11/12 are ORs — reproduce the exact order,
since e.g. an HTC Vision with `T-MOBILE G2` hits 13, not 10.

### 7.4 Screen size

* `GameRenderer.c` / `.d` = `Display.getWidth()` / `getHeight()` captured in
  `GameRenderer.<init>` → passed to `nativeInit` (3rd/4th args).
* `GameGLSurfaceView.onSizeChanged` → statics `a`,`b` → only used as a "layout done" gate.
* `GameRenderer.onSurfaceChanged` → `nativeResize(w,h)` with the **surface** size.
* Java touches use the fixed virtual height **540** (`y' = 540 - y`), i.e. the game logic runs
  in a 960×540 landscape space and the engine letterbox-scales. The `.so` keeps
  `s_windowWidth` / `s_windowHeight` / `SCR_W` / `SCR_H` for the same values.
* `MyVideoView` and `IGPActivity` use `getDefaultDisplay()` for their own layout only.

### 7.5 `GLUtils/Device` (34 methods) — only used by the web/tracking code

`nativeInit()V` is declared but **never called and not exported**.
Fields: `b`=IMEI, `c`=WebView user-agent (fallback `"GL_EMU_001"`), `d`=network operator,
`e`=network operator name, `f`=SIM operator, `g`=SIM operator name, `h`=line1 number
(`"00"` when null), `i`=network country ISO, `j`=SIM country ISO, `k`=roaming,
`m`=`GLUtils/c` carrier object, `n`=WebView, `r`=WifiManager, `s`=ConnectivityManager,
`t`=unique code, `v`=single zero byte.
Notable statics: `getDeviceId()` → IMEI or `Settings.Secure "android_id"` or a UUID stored in
`/sdcard/gameloft/games/SCHP//.nomedia`; `createUniqueCode()` = `(int)(Random.nextDouble()*K1 + K2)`
(two float constants); `getUserAgent()`; `IsWifiEnable()`; `getLanguage()` (§7.1);
`getVersion`-ish `d()` returns the bytes `"3.2.2"`.
**None of this is needed by the native engine** (no `.so` string references `GLUtils`).

---

## 8. License / DRM

**There is no Java-side DRM or licence check before `nativeInit`.**
`SCHP` never instantiates or calls anything from `L…/DRM/Gloft/*`; a whole-DEX scan for
`GloftDRM` matches only `GloftDRM`'s own class body. `GloftDRM` is dead code in this build.

What `GloftDRM` *would* do (for completeness):

* ctor `GloftDRM(Context)`: builds a `StringEncrypter` from `res/raw/serialkey.txt`
  (`openRawResource(0x7F040004)` = `serialkey.txt`, containing `0qKjsQ8D8pU`), reads
  `SharedPreferences`, then `g()` + `e()` (state load).
* `b()Z` ("validate"): reads the serial key, compares with a stored value; if it matches,
  `j = 0` (valid) and returns `true`; otherwise builds
  `http://confirmation.gameloft.com/partners/android/validate_key.php?key=#KEY#&product=#PRODUCT_ID#&imei=#ID#`
  with `#PRODUCT_ID# = "1096"`, then compares the first 2 characters of the response with
  `"OK"` (the literal `"OK 123451234512345"` is used as a template). Failure sets `j = 2`.
* `c()Z`, `d()I`, `a()` expose the state. No UI, no killer switch, no call sites.

The files the *native* engine itself uses (all strings in `libschp.so`, none in the DEX):

| String | Where it comes from | Meaning |
|---|---|---|
| `/sdcard/gameloft/games/SCHP/data` | @0x29703c | engine data root |
| `_settings.dat` | @0x29705d | settings file (data root) |
| `_save.dat` | @0x297360 | profile save (data root) |
| `../androidTrophy.dat` | @0x29760f | trophies, relative to the data dir ⇒ `/sdcard/gameloft/games/SCHP/androidTrophy.dat` |
| `_loadout.dat`, `weaponLoadout.bin` | @0x29777e/0x29778b | loadout persistence |
| `ResetProfile`, `LoadDataFromFile`, `SaveDataToFile` | nearby | log messages for the above |
| `InsTime` | (not in `libschp.so`; the string is **not** present in either the DEX or the `.so`) | **[uncertain]** — I found no `InsTime` anywhere in `classes.dex` or `libschp.so`; if it matters it must come from another component |
| `Gameloft` | @0x297357 | `DebugLog` tag |

Workspace/other files implicitly needed: the whole `data/` tree
(`data/sound/raw_NNN.ogg`, `data/intro/*.mp4`, `data/textures/...`, `*.pack`, language
folders `fr/ ja/ ko/ zh-Hans/`) — the Java layer only ever builds paths under
`/sdcard/gameloft/games/SCHP/` (see the full list in §9.1).

DRM summary: **nothing to bypass**; the only "licence-like" artefacts are the serial key
resource (`res/raw/serialkey.txt`, also used for analytics URLs) and the online
`validate_key.php` path in the unused `GloftDRM`.

---

## 9. Everything else the C port must know

### 9.1 Every path string in the DEX

```
/sdcard/gameloft/games/SCHP/
/sdcard/gameloft/games/SCHP//
/sdcard/gameloft/games/SCHP//.nomedia              (Device unique-id file)
/sdcard/gameloft/games/SCHP//checkInst.dat         (SCHP.onCreate test; MyVideoView creates it)
/sdcard/gameloft/games/SCHP//data/sound/           (audio root, note the "//")
/data/data/com.gameloft.android.GAND.GloftSCHP.ML/pack.info   (GameInstaller)
/sdcard/qaWifiOnlyMode.txt                         (QA override, GameInstaller)
sdcard/gameloft/games/SCHP/data/intro/logo.mp4     (no leading '/')
```
plus (from `libschp.so`): `/sdcard/gameloft/games/SCHP/data`, `_settings.dat`, `_save.dat`,
`../androidTrophy.dat`, `_loadout.dat`, `weaponLoadout.bin`,
`sdcard/gameloft/games/SCHP/data/intro/SC5_intro_854.mp4`, and the `%s.pack` pattern with
**backslash** separators inside asset names (e.g. `textures\nv_sphere_map.tga`), and
`data/`-relative names such as `raw_007.ogg` resolved by the Java path builder.

### 9.2 `res/raw/*` contents

| File | Size | Content (exact) | Read by |
|---|---|---|---|
| `res/raw/data.txt` | 338 B | three CRLF lines of `<FORMAT>:<url>`:<br>`PVRT:http://dl.gameloft.com/hdplus/android/splinter_cell/SE_Zeus/ml/3.1.1/SCHP_SonyEricsson_Zeus_Ver310_PVRT.jar`<br>`ATC:http://dl.gameloft.com/.../SCHP_SonyEricsson_Zeus_Ver310_ATC.jar`<br>`DXT:http://dl.gameloft.com/.../SCHP_SonyEricsson_Zeus_Ver310_DXT.jar` | `GameInstaller` (`openRawResource(0x7F040000)`) — chooses which extra texture-format pack to download |
| `res/raw/pack.info` | 35 169 B | **binary** manifest of the downloadable pack contents. Observed records look like `<u8 flags><u16 nameLen><name><u32 size><u32 crc>` with names such as `.\data`, `.nomedia`, `.nomedia.zip`, `.p`, `editor.pack`, `editor.pack.zip`, `entities.pack`, `entities.pack.zip`, `location_01_m…` — i.e. Windows-style relative paths, some with a `zip` companion. **[uncertain: exact field layout — I did not fully decode it; only `GameInstaller` consumes it, the engine reads the already-extracted files]** | `GameInstaller` (copied to `/data/data/<pkg>/pack.info` first) |
| `res/raw/serialkey.txt` | 11 B | `0qKjsQ8D8pU` (no newline) | `GLUtils/SUtils.GetSerialKey()` (`0x7F040004`) → used by `GLUtils/HTTP.run()` and `GLUtils/XPlayer.buildBaseTracking()`; also `GloftDRM` |
| `res/raw/infoversion.txt` | 5 B | `3.2.2` | `GameInstaller` (`0x7F040002`) — version gate for the downloaded data |
| `res/raw/gi_settings.xml` | 2 170 B | UTF-8 BOM + `<settings><carriers><carrier name="default"><wifi_only>1</wifi_only>…` — per-carrier download policy for the installer | `GameInstaller` (`0x7F040001`) |

Resource id → file map (raw table, alphabetical): `0x7F040000`=`data.txt`,
`0x7F040001`=`gi_settings.xml`, `0x7F040002`=`infoversion.txt`, `0x7F040003`=`pack.info`,
`0x7F040004`=`serialkey.txt`. Other ids used by Java: `0x7F030018` = `res/layout/videoview.xml`,
`0x7F090034` = the `VideoView`, `0x7F090035` = the skip `ImageButton`.

### 9.3 The installer (why the game can boot with no data)

`SCHP.onCreate` only enters the installer branch when the static
`installer/GameInstaller.sbStarted` is true. It is initialised to `false` in
`GameInstaller.<clinit>` and the installer `Activity` is declared in the manifest as
**`disabled_.installer.GameInstaller`** (renamed prefix), so it can never be launched. The
`startActivity` call at `onCreate+0x18` would throw `ActivityNotFoundException`, which is
caught. **Net effect: the installer is completely bypassed** — the game expects the
`/sdcard/gameloft/games/SCHP/data` tree to already exist (shipped in the workspace as the
`gameloft/` directory). `checkInst.dat` is only a marker written by the logo video.

### 9.4 Manifest facts relevant to the port

```
package            com.gameloft.android.GAND.GloftSCHP.ML
versionCode 322 / versionName 3.2.2 / minSdkVersion 9 / compileSdk 23 / debuggable true
uses-feature       android:glEsVersion="0x00020000"
SCHP        screenOrientation="0" (landscape) launchMode="3" (singleInstance)
            clearTaskOnLaunch="true" finishOnTaskLaunch="true" configChanges="0x400001FF"
            theme @android:01030007 (no title bar)   <-- activity is fullscreen + landscape
MyVideoView screenOrientation="0" clearTaskOnLaunch finishOnTaskLaunch configChanges=0x400001FF
GLiveMain   screenOrientation="1" (portrait) theme @android:01030006
IGPActivity screenOrientation="0"
GameInstaller -> "disabled_.installer.GameInstaller"  (disabled)
permissions KILL_BACKGROUND_PROCESSES, WRITE_EXTERNAL_STORAGE, ACCESS_WIFI_STATE,
            READ_PHONE_STATE (x2), BLUETOOTH, BLUETOOTH_ADMIN, MODIFY_AUDIO_SETTINGS,
            RESTART_PACKAGES, "disabled_android.permission.INTERNET" (disabled!),
            WAKE_LOCK, ACCESS_NETWORK_STATE, CHANGE_WIFI_STATE, CHANGE_NETWORK_STATE, VIBRATE
```
(`INTERNET` is renamed to `disabled_android.permission.INTERNET`, so all of the
Gameloft-Live/IGP/tracking HTTP code is inert.)

### 9.5 Miscellaneous classes

* `GLUtils/SUtils`: `setContext/getContext`, `ReadFile(String|int)`, `ReadFileByte`,
  `WriteFile`, `GetSerialKey`, `getPhone*`, `getPreference*`/`setPreference`,
  `isAirplaneModeOn`/`setAirplaneMode`, `readTextFile`, `getUniqueCode`, `release`.
  Used by the installer/IGP/tracking only.
* `GLUtils/HTTP`, `GLUtils/XPlayer`, `GLUtils/ZipFile`, `GLUtils/ConnectionTimer`,
  `GLUtils/a|b|c|d`: HTTP + device-tracking + zip helpers for the (disabled) IGP path.
* `GLiveMain` (Activity, 26 methods + 2 inner classes): the Gameloft-Live WebView UI opened by
  `GLMediaPlayer.OpenGLive(int)`; `GLiveMain.aM` = "live is open", `GLiveMain.aK` = its
  language (read by `GameGLSurfaceView.onWindowFocusChanged`). `nativeInit()V` is dead.
* `IGPActivity`: "more Gameloft games" WebView, target of `LaunchGetGames(int)`.
* `MyVideoView` helpers: `class c` (PhoneStateListener), `class d` (OnCompletionListener,
  §5), `class e` (skip-button OnClickListener).
* `SCHP.i`/`class i`: PhoneStateListener that implements the "resume game after a call"
  logic (`SCHP.a`, `SCHP.c` state machine, restarts the `SCHP` activity).
* `class h`, `g`, `f`: `MediaPlayer` OnCompletion / OnPrepared / OnError listeners for `ax`
  (§4.2). `h.onCompletion` calls `GLMediaPlayer.access$000(id)` → `nativeSetStopOnMusic(id)`.
* `GameGLSurfaceView.c/d/e` = 0/1/2 = "SHOWN"/"HIDDEN"/"?" state constants.
* Dead code worth ignoring: `SCHP.getTransferX/getTransferY` (return `x` / `540-y`, never
  called), `SCHP.sendTrackingInfo()` (empty), `SCHP.enableWifi(int)` (never called),
  `GLMediaPlayer.init(II)` (never called), `GLMediaPlayer.PausedVideo()` (empty),
  `GLMediaPlayer.j` field (always null).

### 9.6 What the C port has to emulate for a *faithful* audio/video experience

1. Sound ids `0..680` mapped to `data/sound/raw_%03d.ogg`; SoundPool semantics
   (20 streams, loop = -1, rate 1.0) for the id set of §4.4, one MediaPlayer per id otherwise.
2. Two volume groups: `1` = "music" (ids 0..281 + 395..680) and `2` = "sfx" (ids 282..394);
   both currently read the *music* volume (bug) — decide whether to reproduce the intent or
   the code.
3. Video pause/resume: whenever `loadMovie` opens `MyVideoView`, the engine gets
   `nativePause()`; when it closes, `nativeResume()` and the render loop resumes; the engine
   polls `isVideoCompleted()` and calls `resetVideo()`.
4. `Paused()` and `Pause()` both throw the app to the background (`moveTaskToBack` /
   `CATEGORY_HOME`).
5. `Exit()` calls `System.exit(0)` (the port should just terminate).
6. `DebugLog` is `Log.w("Gameloft", …)` — the engine logs a lot through it.

---

## Appendix A — quick answers to the "10 most important facts"

1. `GameRenderer.nativeInit(IIII)V` = `(isMotoPhone(), Display.getWidth(), Display.getHeight(), GetDeviceLanguage())`;
   `SCHP.nativeInit(I)V` = `(getNavigationHidden(config))`; `SCHP.nativeGetInfo(String×4)` =
   `(country, deviceId, "MANUFACTURER_MODEL", Build.VERSION.RELEASE)`.
2. `onSurfaceCreated` = `nativeInit(...)` → `GLMediaPlayer.init()` → `GLSoundPool.init(ctx)` →
   `renderer.b=false`; then `onSurfaceChanged` = `nativeResize(w,h)`; then
   `onDrawFrame` = `nativeRender()` throttled to 66 ms.
3. GL context is stock `GLSurfaceView`: **ES 1.0 (libGLESv1_CM.so), RGB_565 16-bit,
   RENDERMODE_CONTINUOUSLY, no EGL chooser, no fixed size**.
4. Audio: `SoundPool(20, STREAM_MUSIC, 0)` for ids `3-22,68,70,74-85,100,101,117-119,139-144,149,151-165,168-175,210,224`,
   `MediaPlayer` per id for the rest; file = `/sdcard/gameloft/games/SCHP//data/sound/raw_%03d.ogg`.
5. `isSoundLoaded*` return **0 = loaded, -1 = not loaded**.
6. Video: `loadMovie(String)` starts `MyVideoView`; completion sets `MyVideoView.a`, polled by
   `isVideoCompleted()I`, cleared by `resetVideo()`; the logo video writes `checkInst.dat`
   and cannot be skipped with BACK.
7. All ~44 JNI callbacks live on `GLMediaPlayer` (sound+video) and `SCHP` (app), except
   `android/view/ViewRoot.setProcessPositionEvents(Z)V`, and `GameRenderer.isMotoPhone()I`.
8. Language index from `SCHP.GetDeviceLanguage()` = 0 EN, 1 FR, 2 DE, 3 ES, 4 IT, 5 JA;
   `GLMediaPlayer.detectPhoneLang()` is hard-coded `-1`.
9. No DRM/licence check: `GloftDRM` is unreferenced dead code; the installer is disabled
   (`disabled_.installer.GameInstaller`, `sbStarted=false`).
10. Screen: engine gets the physical display size and the surface size separately; Java
    touches are pre-flipped against **540** (virtual 960×540 landscape).
