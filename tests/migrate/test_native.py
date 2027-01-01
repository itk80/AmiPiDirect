# SPDX-License-Identifier: MPL-2.0
import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/migrate'))
import native

class Guard(unittest.TestCase):
    seq=b'If EXISTS S:User-Startup\n Execute S:User-Startup\nEndIf\nLoadWB\nEndCLI >NIL:\n'
    def test_position(self):
        data=native.hooks(self.seq)
        self.assertEqual(native.hooks(data),data)
        self.assertTrue(data.startswith(native.HOOK))
        self.assertIn(b'LoadWB\n'+native.ACK,data)
    def test_unsafe(self):
        for bad in (None,self.seq*2,self.seq.replace(b'LoadWB',b'Other'),
                    self.seq+native.HOOK,self.seq+b'DirectUpdate STAGE\n',
                    b'\nLoadWB\nIf EXISTS S:User-Startup\n'):
            with self.assertRaises(ValueError):
                native.hooks(bad)

    def test_updater_pin_and_format(self):
        from unittest.mock import patch
        program=b'\x7fELF\x01\x02'+bytes(12)+b'\x00\x14$VER: DirectUpdate 1.0'
        with patch.object(Path,'read_text',return_value=native.sha(program)+'  DirectUpdate\n'):
            native.check_program(program)
            self.assertRaisesRegex(ValueError,'Unreviewed',native.check_program,program+b'x')
        with patch.object(Path,'read_text',return_value=native.sha(b'bad')+'  DirectUpdate\n'):
            self.assertRaisesRegex(ValueError,'Expected OS4',native.check_program,b'bad')

    def test_existing_installation(self):
        from unittest.mock import patch, Mock
        import tempfile
        import hashlib
        import json
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            (p/'Trusted.pub').write_bytes(bytes(range(32)))
            (p/'DirectUpdate').write_bytes(b'test')
            for name in ('UpdateStatus','UpdateStatus.info'):
                (p/name).write_bytes(b'ui')
            files={native.STARTUP:self.seq,native.PROGRAM:b'test',native.USER:b'LIBS:Picasso96/DirectInit',
                   'DirectUpdate/Lock':b'1','DirectUpdate/Serial':bytes.fromhex('00000027')}
            vol=Mock()
            entry=Mock()
            vol.get_path_name.return_value.get_entries.return_value=[entry]
            filename=entry.get_file_name.return_value
            pins={n:hashlib.sha256(b'ui').hexdigest() for n in ('UpdateStatus','UpdateStatus.info')}
            with patch.object(native,'get',side_effect=lambda v,k:files.get(k)), \
                 patch.object(native,'check_program'), patch.object(Path,'read_text',return_value=json.dumps(pins)):
                args=vol,p/'DirectUpdate',p,p/'Trusted.pub'
                filename.get_name.return_value=native.FSString('Trial')
                with self.assertRaisesRegex(ValueError,'Archive'):
                    native.prepare(*args)
                filename.get_name.return_value=native.FSString('Backup1')
                self.assertEqual(native.prepare(*args)['DirectUpdate/Serial'],files['DirectUpdate/Serial'])
                files['DirectUpdate/Trusted.pub']=b'X'*32
                with self.assertRaisesRegex(ValueError,'rotation'):
                    native.prepare(*args)
