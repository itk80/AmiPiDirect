# SPDX-License-Identifier: MPL-2.0
from pathlib import Path
import tempfile
import sys
import unittest
from unittest.mock import patch, Mock

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/migrate'))
import direct as d


class PlayMigration(unittest.TestCase):
    def test_new_only(self):
        vol=Mock()
        vol.get_path_name.return_value=None
        files={'Kickstart/kernel':b'kernel',
               'Kickstart/KickLayout-A1200':b'MODULE Kickstart/amigappc-sd.device\nMODULE Kickstart/amigappc-usb.device\n',
               d.USER:b'', 'S/Startup-Sequence':b'; AmiPi603',
               'Kickstart/diskboot.config':b'amigappc-sd.device 1 1\n',
               d.NETWORK:b'device=amigappc-net.device\n','.backdrop':b':MyTool\n'}
        with tempfile.TemporaryDirectory() as tmp, patch.object(d.m,'KERNEL',d.sha(b'kernel')), patch.object(d,'get',side_effect=lambda v,k:files.get(k)):
            p=Path(tmp)
            for k in (*d.TARGETS,*d.m.PLAY):
                (p/k).write_bytes(k.encode())
            changes=d.plan(vol,p,True)
            self.assertEqual(changes['Utilities/AmiPiPlay/Emulator/puae'],b'puae')
            self.assertEqual(changes['.backdrop'],b':MyTool\n:Utilities/AmiPiPlay/AmiPiPlay\n')
            self.assertFalse(any('WHDSaves' in k or 'AmiPiPlay.cfg' in k for k in changes))
            self.assertEqual(changes[d.NETWORK],files[d.NETWORK])
            files[d.NETWORK]=b'device=amigappc-ethernet.device\nunit=0\n'
            corrected=d.plan(vol,p,True)
            self.assertEqual(corrected[d.NETWORK],b'device=amigappc-net.device\nunit=0\n')
            self.assertEqual(corrected['C/DirectNV'],b'DirectNV')
            self.assertEqual(corrected['S/NVData'],b'NVData')
            startup=corrected[d.USER].decode()
            self.assertEqual(d.startup(startup).count(d.m.NV_BLOCK),1)
            files['S/NVData']=b'user mountlist'
            with self.assertRaisesRegex(ValueError,'Conflicting file'):
                d.plan(vol,p,True)
            del files['S/NVData']
            vol.get_path_name.return_value=True
            with self.assertRaisesRegex(ValueError,'already installed'):
                d.plan(vol,p,True)
