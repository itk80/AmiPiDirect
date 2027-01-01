#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Compile and test only. Never installs guest files.
set -eu
cd "$(dirname "$0")/.."
sdk=${OS4SDK:-$PWD/private/os4sdk}
p96=${P96:-$PWD/sources/pistorm/platforms/amiga/rtg/rtg_driver_amiga}
for input in "$sdk/u/base/Include/include_h" "$sdk/u/newlib-53.87/newlib/include" "$sdk/minigl-2.24/local/common/include/interfaces/minigl.h" "$p96/boardinfo.h"; do
  [ -e "$input" ] || { echo "Missing external input $input" >&2; exit 1; }
done
out=${GUEST_OUT:-$PWD/build/guest}
mkdir -p "$out"
exec docker run --rm --network none -u "$(id -u):$(id -g)" -v "$sdk:/sdk:ro" -v "$p96:/p96:ro" \
  -v "$PWD/Apps/PiNet:/pinet:ro" -v "$PWD/Drivers:/drivers:ro" -v "$PWD/Hardware/include:/hw:ro" -v "$PWD/Hardware/usb:/usb:ro" -v "$PWD/harness:/h:ro" \
  -v "$PWD/scripts/guest-build.sh:/guest-build.sh:ro" -v "$out:/out" -w /out \
  "${IMG:-amipidirect-toolbox:1}" sh /guest-build.sh
