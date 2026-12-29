# SPDX-License-Identifier: MPL-2.0
"""Verify the ARM handoff without linking a JIT or executing a guest."""
import subprocess
from pathlib import Path
def run(*args):
    return subprocess.check_output(args, text=True)
def check(name, endian, required):
    lib = 'libdirect_' + name + '.a'
    members = run('aarch64-linux-gnu-ar', 't', lib).splitlines()
    if not members or len(set(members)) != len(members):
        raise SystemExit('Empty archive or duplicate object: ' + lib)
    data = [x for x in run('aarch64-linux-gnu-readelf', '-h', lib).splitlines() if 'Data:' in x]
    if len(data) != len(members) or not all(endian + ' endian' in x for x in data):
        raise SystemExit('Wrong byte order: ' + lib)
    # Detect duplicate globals. Do not feed this temporary link to D48:
    # the final link must see separate sections and --wrap relocations.
    obj = name + '-check.o'
    run('aarch64-linux-gnu-ld', '-EB' if name == 'be' else '-EL',
        '-r', '--whole-archive', lib, '-o', obj)
    symbols = run('aarch64-linux-gnu-nm', '-g', '--defined-only', obj)
    missing = set(required.split()) - {x.split()[-1] for x in symbols.splitlines() if x}
    if missing:
        raise SystemExit(f'{lib} missing {sorted(missing)}')
    Path(name + '-imports.txt').write_text(run('aarch64-linux-gnu-nm', '-u', obj))
    print('PASS', lib, len(members), 'objects')
check('be', 'big', 'direct_emmc_open direct_emmc_read __wrap_direct_emmc_write loader_open42 loader34 __wrap_usbPortAccess usbPortAccess user_host_exception rtg3dV3dExecute sha256_vector')
check('le', 'little', 'start31 service30 scan_start usbDwc2Init' +
      (' worker_start pad_poll rp_start configure_ps32 sha256_vector' if Path('/inputs/mesa.tar').is_file() else ''))
