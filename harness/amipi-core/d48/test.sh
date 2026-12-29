#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail
timeout 8 qemu-system-aarch64 -M virt,gic-version=2 -cpu cortex-a76 -m 1024 -display none -nodefaults \
  -serial stdio -nic none -semihosting-config enable=on,target=native -kernel virt-core.elf \
  -device loader,file=virt.bin,addr=0x50000000,force-raw=on | tee probe.log
grep -q 'PASS D42 IRQ RFI MMIO DMA ICBI BAT TLBIE' probe.log
