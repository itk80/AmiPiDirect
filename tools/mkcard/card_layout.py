# SPDX-License-Identifier: MPL-2.0
"""Amiga volume sizes in MiB, excluding the boot area and RDB metadata."""
import re
import rdb_order

DEFAULT = (2046, 2048)
MAX_PARTS = 8
RDB = 2
MAX_AREA = (1 << 20) - 1  # bit 31 selects the FAT unit in the sector protocol
BOOT = 128


def volume(i):
    return 'System' if i == 0 else 'Work' if i == 1 else f'Work{i}'


def parse(text, direct=False):
    fields = [item.strip() for item in text.split(',')]
    if not 1 <= len(fields) <= MAX_PARTS:
        raise ValueError(f'Choose 1 to {MAX_PARTS} partitions.')
    for i, field in enumerate(fields):
        if not field.isascii() or not field.isdecimal() or len(field) > 7:
            raise ValueError(f'DH{i} needs a whole number of MiB.')
        minimum = 1 if i == 0 else 16
        if int(field) < minimum:
            raise ValueError(f'DH{i} needs at least {minimum} MiB.')
    sizes = tuple(map(int, fields))
    limit = MAX_AREA - RDB
    if sum(sizes) > limit:
        raise ValueError(f'Over by {sum(sizes)-limit} MiB. Maximum total is {limit} MiB.')
    return sizes


def describe(sizes, direct=False):
    area = RDB + sum(sizes)
    unit = 'volume' if len(sizes) == 1 else 'volumes'
    return f'{len(sizes)} {unit}  •  {sum(sizes)} MiB  •  IMG {BOOT+area} MiB'


def labels(text, count):
    names = tuple(volume(i) for i in range(count)) if text is None else tuple(text.split(','))
    if len(names) != count or names[0] != 'System':
        raise ValueError('Specify one label per volume, starting with System.')
    if len({name.lower() for name in names}) != count:
        raise ValueError('Volume names must be unique.')
    for name in names[1:]:
        if (not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_. -]{0,29}', name) or name.endswith(' ')
                or re.fullmatch(r'(?i)DH[0-9]+|SYS|RAM|NIL|ENV|ENVARC|DEVS|LIBS|T|C|S|L|FONTS|PROGDIR', name)):
            raise ValueError('Choose a valid, non-reserved data volume name (1–30 characters).')
    return names


def capacity_mib(text):
    text = text.strip()
    if not text:
        return None
    if re.fullmatch(r'[1-9][0-9]{0,3} GB', text):
        return int(text[:-3])*10**9 // (1 << 20)
    if not re.fullmatch(r'[1-9][0-9]{0,6}', text):
        raise ValueError('Enter usable capacity in whole MiB or select a GB preset.')
    return int(text)


def remaining(capacity, sizes):
    free = capacity - BOOT - RDB - sum(sizes)
    if free < 0:
        raise ValueError(f'Image exceeds target capacity by {-free} MiB.')
    return free


def check_payload(tree, size):
    # Fast lower bound. The formatter and actual file writes also check FFS overhead.
    total = sum(p.stat().st_size for p in tree.rglob('*') if p.is_file())
    if total >= size << 20:
        raise ValueError(f'System files alone need {(total+1048575)//1048576} MiB. Increase DH0 for FFS metadata.')


def commands(ffs, sizes, area):
    cmd = ['create', f'chs={area*4},16,32', '+', 'init', 'rdb_cyls=8', '+',
           'fsadd', str(ffs), 'dostype=DOS7', 'version=53.2']
    start = RDB * 4
    for i, size in enumerate(sizes):
        end = start + size * 4
        cmd += ['+', 'add', f'start={start}', f'end={end-1}', f'name=DH{i}', 'dostype=DOS7']
        if not i:
            cmd += ['bootable=true', 'pri=5']
        start = end
    return cmd


def verify(path, sizes, area, names=None):
    """Read back the PART chain and filesystem signatures before publishing."""
    if path.stat().st_size != area << 20:
        raise ValueError('Wrong Amiga disk length')
    with path.open('rb') as stream:
        blocks, order = rdb_order.layout(stream)
        parts = [blocks[n] for n in order if blocks[n][:4] == b'PART']
        if len(parts) != len(sizes):
            raise ValueError('Wrong partition count')
        start = RDB
        for i, (part, size) in enumerate(zip(parts, sizes)):
            stream.seek(start << 20)
            if (part[37:37+part[36]] != f'DH{i}'.encode() or
                    rdb_order.word(part, 5) & 3 != int(i == 0) or
                    (i == 0 and rdb_order.word(part, 47) != 5) or
                    rdb_order.word(part, 35) * rdb_order.word(part, 37) != 512 or
                    rdb_order.word(part, 41) != start * 4 or
                    rdb_order.word(part, 42) != (start+size)*4-1 or
                    part[192:196] != b'DOS\x07' or start + size > area or
                    stream.read(4) != b'DOS\x07'):
                raise ValueError(f'Invalid geometry or filesystem on DH{i}')
            # DOS7 with 512-byte blocks stores the volume name in the middle block.
            stream.seek((start << 20) + (size << 19) + 432)
            label = (names[i] if names else volume(i)).encode('ascii')
            if stream.read(1+len(label)) != bytes([len(label)]) + label:
                raise ValueError(f'Unexpected filesystem label on DH{i}')
            start += size


def preview(sizes, target, compact, grow):
    if not compact:
        return describe(sizes)
    label = f'DH{len(sizes)-1} uses remaining space' if grow else f'{sum(sizes[1:])} MiB data'
    return f'IMG {BOOT+RDB+sizes[0]} MiB  •  First boot: {label}'


def edit(parent, initial, initial_names, initial_target, modes=None):
    import tkinter as tk
    from tkinter import ttk

    win = tk.Toplevel(parent)
    win.title('Amiga partitions')
    win.transient(parent)
    box = ttk.Frame(win, padding=16)
    box.grid()
    target = tk.StringVar(win, value=initial_target)
    count = tk.IntVar(win, value=len(initial))
    values = [tk.StringVar(win, value=str(n)) for n in initial + (256,)*(MAX_PARTS-len(initial))]
    names = [tk.StringVar(win, value=initial_names[i] if i<len(initial) else volume(i)) for i in range(MAX_PARTS)]
    result = initial, initial_names, initial_target
    ttk.Label(box, text='Target capacity').grid(row=0, column=0, sticky='w')
    ttk.Combobox(box, textvariable=target, width=14,
                 values=['']+[f'{n} GB' for n in (8,16,32,64,128,256,512)]).grid(row=0,column=1,sticky='w')
    ttk.Label(box, text='GB preset or exact MiB').grid(row=0,column=2,sticky='e')
    ttk.Label(box, text='GB presets use nominal capacity. Enter actual MiB before filling the card.\n'
              'Leave blank for automatic IMG size. System suggestion: 2046 MiB.').grid(
        row=1, columnspan=3, sticky='w', pady=6)
    ttk.Label(box, text='Partitions').grid(row=2, column=0, sticky='w')
    ttk.Combobox(box, state='readonly', textvariable=count, width=6,
                 values=list(range(1, MAX_PARTS+1))).grid(row=2, column=1, sticky='w')
    ttk.Label(box, text='Size (MiB)').grid(row=2, column=2, sticky='e')
    rows = []
    for i, value in enumerate(values):
        row = (ttk.Label(box, text=f'DH{i}'), ttk.Entry(box, textvariable=names[i], width=22),
               ttk.Entry(box, textvariable=value, width=14, justify='right'))
        rows.append(row)
        for col, widget in enumerate(row):
            widget.grid(row=i+3, column=col, sticky='e' if col == 2 else 'w', pady=2)
    rows[0][1].state(['readonly'])
    chart = tk.Canvas(box, height=16, width=480, highlightthickness=0, background='#64748b')
    chart.grid(row=11, columnspan=3, sticky='ew', pady=(8,0))
    status = tk.StringVar(win)
    ttk.Label(box, textvariable=status, wraplength=500).grid(row=12, columnspan=3, sticky='w', pady=8)
    compact = tk.BooleanVar(win, value=bool(modes and modes[0]))
    grow = tk.BooleanVar(win, value=bool(modes and modes[1]))
    options = ttk.Frame(box)
    options.grid(row=13,columnspan=3,sticky='w')
    small = ttk.Checkbutton(options,text='Compact IMG — create data volumes on first boot',variable=compact)
    last = ttk.Checkbutton(options,text='Use all remaining space for the last data volume',variable=grow)
    if modes is not None:
        small.pack(anchor='w')
        last.pack(anchor='w')
    actions = ttk.Frame(box)
    actions.grid(row=14, columnspan=3, sticky='e')

    def read(items):
        if any(',' in v.get() for v in items):
            raise ValueError('Enter one size per row in MiB.')
        return parse(','.join(v.get() for v in items)) if items else ()

    def update(*_):
        n = count.get()
        for i, row in enumerate(rows):
            for widget in row:
                widget.state(['!disabled' if i < n else 'disabled'])
        small.state(['!disabled' if n>1 else 'disabled'])
        last.state(['!disabled' if n>1 and compact.get() else 'disabled'])
        if n==1 and compact.get():
            compact.set(False)
        if not compact.get() and grow.get():
            grow.set(False)
        if grow.get():
            rows[n-1][2].state(['disabled'])
        chart.delete('all')
        fill.state(['disabled'])
        split.state(['disabled'])
        try:
            cap = capacity_mib(target.get())
            if cap and not grow.get():
                split.state(['!disabled'])
                fill.state(['!disabled'])
            sizes = read(values[:n-1])+(16,) if grow.get() else read(values[:n])
            if cap and grow.get():
                available = remaining(cap,sizes[:-1])
                remaining(cap,sizes)
                sizes = parse(','.join(map(str,sizes[:-1]+(available,))))
            labels(','.join(v.get() for v in names[:n]), n)
            extra = f'  •  {remaining(cap, sizes)} MiB free' if cap else ''
        except ValueError as exc:
            status.set(str(exc)+'\n')
            apply.state(['disabled'])
        else:
            if grow.get():
                extra = f'  •  DH{n-1} est. {sizes[-1]} MiB' if cap else '  •  Size detected on boot'
            status.set(preview(sizes,cap,compact.get(),grow.get())+'\n128 MiB reserved for boot (126 MiB FAT) + 2 MiB RDB'+extra)
            width = max(chart.winfo_width(), 480)
            pos = 0
            colors = ['#475569','#0369a1','#0d9488','#ca8a04','#9333ea','#dc2626','#65a30d','#db2777','#0891b2']
            for size,color in zip((BOOT+RDB,)+sizes,colors):
                end = pos + size * width / (cap or BOOT+RDB+sum(sizes))
                chart.create_rectangle(pos,0,end,16,fill=color,outline='white')
                pos = end
            apply.state(['!disabled'])

    def save():
        nonlocal result
        n = count.get()
        if modes is not None:
            modes[:] = [compact.get(),grow.get()]
        chosen = read(values[:n-1])+(16,) if grow.get() else read(values[:n])
        result = chosen, tuple(v.get() for v in names[:n]), target.get()
        win.destroy()

    def reset():
        compact.set(False)
        grow.set(False)
        target.set('')
        count.set(len(DEFAULT))
        for i, value in enumerate(values):
            value.set(str(DEFAULT[i] if i<len(DEFAULT) else 256))
            names[i].set(volume(i))

    def use_space(even):
        n = count.get()
        try:
            available = remaining(capacity_mib(target.get()), () if even else read(values[:n-1]))
            if even:
                q, r = divmod(available, n)
                for i, value in enumerate(values[:n]):
                    value.set(str(q + (i < r)))
            else:
                values[n-1].set(str(available))
        except ValueError as exc:
            status.set(str(exc)+'\n')

    ttk.Button(actions, text='Defaults', command=reset).pack(side='left')
    split = ttk.Button(actions, text='Split evenly', command=lambda: use_space(True))
    split.pack(side='left')
    fill = ttk.Button(actions, text='Fill last volume', command=lambda: use_space(False))
    fill.pack(side='left')
    ttk.Button(actions, text='Cancel', command=win.destroy).pack(side='left')
    apply = ttk.Button(actions, text='Apply', command=save)
    apply.pack(side='left')
    for var in [count, target, compact, grow, *values, *names]:
        var.trace_add('write', update)
    chart.bind('<Configure>', update)
    update()
    win.bind('<Escape>', lambda _: win.destroy())
    win.wait_visibility()
    win.grab_set()
    parent.wait_window(win)
    return result
