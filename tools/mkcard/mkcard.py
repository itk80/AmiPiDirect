#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Build an SD, eMMC or NVMe image for AmiPi Direct from licensed Classic media."""
import argparse
import errno
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import sys
import tempfile
import firmware_fetch
import direct_icons
import find_inputs
import os4_updates
import os4_install
import card_layout
import firstboot
import rdb_order
from iso9660 import ISO, amiga_name

MIB = 1024 * 1024
BOOT_START = 2048
AMIGA_START = 128 * 2048
BOOT_SECTORS = 126 * 2048
USB_DRIVER = 'amigappc-usb.device'
# S/User-Startup: SoftComposite starts in the background; *>NIL: keeps the startup console from staying open
SOFTCOMPOSITE_BLOCK = (';BEGIN AmiPiDirect SoftComposite\n'
                       'If EXISTS LIBS:Picasso96/SoftComposite\n'
                       '  If NOT EXISTS S:SoftComposite.off\n'
                       '    Run >NIL: <NIL: *>NIL: LIBS:Picasso96/SoftComposite\n'
                       '  EndIf\n'
                       'EndIf\n'
                       ';END AmiPiDirect SoftComposite\n')
# S/Network-Startup: PiNet stays in the background and puts fixed TCP/IP values in when the link changes
PINET_WATCH = 'Run >NIL: SYS:Utilities/PiNet WATCH\n'
# S/User-Startup: the 3D driver over Mesa. GLLib loads the library where the firmware has the GL host (a Pi 5 or
# Compute Module 5) and does nothing elsewhere; the system's own MiniGL in Libs/ stays as it is.
GL_BLOCK = (';BEGIN AmiPiDirect GL\n'
            'If EXISTS LIBS:AmiPiDirect/minigl.library\n'
            '  If NOT EXISTS S:AmiPiDirectGL.off\n'
            '    C:GLLib >NIL: LIBS:AmiPiDirect/minigl.library\n'
            '  EndIf\n'
            'EndIf\n'
            ';END AmiPiDirect GL\n')
NV_BLOCK = """;BEGIN AmiPiDirect NVData
C:DirectNV
If NOT WARN
  C:Mount S:NVData
  If NOT WARN
    C:DirectNV RW
    If WARN
      C:Lock NVData: ON
    EndIf
  EndIf
EndIf
;END AmiPiDirect NVData
"""
DRIVERS = {
    'DirectNV': 'C/DirectNV',
    'NVData': 'S/NVData',
    'amigappc-sd.device': 'Kickstart/amigappc-sd.device',
    'AmigaPPCRTG.card': 'Libs/Picasso96/AmigaPPCRTG.card',
    'W3D_AmigaPPC.library': 'Libs/Warp3D/HWDrivers/W3D_AmigaPPC.library',
    'amigappc-net.device': 'Devs/Networks/amigappc-net.device',
    'DirectInit': 'Libs/Picasso96/DirectInit',
}


def find(base, relative):
    """Resolve existing ISO names case-insensitively without changing their case."""
    for component in relative.split('/'):
        matches = [p for p in base.iterdir() if p.name.casefold() == component.casefold()]
        if len(matches) != 1:
            raise ValueError('required ISO path missing or ambiguous: ' + relative)
        base = matches[0]
    return base


def directory(base, relative):
    for component in relative.split('/'):
        matches = [p for p in base.iterdir() if p.name.casefold() == component.casefold()]
        if len(matches) > 1:
            raise ValueError('ambiguous directory: ' + relative)
        base = matches[0] if matches else base / component
        base.mkdir(exist_ok=True)
    return base


def host_path(path):
    # Extended Windows paths preserve Amiga names such as AUX in the temporary tree.
    value = str(path.resolve())
    if os.name == 'nt' and not value.startswith('\\\\?\\'):
        if value.startswith('\\\\'):
            value = '\\\\?\\UNC\\' + value[2:]
        else:
            value = '\\\\?\\' + value
    return Path(value)


def monitor_icon(data):
    """Replace classic DiskObject ToolTypes, retaining the original image data."""
    if len(data) < 78 or data[:2] != b'\xe3\x10':
        raise ValueError('unsupported monitor icon')
    render, selected = struct.unpack_from('>II', data, 22)
    deftool, tooltypes, _, _, drawer = struct.unpack_from('>IIIII', data, 50)
    pos = 78 + (56 if drawer else 0)
    for present in (render, selected):
        if present:
            width, height, depth, pixels = struct.unpack_from('>HHHI', data, pos + 4)
            pos += 20 + (depth * height * ((width + 15) // 16 * 2) if pixels else 0)
    if deftool:
        pos += 4 + struct.unpack_from('>I', data, pos)[0]
    end = pos
    if tooltypes:
        count = struct.unpack_from('>I', data, end)[0] // 4 - 1
        end += 4
        if not 0 <= count <= 1024:
            raise ValueError('invalid monitor ToolTypes')
        for _ in range(count):
            end += 4 + struct.unpack_from('>I', data, end)[0]
    if end > len(data):
        raise ValueError('truncated monitor icon')
    tips = ['BOARDTYPE=AmigaPPCRTG', 'IGNOREMASK=Yes', 'SOFTSPRITE=Yes', 'CMPLENGTH=11',
            'VSYNCMIN=49', 'VSYNCMAX=76', 'HSYNCMIN=15000', 'HSYNCMAX=100000']
    tips += ['MODE=' + m + '@60' for m in ('640x480', '800x600', '1024x768', '1280x720', '1280x1024', '1920x1080')]
    head = bytearray(data[:pos])
    head[54:58] = struct.pack('>I', 1)
    return head + struct.pack('>I', (len(tips) + 1) * 4) + b''.join(
        struct.pack('>I', len(t) + 1) + t.encode() + b'\0' for t in tips) + data[end:]


FIRST_BOOT_SCREEN = '''; AmiPiDirect: on the first boot open Workbench on the HDMI (RTG) screen
If NOT EXISTS ENVARC:Sys/screenmode.prefs
  C:BuildScreenModePrefs 1024 768 16 DEFAULT
  Copy >NIL: ENV:Sys/screenmode.prefs ENVARC:Sys/ QUIET
EndIf
'''


def install(system, artifacts, disc, trusted=None, sequence=0):
    kick = find(system, 'Kickstart')
    layout = find(kick, 'KickLayout-A1200')
    text = layout.read_text(encoding='latin-1')
    module = 'MODULE Kickstart/amigappc-sd.device'
    if module not in text:
        lines = []
        inserted = 0
        for line in text.splitlines():
            lines.append(line)
            if line.strip().casefold() == 'module kickstart/a1200/scsi.device_ppc.kmod':
                lines.append(module)
                inserted += 1
        if not inserted:
            raise ValueError('Classic A1200 IDE module anchor not found in KickLayout-A1200')
        text = '\n'.join(lines) + '\n'
    usb = artifacts / USB_DRIVER
    if usb.exists():
        if not usb.is_file() or not usb.stat().st_size:
            raise ValueError('USB driver artifact is empty or not a file')
        usb_module = 'MODULE Kickstart/' + USB_DRIVER
        active = {line.strip().casefold() for line in text.splitlines() if not line.lstrip().startswith(';')}
        if usb_module.casefold() not in active:
            text = text.rstrip() + '\n' + usb_module + '\n'
        shutil.copyfile(usb, directory(system, 'Kickstart') / USB_DRIVER)
    # Keep AmigaOS text files in the same format on every host.
    layout.write_text(text, encoding='latin-1', newline='\n')
    config = find(kick, 'diskboot.config')
    text = config.read_text(encoding='latin-1')
    # "device units flags": units 0 to 8 (the first Amiga partition, the FAT boot partition and up to 7 more
    # type 0x76 partitions), flag 1 = mount hard disks. An older "1 1" entry only scanned unit 0.
    entry = 'amigappc-sd.device 9 1'
    lines = [entry if line.split()[:1] == ['amigappc-sd.device'] else line for line in text.splitlines()]
    if entry not in lines:
        lines.append(entry)
    text = '\n'.join(lines) + '\n'
    config.write_text(text, encoding='latin-1', newline='\n')
    for name, destination in DRIVERS.items():
        parent, name_on_disk = destination.rsplit('/', 1)
        shutil.copyfile(artifacts / name, directory(system, parent) / name_on_disk)
    if (artifacts / 'AmiPiPlay').is_file():
        install_play(system, artifacts)
    for tool in ('PiMon', 'PiNet'):
        utilities = directory(system, 'Utilities')
        shutil.copyfile(artifacts / tool, utilities / tool)
        (utilities / (tool + '.info')).write_bytes(direct_icons.icon(tool))
        backdrop = system / '.backdrop'
        lines = backdrop.read_text(encoding='latin-1').splitlines() if backdrop.is_file() else []
        if ':Utilities/' + tool not in lines:
            lines.append(':Utilities/' + tool)
        backdrop.write_text('\n'.join(lines) + '\n', encoding='latin-1', newline='\n')
    if (artifacts / 'PiNet').is_file():
        network = find(system, 'S/Network-Startup')
        text = network.read_text(encoding='latin-1')
        if 'PiNet WATCH' not in text:
            network.write_text(text.rstrip('\n') + '\n\n' + PINET_WATCH, encoding='latin-1', newline='\n')
    # SoftComposite, in release artifact sets from 0.2.7 on: compositing for SDL2 windows, started from S/User-Startup
    if (artifacts / 'SoftComposite').is_file():
        shutil.copyfile(artifacts / 'SoftComposite', directory(system, 'Libs/Picasso96') / 'SoftComposite')
        user = find(system, 'S/User-Startup')
        text = user.read_text(encoding='latin-1')
        if SOFTCOMPOSITE_BLOCK.splitlines()[0] not in text:
            user.write_text(text.rstrip('\n') + '\n\n' + SOFTCOMPOSITE_BLOCK, encoding='latin-1', newline='\n')
    user = find(system, 'S/User-Startup')
    text = user.read_text(encoding='latin-1')
    if NV_BLOCK not in text:
        text += '\n' + NV_BLOCK
    text += '\nIf NOT EXISTS S:Direct.off\n  Run >NIL: <NIL: *>NIL: LIBS:Picasso96/DirectInit\nEndIf\n'
    user.write_text(text, encoding='latin-1', newline='\n')
    if (artifacts / 'minigl.library').is_file() and (artifacts / 'GLLib').is_file():
        shutil.copyfile(artifacts / 'minigl.library', directory(system, 'Libs/AmiPiDirect') / 'minigl.library')
        shutil.copyfile(artifacts / 'GLLib', directory(system, 'C') / 'GLLib')
        user = find(system, 'S/User-Startup')
        text = user.read_text(encoding='latin-1')
        if GL_BLOCK.splitlines()[0] not in text:
            user.write_text(text.rstrip('\n') + '\n\n' + GL_BLOCK, encoding='latin-1', newline='\n')
    monitors = find(system, 'Devs/Monitors')
    shutil.copyfile(find(disc, 'Installation-Files/RTG'), monitors / 'AmigaPPCRTG')
    (monitors / 'AmigaPPCRTG.info').write_bytes(monitor_icon(find(disc, 'Installation-Files/RTG.info').read_bytes()))
    interfaces = directory(system, 'Devs/NetInterfaces')
    (interfaces / 'AmigaPPCNet').write_text(
        'device=amigappc-net.device\nunit=0\nconfigure=dhcp\n', encoding='ascii', newline='\n')
    # First boot only: put Workbench on the RTG (HDMI) screen, 1024x768x16, with the user's own copy of the
    # tool the Live CD uses for the same purpose; IPrefs then opens Workbench there.
    shutil.copyfile(find(disc, 'Installation-Support/BuildScreenModePrefs'), find(system, 'C') / 'BuildScreenModePrefs')
    startup = find(system, 'S/Startup-Sequence')
    text = startup.read_text(encoding='latin-1')
    if FIRST_BOOT_SCREEN not in text:
        if '\nIPrefs\n' not in text:
            raise ValueError('IPrefs line not found in S/Startup-Sequence')
        text = text.replace('\nIPrefs\n', '\n' + FIRST_BOOT_SCREEN + 'IPrefs\n', 1)
        startup.write_text(text, encoding='latin-1', newline='\n')
    if (artifacts/'DirectUpdate').is_file():
        if (artifacts/'AmiPiHDD').is_file():
            for name in APP_FILES:
                target=directory(system,'C' if name=='GuestBench' else 'Utilities')/name
                data=(artifacts/name).read_bytes()
                if target.exists() and target.read_bytes()!=data:
                    raise ValueError('Existing application '+name)
                target.write_bytes(data)
        install_docs(system)
        for dest, data in update_files(artifacts, startup.read_bytes(), trusted, sequence).items():
            folder, leaf = dest.split('/')
            file = startup if folder=='S' else directory(system, folder)/leaf
            if file != startup and file.exists():
                raise ValueError('Existing updater file: '+dest)
            file.write_bytes(data)
        install_app_drawer(system)
    saved_env = directory(system, 'Prefs/Env-Archive/Warp3D')
    (saved_env / 'HWDriver').write_text('W3D_AmigaPPC.library\n', encoding='ascii', newline='\n')
    for item in saved_env.iterdir():
        if item.name.casefold() == 'cpudriver':
            item.unlink()  # Only the temporary extracted copy is changed.
    return find(system, 'L/FastFileSystem')


def fat_image(path, source):
    from pyfatfs.PyFat import PyFat
    from pyfatfs.PyFatFS import PyFatFS
    path.touch()
    fat = PyFat()
    fat.mkfs(str(path), fat_type=PyFat.FAT_TYPE_FAT32, size=BOOT_SECTORS * 512, label='DIRECT')
    fat.close()
    # pyfatfs gives the plain short name to the first file that asks for it. The Pi 4 firmware finds a name that fits
    # 8.3 by its short name, so those files go first: AmiPi603-pi5.img must not become AMIPI603.IMG.
    def order(p):
        stem, _, ext = p.name.partition('.')
        return len(stem) > 8 or len(ext) > 3 or '.' in ext, p
    with PyFatFS(str(path)) as fs:
        for p in sorted(source.rglob('*'), key=order):
            rel = p.relative_to(source).as_posix()
            if p.is_dir():
                fs.makedirs(rel, recreate=True)
            else:
                fs.writebytes(rel, p.read_bytes())
    with PyFatFS(str(path), read_only=True) as fs:
        for p in source.rglob('*'):
            if p.is_file() and fs.readbytes(p.relative_to(source).as_posix()) != p.read_bytes():
                raise ValueError('FAT readback mismatch')
    # pyfatfs leaves 0 sectors per track and 0 heads. CrossDOS of AmigaOS 4.1 divides the size by them for a volume
    # that starts its unit, as this one does for amigappc-sd.device, and warns "Volume exceeds end of disk".
    with path.open('r+b') as f:
        backup = struct.unpack_from('<H', f.read(512), 50)[0]
        for sector in (0, backup):
            f.seek(sector * 512 + 24)
            f.write(struct.pack('<HH', 63, 255))


def amiga_image(path, tree, ffs, sizes, area_mb, names=None):
    from amitools.tools import rdbtool, xdftool
    def run(function, args):
        result = function([str(path)] + args)
        if result not in (0, None):
            raise ValueError('amitools returned ' + str(result))
    names = names or card_layout.labels(None, len(sizes))
    card_layout.check_payload(tree, sizes[0])
    run(rdbtool.main, card_layout.commands(ffs, sizes, area_mb))
    rdb_order.reorder(path)
    run(xdftool.main, ['open', 'part=DH0', '+', 'format', os4_install.VOLUME_NAME, 'DOS7'])
    for p in sorted(tree.iterdir()):
        run(xdftool.main, ['open', 'part=DH0', '+', 'write', str(p)])
    # Restore escaped host names; deepest first so parent paths are still the host names.
    escaped = sorted((p.relative_to(tree).as_posix() for p in tree.rglob('*') if amiga_name(p.name) != p.name),
                     key=lambda rel: -rel.count('/'))
    renames = ['open', 'part=DH0']
    for rel in escaped:
        parent, _, name = rel.rpartition('/')
        renames += ['+', 'rename', rel, (parent + '/' if parent else '') + amiga_name(name)]
    if escaped:
        run(xdftool.main, renames)
    for i in range(1, len(sizes)):
        run(xdftool.main, ['open', f'part=DH{i}', '+', 'format', names[i], 'DOS7'])
    card_layout.verify(path, sizes, area_mb, names)



def publish(image, output):
    try:
        if os.name == 'nt':
            os.rename(image, output)  # Windows refuses an existing destination
        else:
            os.link(image, output)
    except FileExistsError:
        raise ValueError('Output appeared during build. Choose a new name.') from None
    except OSError as error:
        raise ValueError('Cannot publish this image. Use local APFS or NTFS. '+str(error)) from error


class Cancelled(Exception):
    """The user stopped a build before publication."""


def sparse_output(folder):
    """Probe real allocation on the destination, never the source media."""
    if sys.platform != 'darwin':
        return False
    try:
        with tempfile.TemporaryFile(dir=folder) as probe:
            # APFS may allocate an 8 or 16 MiB gap even on a sparse-capable
            # volume. Measure a gap closer to an empty data partition.
            probe.seek(64*MIB-1)
            probe.write(b'1')
            probe.flush()
            os.fsync(probe.fileno())
            info = os.fstat(probe.fileno())
            return info.st_size == 64*MIB and info.st_blocks * 512 < 16*MIB
    except OSError:
        return False


def checkpoint(args):
    if getattr(args, 'sparse_build', False) and shutil.disk_usage(args.output.parent).free < (1<<30):
        raise ValueError('Less than 1 GiB remains. Free space or choose another output folder.')
    callback = getattr(args, 'cancelled', None)
    if callback and callback():
        raise Cancelled('Build cancelled. No image was published.')


def build(args):
    if args.output.exists() or args.output.is_symlink():
        raise ValueError('output already exists; choose a new image filename')
    if not args.output.parent.is_dir() or not args.output.name.lower().endswith(".img"):
        raise ValueError('invalid output directory or partition size')
    spec = getattr(args, 'partitions', None)
    sizes = card_layout.DEFAULT if spec is None else card_layout.parse(spec, direct=True)
    grow = getattr(args, 'grow_last', False)
    compact = getattr(args, 'first_boot', False) or grow
    if compact and (len(sizes)<2 or getattr(args,'cow',False)):
        raise ValueError('First boot setup needs a data volume and persistent writes.')
    if grow:
        sizes = sizes[:-1] + (16,)
    working = (sizes[0],) + (16,)*(len(sizes)-1) if compact else sizes
    area_mb = sum(working) + card_layout.RDB
    names = card_layout.labels(getattr(args, 'labels', None), len(sizes))
    if getattr(args, 'capacity_mib', None) is not None:
        card_layout.remaining(args.capacity_mib, sizes)
    required = max(10, (2*area_mb + 2048 + 1023)//1024)
    free = shutil.disk_usage(args.output.parent).free
    args.sparse_build = free < required*1024**3 and sparse_output(args.output.parent)
    if args.sparse_build:
        # Temporary extraction, system twice, FAT, filesystem bitmaps and headroom.
        required = 4 + max(0, area_mb-4096)//32768
        print('Sparse IMG supported. Unwritten blocks will not use disk space.')
    if free < required*1024**3:
        raise ValueError(f'Allow at least {required} GiB free space on the output volume.')
    checkpoint(args)
    if not find_inputs.classic(args.iso):
        raise ValueError(f'{args.iso.name}: select an extracted Classic FE installation ISO.')
    print('Checking firmware and driver checksums…')
    verify(args.artifacts)
    if sorted(os4_updates.identify(a) for a in args.update) != [1,2,3]:
        raise ValueError('Supply Classic FE Updates 1, 2 and 3 exactly once')
    args.update.sort(key=os4_updates.identify)
    # Keep temporary files on the output filesystem; publish only after all image checks.
    with tempfile.TemporaryDirectory(prefix='direct-', dir=args.output.parent) as tmp:
        tmp = Path(tmp)
        tree, boot = tmp / 'iso', tmp / 'boot'
        boot.mkdir()
        cache = args.firmware_dir if args.firmware_dir else tmp / 'firmware-cache'
        files = firmware_fetch.collect(cache, offline=args.offline)
        print('Reading Classic FE disc…')
        checkpoint(args)
        ISO(args.iso).extract(tree)
        checkpoint(args)
        system = os4_install.prepare(tree, tmp / 'system')
        if getattr(args, 'diskimage', False):
            os4_install.install_diskimage(tree, system)
        checkpoint(args)
        os4_updates.apply_updates(system, getattr(args, 'update', []))
        checkpoint(args)
        ffs = install(system, args.artifacts, tree, getattr(args,'update_key',None),
                      getattr(args,'update_sequence',0))
        if hashlib.sha256(find(system,'Kickstart/kernel').read_bytes()).hexdigest() != KERNEL:
            raise ValueError('Direct requires Classic kernel 54.57 (Update 3)')
        boot_tree(args.artifacts, boot, files, args.storage, args.cow)
        print('Building and checking the boot partition…')
        checkpoint(args)
        fat_image(tmp / 'boot.fat', boot)
        print('Installing System and formatting volumes…', sizes)
        checkpoint(args)
        amiga_image(tmp / 'amiga.hdf', system, ffs, working, area_mb, names)
        sectors = (tmp / 'amiga.hdf').stat().st_size // 512
        if compact:
            sectors = (sizes[0]+card_layout.RDB)*2048
        mbr = make_mbr(args.storage, sectors)
        if compact:
            plan = firstboot.seed(tmp/'amiga.hdf', mbr, sizes, names, grow)
            print('First boot setup: use only on a dedicated, expendable drive.')
        image = tmp / 'card.img'
        with image.open('wb') as out:
            try:
                out.truncate((AMIGA_START + sectors) * 512)
            except OSError as exc:
                if exc.errno == errno.EFBIG or getattr(exc,'winerror',None)==223:
                    raise ValueError('IMG exceeds 4 GiB. Choose an APFS or NTFS volume instead of FAT32.') from exc
                raise
            out.write(mbr)
            if compact:
                out.seek(8*512)
                out.write(plan)
            for source, start in ((tmp / 'boot.fat', BOOT_START), (tmp / 'amiga.hdf', AMIGA_START)):
                out.seek(start * 512)
                with source.open('rb') as inp:
                    # A zero-filled run can stay sparse in the new, pre-sized file.
                    zeros = bytes(MIB)
                    while block := inp.read(MIB):
                        checkpoint(args)
                        if block == zeros:
                            out.seek(len(block), os.SEEK_CUR)
                        else:
                            out.write(block)
            out.flush()
            os.fsync(out.fileno())
        print('Checking the assembled image…')
        with image.open('rb') as stream:
            if compact:
                firstboot.verify_seed(stream,make_mbr(args.storage,sectors))
                stream.seek(0)
            digest = hashlib.sha256()
            while block := stream.read(4*MIB):
                checkpoint(args)
                digest.update(block)
            if stream.tell() != (AMIGA_START + sectors) * 512:
                raise ValueError('Incomplete IMG. Check free space and the filesystem file size limit.')
            checksum = digest.hexdigest()
        # Same-volume, no-replace publication. No partial .img after interruption.
        checkpoint(args)
        publish(image, args.output)
        print('SHA-256', checksum)
    print('Created image:', args.output.name)
    print('Keep the image private.', 'Temporary COW writes.' if args.cow else 'Persistent writes enabled.')


KERNEL = 'cfca24c08df118bea7001553a3f3c4f3aa95dd787c9527c40192af4653556f3f'
PAYLOAD = (*DRIVERS, USB_DRIVER, 'PiMon', 'PiNet', 'GLLib', 'minigl.library',
           'SoftComposite', 'AmiPiDirect.gz', 'sd-cow.gz', 'nvme.gz', 'nvme-cow.gz')
UNIVERSAL = ('d2711.img', 'c2711.img', 'mesa4.tar')
DEFAULT = Path(__file__).resolve().parent / 'payload'


PLAY = ('AmiPiPlay', 'AmiPiPlay.txt', 'puae', 'COPYING', 'PUAE.txt', 'PUAE-source.tar.gz')
UPDATE = ('DirectUpdate', 'UpdateStatus', 'UpdateStatus.info')
PLAY_DIR = 'Utilities/AmiPiPlay'


APP_DIR = 'AmiPi Apps'
APP_PATHS = {
    'PiMon':'Utilities/PiMon', 'PiNet':'Utilities/PiNet',
    'AmiPiPlay':PLAY_DIR+'/AmiPiPlay', 'DirectUpdate':'Utilities/DirectUpdate',
    'AmiPiHDD':'Utilities/AmiPiHDD', 'PiRamTest':'Utilities/PiRamTest',
    'PiBench':'Utilities/PiBench', 'GuestBench':'C/GuestBench',
    'amigentd':'Utilities/amigentd',
}
APP_FILES = ('AmiPiHDD','PiRamTest','PiBench','GuestBench','amigentd',
             'PiRamTest.txt','amigentd-MIT.txt')


def app_files(read, backdrop):
    """IconX projects launch the current SYS copy, including after rollback."""
    drawer=read('Prefs/Env-Archive/Sys/def_drawer.info')
    if not drawer or drawer[48:49]!=b'\x02' or not read('C/IconX'):
        raise ValueError('Missing Workbench drawer icon or C:IconX')
    result={APP_DIR+'.info':drawer}
    replaced={b':amipi apps'}
    for name,target in APP_PATHS.items():
        if not read(target):
            continue
        command='SYS:'+target
        if name=='DirectUpdate':
            command='Execute '+command
        elif name=='GuestBench':
            command+=' --clock-sample 1\nWait 10'
        elif name=='amigentd':
            command=('Echo "Remote access on port 6801. Use only on a trusted network."\n'
                     'Ask "Start amigentd for this session"\nIf WARN\n'
                     '  Run >NIL: <NIL: *>NIL: '+command+' NODEBUG\nEndIf')
        else:
            command='Run >NIL: <NIL: *>NIL: '+command
        path=APP_DIR+'/'+name
        result[path]=(command+'\n').encode('ascii')
        result[path+'.info']=direct_icons.icon('UpdateStatus' if name=='DirectUpdate' else name,tool=False)
        replaced.add((':'+target).lower().encode('ascii'))
    if len(result)==1:
        raise ValueError('No Direct applications installed')
    import amelinium
    installer=APP_DIR+'/Install-Amelinium'
    result[installer]=amelinium.INSTALL
    result[installer+'.info']=direct_icons.icon('Install-Amelinium',tool=False)
    lines=[line for line in (backdrop or b'').splitlines() if line.strip().lower() not in replaced]
    result['.backdrop']=b'\n'.join(lines+[b':AmiPi Apps'])+b'\n'
    return result


def install_app_drawer(system):
    if any(p.name.casefold() in ('amipi apps','amipi apps.info') for p in system.iterdir()):
        raise ValueError('Existing AmiPi Apps installation')
    def read(name):
        try:
            path=find(system,name)
        except ValueError:
            return None
        return path.read_bytes()
    entries=app_files(read,read('.backdrop'))
    (system/APP_DIR).mkdir()
    for path,data in entries.items():
        (system/path).write_bytes(data)


def doc_pins():
    pins=json.loads((DEFAULT.parent/'docpins.json').read_text())
    if not pins or any(not name.endswith('.readme') or not name[:-7].isascii() or not name[:-7].isalnum() for name in pins):
        raise ValueError('Invalid AmiPiDocs manifest')
    return pins


def docs():
    for name,pin in doc_pins().items():
        path=DEFAULT.parent/'AmiPiDocs'/name
        data=path.read_bytes()
        if path.is_symlink() or not data.startswith(b'AmiPi Direct - ') or not data.isascii() or b'\0' in data or hashlib.sha256(data).hexdigest()!=pin:
            raise ValueError('Unexpected AmiPiDocs file '+name)
        yield name,data


def doc_files(read,backdrop):
    # Reuse icons from the user's own OS distribution, never from the kit.
    icons='Prefs/Env-Archive/Sys/def_'
    drawer=read(icons+'drawer.info')
    project=read(icons+'ascii.info')
    if not drawer or not project or drawer[48]!=2 or project[48]!=4:
        raise ValueError('Expected OS4 drawer and text project icons')
    result={'AmiPiDocs.info':drawer}
    for name,data in docs():
        result['AmiPiDocs/'+name]=data
        result['AmiPiDocs/'+name+'.info']=project
    lines=(backdrop or b'').splitlines()
    if b':amipidocs' not in [line.strip().lower() for line in lines]:
        result['.backdrop']=(backdrop or b'')+(b'\n' if backdrop and not backdrop.endswith(b'\n') else b'')+b':AmiPiDocs\n'
    return result


def install_docs(system):
    if any(p.name.lower() in ('amipidocs','amipidocs.info') for p in system.iterdir()):
        raise ValueError('Existing AmiPiDocs installation')
    backdrop=system/'.backdrop'
    entries=doc_files(lambda name:find(system,name).read_bytes(),backdrop.read_bytes() if backdrop.exists() else None)
    (system/'AmiPiDocs').mkdir()
    for path,data in entries.items():
        (system/path).write_bytes(data)


def update_hooks(data):
    before = b'If EXISTS S:User-Startup\n'
    after = b'\nLoadWB\n'
    if data.count(before)!=1 or data.count(after)!=1 or data.index(before)>=data.index(after):
        raise ValueError('Unsupported Startup-Sequence for DirectUpdate')
    if b'directupdate' in data.lower():
        raise ValueError('Existing DirectUpdate startup hooks')
    return data.replace(before,b'SYS:C/DirectUpdate BOOT >NIL:\n'+before).replace(
        after,after+b'SYS:C/DirectUpdate CONFIRM >NIL:\n')


# Direct publisher trust anchor shared by new installations and migrations.
PUBLISHER_KEY = bytes.fromhex('e3fdca2ece071dd107049a6a5f2113f54291caacc140e0097c59898b332f4e3a')
PUBLISHER_SEQUENCE = 2


def update_files(artifacts, startup, trusted=None, sequence=0):
    key=trusted.read_bytes() if trusted is not None else None
    if getattr(sys,'frozen',False):
        import kit_pins
        if key is not None or sequence:
            raise ValueError('Use the trust settings embedded in the installer')
        key=kit_pins.UPDATE_KEY
        sequence=kit_pins.UPDATE_SEQUENCE
        if not key or not sequence:
            raise ValueError('Missing publisher settings in frozen installer')
    elif trusted is None:
        key=PUBLISHER_KEY
        sequence=sequence or PUBLISHER_SEQUENCE
    if not 0 <= sequence <= 0xffffffff:
        raise ValueError('Invalid DirectUpdate serial')
    result = {'S/Startup-Sequence':update_hooks(startup),
            'C/DirectUpdate':(artifacts/'DirectUpdate').read_bytes(),
            'DirectUpdate/Lock':b'1',
            'DirectUpdate/Serial':sequence.to_bytes(4,'big'),
            'Utilities/DirectUpdate':(artifacts/'UpdateStatus').read_bytes(),
            'Utilities/DirectUpdate.info':(artifacts/'UpdateStatus.info').read_bytes()}
    if key is not None:
        if len(key)!=32 or not any(key):
            raise ValueError('Expected raw Ed25519 public key')
        result['DirectUpdate/Trusted.pub']=key
    return result


def install_play(system, artifacts):
    # Only the program and user ROMs belong in Emulator. The launcher
    # packs everything in that drawer into its limited ARM memory window.
    drawer = directory(system, PLAY_DIR)
    for name in PLAY:
        dest = directory(drawer, 'Emulator') if name == 'puae' else drawer
        shutil.copyfile(artifacts / name, dest / name)
    (drawer / 'AmiPiPlay.info').write_bytes(direct_icons.icon('AmiPiPlay'))
    backdrop = system / '.backdrop'
    lines = backdrop.read_text(encoding='latin-1').splitlines() if backdrop.exists() else []
    entry = ':' + PLAY_DIR + '/AmiPiPlay'
    if entry not in lines:
        backdrop.write_text('\n'.join(lines + [entry]) + '\n', encoding='latin-1', newline='\n')


def verify(folder):
    pins = json.loads((folder / 'payload.json').read_text(encoding='ascii'))
    if set(pins) not in (set(PAYLOAD), set(PAYLOAD + UNIVERSAL), set(PAYLOAD + UNIVERSAL + PLAY), set(PAYLOAD + UNIVERSAL + PLAY + UPDATE), set(PAYLOAD + UNIVERSAL + PLAY + UPDATE + APP_FILES)):
        raise ValueError('Invalid Direct payload list')
    for name in UNIVERSAL + PLAY + UPDATE + APP_FILES:
        if name not in pins and ((folder/name).exists() or (folder/name).is_symlink()):
            raise ValueError('Unverified BCM2711 payload' if name in UNIVERSAL else 'Unverified Play payload')
    for name in pins:
        p = folder / name
        if not p.is_file() or p.is_symlink() or not p.stat().st_size or hashlib.sha256(p.read_bytes()).hexdigest() != pins[name]:
            raise ValueError('Invalid or missing Direct file: ' + name)


def make_mbr(storage, sectors):
    if not 4096 < sectors < 0x80000000 or sectors % 2048:
        raise ValueError("Unexpected system slice length")
    mbr = bytearray(512)
    for offset, kind, start, count in ((446, 0x0c, BOOT_START, BOOT_SECTORS), (462, 0x76, AMIGA_START, sectors)):
        mbr[offset:offset + 16] = struct.pack('<B3sB3sII', 0, b'\xfe\xff\xff', kind, b'\xfe\xff\xff', start, count)
    mbr[510:] = b'\x55\xaa'
    if storage == 'nvme':
        mbr[432:440] = b'ADNVME01'
    return mbr


def boot_tree(artifacts, target, files, storage="emmc", cow=False):
    for name in firmware_fetch.PINS['boot']:
        (target / name).write_bytes(files[name])
    if storage not in ('sd','emmc','nvme'):
        raise ValueError("Unknown storage")
    nvme = storage == 'nvme'
    shutil.copyfile(artifacts / ('nvme.gz' if nvme else 'AmiPiDirect.gz'), target / 'direct.gz')
    shutil.copyfile(artifacts / ('nvme-cow.gz' if nvme else 'sd-cow.gz'), target / 'cow.gz')
    kernel = 'cow.gz' if cow else 'direct.gz'
    shared = (artifacts / 'd2711.img').is_file() and not nvme
    config = ['# AmiPi Direct', '[all]', 'arm_64bit=1', 'os_check=0',
              'disable_splash=1', 'kernel_address=0x80000', 'auto_initramfs=0']
    if shared:
        for name in UNIVERSAL:
            shutil.copyfile(artifacts / name, target / name)
        # Keep CM4 SD/eMMC and Pi 4 on the same image. Modules also
        # match the respective Pi family filter on recent firmware.
        config.extend(['[pi4]', 'gpu_mem=32',
                       'kernel=' + ('c2711.img' if cow else 'd2711.img'),
                       'device_tree=bcm2711-rpi-4-b.dtb'])
        radio = None
        if not cow:
            # One initramfs per family. Mesa stays at 32 MiB and the
            # Pi 4B radio starts at 60 MiB. Keep mesa4.tar for rollback.
            initrd = 'mesa4.tar'
            if any(name in files for name in firmware_fetch.PINS['wifi']):
                for name, pin in firmware_fetch.PINS['wifi'].items():
                    if name not in files or hashlib.sha256(files[name]).hexdigest() != pin['sha256']:
                        raise ValueError('Missing or invalid radio file: ' + name)
                mesa = (target / initrd).read_bytes()
                if not 0 < len(mesa) <= 28 * 1024 * 1024:
                    raise ValueError('Invalid Mesa archive length')
                initrd = 'wifi4.bin'
                radio = firmware_fetch.pack_radio(files)
                (target / initrd).write_bytes(mesa.ljust(28 * 1024 * 1024, b'\0') + radio)
                (target / 'wifi5.bin').write_bytes(radio)
                notice = 'CYPRESS-COPYRIGHT.txt'
                (target / notice).write_bytes(files[notice])
            config.append('initramfs ' + initrd + ' 0x02000000')
        config.extend(['[cm4]', 'device_tree=bcm2711-rpi-cm4.dtb'])
        # Let the Pi 5 EEPROM pick the correct 2712 stepping's DTB.
        config.extend(['[pi5]', 'kernel=' + kernel])
        if radio is not None:
            config.append('initramfs wifi5.bin 0x03c00000')
        config.extend(['total_mem=2048',
                       'framebuffer_depth=32', 'framebuffer_ignore_alpha=1',
                       'framebuffer_width=1920', 'framebuffer_height=1080'])
    config.extend(['[cm5]', 'kernel=' + kernel,
                   'device_tree=bcm2712-rpi-cm5-cm5io.dtb', 'total_mem=2048',
                   'framebuffer_depth=32', 'framebuffer_ignore_alpha=1',
                   'framebuffer_width=1920', 'framebuffer_height=1080','[all]'])
    (target / 'config.txt').write_bytes(('\n'.join(config)+'\n').encode('ascii'))


def main(argv=None, *, gui=False, cancelled=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--storage', choices=['emmc','sd','nvme'], default='emmc')
    parser.add_argument('--update-key', type=Path, help='Independently trusted raw Ed25519 public key')
    parser.add_argument('--update-sequence', type=int, default=0, help='Installed release serial')
    parser.add_argument('--diskimage', action='store_true', help='Install DiskImage from the Classic FE disc')
    parser.add_argument('--cow', action='store_true', help='Diagnostic only. Discard guest writes at restart')
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('--source', '--folder', type=Path, help='Classic FE ISO and Update 1–3 LHA folder')
    source.add_argument('--iso', type=Path)
    parser.add_argument('--update', type=Path, action='append', default=[], help='Repeat for Updates 1, 2 and 3')
    parser.add_argument('--output', type=Path, required=True, help='New regular .img file')
    parser.add_argument('--firmware-dir', type=Path, help='Cache for Raspberry Pi files')
    parser.add_argument('--offline', action='store_true')
    parser.add_argument('--first-boot', action='store_true', help='Create data volumes on first boot (dedicated target only)')
    parser.add_argument('--grow-last', action='store_true', help='Use remaining whole MiB for the last data volume on first boot')
    parser.add_argument('--partitions', metavar='MIB,...',
                        help='1-8 volume sizes in MiB, starting with System (example: 2046,1024,1024)')
    parser.add_argument('--labels', help='Comma-separated volume labels starting with System')
    parser.add_argument('--capacity-mib', type=int, help='Actual target capacity in whole MiB, including boot area')
    args = parser.parse_args(argv)
    if args.source:
        if args.update:
            parser.error('Use --source alone or --iso with three --update options.')
        try:
            args.iso,args.update = find_inputs.scan(args.source)
        except (OSError,ValueError) as exc:
            parser.error(str(exc))
    elif len(args.update)!=3:
        parser.error('Specify all three updates or use --source.')
    args.cancelled = cancelled
    args.artifacts = DEFAULT
    if not args.firmware_dir and (DEFAULT.parent/'firmware').is_dir():
        args.firmware_dir = DEFAULT.parent/'firmware'
        args.offline = True
    if args.output.is_symlink():
        parser.error('Output cannot be a symbolic link')
    args.output = host_path(args.output)
    try:
        build(args)
    except (ValueError, OSError, ImportError) as exc:
        if gui:
            raise
        parser.exit(1, 'Image creation failed: ' + str(exc) + '\n')


if __name__ == '__main__':
    main()
