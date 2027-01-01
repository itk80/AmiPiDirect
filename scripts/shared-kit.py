#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Stage R2 offline. Inputs are reviewed binaries, never a user's disk."""
from pathlib import Path
import argparse
import gzip
import hashlib
import json
import shutil
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PINS = {
    'd2711.img': 'f3e692de6b04c94179f770b499e08890131c1a14e51f7a8ea497d2439ef0c757',
    'c2711.img': '8898b21d7db9ddc3d7b26e0430077bf407a10f37492ae2e6285a2752cc64fbcb',
    'mesa4.tar': '8a398af346c82448d2ae2ae815dc50a853ef1ddb82017e1674a7ca9b22688f3e',
    'AmiPiDirect.gz': 'd5267bb2b4111c05cbb5a2d995ddf370f77523c49727191fa4ffdf7060435ff0',
}


PLAY = json.loads((ROOT/'release/play.json').read_text())
PLAY_FILES = {
    'puae': 'Emulator/puae.gz',
    'PUAE-source.tar.gz': 'Emulator/PUAE-source.tar.gz',
    'COPYING': 'Emulator/COPYING',
    'PUAE.txt': 'Emulator/README.md',
    'AmiPiPlay.txt': 'Apps/AmiPiPlay/README.txt',
}


def utilities():
    pins=json.loads((ROOT/'tools/migrate/extras.json').read_text())
    return {name:pin for name,pin in pins.items() if not name.endswith('.info')}


def release_pins():
    pins = json.loads((ROOT / 'release/payload.json').read_text())
    pins['mesa4.tar'] = PINS['mesa4.tar']
    if any(pins[k] != PLAY[k] for k in ('AmiPiDirect.gz', 'nvme.gz')):
        raise ValueError('Different active CM5 firmware manifests')
    pins.update(PLAY)
    pins.update(utilities())
    pins['amigentd-MIT.txt']='67f9c9e5b98f8b27af47bbed265a263e5be6ca30dfbfb376b84784cfc3a0d3ea'
    pins['AmiPiHDD']=(ROOT/'release/direct-hdd.sha256').read_text().split()[0]
    pins['DirectUpdate']=(ROOT/'release/directupdate.sha256').read_text().split()[0]
    pins.update(json.loads((ROOT/'release/update-ui.json').read_text()))
    return pins


def stage(base, run, cow, mesa, cm5, out, *, legacy=False, extras=None):
    if out.exists() or out.is_symlink():
        raise ValueError('Choose a new destination')
    pins = json.loads((ROOT / 'release/payload.json').read_text())
    if legacy:
        pins = json.loads((ROOT / 'release/rc1-payload.json').read_text())
    inputs = {k:base/k for k in pins}
    inputs.update({'d2711.img':run, 'c2711.img':cow, 'mesa4.tar':mesa, 'AmiPiDirect.gz':cm5})
    if legacy:
        pins.update(PINS)
    else:
        pins = release_pins()
        inputs.update({k: ROOT/v for k,v in PLAY_FILES.items()})
        inputs['AmiPiPlay'] = base/'AmiPiPlay'
        tools=ROOT/'build/apps'/('AmiPiDirect-Tools-'+(ROOT/'VERSION').read_text().strip()+'-W4')
        inputs.update({name:(extras or base)/name for name in utilities()})
        inputs['amigentd-MIT.txt']=ROOT/'tools/migrate/amigentd-MIT.txt'
        for name in ('AmiPiHDD','DirectUpdate','UpdateStatus','UpdateStatus.info'):
            inputs[name]=tools/name
        if set(inputs) != set(pins):
            raise ValueError('Unexpected Play package list')
    with tempfile.TemporaryDirectory(dir=out.parent) as temp:
        kit = Path(temp)/'mkcard'
        kit.mkdir()
        for name in (ROOT / 'release/manifest.txt').read_text().splitlines():
            if name.startswith('tools/mkcard/') and Path(name).parent.as_posix()=='tools/mkcard':
                shutil.copy(ROOT/name, kit/Path(name).name)
        for name,pin in json.loads((kit/'docpins.json').read_text()).items():
            if not name.endswith('.readme') or not name[:-7].isascii() or not name[:-7].isalnum():
                raise ValueError('Bad README name')
            src=ROOT/'tools/mkcard/AmiPiDocs'/name
            if src.is_symlink() or hashlib.sha256(src.read_bytes()).hexdigest()!=pin:
                raise ValueError(name)
            (kit/'AmiPiDocs').mkdir(exist_ok=True)
            shutil.copyfile(src,kit/'AmiPiDocs'/name)
        payload = kit/'payload'
        payload.mkdir()
        for name,path in inputs.items():
            if path.is_symlink() or not path.is_file() or Path(name).name!=name:
                raise ValueError('Invalid input '+name)
            data = path.read_bytes()
            if name == 'puae':
                data = gzip.decompress(data)
            if hashlib.sha256(data).hexdigest()!=pins[name]:
                raise ValueError('Unexpected SHA-256 for '+name)
            (payload/name).write_bytes(data)
        (payload/'payload.json').write_text(json.dumps(pins,indent=2,sort_keys=True)+'\n')
        kit.rename(out)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('base','run','cow','mesa','cm5','out'):
        parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--extras',type=Path,help='Reviewed diagnostic programs (defaults to base)')
    parser.add_argument('--legacy',action='store_true',help='Reproduce the pre-Play RC1 kit')
    stage(**vars(parser.parse_args()))
