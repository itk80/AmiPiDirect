#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Run in the toolbox, /src read-only, empty /out. The firmware embeds no guest.
set -euo pipefail
c=/src/harness/amipi-core
h=/src/harness/direct-os4/jit
cd /out
if [[ ${CM4_Z12:-0} == 1 ]]; then export CFLAGS="${CFLAGS:-} -DPPC_A72_DCBZ_HINT=1"; fi
case ${PPC_UNROLL:-1} in
    1) ;;
    4) export CFLAGS="${CFLAGS:-} -DPPC_UNROLL=4" ;;
    split) export CFLAGS="${CFLAGS:-} -DPPC_UNROLL=4 -DPPC_SPLIT_TAIL=1" ;;
    *) echo "PPC_UNROLL must be 1, 4 or split" >&2; exit 1 ;;
esac
cmake -S /src/PPC -B ppc -G Ninja -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc
cmake --build ppc --parallel 5
source "$c/d48/members.sh"
ppc_members ppc/libdirect_ppc.a
common=(-mcpu=cortex-a72 -mno-outline-atomics -O2 -Wall -Werror -ffreestanding -fno-stack-protector -mgeneral-regs-only -ffunction-sections -fdata-sections -DCORE_2711 -DCORE_DISPLAY -DCM4_RUN -DCM4_PEER="${CM4_PEER:-0}" -DD10 -DD11 -DD12 -DD17 -DD18 -DD20=1584 -I/src/Hardware/include -I/src/Hardware/bcm2712 -I"$h")
if [[ ${RTG_STATS:-0} == 1 ]];then common+=(-DRTG_STATS); if [[ ${CM4_E78:-0} == 1 ]]; then common+=(-DCM4_E78); fi; fi
if [[ ${CM4_HVS:-1} == 1 ]];then common+=(-DCM4_HVS);fi
if [[ ${CM4_E9_AB:-0} == 1 ]];then common+=(-DCM4_E9_AB);fi
gl=()
if [[ -n ${CM4_MESA:-} ]];then
    [[ ${CM4_COW:-0} == 0 ]] || { echo "COW overlaps the Mesa archive" >&2; exit 2; }
    python3 /src/scripts/payload.py "$CM4_MESA" /out/mesa4.h 0.0.0.0
    if [[ ${DIRECT_W4:-0} == 1 ]]; then common+=(-DDIRECT_W4);fi
    profile=()
    if [[ ${CM4_MESA_PROFILE:-0} == 1 ]];then profile+=(-DCM4_MESA_PROFILE);fi
    common+=(-DCM4_MESA -I/out "${profile[@]}")
    gl=(user_host.o)
    aarch64-linux-gnu-gcc -mcpu=cortex-a72 -O3 -mno-outline-atomics -ffreestanding -mbig-endian -fno-pic -fno-pie -ffixed-x12 -ffixed-v{19..26} -ffunction-sections -fdata-sections -fno-stack-protector -DCORE_2711 -DCM4_MESA "${profile[@]}" -DPPC_BOARD=1 -DPPC_BRIDGE=1 -DPPC_SYSTEM_MODE=1 -DUSER_HOST_MB=78 -DUSER_BO_MB=56 -I/src/Hardware/include -I/src/Hardware/bcm2712 -c /src/Hardware/user_host.c
fi
d22=(); if [[ ${#gl[@]} != 0 ]];then d22=(-DD22);fi
if [[ ${CM4_NVBOOT:-0} == 1 ]];then
    [[ ${CM4_COW:-0} == 0 && ${CM4_NVME:-0} == 0 ]] || exit 2
    common+=(-DCM4_NVBOOT)
elif [[ ${CM4_COW:-0} == 0 ]];then common+=(-DCM4_DM);fi
if [[ ${CM4_NVME:-0} == 1 && ${CM4_COW:-0} == 0 ]];then common+=(-DCM4_NVME);fi
common+=(-DPI4_VL805 -DD31 -DPPC_USB=1 -DPPC_USB_READ_ONLY=1)
if [[ ${DIRECT_WIFI:-0} == 1 ]];then common+=(-DDIRECT_WIFI);fi
if [[ ${CM4_WIFI:-0} == 1 ]];then common+=(-DCM4_WIFI);fi
be=(aarch64-linux-gnu-gcc "${common[@]}" -DD15 "${d22[@]}" -DD21 -DD27 -DCM4_COMP -DCM4_V42 -mbig-endian -fno-pic -fno-pie -ffixed-x{12..29})
"${be[@]}" -DPPC_BOARD=1 -c /src/Hardware/usb/usb_port.c
"${be[@]}" -c "$h/entry.S" "$h/host.c" "$c/d42/adapter.c" "$c/c2/guest.c"
"${be[@]}" -DPPC_BOARD=1 -DPPC_V3D=1 -c /src/Hardware/boards/rtg3d_v3d.c /src/Hardware/raspi/{v3d42,v3d_encode,v3d_scene,v3d_job}.c
aarch64-linux-gnu-ld -EB --gc-sections -T "$c/d48/direct.ld" -Map=direct.map -o direct.elf entry.o host.o usb_port.o "${cpu[@]}" adapter.o guest.o rtg3d_v3d.o v3d42.o v3d_encode.o v3d_scene.o v3d_job.o "${gl[@]}" --wrap=tick --wrap=tlsf_init_with_memory
aarch64-linux-gnu-objcopy -O binary direct.elf direct.bin
version=$(cat /src/VERSION)
[[ $version =~ ^[0-9][0-9A-Za-z.+-]*$ ]] || exit 2
le=(aarch64-linux-gnu-gcc "-DBOOT_VERSION=\"$version\"" "${common[@]}" -mstrict-align -DCM5_BOOT -DD142 -DCM4_SD_PROBE -DPPC_BOARD=1 -DSD_HIGH_SPEED=0 -D_REGLOCK_H=1)
"${le[@]}" "${d22[@]}" -DD15 -c "$c/start.S" "$c/el1.c" "$c/d15/worker.c" "$c/d15/scanout.c"
"${le[@]}" -DD22 -c "$c/d15/worker.S" -o launch.o
audio=()
if [[ ${DIRECT_W4:-0} == 1 && -n ${CM4_MESA:-} ]]; then
    "${le[@]}" -DPPC_HDMI_AUDIO=1 -c /src/harness/whdload/w4/pcm4.c /src/Hardware/Audio/hdmi_audio_signal.c
    audio=(pcm4.o hdmi_audio_signal.o)
fi
rw=()
case ${CM4_COW:-0} in 0) rw=(-DCM4_RW);; 1) ;; *) exit 2;; esac
"${le[@]}" "${rw[@]}" -c "/src/Hardware/usb/usb_dwc2.c" "$c/c2/card.c" /src/Hardware/loader/hash.c
"${le[@]}" -c /src/Hardware/usb/{usb_pcie,usb_xhci}.c "$c/d31/storage.c"
radio=()
if [[ ${DIRECT_WIFI:-0} == 1 ]];then
 w=/src/Hardware/wifi
 "${le[@]}" -Wno-unused -I"$w" -I"$w/compat" -I"$w/upstream" -c "$w"/{board,wifi,firmware_container,control,service}.c "$w"/upstream/{sdio,wifipi}.c
 radio=(board.o wifi.o firmware_container.o control.o service.o sdio.o wifipi.o)
fi
for target in run model;do
 extra=("${rw[@]}"); card=card.o; fpga=()
 if [[ $target == run && ${DIRECT_WIFI:-0} == 1 && ${WIFI_DIAG:-0} == 1 ]];then extra+=(-DWIFI_DIAG);fi
 loader=()
 if [[ $target == run && ${CM4_NVBOOT:-0} == 1 ]];then loader=(-Ddirect_emmc_read=loader4_read);fi
 "${le[@]}" "${rw[@]}" "${loader[@]}" -c "$c/d34/loader.c"
 if [[ $target == run && ${CM4_PS32:-0} == 1 ]];then
    blob=/src/build/inputs/firmware_ps32.bin.gz
    echo "57e3a13bf452b57a7eddcbeb0685e5a6c21ec310d0ef466dc02c37d2a1d71222  $blob" | sha256sum -c -
    gzip -dc "$blob" >ps32.bin
    "${le[@]}" -c "$c/c2/fpga.S"
    extra+=(-DCM4_PS32); fpga=(fpga.o)
 fi
 if [[ $target == model ]];then extra=(-DCM4_MODEL); card=model.o; "${le[@]}" -c "$c/c2/model.c";fi
 "${le[@]}" "${extra[@]}" -c "$c/d14.S"
 "${le[@]}" "${extra[@]}" -c "$c/d14.c" -o d14c.o
 aarch64-linux-gnu-ld --gc-sections -T "$c/d14.ld" -Map=$target.map -o $target.elf d14.o start.o el1.o worker.o launch.o scanout.o "${audio[@]}" d14c.o usb_dwc2.o usb_pcie.o usb_xhci.o storage.o "${radio[@]}" "${fpga[@]}" "$card" loader.o hash.o
 aarch64-linux-gnu-objcopy -O binary $target.elf AmiPiDirect-2711-$target.img
 python3 "$c/hdd/fw-id.py" "AmiPiDirect-2711-$target.img"
done
python3 "$c/c2/isa.py" direct.elf run.elf
sha256sum direct.bin AmiPiDirect-2711-*.img
