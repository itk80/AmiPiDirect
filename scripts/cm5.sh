#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# A fresh offline build. Only publish the path after every check succeeds.
set -eu
cd "$(dirname "$0")/.."
# High-level builds are persistent. Explicit historical profiles retain their flags.
case ${DIRECT_STORAGE:-auto} in
  auto)
    if [ "${D54:-0}${N1:-0}${N2:-0}${N3:-0}${N4:-0}${N5:-0}" = 000000 ]; then
      DIRECT_STORAGE=sd
    else
      DIRECT_STORAGE=legacy
    fi ;;
esac
case "$DIRECT_STORAGE" in
  sd|emmc|sd-cow|emmc-cow|nvme|nvme-cow)
    for flag in D54 D56 D57 D58 N1 N2 N3 N3_RESUME N4 N5 N6 N7 N8; do
      eval "value=\${$flag:-0}"
      [ "$value" = 0 ] || { echo "Conflicting option: $flag" >&2; exit 2; }
    done
    export D52=1 DIRECT_CARD=1
    case "$DIRECT_STORAGE" in
      sd|emmc|nvme) export DIRECT_W4=${DIRECT_W4:-1} CM5_HVS=${CM5_HVS:-1} ;;
    esac
    case "$DIRECT_STORAGE" in
      sd|emmc) export DIRECT_WIFI=${DIRECT_WIFI:-1} D54=1 D56=1 D57=1 D58=1 ;;
      nvme) export N1=1 N5=1 N7=1 N8=1 ;;
      nvme-cow) export N1=1 N5=1 DIRECT_COW=1 ;;
      *) export DIRECT_COW=1 ;;
    esac ;;
  legacy) ;;
  *) echo "Invalid DIRECT_STORAGE" >&2; exit 2 ;;
esac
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
