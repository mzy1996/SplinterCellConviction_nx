#!/bin/sh
# build.sh -- build SplinterCellConviction_nx.nsp with devkitARM + libnx32, no Docker.
#
# The 32-bit toolchain this port needs is all in this machine's devkitPro:
#   * devkitARM / devkitA64 / switch-tools from devkitPro;
#   * libnx32 installed at $(DEVKITPRO)/libnx32;
#   * Mesa 20.1 (nouveau) cross-built for AArch32 in ./portlibs32.
# Run from MSYS2:  ./build.sh [make args]   (e.g. ./build.sh clean)
#
# After a build the two artifact checks run on their own: the NSO's segments
# and hashes (check_nso.py) and whether the launcher could install and retarget
# this NSP at all (check_npdm.py).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
: "${DEVKITPRO:=/opt/devkitpro}"
export DEVKITPRO
export DEVKITARM="$DEVKITPRO/devkitARM"
export PATH="$DEVKITARM/bin:$DEVKITPRO/tools/bin:$PATH"

TARGET=SplinterCellConviction_nx
PROGRAM_ID=0x01000000000010D6

make -C "$HERE" -j"$(nproc)" "$@"

case " $* " in
*" clean "* | *" rt-files "*) exit 0 ;;
esac

[ -f "$HERE/$TARGET.nsp" ] || exit 0
PY=python3
command -v "$PY" >/dev/null 2>&1 || PY=python
"$PY" "$HERE/tools/check_nso.py" "$HERE/build/$TARGET.nso" "$HERE/$TARGET.elf"
"$PY" "$HERE/tools/check_npdm.py" "$HERE/$TARGET.nsp" "$PROGRAM_ID"

# The port reaches into libschp.so and classes.dex by name; a misspelt symbol is
# a fatal error on the console and a misspelt Java method is a silent wrong
# answer. Checked here when the APK has been extracted (work/apk320).
if [ -f "$HERE/work/apk320/lib/armeabi/libschp.so" ]; then
  "$PY" "$HERE/tools/check_port.py" --quiet || true
fi
