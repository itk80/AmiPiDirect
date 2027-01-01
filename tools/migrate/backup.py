# SPDX-License-Identifier: MPL-2.0
"""R7a. Validate and duplicate an offline SD/eMMC image into a new directory."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import struct

# M1 geometry checks from AmiPiDirect integration, tools/migrate/migrate.py.
def require(ok, reason):
    if not ok:
        raise ValueError(reason)

def geometry(f):
    size = os.fstat(f.fileno()).st_size
    require(size % 512 == 0, 'non-sector length')
    def block(n):
        f.seek(n*512)
        data = f.read(512)
        require(len(data) == 512, 'short sector')
        return data

    m = block(0)
    require(m[510:] == b'\x55\xaa', 'MBR signature')
    parts = []
    for pos in range(450, 514, 16):
        kind, first, count = struct.unpack_from('<B3xII', m, pos)
        if not (kind or first or count):
            continue
        require(kind in (6, 11, 12, 14, 118), 'unsupported MBR partition')
        require(first and count and first+count <= min(size//512, 2**32), 'MBR range')
        require(all(first+count <= a or a+b <= first for _, a, b in parts), 'MBR overlap')
        parts.append((kind, first, count))
    drives = [(a,b) for k,a,b in parts if k==118]
    require(len(drives)==1, 'expected one 0x76')
    start, length = drives[0]
    require(length >= 4096, 'slice too small')
    def read(i, magic):
        require(i < length, 'RDB pointer')
        data = block(start+i)
        require(data[:4] == magic, 'RDB type')
        w = struct.unpack('>128I', data)
        require(49 <= w[1] <= 128 and sum(w[:w[1]]) % 2**32 == 0, 'RDB checksum')
        return data,w
    idx = next((i for i in range(16) if block(start+i)[:4]==b'RDSK'), None)
    require(idx is not None, 'missing RDSK')
    _,r = read(idx,b'RDSK')
    require(r[4]==512 and r[34] and r[34]<=r[35] and
            r[35]<r[16] and r[16]*r[17]*r[18]<=length, 'RDB geometry')
    i = r[7]
    volumes = {}
    seen = {idx}
    while i != 0xffffffff:
        require(i not in seen and len(volumes)<32 and i<r[34]*r[17]*r[18], 'PART chain')
        seen.add(i)
        data,w = read(i,b'PART')
        name = data[37:37+data[36]].decode('ascii').upper()
        require(re.fullmatch('[A-Z0-9._-]{1,31}',name) and name not in volumes,'PART name')
        e = w[32:]
        cyl = e[3]*e[5]
        require(e[0]>=16 and e[1]==128 and e[4]==1 and cyl and cyl==r[17]*r[18]
                and r[34]<=e[9]<=e[10]<=r[35], 'PART geometry')
        lo,hi = cyl*e[9],cyl*(e[10]+1)
        require(all(hi<=v['first'] or lo>=v['end'] for v in volumes.values()), 'PART overlap')
        volumes[name] = dict(first=lo,end=hi,dostype=hex(e[16]))
        i = w[4]
    require('DH0' in volumes and volumes['DH0']['dostype']=='0x444f5307','need DH0 DOS7')
    return dict(base=start,sectors=length,volumes=volumes)


def regular(path):
    require(stat.S_ISREG(path.lstat().st_mode), 'Expected a regular offline image file')
    f = path.open('rb')
    if not stat.S_ISREG(os.fstat(f.fileno()).st_mode):
        f.close()
        raise ValueError('Not a regular file')
    return f


def copy_image(source, target, medium, expected=None):
    require(medium in ('sd','emmc'), 'Unsupported medium')
    with regular(source) as src:
        initial = os.fstat(src.fileno())
        layout = geometry(src)
        src.seek(432)
        require(src.read(8)!=b'ADNVME01','NVMe migration unsupported')
        require(shutil.disk_usage(target.parent).free >= initial.st_size, 'Not enough free space')
        src.seek(0)
        digest = hashlib.sha256()
        with target.open('xb') as dst:
            try:
                zeros = bytes(256 << 10)
                while data := src.read(len(zeros)):
                    digest.update(data)
                    if data == zeros:
                        dst.seek(len(data),os.SEEK_CUR)
                    else:
                        dst.write(data)
                dst.truncate(dst.tell())
                dst.flush()
                os.fsync(dst.fileno())
                final = os.fstat(src.fileno())
                require((initial.st_size,initial.st_mtime_ns)==(final.st_size,final.st_mtime_ns),
                        'Source changed during copy')
                record = dict(format=1,medium=medium,size=initial.st_size,
                              sha256=digest.hexdigest(),geometry=layout)
                if expected is not None:
                    require(record==expected,'Backup differs from manifest')
                with regular(target) as check:
                    require(hashlib.file_digest(check,'sha256').hexdigest()==record['sha256'],
                            'Readback mismatch')
                return record
            except BaseException:
                dst.close()
                target.unlink()
                raise


def backup(image, folder, medium):
    folder.mkdir(mode=0o700)
    record = copy_image(image,folder/'original.img',medium)
    with (folder/'manifest.json').open('x',encoding='utf-8') as f:
        json.dump(record,f,sort_keys=True,indent=2)
        f.flush()
        os.fsync(f.fileno())
    return record


def restore(folder, target):
    with regular(folder/'manifest.json') as f:
        record = json.load(f)
    return copy_image(folder/'original.img',target,record['medium'],record)


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    cmd = parser.add_subparsers(dest='operation',required=True)
    save = cmd.add_parser('backup')
    save.add_argument('image',type=Path)
    save.add_argument('folder',type=Path)
    save.add_argument('--medium',choices=['sd','emmc'],required=True)
    load = cmd.add_parser('restore')
    load.add_argument('folder',type=Path)
    load.add_argument('target',type=Path)
    args = parser.parse_args()
    try:
        if args.operation=='backup':
            result = backup(args.image,args.folder,args.medium)
        else:
            result = restore(args.folder,args.target)
        print(result['medium'],result['size'],result['sha256'])
    except (OSError,ValueError,TypeError,KeyError) as error:
        parser.exit(1,str(error)+'\n')
