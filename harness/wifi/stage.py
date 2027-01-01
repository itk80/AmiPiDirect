#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Make private Direct initramfs files. No ROM, credentials or automatic downloads."""
import argparse
import hashlib
from pathlib import Path
import struct

def pack(files):
    blob=bytearray(b'AP603WF1'+struct.pack('<II',3,0))
    for name in ('cyfmac43455-sdio.bin','cyfmac43455-sdio.clm_blob','brcmfmac43455-sdio.txt'):
        data=(files/name).read_bytes()
        if not data or len(data)>(65536 if name.endswith('.txt') else 1048576):
            raise ValueError(name)
        blob+=bytes(-len(blob)%4096)+struct.pack('<32sII32s',name.encode(),len(data),0,hashlib.sha256(data).digest())
        blob+=bytes(-len(blob)%4096)+data
    blob+=bytes(-len(blob)%4096)
    if len(blob)>1048576:
        raise ValueError('Radio payload exceeds 1 MiB')
    return blob

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('files','mesa','out'):
        parser.add_argument('--'+key,type=Path,required=True)
    args=parser.parse_args()
    radio=pack(args.files)
    mesa=args.mesa.read_bytes()
    if not 0<len(mesa)<=28*1024*1024:
        raise ValueError('Invalid Mesa archive length')
    args.out.mkdir(mode=0o700)
    for name,data in [('wifi5.bin',radio),('wifi4.bin',mesa.ljust(28*1024*1024,b'\0')+radio)]:
        (args.out/name).write_bytes(data)
        print(hashlib.sha256(data).hexdigest(),name)
