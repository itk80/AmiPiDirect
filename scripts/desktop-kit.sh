#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Offline packaging. Use an R2 payload, pinned boot cache and fresh directory.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${1:?payload folder}" "${2:?boot cache}" "${3:?output directory}"
mkdir "$3"
out=$(cd "$3" && pwd)
src=$out/src
mkdir "$src"
python3 -B - "$1" "$2" "$src" <<'PY'
import sys,json,shutil,runpy,hashlib,os
from pathlib import Path
sys.path.insert(0,'tools/mkcard')
import firmware_fetch, mkcard
base,boot,dst=map(Path,sys.argv[1:])
pins=runpy.run_path('scripts/shared-kit.py')['release_pins']()
if json.loads((base/'payload.json').read_text())!=pins:
    raise ValueError('Unexpected payload manifest')
mkcard.verify(base)
keyfile=os.environ.get('DIRECT_UPDATE_PUBLIC')
sequence=int(os.environ.get('DIRECT_UPDATE_SEQUENCE','0'))
key=Path(keyfile).read_bytes() if keyfile else mkcard.PUBLISHER_KEY
if not keyfile and not sequence:
    sequence=mkcard.PUBLISHER_SEQUENCE
if key!=mkcard.PUBLISHER_KEY or sequence!=mkcard.PUBLISHER_SEQUENCE:
    raise ValueError('Desktop trust settings differ from the reviewed image baseline')
if key is not None and (len(key)!=32 or not any(key) or not 1<=sequence<=0xffffffff):
    raise ValueError('Expected raw Ed25519 public key and positive release sequence')
if key is None and (sequence or os.environ.get('DIRECT_SIGNED_RELEASE')=='1'):
    raise ValueError('Missing trusted DirectUpdate public key')
(dst/'kit_pins.py').write_text('PINS = '+repr(pins)+'\nUPDATE_KEY = '+repr(key)+
                               '\nUPDATE_SEQUENCE = '+str(sequence)+'\n')
for name in ('backup','direct','recovery'):
    shutil.copyfile(Path('tools/migrate')/(name+'.py'),dst/(name+'.py'))
(dst/'payload').mkdir()
for name in pins:
    data=(base/name).read_bytes()
    if hashlib.sha256(data).hexdigest()!=pins[name]:
        raise ValueError(name)
    (dst/'payload'/name).write_bytes(data)
(dst/'payload/payload.json').write_text(json.dumps(pins,sort_keys=True))
(dst/'AmiPiDocs').mkdir()
for name,data in mkcard.docs():
    (dst/'AmiPiDocs'/name).write_bytes(data)
(dst/'firmware').mkdir()
for name,data in firmware_fetch.collect(boot,offline=True).items():
    (dst/'firmware'/name).write_bytes(data)
for name in Path('release/manifest.txt').read_text().splitlines():
    if name.startswith('tools/mkcard/') and name.endswith(('.py','.json')):
        shutil.copyfile(name,dst/Path(name).name)
PY
cat > "$src/freeze.py" <<'PY'
import sys
import PyInstaller.__main__
win=sys.platform=='win32'
opts=['--noupx','--windowed','--name','AmiPi-Direct','--distpath','../out','--workpath','../work','--specpath','../work']
opts+=['--onefile'] if win else ['--osx-bundle-identifier','org.amipidirect.imagebuilder']
for data in ('payload','firmware','firmware-pins.json','docpins.json','AmiPiDocs'):
    opts+=['--add-data','../src/'+data+':'+('.' if data.endswith('.json') else data)]
for lib in ('amitools','fs','pyfatfs'):
    opts+=['--collect-submodules',lib]
PyInstaller.__main__.run(opts+['card.py'])
PY
case "${4:-mac}" in
win)
 docker run --rm --platform linux/amd64 --network none -v "$out:/job" -w /job/src \
   "${WINE_IMAGE:-amipidirect-pywine:r6}" bash -o pipefail -c 'wine python freeze.py 2>&1 | cat'
 test -s "$out/out/AmiPi-Direct.exe";;
mac)
 cd "$src"
 "${PYTHON:-python3}" freeze.py
 codesign --verify --deep --strict ../out/AmiPi-Direct.app
 hdiutil create -quiet -volname 'AmiPi Direct' -srcfolder ../out/AmiPi-Direct.app -format UDZO ../AmiPi-Direct.dmg;;
*) exit 2;;
esac
