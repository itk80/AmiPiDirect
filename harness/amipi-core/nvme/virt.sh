#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
echo 'ENTRY(_start)
SECTIONS { . = 0x40080000; .text : { *(.text.boot) *(.text*) } .rodata : { *(.rodata*) } . = ALIGN(65536); .bss : { *(.bss*) } .dma : { *(.dma) } }' >"$tmp/t.ld"
aarch64-linux-gnu-gcc -O2 -Wall -Werror -mgeneral-regs-only -ffreestanding -static -nostdlib -Wl,--build-id=none -T "$tmp/t.ld" virt.c -o "$tmp/t.elf"
for sz in 512 4096;do
python3 - "$tmp" "$sz" <<'PY'
import sys,zlib,pathlib
root=pathlib.Path(sys.argv[1])
size=int(sys.argv[2])
count=(512<<30)//size
with (root/'disk').open('wb') as f,(root/'pattern').open('w') as log:
    f.truncate(count*size)
    for i in [0,1,2048,count//2,count-1]:
        f.seek(i*size)
        b=i.to_bytes(8,'little')*(size//8)
        f.write(b)
        print(f'N1 LBA {i:08X}\nCRC {zlib.crc32(b):08X}',file=log)
PY
timeout 4 qemu-system-aarch64 -M virt,highmem=off -cpu cortex-a72 -m 128M -nodefaults -display none -serial stdio -semihosting -kernel "$tmp/t.elf" -drive file="$tmp/disk",format=raw,if=none,id=drive0,snapshot=on -device nvme,drive=drive0,serial=TEST,addr=1,logical_block_size=$sz,physical_block_size=$sz >"$tmp/out" || { cat "$tmp/out"; exit 1; }
cat "$tmp/out"
grep -q "N2 LOCK OK" "$tmp/out"
grep -q "N2 WRITE FLUSH READ OK" "$tmp/out"
grep -q 'N1 PASS' "$tmp/out"
grep -E '^(N1 LBA|CRC)' "$tmp/out" | diff -u "$tmp/pattern" -
done
aarch64-linux-gnu-gcc -DN3 -DN3_CLONE -O2 -Wall -Werror -mgeneral-regs-only -ffreestanding -static -nostdlib -Wl,--build-id=none -T "$tmp/t.ld" virt.c -o "$tmp/t.elf"
truncate -s 0 "$tmp/disk"
truncate -s 512G "$tmp/disk"
timeout 5 qemu-system-aarch64 -M virt,highmem=off -cpu cortex-a72 -m 128M -nodefaults -display none -serial stdio -semihosting -kernel "$tmp/t.elf" -drive file="$tmp/disk",format=raw,if=none,id=drive0,snapshot=on -device nvme,drive=drive0,serial=TEST,addr=1 >"$tmp/out" || { tail -18 "$tmp/out"; exit 1; }
cat "$tmp/out"
grep -q 'N3 PASS' "$tmp/out"

aarch64-linux-gnu-gcc -DN3 -DN5 -DN6 -DN7 -O2 -Wall -Werror -mgeneral-regs-only -ffreestanding -static -nostdlib -Wl,--build-id=none -T "$tmp/t.ld" virt.c -o "$tmp/t.elf"
truncate -s 0 "$tmp/disk"
truncate -s 512G "$tmp/disk"
timeout 5 qemu-system-aarch64 -M virt,highmem=off -cpu cortex-a72 -m 128M -nodefaults -display none -serial stdio -semihosting -kernel "$tmp/t.elf" -drive file="$tmp/disk",format=raw,if=none,id=drive0,snapshot=on -device nvme,drive=drive0,serial=TEST,addr=1 >"$tmp/out" || { tail -18 "$tmp/out"; exit 1; }
cat "$tmp/out"
grep -q 'N5 RANGE FLUSH READBACK OK' "$tmp/out"
grep -q 'N7 PRP PASS' "$tmp/out"

aarch64-linux-gnu-gcc -DN3 -DN5 -DN6 -DN7 -DN8 -O2 -Wall -Werror -mgeneral-regs-only -ffreestanding -static -nostdlib -Wl,--build-id=none -T "$tmp/t.ld" virt.c -o "$tmp/t.elf"
truncate -s 0 "$tmp/disk"
truncate -s 512G "$tmp/disk"
timeout 5 qemu-system-aarch64 -M virt,highmem=off -cpu cortex-a72 -m 128M -nodefaults -display none -serial stdio -semihosting -kernel "$tmp/t.elf" -drive file="$tmp/disk",format=raw,if=none,id=drive0,snapshot=on -device nvme,drive=drive0,serial=TEST,addr=1 >"$tmp/out" || { tail -18 "$tmp/out"; exit 1; }
cat "$tmp/out"
grep -q 'N5 RANGE FLUSH READBACK OK' "$tmp/out"
grep -q 'N7 PRP PASS' "$tmp/out"
grep -q 'N8 FUA PASS' "$tmp/out"
grep -q 'N8 STALE CQ REJECTED' "$tmp/out"

# Two independent QEMU processes. Only this disposable, private file is writable.
python3 - "$tmp/card" <<'PY'
import struct,sys
m = bytearray(512)
m[432:440] = b'ADNVME01'
for pos,kind,first,count in ((446,12,2048,126*2048),(462,118,262144,8388608)):
    m[pos+4]=kind
    struct.pack_into('<II',m,pos+8,first,count)
m[510:]=bytes([85,170])
with open(sys.argv[1],'xb') as f:
    f.write(m)
    f.truncate(512*(262144+8388608))
PY
for boot in FIRST_BOOT SECOND_BOOT; do
    aarch64-linux-gnu-gcc -DN3 -DN5 -DN7 -DN8 -DDIRECT_CARD -mstrict-align -D"$boot" -O2 -Wall -Werror -mgeneral-regs-only -ffreestanding -static -nostdlib -Wl,--build-id=none -T "$tmp/t.ld" virt.c -o "$tmp/t.elf"
    timeout 5 qemu-system-aarch64 -M virt,highmem=off -cpu cortex-a72 -m 128M -nodefaults -display none -serial stdio -semihosting -kernel "$tmp/t.elf" -drive file="$tmp/card",format=raw,if=none,id=drive0 -device nvme,drive=drive0,serial=TEST,addr=1 >"$tmp/out" || { tail -18 "$tmp/out"; exit 1; }
    cat "$tmp/out"
    grep -q 'N3 PASS' "$tmp/out"
done
grep -q 'DIRECT NVME REBOOT PASS' "$tmp/out"
