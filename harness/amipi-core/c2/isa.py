# SPDX-License-Identifier: MPL-2.0
"""Reject known A76-only code generation in A72 diagnostics."""
import re
import subprocess
import sys

for path in sys.argv[1:]:
    code = subprocess.check_output(['aarch64-linux-gnu-objdump','-d','--no-show-raw-insn',path],text=True)
    ops = re.findall(r'^\s*[0-9a-f]+:\s+([a-z0-9.]+)',code,re.M)
    late = sorted({op for op in ops if re.match(
        r'smc|ldap[ru]|stlur|(?:ld|st)(?:add|clr|eor|set|smax|smin|umax|umin)|swp|cas|pac|aut|retaa|retab|sqrdml',op)})
    if not ops or late:
        raise ValueError((path, late))
    print(path, len(ops), 'instructions checked')
