#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The members of libdirect_ppc.a against the objects in the D42 image d42d979c57.gz, the one that ran on the CM5:
# the same instructions and relocations. d42.sum has, for each object, the SHA-256 of what
# `objdump -d -r --no-show-raw-insn` prints after its file header.
#   sh PPC/check.sh <libdirect_ppc.a>           compare
#   sh PPC/check.sh <libdirect_ppc.a> print     only print the sums of this library
set -eu
export LC_ALL=C
lib=$(realpath "$1"); here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$lib.members"; cd "$lib.members"
aarch64-linux-gnu-ar x "$lib"
for o in *.o; do
    printf '%s  %s\n' "$(aarch64-linux-gnu-objdump -d -r --no-show-raw-insn "$o" | tail -n +4 | sha256sum | cut -d' ' -f1)" "$o"
done > ../code.sum
[ "${2:-}" = print ] && exec cat ../code.sum
# support.c.o is no longer the Emu68 file of D42: it is tested below. engine.c.o and translate.c.o are those of the
# floating-point work of 2026-12-29 (STATUS.md); d42.sum has their sums of that day, the other six are still D42's.
grep -v ' support.c.o$' ../code.sum > ../code8.sum
grep -v ' support.c.o$' "$here/d42.sum" | diff ../code8.sum -
echo "PASS $(wc -l < ../code8.sum) members have the code on record: 6 of D42 d42d979c57, engine.c.o and translate.c.o of 2026-12-29"
# Translated code keeps guest registers in d8-d15 and d19-d26 across the platform's handlers. A C function gives
# d8-d15 back by the rules of the ABI; v19-v26 it must not touch at all (-ffixed-v19 to -ffixed-v26).
used=$(aarch64-linux-gnu-objdump -d --no-show-raw-insn *.o | cut -f3 | sed 's,//.*,,;s,<.*,,' |
       grep -Ec '(^|[ ,{[])[vqdshb](19|2[0-6])([] ,.}]|$)' || true)
[ "$used" = 0 ] || { echo "FAIL $used instructions use v19-v26"; exit 1; }
echo "PASS no member uses v19-v26"
want="arm_dcache_invalidate arm_flush_cache arm_icache_invalidate bzero memcpy memset strlen tlsf"
have=$(aarch64-linux-gnu-nm -g --defined-only support.c.o | awk '{print $3}' | sort | xargs)
[ "$have" = "$want" ] || { echo "FAIL support.c.o exports: $have"; exit 1; }
# No relocation in its code but bzero's jump to memset: a copy loop turned into a call of itself would show here.
rel=$(aarch64-linux-gnu-objdump -d -r support.c.o | grep R_AARCH64_ | grep -vc 'JUMP26.*memset' || true)
[ "$rel" = 0 ] || { echo "FAIL support.c.o: $rel unexpected relocations"; exit 1; }
gcc -w -O3 -ffreestanding -DRASPI -I"$here/include" "$here/src/support.c" "$here/support_test.c" -o ../support_test
../support_test || { echo "FAIL support_test rc $?"; exit 1; }
echo "PASS support.c.o: 8 exports, no call of itself, support_test"
