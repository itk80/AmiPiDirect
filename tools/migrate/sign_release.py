# SPDX-License-Identifier: MPL-2.0
"""Offline release signing. Only the publisher needs a private key."""
import argparse
import json
from pathlib import Path
import runpy
import subprocess
import sys
import direct as d
import update
from firmware_trial import FAMILIES
from recovery import check_offline

sys.path.insert(0,str(d.ROOT/'Apps/DirectUpdate'))
import package


def publish(src,payload,key,model,out):
    check_offline(src)
    active,target,_,models=FAMILIES[model[-1]]
    version=(d.ROOT/'VERSION').read_text().strip()
    record=update.descriptor(src,payload,version,models)
    record['scope']='firmware-trial'
    update.validate(record,model)
    approved=runpy.run_path(str(d.ROOT/'scripts/shared-kit.py'))['release_pins']()
    d.require(record['files']==approved,'Not the reviewed shared kit')
    d.require(record['base'][active]!=approved[target],'Identical firmware')
    data=(json.dumps(record,sort_keys=True,separators=(',',':'))+'\n').encode()
    sig=package.sign(data,key)
    out.mkdir(mode=0o700)
    (out/'manifest.json').write_bytes(data)
    (out/'manifest.sig').write_bytes(sig)
    # Provision these independently on trusted media, never from a download.
    (out/'Trusted.pub').write_bytes(package.public(key))
    subprocess.run(['openssl','pkey',*package.passin(),'-in',key,'-pubout','-out',out/'public.pem'],check=True)
    update.verified(out/'manifest.json',out/'manifest.sig',out/'public.pem',model)
    print('Public key SHA-256',d.digest(out/'Trusted.pub'))


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('src','payload','key','out'):
        p.add_argument(name,type=Path)
    p.add_argument('model',choices=update.MODELS)
    publish(**vars(p.parse_args()))
