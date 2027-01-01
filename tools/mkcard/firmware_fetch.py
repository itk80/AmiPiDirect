# SPDX-License-Identifier: MPL-2.0
"""Download verified CM5 device tree and license files into a local cache."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import urllib.parse
import urllib.request

PINS = json.loads(Path(__file__).with_name('firmware-pins.json').read_text())
MAX_FILE = 16 * 1024 * 1024


def url_for(pin):
    return 'https://raw.githubusercontent.com/' + pin['repository'] + '/' + pin['revision'] + '/' + pin['path']


def download(pin, target):
    with urllib.request.urlopen(url_for(pin), timeout=60) as response:
        final = urllib.parse.urlparse(response.geturl())
        if final.scheme != 'https' or final.hostname != 'raw.githubusercontent.com':
            raise ValueError('unexpected firmware download origin')
        data = response.read(MAX_FILE + 1)
    if len(data) > MAX_FILE:
        raise ValueError('firmware file exceeds download limit: ' + target.name)
    if hashlib.sha256(data).hexdigest() != pin['sha256']:
        raise ValueError('firmware file SHA-256 mismatch: ' + target.name)
    with tempfile.NamedTemporaryFile(dir=target.parent, delete=False) as f:
        temporary = Path(f.name)
        f.write(data)
    try:
        temporary.replace(target)
    finally:
        temporary.unlink(missing_ok=True)
    return data


def read_verified(path, pin):
    if path.stat().st_size > MAX_FILE:
        raise ValueError('firmware file too large: ' + path.name)
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != pin['sha256']:
        raise ValueError('firmware file SHA-256 mismatch: ' + path.name)
    return data


def collect(cache, offline=False):
    cache = Path(cache)
    cache.mkdir(parents=True, exist_ok=True)
    files = {}
    for group in PINS:
        for name, pin in PINS[group].items():
            path = cache / name
            if path.is_file():
                files[name] = read_verified(path, pin)
            elif offline:
                raise ValueError('offline firmware file missing: ' + name)
            else:
                print('Downloading', name, 'from', pin['repository'], pin['revision'][:12])
                files[name] = download(pin, path)
    return files


def pack_radio(files):
    blob=bytearray(b'AP603WF1'+struct.pack('<II',3,0))
    for name in ('cyfmac43455-sdio.bin','cyfmac43455-sdio.clm_blob','brcmfmac43455-sdio.txt'):
        data=files[name]
        if not data or len(data)>(65536 if name.endswith('.txt') else 1048576):
            raise ValueError(name)
        blob+=bytes(-len(blob)%4096)+struct.pack('<32sII32s',name.encode(),len(data),0,hashlib.sha256(data).digest())
        blob+=bytes(-len(blob)%4096)+data
    blob+=bytes(-len(blob)%4096)
    if len(blob)>1048576:
        raise ValueError('Radio payload exceeds 1 MiB')
    return blob


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cache-dir', type=Path, required=True, help='directory for the verified files (reusable offline)')
    p.add_argument('--offline', action='store_true')
    a = p.parse_args()
    try:
        files = collect(a.cache_dir, a.offline)
        print('Verified official firmware files:', len(files))
    except (OSError, ValueError) as error:
        p.exit(1, 'Firmware download failed: ' + str(error) + '\n')


if __name__ == '__main__':
    main()
