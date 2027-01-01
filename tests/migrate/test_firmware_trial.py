# SPDX-License-Identifier: MPL-2.0
from pathlib import Path
import json
import subprocess as sp
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/migrate'))
import firmware_trial as f


class Trial(unittest.TestCase):
    def test_select(self):
        sample=b'[pi4]\nkernel=d2711.img\n[pi5]\nkernel=direct.gz\n[cm5]\nkernel=direct.gz\n'
        for model in ('pi4','cm4','pi5','cm5'):
            active,_,trial,_=f.FAMILIES[model[-1]]
            self.assertEqual(f.alternate(sample,model),sample.replace(active.encode(),trial.encode()))
            with self.assertRaises(ValueError):
                f.alternate(sample+sample,model)

    def test_signed(self):
        with tempfile.TemporaryDirectory() as tmp:
            work=Path(tmp)
            def run(*cmd):
                sp.run(['openssl',*cmd],cwd=work,check=True,capture_output=True)
            for name in ('trusted','other'):
                run('genpkey','-algorithm','ED25519','-out',name)
                run('pkey','-in',name,'-pubout','-out',name+'.pub')
            desc=work/'bundle'
            sig=work/'signature'
            key=work/'trusted.pub'
            record=dict(product='AmiPiDirect',abi=f.update.ABI,storage='sd-emmc',
                        models=['pi4','cm4'],version=(ROOT/'VERSION').read_text().strip(),
                        base={'d2711.img':'0'*64},
                        files=dict.fromkeys(f.d.m.PAYLOAD+f.d.m.UNIVERSAL,'1'*64))
            def sign():
                desc.write_text(json.dumps(record))
                run('pkeyutl','-sign','-inkey','trusted','-rawin','-in','bundle','-out','signature')
            sign()
            self.assertEqual(f.update.verified(desc,sig,key,'cm4'),record)
            with self.assertRaises(sp.CalledProcessError):
                f.update.verified(desc,sig,work/'other.pub','cm4')
            with self.assertRaises(ValueError):
                f.update.verified(desc,sig,key,'cm5')
            with patch.object(f,'check_offline'),patch.object(f.d,'transaction') as tx:
                with self.assertRaises(ValueError):
                    f.change_boot(None,None,None,None,desc,sig,key,'cm4','accept','0'*64)
                tx.assert_not_called()
            desc.write_bytes(desc.read_bytes()+b' ')
            with self.assertRaises(sp.CalledProcessError):
                f.update.verified(desc,sig,key,'cm4')
            record['version']='wrong'
            sign()
            with self.assertRaises(ValueError):
                f.update.verified(desc,sig,key,'cm4')

    def test_interrupted_staging_does_not_publish(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp)/'source.img'
            out = Path(tmp)/'new'
            src.write_bytes(b'original')
            def interrupt(candidate, scratch):
                candidate.write_bytes(b'incomplete')
                raise InterruptedError('power failure before FAT readback')
            with patch.object(f.d, 'inspect', return_value={}):
                with self.assertRaises(InterruptedError):
                    f.d.transaction(src, out, interrupt)
            self.assertEqual(src.read_bytes(), b'original')
            self.assertEqual(list(out.iterdir()), [])
