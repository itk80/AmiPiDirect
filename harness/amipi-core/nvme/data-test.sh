#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
echo 'ENTRY(_start)
SECTIONS { . = 0x40080000; .text : { *(.text.boot) *(.text*) } .rodata : { *(.rodata*) } . = ALIGN(65536); .bss : { *(.bss*) } .dma : { *(.dma) } }' >"$tmp/t.ld"
aarch64-linux-gnu-gcc -DN3 -DDIRECT_CARD -DCM5_DATA -mstrict-align -O2 -Wall -Werror -mgeneral-regs-only -ffreestanding -static -nostdlib -Wl,--build-id=none -T "$tmp/t.ld" virt.c -o "$tmp/t.elf"
for valid in 0 1; do
python3 - "$tmp/disk" "$valid" <<'PY'
import sys,struct
base,start,end=262144,20971520,1953033*512
with open(sys.argv[1],'wb') as f:
    f.truncate(1000215216*512)
    f.seek(450);f.write(struct.pack('<B3xII',0x76,base,start))
    f.seek(510);f.write(b'\x55\xaa')
    f.seek(base*512);f.write(b'RDSK')
    f.seek((base+start)*512)
    f.write(struct.pack('>I28xQQII',0x53465302,start*512,end*512,end-start,511+int(sys.argv[2])))
PY
timeout 4 qemu-system-aarch64 -M virt,highmem=off -cpu cortex-a72 -m 128M -nodefaults -display none -serial stdio -semihosting -kernel "$tmp/t.elf" -drive file="$tmp/disk",format=raw,if=none,id=drive0 -device nvme,drive=drive0,serial=TEST,addr=1 >"$tmp/out" || { cat "$tmp/out"; exit 1; }
if [ "$valid" = 1 ]; then grep 'N3 PASS' "$tmp/out"; else grep 'N3 FAIL' "$tmp/out"; fi
python3 - "$tmp/disk" "$valid" <<'PY'
import sys
with open(sys.argv[1],'rb') as f:
    f.seek((262144+1953033*512-128)*512)
    assert f.read(65536)==(bytes((i*31+1)%256 for i in range(65536)) if int(sys.argv[2]) else bytes(65536))
    assert f.read(512)==bytes(512)
    f.seek(-512,2);assert f.read()==bytes(512)
PY
done
