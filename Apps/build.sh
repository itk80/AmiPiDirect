#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Runs in the toolbox container (scripts/apps.sh): host tests of the Direct programs, then their AmigaOS 4 builds.
set -eu
t=$(mktemp -d)
host() { o=$1; shift; gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined "$@" -o "$t/$o"; "$t/$o"; }
host pimon -DPIMON_TEST /apps/PiMon/pimon.c
host pinet -I/apps/PiNet /apps/PiNet/test.c
host directupdate /apps/DirectUpdate/test.c
g=powerpc-linux-gnu-gcc-15
app() {
 "$g" -std=gnu11 -O2 -Wall -Werror -mcpu=603e -msdata=none -ffreestanding -fno-builtin -fno-pic -fno-pie \
 -fno-tree-loop-distribute-patterns -fno-stack-protector -fno-asynchronous-unwind-tables \
 -D__amigaos4__ -D__AMIGAOS4__ -DAPICALL= -U__linux__ -isystem /sdk/u/base/Include/netinclude \
 -isystem /sdk/u/base/Include/include_h -isystem /sdk/u/newlib-53.87/newlib/include -I"$t" -c "$2" -o "$t/$1.o"
 powerpc-linux-gnu-ld -m elf32ppc -static --emit-relocs -T /h/sd/os4.ld "$t/$1.o" ${3:-} "$("$g" -print-libgcc-file-name)" -o "$1"
 test -z "$(powerpc-linux-gnu-nm -u "$1")"
 grep -a -q "\$VER: $1 [0-9]" "$1"
}
sh /apps/AmiPiHDD/build.sh
app PiMon /apps/PiMon/pimon.c
app PiNet /apps/PiNet/pinet.c
python3 /apps/DirectUpdate/catalog.py /payload.json >"$t/catalog.h"
"$g" -O2 -mcpu=603e -msdata=none -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-tree-loop-distribute-patterns -c /hash.c -o "$t/hash.o"
app DirectUpdate /apps/DirectUpdate/update.c "$t/hash.o"
cp /apps/Install-AmiPiTools /apps/README.txt .
set --
if [ "${DIRECT_W4:-0}" = 1 ]; then
  cp /play/AmiPiPlay .
  cp /apps/AmiPiPlay/README.txt AmiPiPlay.txt
  set -- AmiPiPlay AmiPiPlay.txt AmiPiPlay.info
fi
if [ "${DIRECT_W4:-0}" = 1 ]; then python3 /direct_icons.py --play
else python3 /direct_icons.py
fi
cp /apps/UpdateStatus .
sha256sum "$@" PiMon.info PiNet.info UpdateStatus UpdateStatus.info AmiPiHDD DirectUpdate Install-AmiPiTools PiMon PiNet README.txt | tee SHA256SUMS
