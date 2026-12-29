#!/bin/sh
# Run offline commands in the toolbox with read-only sources.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
IMG=${IMG:-amipidirect-toolbox:1}
NET=${NET:-none}
if [ "$1" = build-image ]; then
  exec docker build -t "$IMG" "$ROOT/harness/docker"
fi
mkdir -p "$ROOT/build"
exec docker run --rm ${SHM:+--shm-size=$SHM} ${PORTS:+-p $PORTS} --network "$NET" -u "$(id -u):$(id -g)" -e HOME=/tmp \
  -e GIT_CONFIG_COUNT=1 -e GIT_CONFIG_KEY_0=safe.directory -e GIT_CONFIG_VALUE_0='*' \
  -v "$ROOT/harness:/work/harness:ro" \
  -v "$ROOT/PPC:/work/PPC:ro" \
  -v "$ROOT/Hardware:/work/Hardware:ro" \
  -v "$ROOT/build:/work/build" \
  -v "$ROOT/Drivers:/work/drivers:ro" \
  -w /work "$IMG" "$@"
