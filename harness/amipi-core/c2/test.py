# SPDX-License-Identifier: MPL-2.0
"""Bounded offline Pi 4 system tests. No disks or network."""
from pathlib import Path
import subprocess as sp
import sys
import tempfile

normal, fixture, dtb = sys.argv[1:]


def boot(image, extra, expected):
    cmd = ['qemu-system-aarch64', '-M', 'raspi4b', '-m', '2G', '-nic', 'none',
           '-display', 'none', '-serial', 'stdio', '-kernel', image, '-dtb', dtb]
    if extra:
        cmd.extend(['-device', f'loader,file={extra},addr=0x300000,force-raw=on'])
    try:
        result = sp.run(cmd, capture_output=True, timeout=1.2)
        raise RuntimeError(result.stderr)
    except sp.TimeoutExpired as e:
        lines = (e.stdout or b'').decode().splitlines()
    if expected == 'reject':
        assert lines[-2:] == ['FDT FAIL','SMP FAIL'] and not any('EL1 CPU' in x for x in lines), lines
    else:
        suffix = ['EL1 CPU 00000401','EL1 CPU 00000402','EL1 CPU 00000403']
        if expected == 'OK':
            suffix.extend(['CPU1 HIGH OK','WORKER 00000002','CPU1 IRQ OK'])
        suffix.extend(['SMP PASS','D14 PASS'])
        assert lines[-len(suffix):] == suffix and 'RAM MAP '+expected in lines, lines
        assert 'GICD FF841000' in lines and 'GICC FF842000' in lines, lines
    print('PASS', expected, lines[-6:])


boot(normal,None,'BLOCK')
with tempfile.TemporaryDirectory() as tmp:
    tree = Path(tmp)/'test.dtb'
    tree.write_bytes(Path(dtb).read_bytes())
    def put(*args):
        sp.run(['fdtput','-t','x',tree,*args],check=True)
    put('/memory@0','reg','0','0','3c000000','0','40000000','40000000')
    boot(fixture,tree,'OK')
    sp.run(['fdtput','-c',tree,'/reserved-memory/busy@44000000'],check=True)
    put('/reserved-memory/busy@44000000','reg','0','44000000','1000')
    boot(fixture,tree,'BLOCK')
    put('/cpus/cpu@2','cpu-release-addr','0','e0')
    boot(fixture,tree,'reject')
