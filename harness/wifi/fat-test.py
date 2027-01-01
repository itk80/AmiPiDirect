#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Build a disposable Wi-Fi boot FAT from a private SD/eMMC kit and verify it."""
import argparse
import hashlib
from pathlib import Path
import sys
import tempfile
from pyfatfs.PyFatFS import PyFatFS
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/mkcard'))
import mkcard as m
from stage import pack

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('payload','boot','radio','fw4','fw5'):
        parser.add_argument('--'+key,type=Path,required=True)
    args=parser.parse_args()
    files={k:(args.boot/k).read_bytes() for k in m.firmware_fetch.PINS['boot']}
    radio=pack(args.radio)
    print('Private radio',len(radio),hashlib.sha256(radio).hexdigest())
    for storage in ('sd','emmc'):
        with tempfile.TemporaryDirectory() as temp:
            boot=Path(temp)/'boot'
            boot.mkdir()
            m.boot_tree(args.payload,boot,files,storage,False)
            config=(boot/'config.txt').read_text('ascii')
            line='initramfs mesa4.tar 0x02000000'
            assert config.count(line)==1 and config.count('kernel=direct.gz')==2
            mesa=(boot/'mesa4.tar').read_bytes()
            assert 0<len(mesa)<=28*1024*1024
            (boot/'mesa4.tar').unlink()
            (boot/'wifi4.bin').write_bytes(mesa.ljust(28*1024*1024,b'\0')+radio)
            (boot/'wifi5.bin').write_bytes(radio)
            (boot/'d2711.img').write_bytes(args.fw4.read_bytes())
            (boot/'direct.gz').write_bytes(args.fw5.read_bytes())
            config=config.replace(line,'initramfs wifi4.bin 0x02000000').replace(
                '[pi5]\n','[pi5]\ninitramfs wifi5.bin 0x03c00000\n')
            (boot/'config.txt').write_text(config,encoding='ascii')
            fat=Path(temp)/'boot.fat'
            m.fat_image(fat,boot)
            with PyFatFS(str(fat),read_only=True) as f:
                for p in boot.rglob('*'):
                    if p.is_file():
                        assert f.readbytes(p.relative_to(boot).as_posix())==p.read_bytes(),p.name
                assert f.readbytes('wifi4.bin')[28*1024*1024:]==f.readbytes('wifi5.bin')
                assert f.readbytes('wifi4.bin')[:len(mesa)]==mesa
                print('PASS',storage,'FAT readback, both kernels, Mesa and SDIO')
if __name__=='__main__':
    main()
