# SPDX-License-Identifier: MPL-2.0
import contextlib
import hashlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/mkcard'))
import find_inputs
import mkcard


class Folder(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)/'Źródło test'
        sub = self.root/'Updates'
        sub.mkdir(parents=True)
        self.iso = self.root/'Disc.ISO'
        self.iso.touch()
        self.updates = [sub/'z.LHA', self.root/'x.lha', sub/'a.lha']
        pins = {}
        for i,path in enumerate(self.updates,1):
            data = bytes([i])
            path.write_bytes(data)
            pins[hashlib.sha256(data).hexdigest()] = i
        for mock in (patch.dict(find_inputs.os4_updates.ARCHIVES,pins,clear=True),
                     patch.object(find_inputs,'classic',return_value=True)):
            mock.start()
            self.addCleanup(mock.stop)
        self.args = ['--source', str(self.root), '--output',str(self.root/'new.img')]

    def test_names_and_duplicates(self):
        (self.root/'copy.lha').write_bytes(bytes([2]))
        (self.root/'unrelated.lha').write_bytes(b'unknown')
        (self.root/'kick.rom').write_bytes(b'ignored')
        with self.assertRaisesRegex(ValueError,'Multiple copies of Update 2'):
            find_inputs.scan(self.root)
        (self.root/'copy.lha').unlink()
        disc,updates = find_inputs.scan(self.root)
        self.assertEqual(disc,self.iso)
        self.assertEqual([p.read_bytes() for p in updates],[bytes([n]) for n in range(1,4)])

    def test_missing_and_depth(self):
        deep = self.root/'Updates'/'deep'
        deep.mkdir()
        self.updates[2].rename(deep/'Update3.lha')
        with self.assertRaisesRegex(ValueError,'Update 3'):
            find_inputs.scan(self.root)

    def test_ambiguous(self):
        (self.root/'other.iso').touch()
        with self.assertRaisesRegex(ValueError,'Multiple'):
            find_inputs.scan(self.root)

    def test_folder_and_legacy(self):
        legacy = ['--iso',str(self.iso)]+self.args[-2:]
        for path in self.updates:
            legacy += ['--update',str(path)]
        for opts in (self.args, ['--folder']+self.args[1:], legacy):
            with patch.object(mkcard,'build') as build:
                mkcard.main(opts)
                args = build.call_args.args[0]
                self.assertEqual((args.iso,args.update),(self.iso,self.updates))
                self.assertFalse(args.cow)

    def test_mixed_options(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as exc:
            mkcard.main(self.args+['--update','extra.lha'])
        self.assertEqual(exc.exception.code,2)

    def test_existing_file(self):
        out = Path(self.args[-1])
        out.write_bytes(b'keep')
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as exc:
            mkcard.main(self.args)
        self.assertEqual(exc.exception.code,1)
        self.assertEqual(out.read_bytes(),b'keep')
