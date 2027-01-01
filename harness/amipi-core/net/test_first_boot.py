# SPDX-License-Identifier: MPL-2.0
"""Offline failure fixtures and multi-datagram guest log."""
from unittest.mock import patch
import struct
from client import query
from first_boot import classify

s=dict(events=[],serial="",model=False,started=False,progress=dict(frames=0))
assert classify(s)=="before CPU1"
s["started"]=True
assert classify(s)=="waiting for eMMC loader"
s["serial"]="LOADER FAIL 00000006\n"
assert classify(s)=="LOADER FAIL 00000006"
s["serial"]="EMMC OS4 READY a3000000\n"
assert classify(s)=="loader ready, waiting for scanout"
s["progress"]["frames"]=42
assert classify(s)=="loader ready, scanout recorded"
s["events"]=[(10,"CPU3 FAIL")]
assert classify(s)=="CPU3 FAIL"

with patch("client.socket.socket") as factory:
    sock=factory.return_value.__enter__.return_value
    sock.recv.side_effect=[b"J\x04\x00"+b"a"*1024,b"J\x00\x01b"]
    assert query("127.0.0.1","serial")=="a"*1024+"b"
    sock.send.assert_called_with(b"J"+struct.pack(">I",1024))
    # BCM2711 has a 2 KiB boot journal, twice the BCM2712 size.
    sock.recv.side_effect=[b"L"+struct.pack(">HII",520,2048,i)+b"x"*512
                           for i in range(0,2048,512)]
    assert query("127.0.0.1","log")=="x"*2048
    for limit in (2049,0):
        sock.recv.side_effect=[b"L"+struct.pack(">HII",9,limit,0)+b"x"]
        try:
            query("127.0.0.1","log")
        except ValueError:
            pass
        else:
            raise AssertionError("invalid log length accepted")
    for raw in (b"",struct.pack(">III",1,1,2),struct.pack(">II",1,8)):
        sock.recv.side_effect=[b"T"+struct.pack(">H",len(raw))+raw]
        try:
            query("127.0.0.1","timeline")
        except ValueError:
            continue
        raise AssertionError("invalid timeline accepted")
print("PASS D52 first-boot classifier, paged serial and invalid timestamps")
