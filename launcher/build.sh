#!/bin/sh
# launcher/build.sh -- the 64-bit NRO that installs the 32-bit program as an
# Atmosphère ExeFS override for its forwarder. Builds with devkitA64.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
: "${DEVKITPRO:=/opt/devkitpro}"
export DEVKITPRO
export DEVKITA64="$DEVKITPRO/devkitA64"
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:$PATH"
PAYLOAD=SplinterCellConviction_nx
PORT="$(cd "$HERE/.." && pwd)"
if [ "$1" != "clean" ]; then
  [ -f "$PORT/$PAYLOAD.nsp" ] && [ -f "$PORT/$PAYLOAD.build" ] || {
    echo "build the wrapper first (../build.sh)"
    exit 1
  }
fi
exec make -C "$HERE" -j"$(nproc)" A32="$PORT/runtime" "$@"
