#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build the two utilities in the toolbox container.
set -eu
t=$(mktemp -d)
host() { o=$1; shift; gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined "$@" -o "$t/$o"; "$t/$o"; }
host pimon -DPIMON_TEST /apps/PiMon/pimon.c
host pinet -I/apps/PiNet /apps/PiNet/test.c
g=powerpc-linux-gnu-gcc-15
app() {
 "$g" -std=gnu11 -O2 -Wall -Werror -mcpu=603e -msdata=none -ffreestanding -fno-builtin -fno-pic -fno-pie \
 -fno-tree-loop-distribute-patterns -fno-stack-protector -fno-asynchronous-unwind-tables \
 -D__amigaos4__ -D__AMIGAOS4__ -DAPICALL= -U__linux__ -isystem /sdk/u/base/Include/netinclude \
 -isystem /sdk/u/base/Include/include_h -isystem /sdk/u/newlib-53.87/newlib/include -c "$2" -o "$t/$1.o"
 powerpc-linux-gnu-ld -m elf32ppc -static --emit-relocs -T /h/sd/os4.ld "$t/$1.o" "$("$g" -print-libgcc-file-name)" -o "$1"
 test -z "$(powerpc-linux-gnu-nm -u "$1")"
 grep -a -q "\$VER: $1 [0-9]" "$1"
}
app PiMon /apps/PiMon/pimon.c
app PiNet /apps/PiNet/pinet.c
