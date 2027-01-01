# SPDX-License-Identifier: MPL-2.0
"""Only reviewed user-space components. Boot drivers must never be swapped from DOS."""
import json,sys
from doclist import DOCS
from pathlib import Path
pins=json.loads(Path(sys.argv[1]).read_text())
for name,target in [('PiMon','Utilities/PiMon'),('PiNet','Utilities/PiNet'),
                    ('GLLib','C/GLLib'),('SoftComposite','Libs/Picasso96/SoftComposite'),
                    ('minigl.library','Libs/AmiPiDirect/minigl.library'),
                    ('AmiPiPlay','Utilities/AmiPiPlay/AmiPiPlay'),
                    ('puae','Utilities/AmiPiPlay/Emulator/puae'),
                    ('AmiPiHDD','Utilities/AmiPiHDD'),('PiRamTest','Utilities/PiRamTest'),
                    ('PiBench','Utilities/PiBench'),('GuestBench','C/GuestBench'),
                    ('amigentd','Utilities/amigentd'),*[(name,'AmiPiDocs/'+name) for name in DOCS],
                    ('Sequence','DirectUpdate/Serial'),
                    ('PiMonCLI','C/PiMon')]:
    pins.setdefault(name,'00'*32)
    values=','.join(str(v) for v in bytes.fromhex(pins[name]))
    assert len(bytes.fromhex(pins[name]))==32
    print('{"SYS:%s","SYS:DirectUpdate/%s","SYS:DirectUpdate/%s.old","SYS:DirectUpdate/%s.bad",{%s}},'
          %(target,name,name,name,values))
