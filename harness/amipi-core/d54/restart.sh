#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
src=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
aarch64-linux-gnu-gcc -O2 -Wall -Werror -DDIRECT_CARD -DD56 -I"$src/../../direct-os4/jit" "$src/restart.c" -o test
for size in 4 10 32; do
    qemu-aarch64 ./test write "$size"
    qemu-aarch64 ./test read "$size"
    rm test.card
done
