# SPDX-License-Identifier: MPL-2.0
"""Offline single-partition Raspberry Pi tryboot. No mounted or raw media."""
import argparse
import json
from pathlib import Path
from pyfatfs.PyFatFS import PyFatFS
import update
import direct as d
from direct import require
from recovery import check_offline

# CM modules inherit their Pi family's kernel. Do not silently update a
# second model: a transition must authorize the entire affected family.
FAMILIES = {
    '4': ('d2711.img', 'd2711.img', 'trial4.img', ('pi4','cm4')),
    '5': ('direct.gz', 'AmiPiDirect.gz', 'trial5.gz', ('pi5','cm5')),
}


def alternate(config, model):
    active, _, trial, _ = FAMILIES[model[-1]]
    lines = config.splitlines(keepends=True)
    old = ('kernel='+active+'\n').encode()
    require(lines.count(old)==(1 if model[-1]=='4' else 2), 'Unexpected kernel selection')
    return b''.join(('kernel='+trial+'\n').encode() if line==old else line for line in lines)


def describe(path):
    d.inspect(path)
    with PyFatFS(str(path),offset=d.m.BOOT_START*512,read_only=True) as fat:
        return {name:d.sha(fat.readbytes(name)) for name in fat.listdir('/')}


def change_boot(src,out,payload,cache,manifest,signature,key,model,action,confirmed=None):
    check_offline(src)
    record=update.verified(manifest,signature,key,model)
    active, target, trial, models=FAMILIES[model[-1]]
    require(set(models)<=set(record['models']), 'Authorize both models of this SoC')
    require(action in ('stage','accept','cancel'),'Unknown operation')
    require(action=='accept' or confirmed is None,'Confirmation is only for acceptance')
    base=record['base']
    pin=record['files'][target]
    require(pin!=base[active],'Identical firmware')
    if action=='accept':
        require(confirmed==pin,'Confirm the trial SHA-256 after a successful desktop boot')
    def change(path,tmp):
        require(json.loads((payload/'payload.json').read_text())==record['files'],
                'Payload does not match signed manifest')
        d.m.verify(payload)
        require(update.installed(path)==record['installed'],'Installed software changed')
        ref=tmp/'reference'
        ref.mkdir()
        d.m.boot_tree(payload,ref,d.firmware_fetch.collect(cache,offline=True),'sd')
        expected={p.name:d.digest(p) for p in ref.iterdir()}
        require(set(base)==set(expected),'Only standard SD/eMMC boot files supported')
        require(base['config.txt']==expected['config.txt'],'Custom boot config')
        require(base['mesa4.tar']==expected['mesa4.tar'],'Mesa change requires full update')
        for name in ('wifi4.bin', 'wifi5.bin', 'CYPRESS-COPYRIGHT.txt'):
            require(base.get(name)==expected.get(name),'Radio change requires full update')
        data=(ref/active).read_bytes()
        require(d.sha(data)==pin,'Bad firmware digest')
        alt=alternate((ref/'config.txt').read_bytes(),model)
        staged={**base,trial:pin,'tryboot.txt':d.sha(alt)}
        require(describe(path)==(base if action=='stage' else staged),'Unexpected FAT contents')
        # Rebuild from the approved original files on an isolated FAT.
        # Avoid truncating existing cluster chains in-place.
        fatfile=tmp/'partition.fat'
        with PyFatFS(str(path),offset=d.m.BOOT_START*512,read_only=True) as fat:
            for name in expected:
                (ref/name).write_bytes(fat.readbytes(name))
        result=base
        if action=='stage':
            (ref/trial).write_bytes(data)
            (ref/'tryboot.txt').write_bytes(alt)
            result=staged
        elif action=='accept':
            (ref/active).write_bytes(data)
            result={**base,active:pin}
        d.m.fat_image(fatfile,ref)
        with PyFatFS(str(fatfile),read_only=True) as fat:
            require({n:d.sha(fat.readbytes(n)) for n in fat.listdir('/')}==result,'FAT mismatch')
        # d.transaction also checks MBR, whole FAT readback and all non-DH0 ranges.
        return {},fatfile
    return d.transaction(src,out,change)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('action',choices=['stage','accept','cancel'])
    for k in ('src','out','payload','cache','manifest','signature','key'):
        p.add_argument(k,type=Path)
    p.add_argument('model',choices=update.MODELS)
    p.add_argument('--confirmed',help='exact candidate firmware SHA-256, only after test boot')
    print(change_boot(**vars(p.parse_args())))
