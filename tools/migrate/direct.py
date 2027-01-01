# SPDX-License-Identifier: MPL-2.0
"""Offline transactions on private, unmounted regular image files only."""
import argparse
import contextlib
import hashlib
import json
import os
from pathlib import Path
import runpy
import shutil
import struct
import subprocess
import sys
import tempfile

from amitools.fs.blkdev.RawBlockDevice import RawBlockDevice
from amitools.fs.rdb.RDisk import RDisk
from amitools.fs.ADFSVolume import ADFSVolume
from amitools.fs.FSString import FSString
import backup
from backup import require

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/mkcard'))
import mkcard as m
import firmware_fetch

TARGETS = dict(m.DRIVERS)
TARGETS.update({m.USB_DRIVER:'Kickstart/'+m.USB_DRIVER,'PiNet':'Utilities/PiNet',
                'PiMon':'Utilities/PiMon','GLLib':'C/GLLib',
                'minigl.library':'Libs/AmiPiDirect/minigl.library',
                'SoftComposite':'Libs/Picasso96/SoftComposite'})
NETWORK = 'Devs/NetInterfaces/AmigaPPCNet'
USER = 'S/User-Startup'
INIT = 'If NOT EXISTS S:Direct.off\n  Run >NIL: <NIL: *>NIL: LIBS:Picasso96/DirectInit\nEndIf\n'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def digest(path):
    with backup.regular(path) as f:
        return hashlib.file_digest(f,'sha256').hexdigest()


def inspect(path):
    with backup.regular(path) as f:
        layout = backup.geometry(f)
        f.seek(432)
        require(f.read(8)!=b'ADNVME01','NVMe unsupported')
        f.seek(450)
        require(struct.unpack('<B3xII',f.read(12))==(12,m.BOOT_START,m.BOOT_SECTORS)
                and layout['base']==m.AMIGA_START,'Expected mkcard FAT32 and RDB')
        f.seek(466)
        require(struct.unpack('<B3xII',f.read(12))==(0x76,m.AMIGA_START,layout['sectors']),
                'Expected the Amiga area in the second MBR slot')
        return layout


class Slice(RawBlockDevice):
    def offset(self,n,count):
        require(n>=0 and count>0 and n+count<=self.num_blocks,'Outside RDB')
        return m.AMIGA_START+n

    def read_block(self,blk_num,num_blks=1):
        return super().read_block(self.offset(blk_num,num_blks),num_blks)

    def write_block(self,blk_num,data,num_blks=1):
        require(len(data)==num_blks*512,'Wrong sector length')
        require(self.low<=blk_num and blk_num+num_blks<=self.high,'Outside DH0')
        return super().write_block(self.offset(blk_num,num_blks),data,num_blks)


@contextlib.contextmanager
def system(path,write=False):
    layout=inspect(path)
    raw=Slice(str(path),read_only=not write)
    raw.open()
    try:
        raw.num_blocks=layout['sectors']
        dh=layout['volumes']['DH0']
        raw.low,raw.high=dh['first'],dh['end']
        rdb=RDisk(raw)
        require(rdb.open(),'RDB open failed')
        part=rdb.find_partition_by_drive_name('DH0')
        require(part is not None,'Missing DH0')
        device=part.create_blkdev()
        device.open()
        vol=ADFSVolume(device)
        vol.open()
        yield vol
        vol.close()
    finally:
        raw.close()


def get(vol,name):
    key=FSString(name)
    return bytes(vol.read_file(key)) if vol.get_path_name(key) else None


def put(vol,name,data):
    old=get(vol,name)
    if old==data:
        return
    if old is not None:
        vol.delete(FSString(name))
    if data is not None:
        if '/' in name:
            parent=FSString(name.rsplit('/',1)[0])
            if not vol.get_path_name(parent):
                vol.create_dir(parent)
        vol.write_file(data,FSString(name))


def startup(text):
    text=text.replace('\r\n','\n')
    for block,kind in ((m.SOFTCOMPOSITE_BLOCK,'SoftComposite'),(m.GL_BLOCK,'GL')):
        start=';BEGIN AmiPi603 '+kind
        end=';END AmiPi603 '+kind
        if start in text:
            require(text.count(start)==text.count(end)==1 and text.index(start)<text.index(end),
                    'Ambiguous startup section')
            old=text[text.index(start):text.index(end)+len(end)]
            require(old==block.replace('AmiPiDirect','AmiPi603').rstrip(),'Custom '+kind+' section')
            text=text.replace(old,'')
    for block in (m.SOFTCOMPOSITE_BLOCK,INIT,m.GL_BLOCK,m.NV_BLOCK):
        if block.strip() not in text:
            text=text.rstrip()+'\n\n'+block
    return text


def add_drawer(vol,edits,payload):
    # A user-created drawer must never be merged or replaced silently.
    if vol.get_path_name(FSString(m.APP_DIR)) or get(vol,m.APP_DIR+'.info') is not None:
        raise ValueError('Existing AmiPi Apps installation')
    if (payload/'AmiPiHDD').is_file():
        for name in m.APP_FILES:
            dest=('C/' if name=='GuestBench' else 'Utilities/')+name
            data=(payload/name).read_bytes()
            require(get(vol,dest) in (None,data),'Conflicting application '+dest)
            edits[dest]=data
    def read(name):
        return edits[name] if name in edits else get(vol,name)
    edits.update(m.app_files(read,read('.backdrop')))


def plan(vol,payload,legacy):
    require(sha(get(vol,'Kickstart/kernel') or b'')==m.KERNEL,'Unsupported kernel')
    for name in ('amigappc-sd.device',m.USB_DRIVER):
        require(('MODULE Kickstart/'+name).encode() in
                get(vol,'Kickstart/KickLayout-A1200').splitlines(),'Missing module '+name)
    edits={name:(payload/key).read_bytes() for key,name in TARGETS.items()}
    for key in ('DirectNV','NVData'):
        dest=TARGETS[key]
        require(get(vol,dest) in (None,edits[dest]), 'Conflicting file '+dest)
    text=get(vol,USER).decode('latin1')
    require(('LIBS:Picasso96/DirectInit' in text)!=legacy,'Wrong image family')
    edits[USER]=startup(text).encode('latin1')
    interface=get(vol,NETWORK)
    if legacy:
        require(interface is not None, 'Missing network interface')
    if legacy or (interface and b'device=amigappc-ethernet.device' in interface.splitlines()):
        edits[NETWORK]=interface.replace(b'device=amigappc-ethernet.device',b'device=amigappc-net.device')
        require(b'device=amigappc-net.device' in edits[NETWORK].splitlines(),'Unexpected interface')
    if legacy:
        require(b'AmiPi603' in get(vol,'S/Startup-Sequence'),'Expected AmiPi603 mkcard')
        disk='Kickstart/diskboot.config'
        lines=get(vol,disk).splitlines(keepends=True)
        rows=[i for i,line in enumerate(lines) if line.split()[:1]==[b'amigappc-sd.device']]
        require(len(rows)==1 and lines[rows[0]].split()[1:] in ([b'1',b'1'],[b'9',b'1']),
                'Unsupported diskboot.config')
        lines[rows[0]]=b'amigappc-sd.device 9 1\n'
        edits[disk]=b''.join(lines)
        edits['.backdrop']=b''.join(line for line in (get(vol,'.backdrop') or b'').splitlines(True)
                                    if line.strip().lower()!=b':utilities/amipi603update')
        for suffix in ('','.info'):
            edits['Utilities/AmiPi603Update'+suffix]=None
        if get(vol,'S/AmiPi603GL.off') is not None:
            edits['S/AmiPiDirectGL.off']=b''
    if (payload/'AmiPiPlay').is_file():
        # Never replace an existing user's application, ROMs or saves.
        require(not vol.get_path_name(FSString(m.PLAY_DIR)), 'AmiPiPlay already installed')
        for key in m.PLAY:
            dest = ('Emulator/' if key == 'puae' else '') + key
            edits[m.PLAY_DIR+'/'+dest] = (payload/key).read_bytes()
        edits[m.PLAY_DIR+'/AmiPiPlay.info'] = m.direct_icons.icon('AmiPiPlay')
        links = edits.get('.backdrop', get(vol,'.backdrop') or b'').splitlines()
        entry = b':Utilities/AmiPiPlay/AmiPiPlay'
        if entry.lower() not in [line.lower() for line in links]:
            links.append(entry)
        edits['.backdrop'] = b'\n'.join(links)+b'\n'
    if legacy and (payload/'DirectUpdate').is_file():
        require(not vol.get_path_name(FSString('AmiPiDocs')) and get(vol,'AmiPiDocs.info') is None,
                'Existing AmiPiDocs installation')
        edits.update(m.doc_files(lambda name:get(vol,name),edits.get('.backdrop',get(vol,'.backdrop'))))
        require(not vol.get_path_name(FSString('DirectUpdate')), 'Existing DirectUpdate directory')
        for dest, data in m.update_files(payload, get(vol,'S/Startup-Sequence')).items():
            require(dest=='S/Startup-Sequence' or get(vol,dest) is None, 'Existing '+dest)
            edits[dest]=data
        add_drawer(vol,edits,payload)
    return edits


def boot(payload,cache,tmp):
    m.verify(payload)
    folder=tmp/'boot'
    folder.mkdir()
    m.boot_tree(payload,folder,firmware_fetch.collect(cache,offline=True),'sd')
    target=tmp/'fat.bin'
    m.fat_image(target,folder)
    require(target.stat().st_size==m.BOOT_SECTORS*512,'Bad boot size')
    return target


def clone(src,dst):
    if sys.platform=='darwin' and subprocess.run(['cp','-c',src,dst]).returncode==0:
        return
    with src.open('rb') as source, dst.open('xb') as target:
        zeros = bytes(256 << 10)
        while block := source.read(len(zeros)):
            if block == zeros:
                target.seek(len(block), os.SEEK_CUR)
            else:
                target.write(block)
        target.truncate(target.tell())
        target.flush()
        os.fsync(target.fileno())


def transaction(src,out,change):
    layout=inspect(src)
    before=digest(src)
    out.mkdir(mode=0o700)
    with tempfile.TemporaryDirectory(dir=out) as temp:
        tmp=Path(temp)
        candidate=tmp/'candidate.img'
        clone(src,candidate)
        require(digest(candidate)==before,'Snapshot mismatch')
        edits,fat=change(candidate,tmp)
        if edits:
            with system(candidate,True) as vol:
                for name,data in edits.items():
                    put(vol,name,data)
        with candidate.open('r+b') as f:
            if fat:
                f.seek(m.BOOT_START*512)
                with fat.open('rb') as bootfile:
                    shutil.copyfileobj(bootfile,f,1<<20)
                f.seek(m.BOOT_START*512)
                require(sha(f.read(m.BOOT_SECTORS*512))==digest(fat),'FAT readback failed')
            f.flush()
            os.fsync(f.fileno())
        require(inspect(candidate)==layout,'Geometry changed')
        with system(candidate) as vol:
            for name,data in edits.items():
                require(get(vol,name)==data,'Verification failed '+name)
        with src.open('rb') as a,candidate.open('rb') as b:
            dh=layout['volumes']['DH0']
            ranges=[(0,m.BOOT_START if fat else m.AMIGA_START),
                    (m.BOOT_START+m.BOOT_SECTORS,m.AMIGA_START+dh['first']),
                    (m.AMIGA_START+dh['end'],src.stat().st_size//512)]
            if not edits:
                # A firmware-only trial must also preserve the entire system volume.
                ranges.append((m.AMIGA_START+dh['first'],m.AMIGA_START+dh['end']))
            for first,last in ranges:
                a.seek(first*512)
                b.seek(first*512)
                for pos in range(first,last,8192):
                    size=min(last-pos,8192)*512
                    require(a.read(size)==b.read(size),'Data outside system changed')
        require(digest(src)==before,'Original changed')
        record={'original':before,'candidate':digest(candidate),'files':sorted(edits)}
        (out/'transaction.json').write_text(json.dumps(record,indent=2))
        m.publish(candidate,out/'candidate.img')
        return record


def migration_layout(src):
    layout=inspect(src)
    # Keep every validated PART entry and never resize user data.
    length=layout['sectors']
    require(4096 < length < 0x80000000 and not length%2048,
            'Unsupported 0x76 size. Direct needs a whole-MiB, 31-bit sector range.')
    return layout


def migrate(src,out,payload,cache):
    migration_layout(src)
    if getattr(sys,'frozen',False):
        from kit_pins import PINS as pins
    else:
        pins=json.loads((ROOT/'release/payload.json').read_text())
        shared=runpy.run_path(str(ROOT/'scripts/shared-kit.py'))
        pins.update(shared['PINS'])
        if (payload/'AmiPiPlay').is_file():
            pins.update(shared['PLAY'])
        if (payload/'DirectUpdate').is_file():
            pins=shared['release_pins']()
    require(json.loads((payload/'payload.json').read_text())==pins,'Unexpected Direct kit')
    def convert(path,tmp):
        fat=boot(payload,cache,tmp)
        with system(path) as vol:
            return plan(vol,payload,True),fat
    return transaction(src,out,convert)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('src','out','payload','cache'):
        p.add_argument(key,type=Path)
    args=p.parse_args()
    print(migrate(**vars(args)))
