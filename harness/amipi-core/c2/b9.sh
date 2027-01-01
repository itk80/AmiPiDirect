#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# AArch64 userspace models. No device passthrough.
set -euo pipefail
cd "$(dirname "$0")/../../.."
docker run --rm --network none -v "$PWD/Hardware:/src/Hardware:ro" -v "$PWD/harness:/src/harness:ro" \
  -v "$PWD/PPC/include:/src/PPC/include:ro" -v "$PWD/build/inputs:/inputs:ro" -w /src "${IMG:-amipidirect-toolbox:1}" bash -ec '
u=Hardware/usb
t=harness/usb-host
cc="aarch64-linux-gnu-gcc -static -ffunction-sections -Wl,--gc-sections -std=gnu11 -O2 -Wall -Werror -DPPC_BOARD=1 -DPPC_USB=1 -IHardware/include -I$u"
$cc harness/amipi-core/c2/b9-board.c -o /tmp/select
timeout 3 qemu-aarch64 /tmp/select
$cc $t/pcie.c $u/usb_pcie.c -o /tmp/pci
timeout 10 qemu-aarch64 /tmp/pci
for name in hid test;do
    $cc $t/$name.c $t/model.c $u/usb_xhci.c $u/usb_storage.c -o /tmp/$name
    timeout 15 qemu-aarch64 /tmp/$name
done
$cc -DPPC_USB_READ_ONLY=1 harness/amipi-core/d31/test.c $u/usb_port.c -o /tmp/wire
timeout 5 qemu-aarch64 /tmp/wire
echo PASS USB port
'
