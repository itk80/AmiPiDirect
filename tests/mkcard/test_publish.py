# SPDX-License-Identifier: MPL-2.0
import errno
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/mkcard"))
import mkcard


class Publish(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name) / "new.img"
        self.src = self.out.with_suffix(".tmp")
        self.src.write_bytes(b"complete")

    def test_racing_file(self):
        self.out.write_bytes(b"user")
        with self.assertRaisesRegex(ValueError, "new name"):
            mkcard.publish(self.src, self.out)
        self.assertEqual(self.out.read_bytes(), b"user")
        self.assertEqual(self.src.read_bytes(), b"complete")

    def test_errors_leave_no_img(self):
        method = "rename" if mkcard.os.name == "nt" else "link"
        for code in (errno.ENOSPC, errno.EFBIG, errno.EACCES):
            with self.subTest(code=code), patch.object(mkcard.os, method, side_effect=OSError(code, "failed")):
                with self.assertRaisesRegex(ValueError, "APFS or NTFS"):
                    mkcard.publish(self.src, self.out)
                self.assertFalse(self.out.exists())

    @patch.object(mkcard.sys, 'platform', 'darwin')
    def test_apfs_threshold(self):
        # A small seek can be fully allocated even when larger holes are sparse.
        original = mkcard.os.fstat
        def allocated(fd):
            size = original(fd).st_size
            return SimpleNamespace(st_size=size, st_blocks=32 if size>=32<<20 else size//512)
        with patch.object(mkcard.os, 'fstat', side_effect=allocated):
            self.assertTrue(mkcard.sparse_output(self.out.parent))
        with patch.object(mkcard.os, 'fstat', return_value=SimpleNamespace(
                st_size=64<<20, st_blocks=64*2048)):
            self.assertFalse(mkcard.sparse_output(self.out.parent))

    def test_large_work_partition(self):
        args=SimpleNamespace(output=self.out, partitions='2046,20048',
                             capacity_mib=30517, cancelled=lambda: True)
        with patch.object(mkcard.shutil, 'disk_usage', return_value=SimpleNamespace(free=32<<30)), \
                patch.object(mkcard, 'sparse_output', return_value=True) as probe:
            self.assertRaises(mkcard.Cancelled, mkcard.build, args)
            self.assertTrue(args.sparse_build)
            probe.return_value=False
            self.assertRaisesRegex(ValueError, '46 GiB', mkcard.build, args)

    def test_sparse_space(self):
        args = SimpleNamespace(output=self.out, cancelled=lambda: True)
        with patch.object(mkcard, 'sparse_output', return_value=True), patch.object(
                mkcard.shutil, 'disk_usage', return_value=SimpleNamespace(free=5<<30)) as usage:
            self.assertRaises(mkcard.Cancelled, mkcard.build, args)
            usage.return_value.free = (4<<30)-1
            self.assertRaisesRegex(ValueError, '4 GiB', mkcard.build, args)
            usage.return_value.free = (1<<30)-1
            self.assertRaisesRegex(ValueError, '1 GiB', mkcard.checkpoint, args)
        self.assertFalse(self.out.exists())

    @patch.object(mkcard, 'sparse_output', return_value=False)
    def test_low_space_before_build(self, probe):
        with patch.object(mkcard.shutil, "disk_usage", return_value=SimpleNamespace(free=10*1024**3-1)):
            with self.assertRaisesRegex(ValueError, "10 GiB"):
                mkcard.build(SimpleNamespace(output=self.out))
        self.assertFalse(self.out.exists())

    def test_publish(self):
        mkcard.publish(self.src, self.out)
        self.assertEqual(self.out.read_bytes(), b"complete")

    def test_cancel_before_work(self):
        with patch.object(mkcard.shutil,'disk_usage',return_value=SimpleNamespace(free=16<<30)):
            with self.assertRaises(mkcard.Cancelled):
                mkcard.build(SimpleNamespace(output=self.out,cancelled=lambda:True))
        self.assertFalse(self.out.exists())

    def test_wrong_iso_before_extract(self):
        with patch.object(mkcard.shutil,'disk_usage',return_value=SimpleNamespace(free=16<<30)):
            with self.assertRaisesRegex(ValueError,'new.tmp.*Classic FE'):
                mkcard.build(SimpleNamespace(output=self.out,iso=self.src))
        self.assertFalse(self.out.exists())

    def test_interruption_during_assembly(self):
        from contextlib import ExitStack
        args = SimpleNamespace(output=self.out, iso=self.src, update=[1, 2, 3],
                               artifacts=None, firmware_dir=None, offline=True,
                               storage="sd", cow=False)
        def interrupted():
            if list(self.out.parent.glob("direct-*/card.img")):
                raise KeyboardInterrupt
            return False
        def cancelled():
            return bool(list(self.out.parent.glob("direct-*/card.img")))
        with ExitStack() as context:
            def stub(owner, name, **options):
                return context.enter_context(patch.object(owner, name, **options))
            stub(mkcard.shutil, "disk_usage", return_value=SimpleNamespace(free=16<<30))
            stub(mkcard.find_inputs, "classic", return_value=True)
            stub(mkcard.os4_updates, "identify", side_effect=int)
            stub(mkcard.os4_updates, "apply_updates")
            stub(mkcard.os4_install, "prepare")
            stub(mkcard.firmware_fetch, "collect")
            for name in ("ISO", "verify", "install", "boot_tree"):
                stub(mkcard, name)
            stub(mkcard, "find", return_value=self.src)
            stub(mkcard, "KERNEL", new=mkcard.hashlib.sha256(self.src.read_bytes()).hexdigest())
            stub(mkcard, "make_mbr", return_value=bytes(512))
            stub(mkcard, "AMIGA_START", new=8)
            stub(mkcard, "BOOT_START", new=1)
            stub(mkcard, "fat_image", side_effect=lambda path,*a: path.write_bytes(bytes(512)))
            stub(mkcard, "amiga_image", side_effect=lambda path,*a: path.write_bytes(bytes(512)))
            for callback, exc in ((cancelled, mkcard.Cancelled), (interrupted, KeyboardInterrupt)):
                args.cancelled = callback
                with self.assertRaises(exc):
                    mkcard.build(args)
                self.assertEqual(list(self.out.parent.iterdir()), [self.src])
                self.assertEqual(self.src.read_bytes(), b"complete")
