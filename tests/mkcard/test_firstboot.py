# SPDX-License-Identifier: MPL-2.0
import subprocess, tempfile, shutil, sys, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(ROOT/'tools/mkcard'),str(ROOT/'tools/migrate')]
import firstboot, mkcard as m
import backup
from amitools.fs.ADFSVolume import ADFSVolume
from amitools.fs.FSString import FSString
from amitools.fs.rdb.RDisk import RDisk
from amitools.fs.blkdev.RawBlockDevice import RawBlockDevice

class Slice(RawBlockDevice):
    def open(self):
        super().open()
        self.num_blocks-=262144
    def read_block(self,n,num_blks=1):
        return super().read_block(n+262144,num_blks)
    def write_block(self,n,data,num_blks=1):
        return super().write_block(n+262144,data,num_blks)

def seed(tmp,sizes,grow,storage='sd'):
    tree=tmp/'System'
    tree.mkdir(exist_ok=True)
    (tree/'marker').write_bytes(b'keep me')
    ffs=tmp/'FastFileSystem'
    ffs.write_bytes(b'FFS!'*256)
    disk=tmp/'temp.hdf'
    small=(sizes[0],)+(16,)*(len(sizes)-1)
    names=tuple(['System','Games']+[f'Data{i}' for i in range(2,len(sizes))])
    m.amiga_image(disk,tree,ffs,small,sum(small)+2,names)
    mbr=m.make_mbr(storage,(sizes[0]+2)*2048)
    plan=firstboot.seed(disk,mbr,sizes,names,grow)
    assert disk.stat().st_size==(sizes[0]+2)<<20
    start=disk.read_bytes()
    disk.unlink()
    return mbr,plan,start

def plant(path,data,capacity):
    with path.open('wb') as f:
        f.write(data[0]);f.seek(4096);f.write(data[1])
        f.seek(128<<20);f.write(data[2]);f.truncate((capacity<<20)+512*53)

def verify(image,sizes):
    with image.open('rb') as f:
        layout=backup.geometry(f)
        assert layout['sectors']==(2+sum(sizes))*2048
        assert [(v['end']-v['first'])//2048 for v in layout['volumes'].values()]==list(sizes)
    b=Slice(str(image));b.open()
    try:
        r=RDisk(b);assert r.open()
        for i in range(len(sizes)):
            p=r.get_partition(i).create_blkdev();p.open()
            v=ADFSVolume(p);v.open()
            if i==0:assert v.read_file(FSString('marker'))==b'keep me'
            else:
                assert str(v.name)==('Games' if i==1 else f'Data{i}')
                assert v.bitmap.get_num_used()==v.bitmap.root_blk.blocks_used
                v.write_file(b'First boot complete',FSString('saved'))
                v.close()
                v=ADFSVolume(p);v.open()
                assert v.read_file(FSString('saved'))==b'First boot complete'
            v.close()
    finally:b.close()

@unittest.skipUnless(shutil.which('cc') and (ROOT/'harness/amipi-core/hdd/firstboot-test.c').is_file(),'source harness')
class FirstBoot(unittest.TestCase):
    def setUp(self):
        td=tempfile.TemporaryDirectory()
        self.addCleanup(td.cleanup)
        self.tmp=Path(td.name);self.img=self.tmp/'test.img';self.exe=self.tmp/'run'
        subprocess.run(['cc','-O2','-Wall','-Werror',str(ROOT/'harness/amipi-core/hdd/firstboot-test.c'),'-o',str(self.exe)],check=True)
    def boot(self,cut=0,mode=0,rw=1):
        return tuple(map(int,subprocess.check_output([self.exe,self.img,str(cut),str(mode),str(6*2048),str(rw)]).split()))

    def test_interruption(self):
        data=seed(self.tmp,(4,16,16),True)
        plant(self.img,data,182)
        with self.img.open('rb') as src:
            firstboot.verify_seed(src,m.make_mbr('sd',6*2048))
        final,writes=self.boot()
        self.assertEqual(final,54*2048)
        verify(self.img,(4,16,32))
        self.assertEqual(self.boot(),(final,0))
        for mode in range(3):
            for cut in range(1,writes+1):
                with self.subTest(cut=cut,mode=mode):
                    plant(self.img,data,182)
                    self.assertEqual(self.boot(cut,mode),(0,cut))
                    self.assertEqual(self.boot()[0],final)
                    self.assertEqual(self.boot(),(final,0))
                    with self.img.open('rb') as f:
                        f.seek(130<<20)
                        self.assertEqual(f.read(4<<20),data[2][2<<20:])
        print('Power interruptions',3*writes)

    def test_rejections(self):
        data=seed(self.tmp,(4,32),False)
        plant(self.img,data,165)
        self.assertEqual(self.boot(),(0,0))
        for at in [8*512+7,10*512,474,482,128<<20,130<<20]:
            plant(self.img,data,180)
            self.assertEqual(self.boot(rw=0),(0,0))
            with self.img.open('r+b') as f:
                f.seek(at);val=f.read(1)[0];f.seek(at);f.write(bytes([val^1]))
            self.assertEqual(self.boot(),(0,0))
        plant(self.img,data,180)
        self.assertEqual(self.boot()[0],38*2048)
        verify(self.img,(4,32))
        self.assertEqual(self.boot(rw=0),(38*2048,0))

    def test_eight(self):
        sizes=(4,16,17,18,19,20,21,128)
        plant(self.img,seed(self.tmp,sizes,False,'nvme'),512)
        self.assertEqual(self.boot()[0],(2+sum(sizes))*2048)
        verify(self.img,sizes)
