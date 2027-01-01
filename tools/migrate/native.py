# SPDX-License-Identifier: MPL-2.0
"""Install the trusted native guard and public verification key in a private Direct image."""
import argparse
from pathlib import Path
import json
from direct import FSString, ROOT, USER, get, require, sha, system, transaction

FILES=('PiMon','PiNet','GLLib','SoftComposite','minigl.library')
STARTUP='S/Startup-Sequence'
PROGRAM='C/DirectUpdate'
HOOK=b'SYS:C/DirectUpdate BOOT >NIL:\n'
ACK=b'SYS:C/DirectUpdate CONFIRM >NIL:\n'


def hooks(data):
    require(data and data.count(b'\nLoadWB\n')==1 and
            0<=data.find(b'If EXISTS S:User-Startup\n')<data.find(b'\nLoadWB\n'),
            'Unsupported startup order')
    for anchor,insert,before in [(b'If EXISTS S:User-Startup\n',HOOK,True),
                                 (b'\nLoadWB\n',ACK,False)]:
        require(data.count(anchor)==1,'Unknown startup sequence')
        block=insert+anchor if before else anchor+insert
        if insert in data:
            require(data.count(insert)==1 and block in data,'Unexpected guard placement')
        else:
            data=data.replace(anchor,block)
    require(data.lower().count(b'directupdate')==2,'Unexpected additional update command')
    return data


def check_program(program):
    # The catalog is compiled into the updater. Keep the approved binary
    # identical to the one checked when packaging the application archive.
    pin=(ROOT/'release/directupdate.sha256').read_text('ascii')
    require(pin==sha(program)+'  DirectUpdate\n','Unreviewed DirectUpdate build')
    require(program.startswith(b'\x7fELF\x01\x02') and program[18:20]==b'\x00\x14'
            and b'$VER: DirectUpdate ' in program,'Expected OS4 DirectUpdate')


def prepare(vol,binary,payload,public):
    require(b'LIBS:Picasso96/DirectInit' in get(vol,USER),'Expected Direct')
    program=binary.read_bytes()
    check_program(program)
    key=public.read_bytes()
    require(len(key)==32 and any(key),'Expected a trusted raw Ed25519 public key')
    current=get(vol,PROGRAM)
    previous={'ac3612536a72d61ae2bd658bc52f6f563b05b9b94f247994ec63ce24a61fe68a',
              '963363e4b150adbfd2f7c233d0c2b207123ec381cc1a748982ec9fdd51d6189d',
              '43bec8143a71a060c4700f6da965c7e26876f3c46029bca2d3e4a4292ff6c166',
              '3c8bf7998ab22e7498cef28f628872c62a07901a0818d2a83e79a86cb4950822',
              '28714781ea573d63bc34b5e2a5e9316b7a8639f845664d5322ee9fdeb36e4ee7'}
    require(current in (None,program) or sha(current) in previous,'Unknown updater')
    root='DirectUpdate/'
    folder=vol.get_path_name(FSString('DirectUpdate'))
    if folder:
        require(current and get(vol,root+'Lock')==b'1','Unknown update directory')
        allowed={'lock','trusted.pub','serial'}
        for entry in folder.get_entries():
            name=str(entry.get_file_name().get_name()).lower()
            require(name in allowed or (name.startswith('backup') and name[6:].isdigit()),
                    'Archive previous transaction first')
    require(get(vol,root+'Trusted.pub') in (None,key),'Key rotation requires manual review')
    serial=get(vol,root+'Serial')
    require(serial is None or len(serial) in (4,92),'Invalid installed serial')
    edits={STARTUP:hooks(get(vol,STARTUP)),PROGRAM:program,root+'Lock':b'1',
           root+'Serial':serial or bytes(4),root+'Trusted.pub':key}
    pins=json.loads((ROOT/'release/update-ui.json').read_text())
    for name in ('UpdateStatus','UpdateStatus.info'):
        data=(payload/name).read_bytes()
        dest='Utilities/DirectUpdate'+name[len('UpdateStatus'):]
        require(sha(data)==pins[name] and get(vol,dest) in (None,data),'Unrecognized '+name)
        edits[dest]=data
    from direct import m
    if not vol.get_path_name(FSString('AmiPiDocs')):
        require(get(vol,'AmiPiDocs.info') is None,'Existing AmiPiDocs icon')
        edits.update(m.doc_files(lambda name:get(vol,name),get(vol,'.backdrop')))
    if not vol.get_path_name(FSString(m.APP_DIR)):
        from direct import add_drawer
        if (payload/'AmiPiHDD').is_file():
            m.verify(payload)
            from runpy import run_path
            require(json.loads((payload/'payload.json').read_text())==
                    run_path(str(ROOT/'scripts/shared-kit.py'))['release_pins'](),'Unexpected application kit')
        add_drawer(vol,edits,payload)
    return edits


def install(src,out,binary,payload,public):
    from recovery import check_offline
    check_offline(src)
    def change(path,tmp):
        with system(path) as vol:
            return prepare(vol,binary,payload,public),None
    return transaction(src,out,change)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('src','out','binary','payload','public'):
        parser.add_argument(name,type=Path)
    print(install(**vars(parser.parse_args())))
