# SPDX-License-Identifier: MPL-2.0
"""AmiPi Direct image builder for source and standalone desktop packages."""
import contextlib
import queue
import sys
import threading
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, ttk, messagebox

import card_layout
import find_inputs
import mkcard


def main(folder=None):
    root = tk.Tk()
    root.title('AmiPi Direct  •  Image Builder')
    panel = ttk.Frame(root, padding=22)
    panel.grid(sticky='nsew')
    root.columnconfigure(0, weight=1)
    panel.columnconfigure(1, weight=1)
    root.resizable(True, False)
    paths = [tk.StringVar() for _ in range(5)]
    shared = (mkcard.DEFAULT/'d2711.img').is_file()
    offline = (mkcard.DEFAULT.parent/'firmware').is_dir()
    media = tk.StringVar(value='SD')
    cow = tk.BooleanVar()
    events = queue.Queue()
    controls = []
    cancelled = threading.Event()
    ttk.Label(panel,text='AmiPi Direct',font=('TkDefaultFont',20,'bold')).grid(row=0,column=0,columnspan=2,sticky='w')
    ttk.Label(panel,text='Pi 4  /  CM4  /  Pi 5  /  CM5    •    0.1.0' if shared else 'CM5 preview').grid(
        row=1,column=0,columnspan=3,sticky='w',pady=(0,16))
    ttk.Separator(panel).grid(row=2,columnspan=3,sticky='ew')
    ttk.Label(panel,text='1   Classic FE disc and updates',font=('TkDefaultFont',13,'bold')).grid(
        row=3,columnspan=2,sticky='w',pady=(14,4))
    ttk.Label(panel,text='Select a folder with the extracted ISO and three LHA files. No ROM file required.').grid(
        row=4,columnspan=3,sticky='w',pady=(0,8))

    def button(row, text, cmd):
        b=ttk.Button(panel, text=text, command=cmd)
        b.grid(row=row,column=2,sticky='ew',padx=(10,0))
        controls.append(b)
        return b

    def choose(i):
        if i==4:
            name=filedialog.asksaveasfilename(defaultextension='.img',initialfile='AmiPiDirect.img')
        else:
            name=filedialog.askopenfilename()
        if name:
            paths[i].set(name)

    def autofill(path=None):
        path=path or filedialog.askdirectory(mustexist=True)
        if not path:
            return
        for p in paths[:4]:
            p.set('')
        try:
            iso,updates=find_inputs.scan(path)
        except (ValueError,OSError) as exc:
            messagebox.showwarning('Installation files',str(exc))
            return
        for field,item in zip(paths,[iso,*updates]):
            field.set(str(item))

    button(3,'Choose folder…',autofill)
    for i,label in enumerate(('Classic FE ISO','Update 1','Update 2','Update 3','New image')):
        row=5+i if i<4 else 11
        ttk.Label(panel,text=label).grid(row=row,column=0,sticky='w')
        entry=ttk.Entry(panel,textvariable=paths[i],width=52)
        entry.grid(row=row,column=1,padx=(12,0),pady=4,sticky='ew')
        controls.append(entry)
        button(row,'Browse…',lambda i=i:choose(i))
    ttk.Separator(panel).grid(row=9,columnspan=3,sticky='ew',pady=12)
    ttk.Label(panel,text='2   Save a private image',font=('TkDefaultFont',13,'bold')).grid(
        row=10,columnspan=3,sticky='w',pady=(0,8))
    ttk.Label(panel,text='Storage').grid(row=12,column=0,sticky='w')
    targets=ttk.Frame(panel)
    targets.grid(row=12,column=1,columnspan=1,sticky='w',padx=12,pady=6)
    for label,value in [('SD / eMMC','SD'),('NVMe (CM5 only)','NVMe')]:
        option=ttk.Radiobutton(targets,text=label,value=value,variable=media)
        option.pack(side='left',padx=(0,16))
        controls.append(option)
    sizes = card_layout.DEFAULT
    names = card_layout.labels(None, len(sizes))
    target_size = ''
    modes = [False,False]
    summary = tk.StringVar(value=card_layout.describe(sizes, direct=True))

    def partitions():
        nonlocal sizes, names, target_size
        sizes, names, target_size = card_layout.edit(root, sizes, names, target_size, modes)
        summary.set(card_layout.preview(sizes,target_size,*modes))

    button(12, 'Partitions…', partitions)
    details = ttk.Frame(panel)
    details.grid(row=14, columnspan=3, sticky='w', pady=(6, 4))
    ttk.Label(details, textvariable=summary).pack(anchor='w')
    diag=ttk.Checkbutton(panel,variable=cow,text='Diagnostic COW mode • discard writes on restart, disable Mesa on Pi 4 / CM4')
    diag.grid(row=13,columnspan=3,sticky='w')
    controls.append(diag)
    ttk.Label(details,text='Creates a new .img file only. Free space checked before building. '+
              ('Offline firmware included.' if offline else 'Internet required for firmware.')).pack(anchor='w')
    status=tk.StringVar(value='Ready. Writes persist by default after installation.')
    ttk.Label(panel,textvariable=status,wraplength=550).grid(row=15,columnspan=3,sticky='w',pady=6)
    bar=ttk.Progressbar(panel,mode='indeterminate')
    bar.grid(row=16,columnspan=1,sticky='ew')

    class Reporter:
        checksum = ''
        def write(self,text):
            if len(text.strip())==64 and all(c in '0123456789abcdef' for c in text.strip()):
                self.checksum='SHA-256 '+text.strip()
            if text.strip():
                events.put(('progress',text.strip()))
            return len(text)
        def flush(self):
            pass

    def worker(args):
        log=Reporter()
        try:
            with contextlib.redirect_stdout(log),contextlib.redirect_stderr(log):
                mkcard.main(args,gui=True,cancelled=cancelled.is_set)
        except mkcard.Cancelled as exc:
            events.put(("cancelled",str(exc)))
        except (Exception,SystemExit) as exc:
            events.put(('error',str(exc)))
        else:
            events.put(('done',args[-1]+'\n'+log.checksum))

    def poll():
        while not events.empty():
            kind,text=events.get()
            status.set(text)
            if kind=='progress':
                continue
            bar.stop()
            cancel.state(['disabled'])
            if kind=='cancelled':
                for item in controls:
                    item.state(['!disabled'])
                return
            for item in controls:
                item.state(['!disabled'])
            if kind=='error':
                status.set('Image creation failed.')
                messagebox.showerror('Image creation failed',text)
            else:
                status.set('Image created. Keep it private.')
                messagebox.showinfo('Image created',text)
            return
        root.after(100,poll)

    def build():
        if not all(p.get().strip() for p in paths):
            messagebox.showwarning('Missing input','Select the ISO, Updates 1–3 and a new output file.')
            return
        args=['--storage',media.get().lower(),'--iso',paths[0].get()]
        for p in paths[1:4]:
            args.extend(['--update',p.get()])
        if modes[0]:
            if cow.get():
                messagebox.showwarning('First boot', 'Disable Diagnostic COW or select a full IMG.')
                return
            if not messagebox.askokcancel('Dedicated drive required',
                    'Flash this image only to a dedicated drive. First boot will format new data '
                    'volumes and may overwrite old data beyond the IMG. Back up the entire drive first. '
                    'Keep power connected during setup.'):
                return
            args.append('--grow-last' if modes[1] else '--first-boot')
        if cow.get():
            args.append('--cow')
        args.extend(['--partitions', ','.join(map(str, sizes))])
        args.extend(['--labels', ','.join(names)])
        if target_size:
            args.extend(['--capacity-mib', str(card_layout.capacity_mib(target_size))])
        args.extend(['--output',paths[4].get()])
        for item in controls:
            item.state(['disabled'])
        bar.start()
        cancelled.clear()
        cancel.state(['!disabled'])
        threading.Thread(target=worker,args=(args,)).start()
        poll()

    def stop():
        cancelled.set()
        cancel.state(['disabled'])
        status.set('Finishing the current operation before cancelling…')

    cancel=ttk.Button(panel,text='Cancel build',command=stop,state='disabled')
    cancel.grid(row=16,column=1,sticky='e')
    start=button(16,'Build image',build)
    if offline and shared and (getattr(sys,'frozen',False) or (mkcard.DEFAULT.parent/'kit_pins.py').exists()):
        actions=ttk.Frame(panel)
        actions.grid(row=17,columnspan=3,sticky='w',pady=(14,0))

        def run_action(action):
            def worker_action():
                try:
                    log=Reporter()
                    with contextlib.redirect_stdout(log),contextlib.redirect_stderr(log):
                        summary=action()
                    events.put(('done',summary))
                except Exception as exc:
                    events.put(('error',str(exc) or type(exc).__name__))
            for item in controls:
                item.state(['disabled'])
            status.set('Checking image…')
            bar.start()
            threading.Thread(target=worker_action).start()
            poll()

        def migrate():
            import recovery
            name=filedialog.askopenfilename(title='Full, unmounted AmiPi603 0.4.1 image',
                                           filetypes=[('Disk image','*.img')])
            if not name:
                return
            src=Path(name)
            try:
                info=recovery.preview(src,mkcard.DEFAULT)
            except Exception as exc:
                messagebox.showerror('Cannot migrate this image',str(exc) or 'Unsupported disk layout')
                return
            volumes=', '.join(info['volumes'])
            medium=messagebox.askyesnocancel('Original medium','Is this an eMMC image? Choose No for SD.')
            if medium is None:
                return
            dest=filedialog.asksaveasfilename(title='New migration folder (choose a new name)',
                                             initialfile='Direct-migration')
            if not dest:
                return
            folder=Path(dest)
            warning=(f'Offline source: {src}\nVolumes: {volumes}\nDestination: {folder}\n'
                     'The original is kept. A full backup and a new image will be created. '
                     'Only managed DH0 files are updated. The ENTIRE boot FAT is replaced. '
                     'Custom boot settings and files remain only in the original and backup.\n\n'
                     +'Boot files: '+', '.join(info['boot'][:25])+
                     (' …' if len(info['boot'])>25 else '')+
                     '\n\nConfirm that the image is unmounted and accept replacing FAT in the copy?')
            if not messagebox.askyesno('Review migration',warning,default='no'):
                return
            def convert():
                sha=recovery.convert(src,folder,'emmc' if medium else 'sd',info,
                                     mkcard.DEFAULT,mkcard.DEFAULT.parent/'firmware')
                return f"{folder/'direct/candidate.img'}\nSHA-256 {sha}\nKeep the migration folder for recovery."
            run_action(convert)

        def restore():
            import recovery
            name=filedialog.askdirectory(title='Choose migration folder containing backup/')
            if not name:
                return
            dest=filedialog.asksaveasfilename(title='Restore original to a new file',
                                             defaultextension='.img',initialfile='Restored603.img')
            if dest and messagebox.askyesno('Restore AmiPi603',
                    'This restores the pre-migration state. Save any newer data separately. Continue?',
                    default='no'):
                run_action(lambda: dest+'\nSHA-256 '+recovery.restore(Path(name),Path(dest)))

        for label,action in [('Migrate AmiPi603 image…',migrate),('Restore backup…',restore)]:
            item=ttk.Button(actions,text=label,command=action)
            item.pack(side='left',padx=(0,12))
            controls.append(item)
    root.protocol('WM_DELETE_WINDOW',lambda: root.destroy() if start.instate(['!disabled'])
                  else messagebox.showinfo('Building','Please wait for completion.'))
    if folder:
        root.after(100,lambda:autofill(folder))
    root.mainloop()


if __name__=='__main__':
    if len(sys.argv)==5 and sys.argv[1]=='--migrate-copy-accept-fat':
        import recovery
        src,folder=map(Path,sys.argv[2:4])
        recovery.convert(src,folder,sys.argv[4],recovery.preview(src,mkcard.DEFAULT),
                         mkcard.DEFAULT,mkcard.DEFAULT.parent/'firmware')
    elif len(sys.argv)==4 and sys.argv[1]=='--restore-copy':
        import recovery
        recovery.restore(Path(sys.argv[2]),Path(sys.argv[3]))
    elif len(sys.argv)==4 and sys.argv[1]=='--selftest':
        out=Path(sys.argv[3])
        with Path(str(out)+'.log').open('x',encoding='utf-8',buffering=1) as log:
            with contextlib.redirect_stdout(log),contextlib.redirect_stderr(log):
                try:
                    mkcard.main(['--source',sys.argv[2],'--output',str(out),'--offline'])
                except (Exception,SystemExit):
                    import traceback
                    traceback.print_exc()
                    raise SystemExit(1)
    elif len(sys.argv)>1 and sys.argv[1].startswith('--'):
        mkcard.main()
    else:
        main(sys.argv[1] if len(sys.argv)==2 else None)
