# SPDX-License-Identifier: MPL-2.0
import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/migrate'))
import trial_guard as guard


class TrialGuard(unittest.TestCase):
    def test_only_exact_ack_is_evidence(self):
        pin='1'*64
        rec={'base':{'d2711.img':'0'*64},'files':{'d2711.img':pin},
             'models':['pi4','cm4'],'installed':{}}
        alternate=b'kernel=trial4.img\n'
        expected={**rec['base'],'trial4.img':pin,
                  'tryboot.txt':hashlib.sha256(alternate).hexdigest()}
        def fallback(stage,out,*args):
            self.assertEqual(args[-1],'cancel')
            out.mkdir()
            (out/'candidate.img').write_bytes(b'stable')
        with tempfile.TemporaryDirectory() as tmp, patch.object(guard.fw,'check_offline'), \
             patch.object(guard.fw.update,'verified',return_value=rec), \
             patch.object(guard.fw.update,'installed',return_value={}), \
             patch.object(guard.fw,'describe',return_value=expected), \
             patch.object(guard.fw,'PyFatFS') as fs,patch.object(guard.fw,'change_boot',fallback):
            fs.return_value.__enter__.return_value.readbytes.return_value=b'kernel=d2711.img\n'
            rescue=Path(tmp)/'rescue'
            rescue.write_text('#!'+sys.executable+'\nimport os\nfrom pathlib import Path\n'
                'assert os.environ["DIRECT_TRIAL_FILE"]=="d2711.img"\n'
                'assert Path(os.environ["DIRECT_TRIAL_IMG"]).read_bytes()==b"stable"\n'
                'Path(os.environ["DIRECT_DESKTOP_ACK"]).write_text("0"*64+"\\n")\n')
            rescue.chmod(0o700)
            original=guard.fw.describe
            original.side_effect=lambda p: rec['base'] if p.name=='candidate.img' else expected
            for i,probe in enumerate(['pass','raise SystemExit(4)','import time;time.sleep(3)',
                'save("wrong")','save("'+pin+'")']):
                out=Path(tmp)/str(i)
                code='import os\ndef save(s):open(os.environ["DIRECT_DESKTOP_ACK"],"w").write(s+"\\n")\n'+probe
                args=(Path(tmp),out,None,None,None,None,None,'cm4',[sys.executable,'-c',code],1,rescue)
                self.assertEqual(guard.supervise(*args),i==4)
                self.assertEqual((out/'recovered.txt').exists(),i!=4)
                self.assertEqual((out/'candidate.img').read_bytes(),b'stable')
                with self.assertRaises(FileExistsError):
                    guard.supervise(*args)
