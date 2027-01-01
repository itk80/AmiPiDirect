#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Direct archive. The D42 filename is retained for compatibility.
# d42.sum records the SHA-256 of each member's instructions and relocations:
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
diff "$here/d42.sum" ../code.sum
echo "PASS 9 Direct members match the EC4 instruction and relocation records"
aarch64-linux-gnu-nm -g "$lib" > ../ppc.symbols
if grep -E 'Emu68| (globals|dt_find_node|dt_get_property_value_u32)$' ../ppc.symbols; then
    echo "FAIL legacy CPU dependency"
    exit 1
fi
grep -q ' B direct_jit_base$' ../ppc.symbols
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

gcc -std=c11 -O2 -Wall -Werror -pthread -I"$here/include" "$here/lock_test.c" -o ../lock_test
../lock_test
echo "PASS Direct lock: 4 threads, 100000 increments"
