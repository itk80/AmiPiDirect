#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail
cd "$(dirname "$0")/../../.."
docker run --network none --rm -v "$PWD/Hardware:/src/Hardware:ro" -v "$PWD/harness:/src/harness:ro" -v "$PWD/PPC/include:/src/PPC/include:ro" -w /src "${IMG:-pistormppc-toolbox:1}" bash -ec '
u=Hardware/usb
t=harness/usb-host
d=harness/amipi-core/d31
cc="aarch64-linux-gnu-gcc -static -O2 -Wall -Werror -IHardware/include -I$u -DPPC_BOARD=1 -DPPC_USB=1 -DPI5_USB=1 -DPPC_USB_DWC2=1"
drivers="$u/usb_xhci.c $u/usb_dwc2.c"
$cc -DP2_RP1 $d/p2.c $d/storage.c $t/model.c $drivers -o /tmp/p2
timeout 8 qemu-aarch64 /tmp/p2
timeout 8 qemu-aarch64 /tmp/p2 second
$cc -DP2_MMIO -DP2_RP1 -DDIRECT_HID -DD31 $d/p2_mmio.c $d/storage.c $t/model.c $drivers -o /tmp/mmio
timeout 8 qemu-aarch64 /tmp/mmio
for test in hid hubs dwc2_tree; do
    $cc $t/$test.c $t/model.c $drivers $u/usb_storage.c -o /tmp/$test
    timeout 10 qemu-aarch64 /tmp/$test
done'
