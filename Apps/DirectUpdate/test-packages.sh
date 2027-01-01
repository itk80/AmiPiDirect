#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Run from the repository root with reviewed inputs. Use only a disposable key.
set -eu
: "${1:?payload}" "${2:?tools}" "${3:?extras}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
openssl genpkey -algorithm ED25519 -out "$tmp/key"
openssl pkey -in "$tmp/key" -pubout -out "$tmp/pub"
python3 -B Apps/DirectUpdate/package.py --payload "$1" --tools "$2" --extras "$3" \
    --sequence 2 --all-packages --key "$tmp/key" --out "$tmp"
${CC:-cc} -O2 ${CPPFLAGS:-} ${LDFLAGS:-} Apps/DirectUpdate/package-test.c Hardware/loader/hash.c -lcrypto -o "$tmp/check"
"$tmp/check" "$tmp/DirectUpdate-v4.bin" "$tmp/pub"
for file in "$tmp"/DirectUpdate-v4-*.bin; do
    name=${file##*-}
    echo "${name%.bin} $(wc -c <"$file") bytes"
    "$tmp/check" "$file" "$tmp/pub" "${name%.bin}"
done
