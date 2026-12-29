# SPDX-License-Identifier: MPL-2.0
"""Exercise real D15 launch and all three worker entry paths without an OS."""
import hashlib
from pathlib import Path
import subprocess as sp
import sys
import tempfile

c = Path(__file__).resolve().parents[1]
src = c.parents[1]
dtb = Path(sys.argv[1]).resolve()

with tempfile.TemporaryDirectory() as work:
    def run(*cmd):
        return sp.check_output(cmd,cwd=work,text=True)

    def put(*args):
        run('fdtput','-t','x','banks.dtb',*args)

    Path(work,'banks.dtb').write_bytes(dtb.read_bytes())
    put('/memory@0','reg','0','0','3c000000','0','40000000','40000000')
    digest = ','.join(map(str,hashlib.sha256(bytes(1)).digest()))
    Path(work,'payload.h').write_text('#define MESA_TAR 1\n#define PAGES 0\n#define SEED 4\n'
        '#define TOTAL 11337733\nstatic const unsigned char expected[32]={'+digest+'};\n')
    Path(work,'probe.S').write_text('''mrs x0,mpidr_el1
and w0,w0,#0xff
mov x1,#0x68200000
add x1,x1,#0x1000
str w0,[x1,#0x68]
dsb sy
1: wfe
b 1b
''')
    run('aarch64-linux-gnu-as','probe.S','-o','probe.o')
    run('aarch64-linux-gnu-objcopy','-O','binary','probe.o','direct.bin')
    run('aarch64-linux-gnu-gcc','-mcpu=cortex-a72','-mno-outline-atomics','-mstrict-align',
        '-ffreestanding','-fno-stack-protector','-mgeneral-regs-only','-nostdlib','-O2',
        '-Wall','-Werror','-Wno-unused-function','-static','-Wl,--build-id=none',
        '-DCORE_2711','-DCM5_BOOT','-DD12','-DD15','-DD18','-DD20=1584','-DD22','-DD34',
        '-DCORE_DISPLAY','-DC2_IRQ_TEST','-I.', '-I'+str(src/'Hardware/include'),
        '-I'+str(src/'Hardware/bcm2712'),'-T',c/'d14.ld',c/'d14.S',c/'start.S',c/'el1.c',
        c/'d15/worker.S',c/'d15/worker.c',c/'c2/direct.c',src/'Hardware/loader/hash.c','-o','launch')
    run('aarch64-linux-gnu-objcopy','-O','binary','launch','launch.img')
    print(run('python3',c/'c2/isa.py','launch'))
    try:
        sp.run(['qemu-system-aarch64','-M','raspi4b','-m','2G','-display','none','-nic','none',
                '-serial','stdio','-dtb',dtb,'-kernel','launch.img','-device',
                'loader,file=banks.dtb,addr=0x300000,force-raw=on'],cwd=work,
               capture_output=True,check=True,timeout=4)
    except sp.TimeoutExpired as e:
        lines=(e.stdout or b'').decode().splitlines()
        print(lines)
        assert lines[-5:]==['START PPC','SCAN CPU2','CPU3 WAIT','SPIN OK','DIRECT SPIN PASS']
    else:
        raise RuntimeError('unexpected QEMU exit')
