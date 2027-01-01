#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
g=powerpc-linux-gnu-gcc-15
lib=$($g -print-libgcc-file-name)
r=/drivers/RTG
d=/drivers/GL
cc() {
 "$g" -std=gnu11 -O2 -Wall -mcpu=603e -msdata=none -ffreestanding -fno-builtin -fno-pic -fno-pie \
 -fno-tree-loop-distribute-patterns -fno-stack-protector -fno-asynchronous-unwind-tables \
 -D__amigaos4__ -D__AMIGAOS4__ -DAPICALL= -U__linux__ -I/p96 -I/hw -I"$r" -I"$d" -I/out \
 -isystem /sdk/u/base/Include/include_h -isystem /sdk/u/newlib-53.87/newlib/include -c "$@"
}
link() { powerpc-linux-gnu-ld -m elf32ppc -static --emit-relocs "$@" "$lib"; }
test_ppc() {
 powerpc-linux-gnu-ld -m elf32ppc -static --section-start=.mock_port=0x00f70100 -e test_start "$@" "$lib" -o test
 timeout 6 qemu-ppc ./test
}
cc -DSD_EXPLICIT_SELF /drivers/microSD/os4_device.c -o sd.o
link -T /h/sd/os4.ld sd.o -o amigappc-sd.device
cc -DSD_EXPLICIT_SELF -DUSB_AUTOMOUNT=1 -I/usb /drivers/USB/os4_device.c -o usb-device.o
link -T /h/sd/os4.ld usb-device.o -o amigappc-usb.device
# Direct routes Ethernet through APWF at 0xf70200. APET overlaps USB.
cc -DWIFI_EXPLICIT_SELF -I/pinet /drivers/WiFi/os4_wifi.c -o wifi-dev.o
link -T /h/sd/os4.ld wifi-dev.o -o amigappc-net.device
cc /h/amipi-core/c2/nvcheck.c -o nvcheck.o
link -T /h/sd/os4.ld nvcheck.o -o DirectNV
cp /h/amipi-core/c2/n6-ro/NVData NVData
powerpc-linux-gnu-objcopy --globalize-symbol=init wifi-dev.o net-test.o
powerpc-linux-gnu-objcopy --redefine-sym _start=probe_nv nvcheck.o nv-test.o
cc /h/amipi-core/c2/card-ports-test.c -o ports-test.o
test_ppc --section-start=.mock_sd=0x00f70000 ports-test.o net-test.o nv-test.o
echo "PASS QEMU PPC APWF init and DirectNV"
cc "$r/softcomp.c" -o soft.o
link -T "$r/os4.ld" soft.o -o SoftComposite
cc -DAMIPI_DIRECT_SCAN "$r/card.c" -o card.o
link -T "$r/os4.ld" card.o -o AmigaPPCRTG.card
powerpc-linux-gnu-objcopy --globalize-symbol=init --globalize-symbol=find_card --globalize-symbol=init_card card.o mock.o
cc /h/rtg/card-init.c -o card-test.o
test_ppc card-test.o mock.o
cc -D_start=open_usb /h/amipi-core/d31/probe.c -o usb.o
cc -D_start=install_composite "$r/composite.c" -o comp.o
cc /h/amipi-core/d33/init.c -o init.o
link -T /h/sd/os4.ld init.o usb.o comp.o -o DirectInit
cc /h/amipi-core/d33/test.c -o init-test.o
test_ppc init-test.o init.o
echo "PASS QEMU PPC RTG and DirectInit"
cc "$r/3D/driver/enc.c" -o enc.o
cc "$r/3D/driver/driver.c" -o driver.o
link -T "$r/os4.ld" driver.o enc.o -o W3D_AmigaPPC.library
python3 -B "$d/gen.py" "$d/calls.def" /out
python3 -B "$d/os4/gen_minigl.py" /sdk/minigl-2.24/local/common/include/interfaces/minigl.h "$d/os4/minigl.c" /out/minigl_gen.h "$d/client.h" calls_client.h
objects=
for f in libtess/dict libtess/geom libtess/mesh libtess/normal libtess/priorityq libtess/render libtess/sweep libtess/tess libtess/tessmono libtess-os4/os4; do
 o="tess-${f#*/}.o"
 cc -w -I"$d/os4/libtess-os4" -I"$d/os4/libtess" "$d/os4/$f.c" -o "$o"
 objects="$objects $o"
done
cc -Wno-unused-function "$d/os4/minigl.c" -o minigl.o
link -T "$r/os4.ld" minigl.o $objects -o minigl.library
cc "$d/test/os4/gllib.c" -o gllib.o
link -T /h/sd/os4.ld gllib.o -o GLLib
for f in SoftComposite amigappc-sd.device amigappc-usb.device amigappc-net.device DirectNV AmigaPPCRTG.card DirectInit W3D_AmigaPPC.library minigl.library GLLib; do
 test -z "$(powerpc-linux-gnu-nm -u "$f")"
 sha256sum "$f"
done
