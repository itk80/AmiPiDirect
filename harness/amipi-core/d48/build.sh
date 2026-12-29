#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail
c=/src/harness/amipi-core
d=$c/d42
h=/src/harness/direct-os4/jit
mkdir -p d48
cd d48
# Never leave a stale deployable image behind after a failed link.
rm -f AmiPiDirect.img AmiPiDirect.gz SHA256SUMS
be=(aarch64-linux-gnu-gcc -O2 -Wall -Werror -mbig-endian -ffreestanding -fno-stack-protector -fno-pic -mgeneral-regs-only -ffixed-x{12..29} -ffunction-sections -fdata-sections)
export D54=${3:-0}
storage=cow.c.o
if [[ $D54 == 1 ]]; then storage=persistent.c.o; fi
"${be[@]}" -DN5="${N5:-0}" -DD54="$D54" -DCM5 -DPPC_MAX_BLOCKS="$2" -c "$d/adapter.c" -o adapter.o
source "$c/d48/members.sh"
ppc_members "$1"
base=(entry.S.o host.c.o emmc.c.o usb_port.c.o user_host.c.o v3d71.c.o rtg3d_v3d.c.o v3d_job.c.o v3d_encode.c.o v3d_scene.c.o)
tail=(bridge.c.o loader.c.o attach.c.o hash.c.o "$storage")
extract_ordered ../libdirect_be.a board "${base[@]}" "${tail[@]}"
cpu+=(--wrap=tick --wrap=tlsf_init_with_memory)
link(){
  local name=$1
  shift
  aarch64-linux-gnu-ld -EB --gc-sections -T "$c/d48/direct.ld" -Map="$name.map" -o "$name.elf" "$@"
  aarch64-linux-gnu-objcopy -O binary "$name.elf" "$name.bin"
}
link direct "${base[@]/#/board/}" "${cpu[@]}" adapter.o "${tail[@]/#/board/}" \
  --wrap=usbPortAccess --wrap=StartupPPC --wrap=direct_emmc_{open,read,write}
aarch64-linux-gnu-nm -C direct.elf >symbols
aarch64-linux-gnu-gcc -DD18 -DD22 -c "$c/d15/worker.S" -o worker.o
aarch64-linux-gnu-ld -EL -T "$c/d14.ld" -Map=cm5.map -o cm5.elf --whole-archive ../libdirect_le.a --no-whole-archive worker.o
aarch64-linux-gnu-objcopy -O binary cm5.elf core.img
ls -l direct.bin core.img
# Independent synthetic PPC guest, never included in the CM5 firmware.
powerpc-linux-gnu-as -mppc "$d/probe.S" -o probe.o
powerpc-linux-gnu-ld -Ttext 0x4480db80 -o probe.elf probe.o
powerpc-linux-gnu-objcopy -O binary probe.elf probe.bin
xxd -i probe.bin >probe.h
sed -e 's/^    disk_init();/    (void)disk_init;/' -e '/^    InitPPC(); StartupPPC()/i\    memcpy(AT(0x4480db80),probe_bin,0x500);memcpy(AT(0x4bf00500),probe_bin+0x500,probe_bin_len-0x500);' \
    -e '/^void direct_poll.*{/a\    ctx[418]=ctx[420]=1;return;' \
    -e "/if(transactions++/r $d/probe.inc" "$h/host.c" >test.c
"${be[@]}" -I/src/Hardware/include -I"$h" -include probe.h -c test.c
"${be[@]}" -c "$h/entry.S"
"${be[@]}" -c "$d/adapter.c" -o virt-adapter.o
link virt entry.o test.o "${cpu[@]}" virt-adapter.o
# Original D42 virtual host without the synthetic probe or RTG.
"${be[@]}" -fomit-frame-pointer -I/src/Hardware/include -fno-function-sections -fno-data-sections -c "$h/host.c" -o ref-host.o
link reference entry.o ref-host.o "${cpu[@]}" virt-adapter.o
aarch64-linux-gnu-gcc -DDIRECT_JIT -DCORE_RAM_MB=1024 -ffreestanding -mgeneral-regs-only -fno-stack-protector \
  -nostdlib -static -s -O2 -Wall -Wextra -Werror -Wl,--build-id=none -Wa,-I.. -T "$c/virt.ld" \
  "$c"/{start.S,bus.c,virt.c,el1.c,bus_test.c,handoff.c} -o virt-core.elf
python3 -B "$c/d48/image.py"
sha256sum AmiPiDirect.img AmiPiDirect.gz core.img direct.bin direct.elf virt.bin virt-core.elf ../PPC/libdirect_ppc.a ../libdirect_{le,be}.a > SHA256SUMS
