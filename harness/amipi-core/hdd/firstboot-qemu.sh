#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Run only under an isolated toolbox. A private regular file is created from
# the read-only input. Never pass a path to a block device.
set -eu
test -f /seed.img && test ! -L /seed.img && test ! -e /out/card.img
aarch64-linux-gnu-gcc -O2 -Wall -Werror -static /src/harness/amipi-core/hdd/firstboot-test.c -o /tmp/fb
cp --sparse=always /seed.img /out/card.img
truncate -s 30517M /out/card.img
cd /out
# System 2046 MiB + 2 MiB metadata. Cut mid-bitmap, restart and verify
# that a subsequent boot issues no writes. Never modify the source image.
test "$(qemu-aarch64 /tmp/fb card.img 12 2 4194304 1)" = "0 12"
readout=$(qemu-aarch64 /tmp/fb card.img 0 0 4194304 1)
echo "recovery: $readout"
test "${readout% *}" = 62236672
test "$(qemu-aarch64 /tmp/fb card.img 0 0 4194304 1)" = "62236672 0"
echo "PASS interrupted first boot and clean reboot"
