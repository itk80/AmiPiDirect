# SPDX-License-Identifier: MPL-2.0
"""Discover Classic FE and reviewed updates at depth zero or one."""
from pathlib import Path
from iso9660 import ISO, SECTOR, number
import os4_updates


def classic(path):
    try:
        disc = ISO(path)
        with disc.file:
            size = number(disc.root, 10)
            if size > 32*1024*1024:
                return False
            root = disc.read(number(disc.root, 2)*SECTOR, size)
            if disc.joliet:
                root = root.replace(b'\x00', b'')
            root = root.lower()
            return b'installation-files' in root and b'bootfloppy' in root and b'system' in root
    except (ValueError, IndexError):
        return False


def scan(folder):
    folder = Path(folder)
    if not folder.is_dir():
        raise ValueError('Choose a folder containing Classic FE and the three updates.')
    discs, updates, rejected = [], {}, []
    folders = [folder] + sorted(p for p in folder.iterdir()
                                if not p.name.startswith('.') and not p.is_symlink() and p.is_dir())
    for directory in folders:
        for path in sorted(directory.iterdir()):
            ext = path.suffix.lower()
            if ext not in ('.lha', '.iso') or path.name.startswith('.') or path.is_symlink() or not path.is_file():
                continue
            if ext == '.iso':
                if classic(path):
                    discs.append(path)
                else:
                    rejected.append(path.name)
            elif path.stat().st_size <= 128*1024*1024:
                try:
                    key = os4_updates.identify(path)
                except ValueError:
                    if 'update' in path.name.lower():
                        rejected.append(path.name)
                    continue
                if key in updates:
                    raise ValueError(f'Multiple copies of Update {key} ({updates[key]} and {path}). Select one manually.')
                updates[key] = path
    if len(discs)>1:
        raise ValueError('Multiple Classic FE discs found. Select one ISO manually.')
    missing = ([] if discs else ['extracted Classic FE .iso']) + [
        'Update '+str(n)+' .lha' for n in (1,2,3) if n not in updates]
    if missing:
        detail = (' Check these files: '+', '.join(rejected[:6])+'.') if rejected else ''
        raise ValueError('Missing or unrecognized: '+', '.join(missing)+'.'+detail+
                         ' Select the Classic FE ISO and original Update 1, 2 (53.14), 3 (53.34) archives.')
    return discs[0], [updates[n] for n in (1,2,3)]
