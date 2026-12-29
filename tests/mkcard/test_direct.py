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
