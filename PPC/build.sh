#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build/ppc/libdirect_ppc.a from this directory alone, in the toolbox, and its code against D42 (check.sh).
# Run on the Mac: sh PPC/build.sh [-DPPC_COUNTERS=ON] [-DPPC_MAX_BLOCKS=16384]   (those two leave the comparison out)
set -eu
cd "$(dirname "$0")/.."
exec scripts/toolbox.sh sh -ec "cmake -S /work/PPC -B /work/build/ppc -G Ninja -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc -DPPC_COUNTERS=OFF -DPPC_MAX_BLOCKS=65536 $* >/work/build/ppc.cmake.log
cmake --build /work/build/ppc
ctest --test-dir /work/build/ppc --output-on-failure"
