#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Build the two BCM2711 card profiles without a console peer. Optional
# read-only loader test uses the same 128 MiB / 4 GiB image layout.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/cm4
out=$(mktemp -d "$PWD/build/cm4/run.XXXXXX")
echo "CM4 output: $out"
args=(-v "$PWD/VERSION:/src/VERSION:ro" --rm --network none -u "$(id -u):$(id -g)" -e HOME=/tmp)
for tree in Hardware PPC harness scripts; do
    args+=(-v "$PWD/$tree:/src/$tree:ro")
done
for input in build/inputs/firmware_ps32.bin.gz build/inputs/bcm2711-rpi-cm4.dtb build/mesa/gl.tar; do
    [ -s "$input" ] || { echo "Missing $input" >&2; exit 1; }
done
peer=0
if [[ -n ${CM4_TRACE_PEER:-} ]]; then
    [[ ${RTG_STATS:-0} == 1 ]] || { echo "CM4 trace requires RTG_STATS=1" >&2; exit 2; }
    peer=$(python3 -c 'import ipaddress,sys
a=ipaddress.IPv4Address(sys.argv[1])
if not a.is_private or a.is_loopback or a.is_unspecified or a.is_reserved: sys.exit("Use a private LAN address")
print(hex(int(a)))' "$CM4_TRACE_PEER")
fi
args+=(-v "$PWD/build/inputs/firmware_ps32.bin.gz:/src/build/inputs/firmware_ps32.bin.gz:ro"
       -v "$PWD/build/inputs/bcm2711-rpi-cm4.dtb:/cm4.dtb:ro"
       -v "$PWD/build/mesa/gl.tar:/mesa.tar:ro" -e CM4_PS32=1 -e CM4_PEER="$peer")
cmd='bash /src/harness/amipi-core/c2/guest.sh'
if [[ -n ${CARD:-} ]]; then
    [[ "$CARD" = /* && -f "$CARD" && ! -L "$CARD" ]] || { echo "Use an absolute regular image file" >&2; exit 1; }
    args+=(-v "$CARD:/card.img:ro")
    cmd+=' && bash /src/harness/amipi-core/c2/guest-test.sh'
fi
for profile in sd cow; do
    mkdir "$out/$profile"
    opts=(-e DIRECT_W4="${DIRECT_W4:-1}" -e CM4_MESA=/mesa.tar)
    if [[ $profile == sd && ${CM4_NVBOOT:-0} == 1 ]]; then opts+=(-e CM4_NVBOOT=1); fi
    if [[ $profile == sd && ${CM4_NVBOOT:-0} != 1 && ${CM4_NVME:-1} == 1 ]]; then opts+=(-e CM4_NVME=1); fi
    if [[ $profile == cow ]]; then opts=(-e CM4_COW=1); fi
    opts+=(-e CM4_Z12="${CM4_Z12:-0}" -e PPC_UNROLL="${PPC_UNROLL:-1}")
    opts+=(-e CM4_WIFI="${CM4_WIFI:-0}" -e WIFI_DIAG="${WIFI_DIAG:-0}" -e DIRECT_WIFI="${DIRECT_WIFI:-1}" -e CM4_HVS="${CM4_HVS:-1}" -e CM4_E9_AB="${CM4_E9_AB:-0}" -e CM4_E78="${CM4_E78:-0}" -e RTG_STATS="${RTG_STATS:-0}")
    docker run "${args[@]}" "${opts[@]}" -v "$out/$profile:/out" "${IMG:-amipidirect-toolbox:1}" bash -ec "$cmd"
done
