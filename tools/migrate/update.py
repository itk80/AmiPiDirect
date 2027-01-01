# SPDX-License-Identifier: MPL-2.0
"""Offline update of a Direct image using an independently trusted public key."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile
from pyfatfs.PyFatFS import PyFatFS
import direct as d
from direct import require

MODELS=('pi4','cm4','pi5','cm5')
ABI='direct-os4-u3-1584-v1'


def inventory(src):
    d.inspect(src)
    with PyFatFS(str(src),offset=d.m.BOOT_START*512,read_only=True) as fs:
        config=fs.readbytes('config.txt')
        require(config.startswith(b'# AmiPi Direct') and b'kernel=direct.gz' in config.splitlines(),
                'Expected a persistent Direct image')
        return {name:d.sha(fs.readbytes(name)) for name in sorted(fs.listdir('/'))}


def installed(src):
    with d.system(src) as vol:
        return {key:d.sha(d.get(vol,path) or b'') for key,path in d.TARGETS.items()}


def descriptor(src,payload,version,models):
    d.m.verify(payload)
    return dict(product='AmiPiDirect',abi=ABI,storage='sd-emmc',models=list(models),
                version=version,base=inventory(src),installed=installed(src),
                files=json.loads((payload/'payload.json').read_text()))


def validate(record,model):
    require(record['product']=='AmiPiDirect' and record['abi']==ABI and
            record['storage']=='sd-emmc','Wrong product, storage or ABI')
    require(model in MODELS and model in record['models'] and
            set(record['models'])<=set(MODELS),'Unsupported model')
    require(set(record['files']) in [set(d.m.PAYLOAD+d.m.UNIVERSAL+extra) for extra in ((),d.m.PLAY,d.m.PLAY+d.m.UPDATE,d.m.PLAY+d.m.UPDATE+d.m.APP_FILES)],'Expected shared kit')
    require(record['version']==(d.ROOT/'VERSION').read_text().strip(),'Wrong build version')


def verified(manifest,signature,key,model):
    # Verify the exact bytes that are parsed. Never take the key from the bundle.
    with tempfile.TemporaryDirectory() as folder:
        copy=Path(folder)/'manifest'
        data=manifest.read_bytes()
        copy.write_bytes(data)
        subprocess.run(['openssl','pkeyutl','-verify','-pubin','-inkey',key,
                        '-rawin','-in',copy,'-sigfile',signature],check=True)
    record=json.loads(data)
    validate(record,model)
    return record


def update(src,out,payload,cache,manifest,signature,key,model):
    record=verified(manifest,signature,key,model)
    require(record.get('scope')!='firmware-trial','Use firmware_trial.py for a firmware release')
    def change(path,tmp):
        require(inventory(path)==record['base'],'Unrecognized or modified boot partition')
        require(installed(path)==record['installed'],'Installed drivers or tools differ from the signed base')
        local=tmp/'verified'
        local.mkdir()
        for name,pin in record['files'].items():
            data=(payload/name).read_bytes()
            require(d.sha(data)==pin,'Bad digest '+name)
            (local/name).write_bytes(data)
        (local/'payload.json').write_text(json.dumps(record['files']))
        fat=d.boot(local,cache,tmp)
        with d.system(path) as vol:
            edits=d.plan(vol,local,False)
        return edits,fat
    return d.transaction(src,out,change)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for field in ('src','out','payload','cache','manifest','signature','key'):
        parser.add_argument(field,type=Path)
    parser.add_argument('--model',choices=MODELS,required=True)
    print(update(**vars(parser.parse_args())))
