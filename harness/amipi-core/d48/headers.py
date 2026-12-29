# SPDX-License-Identifier: MPL-2.0
"""Only the CPU implementation imports the legacy A64 helpers."""
from pathlib import Path
root = Path(__file__).resolve().parents[3]
for name in ('config.h', 'support.h', 'globals.h', 'tlsf.h', 'mmu.h', 'RegLock.h', 'support_rpi.h'):
    cpu = (root / 'PPC/include' / name).read_bytes()
    board = (root / 'Hardware/include' / name).read_bytes()
    if name == 'support.h':
        cpu = cpu.replace(b'#include "A64.h"\n', b'', 1)
    if name == 'mmu.h':
        board = board.replace(b'/* BCM2712: the cached view', b'/* the cached view', 1)
    if cpu != board:
        raise SystemExit('PPC / platform header drift: ' + name)
print('PASS shared headers; A64.h CPU-only')
