# SPDX-License-Identifier: MPL-2.0
"""Build a CM5 flat image directly from the LE link, BE worker and ARM Mesa."""
from pathlib import Path
import os
import gzip
import hashlib
import re
import struct
import subprocess
import sys

RW = os.getenv("D54") == "1"
BASE = 0x80000
MESA = 0x400000
COW = 0xffffff905b400000

def sha(data):
    return hashlib.sha256(data).hexdigest()

def validate(symbols, layout, le, core, worker):
    names = {line.split()[-1] for line in symbols.splitlines() if line.strip()}
    required = {'enter', 'loader_open42', 'user_host_exception', 'rtg3dV3dExecute',
                'usbPortAccess', 'loader34', 'setup_gl'}
    required.update('__wrap_' + s for s in (
        'StartupPPC', 'direct_emmc_read', 'direct_emmc_write', 'direct_emmc_open',
        'tlsf_init_with_memory', 'tick', 'usbPortAccess'))
    if required - names:
        raise ValueError(f'missing symbols {sorted(required - names)}')
    if ('direct_emmc_write' in names) != RW or 'PPC_Translator' in symbols or 'PPCMainLoopOwn' not in symbols:
        raise ValueError('unsafe writer or mixed PPC engine')
    def region(name):
        match = re.search(r'^\.' + name + r'\s+(0x[\da-f]+)\s+(0x[\da-f]+)', layout, re.M)
        if not match:
            raise ValueError(name)
        start, size = (int(x, 16) for x in match.groups())
        return start, start + size
    base = 0xffffff9050000000
    b, end = region('bss')
    j, meta = region('jitmeta')
    r, rest = region('blockrest')
    if not (region('text')[0] == base and base + len(worker) <= b < end <= base + 0x600000):
        raise ValueError('PPC RAM overlap')
    if not (j == 0xffffff905a800000 and j < meta <= r < rest <= COW):
        raise ValueError('TLSF/JIT/COW overlap')
    if not (le['_start'] == BASE and BASE + len(core) <= le['bss_start'] < le['stack_top'] <= 0x200000):
        raise ValueError('early RAM overlap')
    lo, hi = le['translator'] - BASE, le['translator_end'] - BASE
    if not (0 <= lo < hi <= len(core) and 0 < len(worker) <= 0x100000 and core[lo:hi] == worker):
        raise ValueError('embedded worker mismatch')
    if core[56:60] != b'ARM\x64' or int.from_bytes(core[8:16], 'little') != BASE:
        raise ValueError('bad arm64 header')
    print('PASS direct link, persistent:', RW, 'bytes before COW:', COW-rest)

def load():
    lines = subprocess.check_output(['aarch64-linux-gnu-nm', 'cm5.elf'], text=True)
    le = {s[2]: int(s[0], 16) for line in lines.splitlines() if len(s := line.split()) == 3}
    return (Path('symbols').read_text(), Path('direct.map').read_text(), le,
            Path('core.img').read_bytes(), Path('direct.bin').read_bytes())

def test(data):
    symbols, layout, le, core, worker = data
    bad = re.sub(r'(?m)^\.blockrest\s+0x[\da-f]+', f'.blockrest {COW:#x}', layout)
    wrong = symbols.replace(' direct_emmc_write', ' removed') if RW else symbols+'\n0 T direct_emmc_write'
    for args in [(wrong, *data[1:]),
                 (symbols.replace('__wrap_tick','missing'), *data[1:]),
                 (symbols, bad, *data[2:]),
                 (symbols, layout, dict(le, stack_top=MESA), core, worker),
                 (*data[:-1], worker[:-1])]:
        try:
            validate(*args)
        except ValueError:
            continue
        raise RuntimeError('invalid fixture accepted')
    print('PASS 5 rejected fixtures: writer, wrap, COW, stack, worker')

def pack(core):
    mesa = Path('/inputs/mesa.tar').read_bytes()
    signature = ','.join(map(str, hashlib.sha256(mesa).digest()))
    if not 0 < len(mesa) <= 28*1024*1024 or signature not in Path('../payload.h').read_text():
        raise ValueError('wrong Mesa payload')
    image = bytearray(core.ljust(MESA-BASE, b'\0') + mesa)
    struct.pack_into('<Q', image, 16, len(image))
    import runpy
    image=runpy.run_path(str(Path(__file__).resolve().parents[1]/'hdd/fw-id.py'))['stamp'](image)
    packed = gzip.compress(image, compresslevel=9, mtime=0)
    if gzip.decompress(packed) != image:
        raise ValueError('gzip verification failed')
    Path('AmiPiDirect.img').write_bytes(image)
    Path('AmiPiDirect.gz').write_bytes(packed)
    print('CM5', len(image), len(packed), sha(packed))

if __name__ == '__main__':
    data = load()
    validate(*data)
    if sys.argv[1:] == ['test']:
        test(data)
        image = Path('AmiPiDirect.img').read_bytes()
        import runpy
        check=bytearray(data[3].ljust(MESA-BASE,b'\0')+Path('/inputs/mesa.tar').read_bytes())
        struct.pack_into('<Q',check,16,len(check))
        if image!=runpy.run_path(str(Path(__file__).resolve().parents[1]/'hdd/fw-id.py'))['stamp'](check):
            raise ValueError('firmware stamp')
        if (gzip.decompress(Path('AmiPiDirect.gz').read_bytes()) != image or
            int.from_bytes(image[16:24], 'little') != len(image) or
            image[MESA-BASE:] != Path('/inputs/mesa.tar').read_bytes() or
            image[:16] != data[3][:16]):
            raise ValueError('image round trip')
    else:
        pack(data[3])
