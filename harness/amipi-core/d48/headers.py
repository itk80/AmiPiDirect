# SPDX-License-Identifier: MPL-2.0
"""Shared hardware headers must resolve to the standalone CPU contracts."""
from pathlib import Path
root = Path(__file__).resolve().parents[3]
for name in ('config.h', 'support.h', 'globals.h', 'tlsf.h', 'mmu.h'):
    target = root/'PPC/include'/name
    board = root/'Hardware/include'/name
    if not target.is_file() or board.read_text().splitlines()[1:] != [f'#include "../../PPC/include/{name}"']:
        raise SystemExit('Platform header does not forward to PPC: ' + name)
for path in ('PPC/start.cpp', 'PPC/include/RegLock.h', 'PPC/include/devicetree.h'):
    if (root/path).exists():
        raise SystemExit('Legacy dependency: ' + path)
print('PASS single set of Direct headers')
