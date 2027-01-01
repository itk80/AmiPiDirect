# SPDX-License-Identifier: MPL-2.0
from pathlib import Path
import tempfile,sys,unittest
from unittest.mock import patch
from types import SimpleNamespace
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/mkcard'))
import mkcard as m

class Update(unittest.TestCase):
    def test_integration(self):
        startup=b'If EXISTS S:User-Startup\nEndIf\nLoadWB\nEndCLI\n'
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)
            for name in m.UPDATE:
                (p/name).write_bytes(name.encode())
            files=m.update_files(p,startup)
            self.assertEqual(files['C/DirectUpdate'],b'DirectUpdate')
            self.assertEqual(files['Utilities/DirectUpdate.info'],b'UpdateStatus.info')
            self.assertEqual(files['DirectUpdate/Lock'],b'1')
            self.assertEqual(files['DirectUpdate/Serial'],m.PUBLISHER_SEQUENCE.to_bytes(4,'big'))
            import hashlib
            self.assertEqual(hashlib.sha256(files['DirectUpdate/Trusted.pub']).hexdigest(),
                             '12971fc13f9085cd067ac27a9839f3581aefa17326680ef3d1ecf6fea075c004')
            key=p/'trusted'
            for bad in (bytes(32),b'bad',bytes(33)):
                key.write_bytes(bad)
                with self.assertRaises(ValueError):
                    m.update_files(p,startup,key,1)
            key.write_bytes(bytes(range(32)))
            trusted=m.update_files(p,startup,key,256)
            self.assertEqual(trusted['DirectUpdate/Trusted.pub'],key.read_bytes())
            self.assertEqual(trusted['DirectUpdate/Serial'],bytes.fromhex('00000100'))
            with patch.object(sys,'frozen',True,create=True), patch.dict(sys.modules,
                    {'kit_pins':SimpleNamespace(UPDATE_KEY=key.read_bytes(),UPDATE_SEQUENCE=256)}):
                self.assertEqual(m.update_files(p,startup),trusted)
                with self.assertRaises(ValueError):
                    m.update_files(p,startup,key,1)
            s=files['S/Startup-Sequence']
            self.assertIn(b'BOOT >NIL:\nIf EXISTS',s)
            self.assertIn(b'LoadWB\nSYS:C/DirectUpdate CONFIRM >NIL:\n',s)
            for bad in (s,startup*2,b'',b'LoadWB\n'):
                with self.assertRaises(ValueError):
                    m.update_hooks(bad)
