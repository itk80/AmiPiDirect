#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
cd "$(dirname "$0")/.."
img=${MESA_IMG:-amipidirect-mesa:26.3.3}
if [ "${1:-}" = build-image ]; then exec docker build -t "$img" - < scripts/mesa/Dockerfile; fi
src=${MESA_SRC:-$PWD/sources}
test -f "$src/mesa-26.3.3.tar.xz" || { echo "Provide mesa-26.3.3.tar.xz under MESA_SRC" >&2; exit 1; }
mkdir -p build/mesa
docker run --rm --network none -e JOBS="${JOBS:-5}" -v "$src/mesa-26.3.3.tar.xz:/src/mesa-26.3.3.tar.xz:ro" -v "$PWD/Drivers/GL:/gl:ro" -v "$PWD/scripts/mesa:/tools:ro" -v "$PWD/build/mesa:/o" "$img" sh /tools/inside.sh
