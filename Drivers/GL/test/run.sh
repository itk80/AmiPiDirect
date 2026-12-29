#!/bin/sh
# MPL-2.0: https://mozilla.org/MPL/2.0/
# Builds the server and the ring test against a Mesa build and runs them on Mesa's stand-in for the GPU.
# Inside the Mesa container (build/mesa-spike/Dockerfile, Mesa installed under /b/inst):
#   sh /gl/test/run.sh <output folder>
# The two programs it leaves there run as they are on a Raspberry Pi 5 with the same Mesa libraries:
#   scene ./server /dev/shm/amipi603-gl-ring check
set -eu
S=$(cd "$(dirname "$0")/.." && pwd); O=$1; M=${MESA:-/b/inst}
mkdir -p "$O"
python3 "$S/gen.py" "$S/calls.def" "$O"
W="-O2 -Wall -Werror -Wno-unused-parameter"
gcc $W -o "$O/server" "$S/server.c" -I"$O" -I"$S" -I"$M/include" -L"$M/lib" -Wl,-rpath-link,"$M/lib" -lEGL -lgbm
gcc $W -o "$O/scene" "$S/test/scene.c" -I"$O" -I"$S" -I"$M/include"
LD_LIBRARY_PATH="$M/lib" LD_PRELOAD="$M/lib/libv3d_noop_drm_shim.so" V3D_GPU_ID=71 "$O/scene" "$O/server" /dev/shm/amipi603-gl-ring 2>&1 | grep -v '^submit\|Export failed'
