#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Arguments: extracted Maker FAT, d2711.img, direct.gz. All writes in memory.
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
${CC:-cc} -Wall -Werror -O2 ${CFLAGS:-} Apps/DirectUpdate/fat-test.c Hardware/loader/hash.c -o "$out/check"
${RUNNER:-} "$out/check" "$1" 4 "$2"
${RUNNER:-} "$out/check" "$1" 5 "$3"
