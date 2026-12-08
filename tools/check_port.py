#!/usr/bin/env python3
"""check_port.py -- the names this port reaches into the game by.

The 32-bit program calls the engine's exported JNI natives by their mangled
symbol names, and the engine calls back into Java methods by name through the
port's JNI table. A misspelt symbol is a fatal error on the console; a
misspelt Java method is a silent wrong answer. Both are cheap to check here,
against the player's own APK (work/apk320, written by the extraction step).

    python3 tools/check_port.py [--quiet]

Exit status 1 when a name is missing, so build.sh can stop.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(HERE)
SO = os.path.join(PORT, "work", "apk320", "lib", "armeabi", "libschp.so")
DEX = os.path.join(PORT, "work", "apk320", "classes.dex")

PFX = "Java_com_gameloft_android_GAND_GloftSCHP_"

# Every native schp_main.c / schp_input.c resolves by name. 3.2.0 exports
# exactly these (no JNI_OnLoad, no nativeOnConfigurationChanged or
# nativeProcessTouchpadAsPointer -- the port never called either).
ENGINE_NATIVES = [
    "SCHP_nativeInit",
    "SCHP_nativeGetInfo",
    "SCHP_nativeCanInterrupt",
    "SCHP_nativeAccelerator",
    "SCHP_nativeOrientation",
    "SCHP_nativeOnKeyDown",
    "SCHP_nativeOnKeyUp",
    "GameRenderer_nativeInit",
    "GameRenderer_nativeRender",
    "GameRenderer_nativeResize",
    "GameRenderer_nativeDone",
    "GameGLSurfaceView_nativeOnTouch",
    "GameGLSurfaceView_nativePause",
    "GameGLSurfaceView_nativeResume",
    "GLMediaPlayer_nativeInit",
    "GLMediaPlayer_nativeGetTotalSounds",
    "GLMediaPlayer_nativeGetTotalSoundsOfSameInstance",
    "GLMediaPlayer_nativeSetStopOnMusic",
]

# Every method schp_jni.c answers (the engine looks these up on the jclass it
# was handed). They must all exist in the dex. 3.2.0 renamed LaunchGetGames to
# launchGetGames()V and replaced SetIGPLanguage with sendTrackingInfo()V (both
# are answered; only the methods the engine looks up are listed here);
# setProcessPositionEvents is a framework method (android/view/ViewRoot), never
# in the game's dex.
JAVA_METHODS = [
    "isSoundLoaded", "isSoundLoadedBig", "loadSound", "loadSoundBig", "playSound",
    "playSoundBig", "unloadSound", "unloadSoundBig", "pauseSound", "pauseSoundBig",
    "resumeSound", "resumeSoundBig", "stopSound", "stopSoundBig", "setVolume",
    "setVolumeBig", "getVolumeBig", "resetSound", "setPitch", "stopAllSounds",
    "updateSoundVolume", "resumeAllSoundBig", "pauseAllSoundBig", "stopAllPool",
    "stopAllBig", "stopAllSfx", "stopAllMusic", "stopAllVoice", "destroySoundPool",
    "releaseSoundPool", "initSoundPoolArray", "refreshSoundPool", "isMediaPlaying",
    "loadMovie", "isVideoCompleted", "resetVideo", "detectPhoneLang",
    "detectPhoneManufacturer", "Paused", "OpenGLive", "openBrowser",
    "sendAppToBackground", "Exit", "DebugLog", "GetCurrentTime",
    "sendTrackingInfo", "Pause", "isWifiEnabled", "isMotoPhone",
]


def dynsyms(path):
    """(name, defined, weak) for every entry of an ELF's dynamic symbol table."""
    sys.path.insert(0, HERE)
    import gen_needed  # noqa: E402
    out = []
    for name, shndx, weak in gen_needed.dynsyms(path):
        out.append((name, shndx != 0, weak))
    return out


def main(argv):
    quiet = "--quiet" in argv
    if not os.path.exists(SO) or not os.path.exists(DEX):
        print("check_port: work/apk320 not extracted; nothing to check", file=sys.stderr)
        return 0

    syms = {n for n, defined, _ in dynsyms(SO) if defined}
    missing = [n for n in ENGINE_NATIVES if (PFX + n) not in syms]
    for n in ENGINE_NATIVES:
        if (PFX + n) not in syms:
            print("check_port: libschp.so does not export %s%s" % (PFX, n), file=sys.stderr)

    dex = open(DEX, "rb").read()
    jmiss = [m for m in JAVA_METHODS if m.encode("ascii") not in dex]
    for m in jmiss:
        print("check_port: classes.dex has no method named %s" % m, file=sys.stderr)

    if not quiet:
        print("check_port: %d/%d engine natives, %d/%d Java methods"
              % (len(ENGINE_NATIVES) - len(missing), len(ENGINE_NATIVES),
                 len(JAVA_METHODS) - len(jmiss), len(JAVA_METHODS)))
    return 1 if (missing or jmiss) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
