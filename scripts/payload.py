# SPDX-License-Identifier: MPL-2.0
"""Generate the D34 header for a locally built ARM Mesa archive."""
from pathlib import Path
import ipaddress, hashlib, sys, tarfile
p=Path(sys.argv[1])
size=p.stat().st_size
if not 0<size<=28*1024*1024:
    raise SystemExit("Mesa archive outside D34 reservation")
with tarfile.open(p,'r:') as t:
    for name in ('init','lib/aarch64-linux-gnu/libgallium-26.3.3.so','lib/aarch64-linux-gnu/libEGL.so.1'):
        ident=t.extractfile(name).read(20)
        if ident[:6]!=b'\x7fELF\x02\x01' or ident[18:20]!=b'\xb7\x00':
            raise SystemExit('Not an ARM64 LE ELF: '+name)
    if not t.getmember('dev/dri/renderD128').ischr() or not t.getmember('dev/amipi603-gl').ischr():
        raise SystemExit("Missing device nodes")
digest=hashlib.sha256(p.read_bytes()).digest()
Path(sys.argv[2]).write_text(f"""#define PEER {int(ipaddress.IPv4Address(sys.argv[3]))}u
#define TOTAL {size+11337728+4}u
#define MESA_TAR 1
#define SEED 4u
#define PAGES 0u
static const unsigned char expected[32]={{{','.join(map(str,digest))}}};
""")
print('Mesa archive',size,digest.hex())
