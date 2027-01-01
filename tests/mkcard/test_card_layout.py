# SPDX-License-Identifier: MPL-2.0
import importlib.util
from pathlib import Path
import sys
import tempfile
import unittest

TOOLS = Path(__file__).resolve().parents[2] / 'tools/mkcard'
sys.path.insert(0, str(TOOLS))
import card_layout as layout

DIRECT = (TOOLS / 'mkcard.py').is_file()
SPEC = importlib.util.spec_from_file_location('layout_engine', TOOLS / ('mkcard.py' if DIRECT else 'amipi603-mkcard.py'))
engine = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(engine)


class LayoutTest(unittest.TestCase):
    def test_sizes(self):
        self.assertEqual(layout.parse('2046, 2048', True), layout.DEFAULT)
        self.assertEqual(layout.parse('4094', True), (4094,))
        self.assertEqual(layout.parse('2046,8192'), (2046, 8192))
        for bad in ['', '0', '512,', '512,15', '512,-1', '512,1.5', '512'+',16'*8, '1048574']:
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                layout.parse(bad)
        with self.assertRaises(ValueError):
            layout.remaining(4096, (2048,2048))
        self.assertEqual(layout.parse('256,2048', True), (256,2048))
        self.assertEqual(layout.capacity_mib('32 GB'), 30517)
        self.assertEqual(layout.remaining(30517, (8192,8192,8192)),5811)
        self.assertEqual(layout.remaining(30517, (8192,8192,8192,5811)),0)
        self.assertEqual(layout.capacity_mib('29999'),29999)
        for text in ['System,Test,test','System,RAM','System,a:b','System,','System,DH0','Boot,Work']:
            with self.assertRaises(ValueError):
                layout.labels(text,len(text.split(',')))
        with tempfile.TemporaryDirectory() as tmp:
            tree = Path(tmp)
            with (tree/'large').open('wb') as f:
                f.truncate(2<<20)
            with self.assertRaisesRegex(ValueError, 'Increase DH0'):
                layout.check_payload(tree, 1)

    def test_images(self):
        for spec in ['128', '2046,1024,1024', '513,17,18,19,20,21,22,23', '8192,8192,8192,5811']:
            with self.subTest(spec=spec), tempfile.TemporaryDirectory() as tmp:
                folder = Path(tmp)
                tree = folder/'System'
                tree.mkdir()
                (tree/'marker').write_bytes(b'test')
                ffs = folder/'FastFileSystem'
                ffs.write_bytes(b'FFS!'*256)
                sizes = layout.parse(spec, DIRECT)
                area = 2+sum(sizes)
                path = folder/'card.hdf'
                names = layout.labels('System,Work,Games,Files' if len(sizes)==4 else None,len(sizes))
                engine.amiga_image(path, tree, ffs, sizes, area, names)
                start = 2
                with path.open('rb') as image:
                    for i, size in enumerate(sizes):
                        image.seek((start << 20) + (size << 19) + 432)
                        name = image.read(1)[0]
                        self.assertEqual(image.read(name), names[i].encode())
                        start += size
                with path.open('r+b') as image:
                    image.seek((start-sizes[-1]) << 20)
                    image.write(b'BAD!')
                with self.assertRaises(ValueError):
                    layout.verify(path, sizes, area, names)
