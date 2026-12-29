# SPDX-License-Identifier: MPL-2.0
"""Audit the AArch64 objdump -d output of a linked CM5 direct.elf."""
import re
import sys
from pathlib import Path


def audit(text):
    bodies = {}
    func = None
    for line in text.splitlines():
        label = re.match(r'^\w+ <(.*)>:', line)
        if label:
            func = label[1]
            bodies[func] = []
        ins = re.match(r'^\w+:\s+[0-9a-f]{8}\s+(.+)', line)
        if not ins or not func:
            continue
        op = ' '.join(ins[1].split('<')[0].split())
        bodies[func].append(op)
        if re.search(r'\b[bhsdqv](?:19|2[0-6])\b', op):
            if func not in ('user_enter','user_back','trap') or not re.match(r'(?:stp|ldp|str|ldr) q', op):
                raise ValueError((func,op))

    for func,op,reg in [('user_enter','stp','mrs'),('user_back','ldp','msr')]:
        code=bodies[func]
        for i in range(8,32,2):
            suffix = ', #'+str((i-8)*16) if i>8 else ''
            if f'{op} q{i}, q{i+1}, [x10{suffix}]' not in code:
                raise ValueError((func,i))
        for field in ('fpcr','fpsr'):
            if not any(x.startswith(reg+' ') and field in x for x in code):
                raise ValueError((func,field))

    for i in range(8,16,2):
        for op in ('stp','ldp'):
            if not any(x.startswith(f'{op} d{i}, d{i+1}, [') for x in bodies['ppc_run']):
                raise ValueError(('ppc_run',op,i))
    for i in range(32):
        for op in ('str','ldr'):
            if f'{op} q{i}, [sp, #{256+16*i}]' not in bodies['trap']:
                raise ValueError(('trap',op,i))
    for fn in ('timer','__wrap_tick','tick'):
        for op in bodies[fn]:
            if re.search(r'\b(?:[bhsdqv]\d+|fpsr|fpcr)\b',op):
                raise ValueError((fn,op))
    print('PASS trap q0-q31, user q8-q31 and FP controls, reserved lanes, timer/tick')


if __name__ == '__main__':
    audit(Path(sys.argv[1]).read_text())
