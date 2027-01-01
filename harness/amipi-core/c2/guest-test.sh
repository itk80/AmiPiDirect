#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Inside an isolated toolbox. Mount only the owner's 0.4.1 SD image at
# /card.img read-only and the CM4 device tree at /cm4.dtb. No host network.
set -euo pipefail
test -f /card.img && test -f /cm4.dtb
cd /out
aarch64-linux-gnu-gcc -static -O2 -Wall -Werror -DD17 -DD20=1584 /src/harness/amipi-core/c2/guest-memory.c -o memory4
timeout 3 qemu-aarch64 ./memory4
aarch64-linux-gnu-gcc -static -O2 -Wall -Werror -DD22 -DD20=1584 /src/harness/amipi-core/d20/test.c -o glmap
timeout 3 qemu-aarch64 ./glmap
for case4 in d22/test c2/compose-test d32/test c2/write-test c2/io-test d15/test_input d19/test;do
  aarch64-linux-gnu-gcc -static -O2 -Wall -Werror "/src/harness/amipi-core/$case4.c" -o check4
  timeout 3 qemu-aarch64 ./check4
done
cp /cm4.dtb banks.dtb
fdtput -t x banks.dtb /memory@0 reg 0 0 3c000000 0 40000000 40000000
mesa=()
if [[ -n ${CM4_MESA:-} ]]; then
    test -f "$CM4_MESA"
    mesa=(-device "loader,file=$CM4_MESA,addr=0x02000000,force-raw=on")
fi
timeout 12 qemu-system-aarch64 "${mesa[@]}" -M raspi4b -m 2G -nic none -display none -serial stdio \
  -dtb /cm4.dtb -kernel AmiPiDirect-2711-model.img \
  -device loader,file=banks.dtb,addr=0x300000,force-raw=on \
  -semihosting-config enable=on,target=native >boot.log 2>qemu.log || test $? = 124
if [[ -n ${CM4_MESA:-} ]]; then
    grep -aF "${EXPECT_MESA:-MESA SHA OK}" boot.log
    if [[ ${EXPECT_MESA:-} == 'MESA ABSENT' ]]; then
        ! grep -aF 'MESA CPU3 ready' boot.log || exit 1
    else
        grep -aF 'MESA CPU3 ready' boot.log
        grep -aF 'MESA before PPC' boot.log
        ! grep -aF 'MESA CPU3 timeout' boot.log || exit 1
    fi
fi
for item in 'Kernel SHA OK'  'Modules  00000058' 'HEAPS OK' 'SPIN OK' 'IRQ TEST 00000002' \
   'PPC entry 000000004480db80' 'SD 0000000000000001 0000000000000000 0000000000000000';do
  grep -aF "$item" boot.log
done
python3 - <<'PY'
from pathlib import Path
lines=Path("boot.log").read_bytes().decode("latin1").splitlines()
assert not any("STOP" in row for row in lines)
if "MESA SHA OK" in lines:
    assert lines.index("MESA CPU3 ready") < lines.index("MESA before PPC") < next(
        i for i, row in enumerate(lines) if row.startswith("PPC entry "))
stats=[tuple(int(s,16) for s in row.split()[1:]) for row in lines if row.startswith("PC ") and len(row.split())==7]
assert any(dec and ext and reads for pc,io,dec,ext,reads,writes in stats), stats
# The original driver scans sectors 0,1. The RDB geometry query reads
# sector zero again. Require subsequent progress beyond the RDB in that case.
sd=[tuple(int(s,16) for s in row.split()[1:]) for row in lines
    if row.startswith("SD ") and len(row.split())==4 and row.split()[1].isdigit()]
assert sd[:2] in ([(1,0,0),(2,1,0)],[(1,0,0),(2,0,0)]),sd
if sd[1][1]==0:
    assert any(n>=512 and lba>=16 and not rc for n,lba,rc in sd),sd
    assert any(reads>=512 and not writes for pc,io,dec,ext,reads,writes in stats),stats
print("SD samples",sd)
print("last sample (pc unavailable, IO, DEC, external samples, reads, writes)",stats[-1])
PY
