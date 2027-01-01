# SPDX-License-Identifier: MPL-2.0
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/mkcard'))
import mkcard as m


class Play(unittest.TestCase):
    def test_install(self):
        with tempfile.TemporaryDirectory() as d:
            base=Path(d)
            system=base/'system'
            system.mkdir()
            pins={}
            for name in m.PAYLOAD+m.UNIVERSAL+m.PLAY:
                data=name.encode()
                pins[name]=hashlib.sha256(data).hexdigest()
                (base/name).write_bytes(data)
            (base/'payload.json').write_text(json.dumps(pins))
            m.verify(base)
            for _ in range(2):
                m.install_play(system,base)
            app=system/m.PLAY_DIR
            self.assertEqual([x.name for x in (app/'Emulator').iterdir()],['puae'])
            self.assertEqual((app/'Emulator/puae').read_bytes(),b'puae')
            self.assertEqual((app/'AmiPiPlay.info').read_bytes(),m.direct_icons.icon('AmiPiPlay'))
            self.assertEqual((system/'.backdrop').read_bytes(),b':Utilities/AmiPiPlay/AmiPiPlay\n')
            for name in m.PLAY:
                self.assertTrue((app/('Emulator' if name=='puae' else '')/name).is_file())
                (base/name).write_bytes(b'wrong')
                with self.assertRaises(ValueError):
                    m.verify(base)
                (base/name).write_bytes(name.encode())
            del pins['PUAE-source.tar.gz']
            (base/'payload.json').write_text(json.dumps(pins))
            with self.assertRaises(ValueError):
                m.verify(base)
