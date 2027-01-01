#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Runs in the toolbox container: the host test of AmiPiHDD, then its AmigaOS 4 build into the current directory.
#   docker run --rm --network none -v "$OS4SDK:/sdk:ro" -v "$PWD/Apps:/apps:ro" -v "$PWD/harness:/h:ro" \
#     -v "$out:/out" -w /out amipidirect-toolbox:1 sh /apps/AmiPiHDD/build.sh
# The compiler options are those of Apps/build.sh.
set -eu
t=$(mktemp -d)
gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined /apps/AmiPiHDD/test.c -o "$t/test"
"$t/test"
gcc -std=gnu11 -O1 -g -Wall -Werror -Wno-unused-function -fsanitize=address,undefined /apps/AmiPiHDD/fuzz.c -o "$t/fuzz"
"$t/fuzz" 150 7
g=powerpc-linux-gnu-gcc-15
"$g" -std=gnu11 -O2 -Wall -Werror -mcpu=603e -msdata=none -ffreestanding -fno-builtin -fno-pic -fno-pie \
 -fno-tree-loop-distribute-patterns -fno-stack-protector -fno-asynchronous-unwind-tables \
 -D__amigaos4__ -D__AMIGAOS4__ -DAPICALL= -U__linux__ -isystem /sdk/u/base/Include/netinclude \
 -isystem /sdk/u/base/Include/include_h -isystem /sdk/u/newlib-53.87/newlib/include -c /apps/AmiPiHDD/amipihdd.c -o "$t/AmiPiHDD.o"
powerpc-linux-gnu-ld -m elf32ppc -static --emit-relocs -T /h/sd/os4.ld "$t/AmiPiHDD.o" "$("$g" -print-libgcc-file-name)" -o AmiPiHDD
test -z "$(powerpc-linux-gnu-nm -u AmiPiHDD)"
grep -a -q "\$VER: AmiPiHDD [0-9]" AmiPiHDD
sha256sum AmiPiHDD
