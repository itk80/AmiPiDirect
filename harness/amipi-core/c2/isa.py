# SPDX-License-Identifier: MPL-2.0
"""Reject known A76-only code generation in A72 diagnostics."""
import re
import subprocess
import sys

for path in sys.argv[1:]:
    if path.rsplit('/', 1)[-1] == 'run.elf':
        symbols = subprocess.check_output(['aarch64-linux-gnu-nm', '-S', path], text=True)
        match = re.search(r'^([0-9a-f]+)\s+([0-9a-f]+)\s+\w host4$', symbols, re.M)
        if not match:
            raise ValueError('missing host4 DMA arena')
        base, size = (int(field, 16) for field in match.groups())
        if base & 0xffff or base < 0x200000 or not size or base + size > 0x400000:
            raise ValueError(f'VL805 DMA range or alignment: {base:#x}+{size:#x}')
        print(f'VL805 DMA OK: {base:#x}+{size:#x}')
    code = subprocess.check_output(['aarch64-linux-gnu-objdump','-d','--no-show-raw-insn',path],text=True)
    ops = re.findall(r'^\s*[0-9a-f]+:\s+([a-z0-9.]+)',code,re.M)
    late = sorted({op for op in ops if re.match(
        r'smc|ldap[ru]|stlur|(?:ld|st)(?:add|clr|eor|set|smax|smin|umax|umin)|swp|cas|pac|aut|retaa|retab|sqrdml',op)})
    if not ops or late:
        raise ValueError((path, late))
    print(path, len(ops), 'instructions checked')
