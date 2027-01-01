#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail
cd "$(dirname "$0")/../.."
optional=(--network none)
if [[ -n ${RADIO_DIR:-} ]]; then
    [[ -d "$RADIO_DIR" && "$RADIO_DIR" == /* ]]
    optional+=(-v "$RADIO_DIR:/local-radio:ro")
fi
docker run "${optional[@]}" --rm -i -v "$PWD/Hardware/wifi:/w:ro" -v "$PWD/harness/wifi:/t:ro" -v "$PWD/harness/amipi-core:/c:ro" -v "$PWD/Hardware/wifi:/Hardware/wifi:ro" -w /tmp "${IMG:-pistormppc-toolbox:1}" bash -es <<'IN'
mkdir files
for name in cyfmac43455-sdio.bin cyfmac43455-sdio.clm_blob brcmfmac43455-sdio.txt; do
    printf 'key=1\n' >files/$name
done
src=files
if [[ -d /local-radio ]]; then src=/local-radio; fi
python3 -B /t/stage.py --files "$src" --mesa files/cyfmac43455-sdio.bin --out staged
cp staged/wifi5.bin mock.bin
tail -c +29360129 staged/wifi4.bin | cmp - mock.bin
sed '/^#ifdef CM4_RUN$/,$d' /c/d19/ports.inc >ethernet.inc
for cpu in cortex-a72 cortex-a76; do
    cc=(aarch64-linux-gnu-gcc -O2 -Wall -Werror -Wno-unused -ffreestanding -fno-builtin -mno-outline-atomics -mcpu=$cpu -mgeneral-regs-only -I/w -I/w/compat -I/w/upstream)
    if [[ $cpu == cortex-a76 ]]; then cc+=(-DCORE_2712); else cc+=(-DCORE_2711); fi
    "${cc[@]}" -c /w/{board,wifi,firmware_container,control,service}.c /w/upstream/{sdio,wifipi}.c
    "${cc[@]}" -static /t/reset-test.c sdio.o -o reset-test
    timeout 6 qemu-aarch64 -cpu "$cpu" ./reset-test
    aarch64-linux-gnu-ld -r *.o -o stack.tmp
    test -z "$(aarch64-linux-gnu-nm -u stack.tmp |grep -v ' U memset$')"
    aarch64-linux-gnu-size stack.tmp
    "${cc[@]}" -static /t/board-test.c *.o -o boards
    "${cc[@]}" -static /t/service-test.c service.o -o control
    "${cc[@]}" -static /t/image-test.c -o image
    timeout 6 qemu-aarch64 -cpu "$cpu" ./image
    for flags in '-DCM4_RUN -DEXPECT=1' '-DD22 -DEXPECT=5'; do
        "${cc[@]}" -static -I/c/d19 -I/tmp -DDIRECT_WIFI $flags /t/port-test.c -o port
        timeout 6 qemu-aarch64 -cpu "$cpu" ./port
    done
    timeout 6 qemu-aarch64 -cpu "$cpu" ./boards mock.bin
    timeout 6 qemu-aarch64 -cpu "$cpu" ./control
done
IN
