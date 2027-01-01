# SPDX-License-Identifier: MPL-2.0
"""Supervise one offline test. Only a separate, explicit acceptance can promote firmware."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

import firmware_trial as fw
from direct import require


def supervise(stage, out, payload, cache, manifest, signature, key, model, probe, timeout, fallback_probe=None):
    """Probe is a trusted local test command. No command comes from the manifest."""
    require(0 < timeout <= 600 and probe, 'Expected a bounded local boot test')
    fw.check_offline(stage)
    rec=fw.update.verified(manifest,signature,key,model)
    active,target,trial,models=fw.FAMILIES[model[-1]]
    pin=rec['files'][target]
    require(set(models)<=set(rec['models']) and rec['base'][active]!=pin,'Wrong trial')
    with fw.PyFatFS(str(stage),offset=fw.d.m.BOOT_START*512,read_only=True) as fat:
        config=fat.readbytes('config.txt')
    expected={**rec['base'],trial:pin,'tryboot.txt':fw.d.sha(fw.alternate(config,model))}
    require(fw.describe(stage)==expected and fw.update.installed(stage)==rec['installed'],
            'Unrecognized staged image')
    # Publish a verified fallback BEFORE attempting the boot. Even loss of
    # the test host cannot leave the candidate selected for normal boots.
    fw.change_boot(stage,out,payload,cache,manifest,signature,key,model,'cancel')
    ticket=out/'attempt.json'
    with ticket.open('x') as stream:
        json.dump({'model':model,'trial':pin,'fallback':rec['base'][active]},stream)
        stream.flush()
        os.fsync(stream.fileno())
    reason='no desktop confirmation'
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        ack=Path(tmp)/'desktop'
        env=dict(os.environ,DIRECT_TRIAL_IMG=str(stage.resolve()),DIRECT_MODEL=model,
                 DIRECT_TRIAL_FILE=trial,DIRECT_DESKTOP_ACK=str(ack.resolve()))
        try:
            result=subprocess.run(probe,env=env,timeout=timeout,check=False)
            if result.returncode:
                reason='probe exited '+str(result.returncode)
            elif ack.is_file() and not ack.is_symlink() and ack.read_bytes()==(pin+'\n').encode():
                require(fw.describe(stage)==expected,'Trial image changed')
                reason='desktop confirmed, awaiting explicit acceptance'
        except subprocess.TimeoutExpired:
            reason='timeout'
        except OSError:
            reason='cannot launch probe'
    (out/'outcome.txt').write_text(reason+'\n')
    print(reason, 'normal boot remains',rec['base'][active])
    if reason.startswith('desktop confirmed'):
        return True
    if fallback_probe:
        # Never pass the candidate path, its arguments or its ACK to recovery.
        fallback=out/'candidate.img'
        require(fw.describe(fallback)==rec['base'],'Damaged fallback')
        with tempfile.TemporaryDirectory(dir=out) as tmp:
            ack=Path(tmp)/'recovered'
            env=dict(os.environ,DIRECT_TRIAL_IMG=str(fallback.resolve()),DIRECT_MODEL=model,
                     DIRECT_TRIAL_FILE=active,DIRECT_DESKTOP_ACK=str(ack.resolve()))
            subprocess.run([fallback_probe],env=env,timeout=timeout,check=True)
            require(ack.is_file() and not ack.is_symlink() and
                    ack.read_bytes()==(rec['base'][active]+'\n').encode(),
                    'Recovery boot did not confirm the original firmware')
        (out/'recovered.txt').write_text(rec['base'][active]+'\n')
    return False


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('stage','out','payload','cache','manifest','signature','key'):
        parser.add_argument(name,type=Path)
    parser.add_argument('--fallback-probe',type=Path,help='Trusted recovery executable, called once after failure')
    parser.add_argument('model',choices=fw.update.MODELS)
    parser.add_argument('timeout',type=int)
    parser.add_argument('probe',nargs=argparse.REMAINDER)
    raise SystemExit(0 if supervise(**vars(parser.parse_args())) else 2)
