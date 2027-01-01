# SPDX-License-Identifier: MPL-2.0
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from types import SimpleNamespace
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/mkcard'))
import mkcard as m


class Direct(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        pins = {}
        for name in m.PAYLOAD:
            (self.root / name).write_bytes(b"fixture")
            pins[name] = hashlib.sha256(b"fixture").hexdigest()
        (self.root / "payload.json").write_text(json.dumps(pins))

    def test_hash(self):
        m.verify(self.root)
        (self.root / "AmiPiDirect.gz").write_bytes(b"changed")
        with self.assertRaises(ValueError):
            m.verify(self.root)

    def test_no_replace(self):
        out = self.root / "disk.img"
        out.write_bytes(b"protected")
        with self.assertRaises(ValueError):
            m.build(SimpleNamespace(output=out))
        self.assertEqual(out.read_bytes(), b"protected")

    def test_boot(self):
        dst = self.root / 'boot'
        dst.mkdir()
        files = {name:b'test' for name in m.firmware_fetch.PINS['boot']}
        m.boot_tree(self.root, dst, files)
        self.assertEqual((dst/'direct.gz').read_bytes(), b'fixture')
        config = (dst/'config.txt').read_bytes()
        self.assertIn(b'[cm5]\n', config)
        self.assertIn(b'kernel=direct.gz\n', config)
        self.assertNotIn(b'\r', config)
        self.assertNotIn('AmiPiUpdater', m.PAYLOAD)

    def test_fat_geometry(self):
        src = self.root / 'fat'
        src.mkdir()
        (src / 'config.txt').write_bytes(b'x')
        m.fat_image(self.root / 'fat.img', src)
        with (self.root / 'fat.img').open('rb') as f:
            head = f.read(16 * 512)
        # CrossDOS of OS4 warns "Volume exceeds end of disk" with 0 sectors per track and 0 heads
        for sector in (0, int.from_bytes(head[50:52], 'little')):
            self.assertEqual(head[sector * 512 + 24:sector * 512 + 28], b'\x3f\0\xff\0')

    def test_offline(self):
        with self.assertRaises(ValueError):
            m.firmware_fetch.collect(self.root, True)

    def test_profiles(self):
        for storage in ('sd', 'emmc', 'nvme'):
            for cow in (False, True):
                dst = self.root / (storage+str(cow))
                dst.mkdir()
                for name in m.PAYLOAD:
                    (self.root/name).write_bytes(name.encode())
                m.boot_tree(self.root, dst, dict.fromkeys(m.firmware_fetch.PINS['boot'],b'test'), storage, cow)
                self.assertEqual((dst/'direct.gz').read_text(), 'nvme.gz' if storage=='nvme' else 'AmiPiDirect.gz')
                self.assertEqual((dst/'cow.gz').read_text(), 'nvme-cow.gz' if storage=='nvme' else 'sd-cow.gz')
                self.assertIn('kernel='+('cow.gz' if cow else 'direct.gz'), (dst/'config.txt').read_text().splitlines())
                block=m.make_mbr(storage,0x800000)
                self.assertEqual(len(block),512)
                self.assertEqual(block[432:440]==b'ADNVME01',storage=='nvme')
                self.assertEqual(block[466],0x76)
        with self.assertRaises(ValueError):
            m.make_mbr('nvme',0x800001)

    def test_shared_profiles(self):
        pins = json.loads((self.root/'payload.json').read_text())
        for name in m.UNIVERSAL:
            (self.root/name).write_bytes(name.encode())
            pins[name]=hashlib.sha256(name.encode()).hexdigest()
        with self.assertRaises(ValueError):
            m.verify(self.root)
        (self.root/'payload.json').write_text(json.dumps(pins))
        m.verify(self.root)
        for cow in (False,True):
            for storage in ('sd','emmc','nvme'):
                dst = self.root/(storage+str(cow))
                dst.mkdir()
                m.boot_tree(self.root,dst,dict.fromkeys(m.firmware_fetch.PINS['boot'],b'tree'),storage,cow)
                config=(dst/'config.txt').read_bytes()
                self.assertNotIn(b'\r',config)
                if storage=='nvme':
                    self.assertNotIn(b'[pi4]',config)
                    self.assertNotIn(b'[pi5]',config)
                    self.assertFalse((dst/'d2711.img').exists())
                    continue
                if storage=='emmc':
                    self.assertEqual(config,(self.root/('sd'+str(cow))/'config.txt').read_bytes())
                for board,family in [('pi4','pi4'),('cm4','pi4'),('pi5','pi5'),('cm5','pi5')]:
                    active=True
                    options={}
                    init=[]
                    for line in config.decode('ascii').splitlines():
                        if line.startswith('['):
                            active=line[1:-1] in ('all',board,family)
                        elif active and '=' in line:
                            key,value=line.split('=',1)
                            options[key]=value
                        elif active and line.startswith('initramfs '):
                            init.append(line)
                    expected=('c2711.img' if cow else 'd2711.img') if family=='pi4' else ('cow.gz' if cow else 'direct.gz')
                    self.assertEqual(options['kernel'],expected)
                    self.assertTrue((dst/expected).is_file())
                    self.assertEqual(init,['initramfs mesa4.tar 0x02000000'] if family=='pi4' and not cow else [])
                    if board=='pi5':
                        self.assertNotIn('device_tree',options)
                        self.assertTrue((dst/'bcm2712-rpi-5-b.dtb').is_file())
                        self.assertTrue((dst/'bcm2712d0-rpi-5-b.dtb').is_file())
                    else:
                        tree={'pi4':'bcm2711-rpi-4-b.dtb','cm4':'bcm2711-rpi-cm4.dtb','cm5':'bcm2712-rpi-cm5-cm5io.dtb'}[board]
                        self.assertEqual(options['device_tree'],tree)
                        self.assertTrue((dst/tree).is_file())
        (self.root/'mesa4.tar').write_bytes(b'changed')
        with self.assertRaises(ValueError):
            m.verify(self.root)
