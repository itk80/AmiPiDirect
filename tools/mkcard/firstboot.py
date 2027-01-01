# SPDX-License-Identifier: MPL-2.0
"""APF1 seed. The first MiB belongs to the installer, outside FAT and RDB."""
import struct
import zlib
import rdb_order as r


def fix(b):
    r.put(b, 2, 0)
    r.put(b, 2, -r.checksum(b) & r.END)


def seed(disk, mbr, sizes, names, grow):
    # Keep the canonical FSHD/LSEG offsets. Temporarily unlink all data PARTs.
    plan = bytearray(512)
    plan[:4] = b'APF1'
    sectors = (2 + sizes[0])*2048
    struct.pack_into('>III', plan, 4, sectors, len(sizes), int(grow))
    for i, (n, name) in enumerate(zip(sizes, names)):
        r.put(plan, 4+i, n)
        struct.pack_into('32p', plan, 48+i*32, name.encode('ascii'))
    with disk.open('r+b') as f:
        templates = [bytearray(f.read(512)) for _ in range(len(sizes)+1)]
        for i, b in enumerate(templates):
            if b[:4] != (b'PART' if i else b'RDSK') or r.checksum(b):
                raise ValueError('Invalid first boot template')
            r.put(plan, 76+i, zlib.crc32(b))
        root, dh = map(bytearray, templates[:2])
        for i in (16,20,24,25,35):
            r.put(root,i,sectors//512 - (i==35))
        r.put(dh,4,r.END)
        fix(root)
        fix(dh)
        f.seek(0)
        f.write(root+dh+bytes(512*(len(sizes)-1)))
        f.truncate(sectors*512)
        f.seek(4096*512)
        for i,b in enumerate((root,dh,f.read(512))):
            r.put(plan,86+i,zlib.crc32(b))
        f.seek(0)
        r.layout(f)
    mbr[400:404] = b'APF1'
    r.put(plan,85,zlib.crc32(mbr))
    r.put(plan,127,zlib.crc32(plan[:508]))
    mbr[404:408] = plan[508:]
    return bytes(plan)+b''.join(templates)


def verify_seed(stream, expected):
    """Check compact media before flashing, including the reserved journal."""
    stream.seek(0)
    mbr = bytearray(stream.read(512))
    if mbr[400:404] != b'APF1':
        raise ValueError('Missing APF1 marker')
    stream.seek(8*512)
    plan = stream.read(512)
    if (len(plan)!=512 or plan[:4]!=b'APF1' or plan[508:]!=mbr[404:408]
            or zlib.crc32(plan[:508])!=r.word(plan,127)):
        raise ValueError('Invalid APF1 checksum')
    mbr[400:408] = bytes(8)
    if (mbr!=expected or r.word(plan,1)!=int.from_bytes(mbr[474:478],'little')
            or not 2<=r.word(plan,2)<=8 or r.word(plan,3)>1):
        raise ValueError('Invalid APF1 geometry')
    mbr[400:404]=b'APF1'
    if zlib.crc32(mbr)!=r.word(plan,85):
        raise ValueError('APF1 MBR mismatch')
    for i in range(1+r.word(plan,2)):
        if zlib.crc32(stream.read(512))!=r.word(plan,76+i):
            raise ValueError('APF1 template mismatch')
    for sector in (24,32,40):
        stream.seek(sector*512)
        if stream.read(512)!=bytes(512):
            raise ValueError('First boot journal already in use')
    for i,sector in enumerate((0,1,4096)):
        stream.seek((262144+sector)*512)
        if zlib.crc32(stream.read(512))!=r.word(plan,86+i):
            raise ValueError('APF1 system mismatch')
