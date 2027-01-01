# SPDX-License-Identifier: MPL-2.0
"""Stamp a deterministic trial identity before compression. Not a signature."""
import hashlib,sys
from pathlib import Path
MARK=b'APDFW-ID-UNSET!!'
def stamp(image):
    if MARK not in image:return image
    if image.count(MARK)!=1:raise ValueError('Ambiguous firmware ID')
    return image.replace(MARK,hashlib.sha256(image).digest()[:16])
if __name__=='__main__':
    p=Path(sys.argv[1])
    p.write_bytes(stamp(p.read_bytes()))
