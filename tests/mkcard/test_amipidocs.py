# SPDX-License-Identifier: MPL-2.0
import json
from pathlib import Path
import runpy
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/mkcard'))
import mkcard as m


class AmiPiDocs(unittest.TestCase):
    def test_docs(self):
        names=runpy.run_path(str(ROOT/'Apps/DirectUpdate/doclist.py'))['DOCS']
        self.assertEqual(list(m.doc_pins()),list(names))
        with tempfile.TemporaryDirectory() as tmp:
            tree=Path(tmp)
            prefs=tree/'Prefs/Env-Archive/Sys'
            prefs.mkdir(parents=True)
            for name,kind in (('drawer',2),('ascii',4)):
                (prefs/('def_'+name+'.info')).write_bytes(bytes(48)+bytes([kind]))
            (tree/'.backdrop').write_bytes(b':Other')
            m.install_docs(tree)
            self.assertEqual((tree/'.backdrop').read_bytes(),b':Other\n:AmiPiDocs\n')
            self.assertEqual((tree/'AmiPiDocs.info').read_bytes()[48],2)
            for name,data in m.docs():
                self.assertTrue(name.endswith('.readme'))
                self.assertTrue(data.isascii())
                self.assertGreater(len(data),900)
                self.assertLessEqual(max(map(len,data.splitlines())),76)
                self.assertEqual((tree/'AmiPiDocs'/name).read_bytes(),data)
                self.assertEqual((tree/'AmiPiDocs'/(name+'.info')).read_bytes()[48],4)
            with self.assertRaisesRegex(ValueError,'Existing'):
                m.install_docs(tree)
            with patch.object(m,'DEFAULT',tree/'payload'):
                for name in ('../outside.readme','AmiPiPlay.readme'):
                    (tree/'docpins.json').write_text(json.dumps({name:'0'*64}))
                    with self.assertRaises(ValueError):
                        list(m.docs())


class AppDrawer(unittest.TestCase):
    def test_grouped_icons(self):
        with tempfile.TemporaryDirectory() as tmp:
            tree=Path(tmp)
            for name in [*m.APP_PATHS.values(),'C/IconX','Prefs/Env-Archive/Sys/def_drawer.info']:
                path=tree/name
                path.parent.mkdir(parents=True,exist_ok=True)
                path.write_bytes(bytes(48)+b'\x02')
            (tree/'.backdrop').write_bytes(b':Other\n:Utilities/PIMON\n:Utilities/AmiPiPlay/AmiPiPlay\n:AmiPiDocs\n:AmiPi Apps')
            m.install_app_drawer(tree)
            self.assertEqual((tree/'.backdrop').read_bytes(),b':Other\n:AmiPiDocs\n:AmiPi Apps\n')
            self.assertEqual(len(m.APP_PATHS),9)
            folder=tree/'AmiPi Apps'
            for name,target in m.APP_PATHS.items():
                self.assertIn('SYS:'+target,(folder/name).read_text())
                icon=(folder/(name+'.info')).read_bytes()
                self.assertEqual(icon[48],4)
                self.assertIn(b'C:IconX\0',icon)
            script=(folder/'Install-Amelinium').read_text()
            self.assertIn('Ask ',script)
            self.assertLess(script.index('h.hexdigest()'),script.index('LhA >NIL: x'))
            self.assertIn(b'C:IconX', (folder/'Install-Amelinium.info').read_bytes())
            self.assertIn('Ask ',(folder/'amigentd').read_text())
            self.assertIn('Execute SYS:Utilities/DirectUpdate',(folder/'DirectUpdate').read_text())
            with self.assertRaisesRegex(ValueError,'Existing'):
                m.install_app_drawer(tree)

    def test_partial_install(self):
        files={'C/IconX':b'x','Utilities/PiNet':b'x','Prefs/Env-Archive/Sys/def_drawer.info':bytes(48)+b'\x02'}
        changes=m.app_files(files.get,b':Utilities/PiMon\n:Utilities/PiNet\n')
        self.assertNotIn('AmiPi Apps/PiMon',changes)
        self.assertEqual(changes['.backdrop'],b':Utilities/PiMon\n:AmiPi Apps\n')
