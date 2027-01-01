# SPDX-License-Identifier: MPL-2.0
"""Sign a fixed Direct ABI v4 catalog with an external Ed25519 key."""
import argparse
import os
from doclist import DOCS
import hashlib
import json
from pathlib import Path
import re
import runpy
import struct
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[2]
FILES=('PiMon','PiNet','GLLib','SoftComposite','minigl.library','AmiPiPlay','puae',
       'AmiPiHDD','PiRamTest','PiBench','GuestBench','amigentd',*DOCS,'Sequence')
GROUPS={name:(name,name+'.readme') for name in
        ('PiMon','PiNet','AmiPiHDD','PiRamTest','PiBench','GuestBench','amigentd')}
GROUPS.update(Graphics=('GLLib','minigl.library','Graphics.readme'),
              SoftComposite=('SoftComposite',),
              AmiPiPlay=('AmiPiPlay','puae','AmiPiPlay.readme','PUAE.readme'),AmiPiDocs=DOCS)
MAGIC=b'ADU4PPC4'
LIMIT=32<<20
DER=bytes.fromhex('302a300506032b6570032100')

def passin():
    # OpenSSL reads the secret from a local file, never from argv.
    source=os.environ.get('DIRECT_SIGN_PASS_FILE')
    return ['-passin','file:'+source] if source else []

def public(key):
    der=subprocess.check_output(['openssl','pkey',*passin(),'-in',key,'-pubout','-outform','DER'])
    if len(der)!=len(DER)+32 or not der.startswith(DER):
        raise ValueError('Expected Ed25519 private key')
    return der[len(DER):]

def sign(data,key):
    public(key)
    with tempfile.TemporaryDirectory() as tmp:
        src=Path(tmp)/'message'
        src.write_bytes(data)
        return subprocess.check_output(['openssl','pkeyutl',*passin(),'-sign','-rawin','-inkey',key,'-in',src])

def package(payload,tools,extras,version,sequence,key,component=None):
    selected=GROUPS[component] if component else FILES
    if not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+(?:-[a-z]+\.[0-9]+)?',version) or len(version)>23:
        raise ValueError('Bad version')
    if not 1<=sequence<=0xffffffff:
        raise ValueError('Bad monotonic release number')
    pins=json.loads((payload/'payload.json').read_text())
    approved=runpy.run_path(str(ROOT/"scripts/shared-kit.py"))["release_pins"]()
    for name in FILES[:7]:
        if name in selected and approved[name]!=pins[name]:
            raise ValueError("Unreviewed "+name)
    docs=ROOT/'tools/mkcard'
    docpins=json.loads((docs/'docpins.json').read_text())
    extra=json.loads((ROOT/'tools/migrate/extras.json').read_text())
    hdd=(ROOT/'release/direct-hdd.sha256').read_text().split()[0]
    header=struct.pack('>8s24s',MAGIC,version.encode())
    body=bytearray()
    for name in FILES:
        if name=='Sequence':
            data=struct.pack('>I',sequence)
        elif name not in selected:
            header+=bytes(36)
            continue
        else:
            folder,pin=((docs/'AmiPiDocs',docpins[name]) if name in DOCS else
                        (tools,hdd) if name=='AmiPiHDD' else
                        (extras,extra[name]) if name in extra else (payload,pins[name]))
            path=folder/name
            if path.is_symlink() or not path.is_file() or not 0<path.stat().st_size<=LIMIT:
                raise ValueError(name)
            data=path.read_bytes()
            if hashlib.sha256(data).hexdigest()!=pin:
                raise ValueError('Unexpected '+name)
        header+=struct.pack('>I32s',len(data),hashlib.sha256(data).digest())
        body.extend(data)
    if len(header)+64+len(body)>LIMIT:
        raise ValueError('Oversized update')
    return header+sign(header,key)+body

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('payload','tools','extras','key','out'):
        parser.add_argument('--'+name,required=True,type=Path)
    parser.add_argument('--sequence',required=True,type=int)
    which=parser.add_mutually_exclusive_group()
    which.add_argument('--component',choices=GROUPS)
    which.add_argument('--all-packages',action='store_true')
    args=parser.parse_args()
    version=(ROOT/'VERSION').read_text().strip()
    for part in ([None,*GROUPS] if args.all_packages else [args.component]):
        data=package(args.payload,args.tools,args.extras,version,args.sequence,args.key,part)
        out=args.out/('DirectUpdate-v4'+('-'+part if part else '')+'.bin')
        with out.open('xb') as f:
            f.write(data)
        print(hashlib.sha256(data).hexdigest(),out.name)
