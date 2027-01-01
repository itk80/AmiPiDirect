# SPDX-License-Identifier: MPL-2.0
"""Create DirectFW.bin with an external Ed25519 publisher key."""
import argparse
import gzip
import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("family", type=int, choices=(4, 5))
    for arg in ("current", "candidate", "unstamped", "key", "output"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    blob = args.candidate.read_bytes()
    plain = gzip.decompress(blob) if args.family == 5 else blob
    original = args.unstamped.read_bytes()
    marker = b"APDFW-ID-UNSET!!"
    digest = lambda x: hashlib.sha256(x).digest()
    # Both linker inputs retain the marker. Pi 5 appends Mesa and
    # updates the header before stamping, Pi 4 extracts a flat binary.
    if original.count(marker) == 1:
        pos = original.index(marker)
        anchor = original[pos-32:pos]
        at = plain.find(anchor)
        while at >= 0:
            start = at+len(anchor)
            raw = plain[:start]+marker+plain[start+16:]
            if digest(raw)[:16] == plain[start:start+16]:
                original = raw
                break
            at = plain.find(anchor, at+1)
    identity = digest(original)[:16]
    if (original.count(marker) != 1 or plain != original.replace(marker, identity)
            or not 0 < len(blob) <= 16*1024*1024 or blob == args.current.read_bytes()):
        parser.error("Expected a distinct stamped release and its linker input (core.img or run.elf)")
    msg = (struct.pack("<8sII", b"APDFW001", args.family, len(blob))
           + digest(args.current.read_bytes()) + digest(blob) + identity)
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)/"manifest"
        path.write_bytes(msg)
        sig = subprocess.check_output(["openssl", "pkeyutl", "-sign", "-rawin",
                                       "-inkey", str(args.key), "-in", str(path)])
    if len(sig) != 64:
        parser.error("Expected an Ed25519 signature")
    with args.output.open("xb") as out:
        out.write(msg+sig)

if __name__ == "__main__":
    main()
