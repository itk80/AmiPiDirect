#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Test and build the AmigaOS programs of Apps/ and pack them. Never installs guest files.
set -eu
cd "$(dirname "$0")/.."
sdk=${OS4SDK:-$PWD/private/os4sdk}
[ -d "$sdk/u/base/Include/netinclude" ] || { echo "Missing external input $sdk/u/base/Include/netinclude" >&2; exit 1; }
name=AmiPiDirect-Tools-$(cat VERSION)
set --
if [ "${DIRECT_W4:-1}" = 1 ]; then
  OS4SDK="$sdk" sh Apps/AmiPiPlay/build.sh
  name="$name-W4"
  set -- -v "$PWD/build/play:/play:ro" -e DIRECT_W4=1
fi
mkdir -p build/apps
stage=$(mktemp -d "$PWD/build/apps/run.XXXXXX")
mkdir "$stage/$name"
python3 -I - "$stage/catalog.json" <<'PYTHON'
import json, pathlib, runpy, sys
pins=runpy.run_path("scripts/shared-kit.py")["release_pins"]()
pins.update(json.loads(pathlib.Path("tools/mkcard/docpins.json").read_text()))
pins["PiMonCLI"]=pins["PiMon"]
pathlib.Path(sys.argv[1]).write_text(json.dumps(pins))
PYTHON
docker run "$@" --rm --network none -u "$(id -u):$(id -g)" -v "$sdk:/sdk:ro" -v "$PWD/Hardware/loader/hash.c:/hash.c:ro" -v "$stage/catalog.json:/payload.json:ro" -v "$PWD/tools/mkcard/direct_icons.py:/direct_icons.py:ro" -v "$PWD/Apps:/apps:ro" -v "$PWD/harness:/h:ro" \
  -v "$stage/$name:/out" -w /out "${IMG:-amipidirect-toolbox:1}" sh /apps/build.sh
# The same sources give the same archive: fixed order and time
python3 -I - "$stage/$name" <<'PY'
import hashlib, pathlib, sys, zipfile
d = pathlib.Path(sys.argv[1])
pin = pathlib.Path('release/directupdate.sha256').read_text('ascii')
if pin != hashlib.sha256((d/'DirectUpdate').read_bytes()).hexdigest()+'  DirectUpdate\n':
    raise SystemExit('DirectUpdate binary differs from the reviewed build. Check the payload catalog.')
with zipfile.ZipFile(f'{d}.zip', 'w', zipfile.ZIP_DEFLATED) as z:
    extra = ('AmiPiPlay', 'AmiPiPlay.txt', 'AmiPiPlay.info') if d.name.endswith('-W4') else ()
    for n in extra + ('PiMon.info', 'PiNet.info', 'UpdateStatus', 'UpdateStatus.info', 'AmiPiHDD', 'DirectUpdate', 'Install-AmiPiTools', 'PiMon', 'PiNet', 'README.txt', 'SHA256SUMS'):
        i = zipfile.ZipInfo(f'{d.name}/{n}', (2026, 1, 1, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; i.external_attr = 0o755 << 16
        z.writestr(i, (d / n).read_bytes())
PY
if [ -e "build/apps/$name" ]; then
  mv "build/apps/$name" "$stage/previous"
fi
mv "$stage/$name" "build/apps/$name"
mv "$stage/$name.zip" "build/apps/$name.zip"
echo "build/apps/$name.zip"
