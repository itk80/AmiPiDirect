#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# A fresh offline build. Only publish the path after every check succeeds.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/cm5
out=$(mktemp -d "$PWD/build/cm5/run.XXXXXX")
unset D12_IMAGE PPC_SRC
echo "CM5 build directory: $out"
D48=1 PLATFORM_OUT="$out" scripts/platform.sh
cd "$out/d48"
if command -v sha256sum >/dev/null; then sha256sum -c SHA256SUMS
else shasum -a 256 -c SHA256SUMS
fi
printf 'Verified CM5 image: %s/d48/AmiPiDirect.gz\n' "$out"
