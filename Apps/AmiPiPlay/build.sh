#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# AmiPiPlay: the logic's test on this machine, the archive tool for the QEMU rig, then the AmigaOS 4 program.
#   OS4SDK=<absolute SDK path> sh Apps/AmiPiPlay/build.sh      (from the tree's root; results in build/play)
# The platform's W4 headers (abi.h, client.h) are taken from W4, by default harness/whdload/w4 of this tree or,
# while that branch is not merged, of the worktree next to it.
set -eu
cd "$(dirname "$0")/../.."
w4=${W4:-harness/whdload/w4}; [ -f "$w4/client.h" ] || w4=../AmiPiDirect-w4/harness/whdload/w4
w4=$(cd "$w4" && pwd); [ -f "$w4/client.h" ] || { echo "no W4 headers" >&2; exit 1; }
mkdir -p build/play
docker run --rm --network none -u "$(id -u):$(id -g)" -v "${OS4SDK:?absolute SDK path}:/sdk:ro" -v "$PWD/Apps:/apps:ro" \
 -v "$PWD/harness:/h:ro" -v "$PWD/Hardware/include:/inc:ro" -v "$w4:/w4:ro" -v "$PWD/build/play:/out" -w /out "${IMG:-pistormppc-toolbox:1}" sh -ec '
t=$(mktemp -d)
gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -I/w4 /apps/AmiPiPlay/test.c -o $t/test
mkdir $t/d && tar=$($t/test $t/d)
python3 -I -c "
import sys, tarfile
names = [(m.name, m.type) for m in tarfile.open(sys.argv[1])]
assert names[:4] == [(\"init\", b\"0\"), (\"lrbench.args\", b\"0\"), (\"dev\", b\"5\"), (\"dev/play\", b\"3\")], names
assert (\"games/Game_AGA.lha\", b\"0\") in names and (\"psys/WHDSaves\", b\"5\") in names and len(names) == 11, names" "$tar"
echo "logic: PASS"
gcc -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-unused-function /apps/AmiPiPlay/mkplay.c -o mkplay
g=powerpc-linux-gnu-gcc-15
$g -std=gnu11 -O2 -Wall -Werror -Wno-unused-function -mcpu=603e -msdata=none -ffreestanding -fno-builtin -fno-pic -fno-pie \
 -fno-tree-loop-distribute-patterns -fno-stack-protector -fno-asynchronous-unwind-tables \
 -D__amigaos4__ -D__AMIGAOS4__ -DAPICALL= -U__linux__ -isystem /sdk/u/base/Include/netinclude \
 -isystem /sdk/u/base/Include/include_h -isystem /sdk/u/newlib-53.87/newlib/include -I/inc -I/w4 -c /apps/AmiPiPlay/amipiplay.c -o $t/amipiplay.o
powerpc-linux-gnu-ld -m elf32ppc -static --emit-relocs -T /h/sd/os4.ld $t/amipiplay.o "$($g -print-libgcc-file-name)" -o AmiPiPlay
test -z "$(powerpc-linux-gnu-nm -u AmiPiPlay)"
grep -a -q "\$VER: AmiPiPlay [0-9]" AmiPiPlay
sha256sum AmiPiPlay; powerpc-linux-gnu-size AmiPiPlay | tail -1'
