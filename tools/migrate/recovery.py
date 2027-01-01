# SPDX-License-Identifier: MPL-2.0
"""Desktop entry points. Never operate on a live volume or raw device."""
import hashlib
import json
from pathlib import Path
import shutil
import tempfile
import subprocess
import sys
import plistlib

from pyfatfs.PyFatFS import PyFatFS
import backup
import direct
from direct import m, require


def check_offline(src):
    # Reject device nodes and links before asking the OS about mounted media.
    with backup.regular(src):
        pass
    if sys.platform=='darwin':
        data=subprocess.check_output(['/usr/bin/hdiutil','info','-plist'],timeout=10)
        for disk in plistlib.loads(data).get('images',[]):
            path=disk.get('image-path')
            if path and Path(path).exists() and src.samefile(path):
                raise ValueError('Eject this disk image before migration.')
    elif sys.platform=='win32':
        # No shell, no interpolation of the user-provided path.
        import ctypes
        from ctypes import wintypes as w
        api=ctypes.WinDLL('kernel32',use_last_error=True)
        op=api.CreateFileW
        op.argtypes=[w.LPCWSTR,w.DWORD,w.DWORD,w.LPVOID,w.DWORD,w.DWORD,w.HANDLE]
        op.restype=w.HANDLE
        handle=op(str(src),0x80000000,0,None,3,0,None)
        if handle==w.HANDLE(-1).value:
            raise ValueError('Image in use or inaccessible. Eject it and close other applications.')
        api.CloseHandle(w.HANDLE(handle))


def preview(src, payload):
    require(src.suffix.lower()=='.img','Select a full offline .img file')
    check_offline(src)
    layout=direct.migration_layout(src)
    m.verify(payload)
    with direct.system(src) as vol:
        edits=direct.plan(vol,payload,True)
    with PyFatFS(str(src),offset=m.BOOT_START*512,read_only=True) as fat:
        files=sorted(fat.walk.files())
        require('/config.txt' in files and '/AmiPi603.img' in files,
                'Expected a standard AmiPi603 boot partition')
    # Bind approval to the actual boot bytes, including modified standard files.
    with backup.regular(src) as f:
        f.seek(m.BOOT_START*512)
        fat_hash=hashlib.sha256(f.read(m.BOOT_SECTORS*512)).hexdigest()
    return dict(volumes=layout['volumes'],size=src.stat().st_size,
                boot=files,boot_sha256=fat_hash,changes=sorted(edits))


def convert(src,folder,medium,approved,payload,cache):
    require(medium in ('sd','emmc'),'Select SD or eMMC')
    require(approved==preview(src,payload),'Source changed. Inspect it again.')
    require(shutil.disk_usage(folder.parent).free>=2*approved['size']+512*1024**2,
            'Allow space for two full images plus 512 MiB')
    folder.mkdir(mode=0o700)
    print('Saving and verifying a complete backup…',flush=True)
    record=backup.backup(src,folder/'backup',medium)
    original=folder/'backup/original.img'
    require(preview(original,payload)==approved,'Backup does not match preview')
    require(direct.digest(src)==record['sha256'],'Source changed during backup')
    (folder/'plan.json').write_text(json.dumps(approved,indent=2),encoding='utf-8')
    print('Creating and checking the Direct image…',flush=True)
    # Keep the backup usable even when the candidate cannot be completed.
    with tempfile.TemporaryDirectory(dir=folder) as temp:
        result=direct.migrate(original,Path(temp)/'direct',payload,cache)
        require(result['original']==record['sha256'] and direct.digest(src)==result['original'],
                'Source or backup changed during migration')
        (Path(temp)/'direct').rename(folder/'direct')
    return result['candidate']


def restore(folder,target):
    require(target.suffix.lower()=='.img','Select a new .img file')
    with tempfile.TemporaryDirectory(dir=target.parent) as temp:
        image=Path(temp)/'restored.img'
        record=backup.restore(folder/'backup',image)
        m.publish(image,target)
    return record['sha256']
