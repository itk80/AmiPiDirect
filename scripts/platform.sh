#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Mount only sources and explicit build inputs. No network or guest access.
set -eu
cd "$(dirname "$0")/.."
img=${IMG:-amipidirect-toolbox:1}
if ! docker image inspect "$img" >/dev/null 2>&1; then
  echo 'Build the toolbox with scripts/toolbox.sh build-image or set IMG' >&2
  exit 1
fi
ps=${PS32_GZ:-$PWD/build/inputs/firmware_ps32_bcm2712.bin.gz}
[ -f "$ps" ] || { echo "Missing PS32_GZ (see docs/platform.md)" >&2; exit 1; }
out=${PLATFORM_OUT:-$PWD/build/platform}
mkdir -p "$out"
set -- -v "$PWD/VERSION:/src/VERSION:ro" -v "$ps:/inputs/ps32.gz:ro"
dtb=${DTB_2711:-$PWD/build/inputs/bcm2711-rpi-4-b.dtb}
if [ -f "$dtb" ]; then set -- "$@" -v "$dtb:/inputs/bcm2711.dtb:ro"; fi
cm4_dtb=${DTB_CM4:-$PWD/build/inputs/bcm2711-rpi-cm4.dtb}
if [ -f "$cm4_dtb" ]; then set -- "$@" -v "$cm4_dtb:/inputs/cm4.dtb:ro"; fi
if [ -f build/mesa/gl.tar ]; then set -- "$@" -v "$PWD/build/mesa/gl.tar:/inputs/mesa.tar:ro"; fi
if [ -n "${D12_IMAGE:-}" ]; then
  test -f "$D12_IMAGE" || exit 1
  set -- "$@" -v "$D12_IMAGE:/inputs/private.img:ro"
fi
if [ "${D48:-0}" = 1 ]; then
  ppc=${PPC_SRC:-$PWD/PPC}
  test -f "$ppc/CMakeLists.txt" && test -f build/mesa/gl.tar || {
    echo 'D48 requires PPC_SRC with CMakeLists.txt and build/mesa/gl.tar' >&2
    exit 1
  }
  set -- "$@" -v "$ppc:/src/PPC:ro"
else
  set -- "$@" -v "$PWD/PPC/include:/src/PPC/include:ro"
fi
case ${D54:-0} in 0|1) ;; *) echo "D54 must be 0 or 1" >&2; exit 1;; esac
exec docker run -e DIRECT_WIFI="${DIRECT_WIFI:-0}" -e DIRECT_W4="${DIRECT_W4:-0}" -e DIRECT_CARD="${DIRECT_CARD:-0}" -e DIRECT_COW="${DIRECT_COW:-0}" -e N6="${N6:-0}" -e N8="${N8:-0}" -e N7="${N7:-0}" -e N5="${N5:-0}" -e N3_RESUME="${N3_RESUME:-0}" -e N3="${N3:-0}" -e N4="${N4:-0}" -e N2="${N2:-0}" -e N1="${N1:-0}" -e D58="${D58:-0}" -e D57="${D57:-0}" -e D56="${D56:-0}" -e D54="${D54:-0}" -e D52="${D52:-0}" -e D48="${D48:-0}" --rm --network none -u "$(id -u):$(id -g)" -e HOME=/tmp \
  -e CM5_HVS="${CM5_HVS:-0}" -e DIRECT_PEER="${DIRECT_PEER:-192.0.2.1}" "$@" -v "$PWD/CMakeLists.txt:/src/CMakeLists.txt:ro" \
  -v "$PWD/harness:/src/harness:ro" -v "$PWD/Hardware:/src/Hardware:ro" \
  -v "$PWD/Drivers:/src/Drivers:ro" -v "$PWD/scripts:/src/scripts:ro" \
  -v "$out:/out" -w /src "$img" \
  sh -ec 'cmake -S /src -B /out -G Ninja -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc -DCMAKE_ASM_COMPILER=aarch64-linux-gnu-gcc -DDIRECT_WIFI="$DIRECT_WIFI" -DDIRECT_W4="$DIRECT_W4" -DDIRECT_CARD="$DIRECT_CARD" -DDIRECT_COW="$DIRECT_COW" -DD48="$D48" -DD52="$D52" -DD54="$D54" -DD56="$D56" -DD57="$D57" -DD58="$D58" -DN6="$N6" -DN8="$N8" -DN7="$N7" -DN5="$N5" -DN3_RESUME="$N3_RESUME" -DN3="$N3" -DN4="$N4" -DN2="$N2" -DN1="$N1" -DCM5_HVS="$CM5_HVS" -DDIRECT_PEER="$DIRECT_PEER"
    cmake --build /out --parallel 4
    ctest --test-dir /out --output-on-failure --timeout 12'
