# SPDX-License-Identifier: MPL-2.0
"""Isolated slirp DHCP, ARP and UDP in the toolbox container."""
from client import query
import socket
import struct
import subprocess
import time
from pathlib import Path

import os
stage=int(os.environ.get("D14_BUS",2))
out = Path(os.environ.get("D14_OUT",f"build/d14{stage}"))
diag=bool(os.getenv("D15")) and os.getenv("D52") in ("1","ON")
version="AmiPi D52" if diag else "AmiPi D15" if os.environ.get("D15") else f"AmiPi D14.{stage}"
for el in ("on","off"):
    log=out/(el+".log")
    cmd=["qemu-system-aarch64","-M","virt,virtualization="+el,"-cpu","cortex-a76",
         "-m","128","-display","none","-nodefaults","-serial","stdio",
         "-global","virtio-mmio.force-legacy=false",
         "-netdev","user,id=lan,hostfwd=udp:127.0.0.1:16868-10.0.2.15:6868",
         "-device","virtio-net-device,netdev=lan,mac=52:54:00:12:34:56",
         "-kernel",str(out/os.environ.get("D14_IMAGE", "d14.img"))]
    with log.open("wb") as stream, subprocess.Popen(cmd,stdout=stream) as proc:
        try:
            end=time.monotonic()+5
            while "UDP 6868 OK" not in log.read_text():
                if proc.poll() is not None or time.monotonic()>end:
                    raise RuntimeError(log.read_text())
                time.sleep(.02)
            with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
                sock.connect(("127.0.0.1",16868))
                sock.settimeout(.5)
                def ask(data):
                    sock.send(data)
                    r=sock.recv(2048)
                    assert r[:1]==data[:1] and int.from_bytes(r[1:3],"big")==len(r)-3,r
                    return r[3:]
                for i in range(24):
                    assert ask(b'P')==version.encode()+b'\0'
                result=ask(b'L'+bytes(4))
                total,start=struct.unpack(">II",result[:8])
                if stage>=3:
                    assert b"PS32 MODEL" in result and b"P2 50322000" in result and b"STOP OK" in result,result
                    assert f"D14.{stage} PASS".encode() in result,result
                    assert (b"VPOSR A300" in result)==(stage==4)
                    if stage==4:
                        assert b"LISA 00F8" in result and b"PRA FF" in result
                assert start==0 and total==len(result)-8 and b'IP 10.0.2.15\n' in result
                assert ask(b'L'+struct.pack(">I",total))==struct.pack(">II",total,total)
                sock.settimeout(.06)
                for bad in (b'M', b'L', b'PP', b'X'*512):
                    sock.send(bad)
                    try: raise ValueError(sock.recv(512))
                    except socket.timeout: pass
                ip,speed,rx,tx,served=struct.unpack(">IIIII",ask(b'E'))
                assert ip==0x0a00020f and served==26 and speed==0
                print(f"PASS virt={el} DHCP UDP ping=24 log=2 rejected=4 rx={rx} tx={tx}")
            assert query("127.0.0.1","ping",16868)==version
            assert "UDP 6868 OK" in query("127.0.0.1","log",16868)
            eth=query("127.0.0.1","eth",16868)
            assert "requests=29" in eth
            print("PASS client",eth)
            if diag:
                from first_boot import capture
                result=capture("127.0.0.1",16868)
                assert result["model"] and not result["started"] and not result["ready"]
                assert result["events"][0][1]=="AMIPI D52 EL1"
                assert result["events"][-1][1]=="UDP 6868 OK"
                assert result["progress"]["frames"]==0 and not result["serial"]
                assert result["status"]=="model"
                import json
                (out/(el+".json")).write_text(json.dumps(result,indent=2))
                print("PASS D52 timed UDP milestones",el)
            if os.environ.get("D15"):
                with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as probe:
                    probe.connect(("127.0.0.1",16868))
                    probe.settimeout(.5)
                    for tag,offset,sz in [(b'B',0,496),(b'B',0xffffffff,16),(b'J',0,0)]:
                        probe.send(tag+struct.pack('>I',offset))
                        reply=probe.recv(2048)
                        assert reply[:3]==tag+struct.pack('>H',sz) and len(reply)==3+sz
                        if tag==b'B':
                            left,state,frames,active=struct.unpack('>4I',reply[3:19])
                            assert left>0 and not (state or frames or active)
                print("PASS D15 status bounds + inactive guest")

        finally:
            proc.terminate()
            proc.wait(timeout=2)

# A separate isolated Ethernet segment. No slirp ARP cache or external socket.
def raw_test():
    import ipaddress
    def ip(s):return ipaddress.ip_address(s).packed
    def word(v):return struct.pack(">H",v)
    def checksum(data):
        if len(data)%2:data+=bytes(1)
        n=sum(x[0] for x in struct.iter_unpack(">H",data))
        while n>>16:n=(n&65535)+(n>>16)
        return word(n^65535)
    server=ip("192.0.2.1")
    client=ip("192.0.2.42")
    host=bytes.fromhex("02123456789a")
    guest=bytes.fromhex("525400123456")
    broadcast=b"\xff"*6
    def packet(payload,dhcp=False):
        addr=b"\xff"*4 if dhcp else client
        h=bytes.fromhex("4500")+word(28+len(payload))+bytes.fromhex("0000000040110000")+server+addr
        u=(word(67)+word(68) if dhcp else word(4321)+word(6868))+word(8+len(payload))+bytes(2)+payload
        return (broadcast if dhcp else guest)+host+word(2048)+h[:10]+checksum(h)+h[12:]+u
    peer,dev=socket.socketpair()
    with peer,dev:
        peer.settimeout(2)
        def read(n):
            data=bytearray()
            while len(data)<n:
                chunk=peer.recv(n-len(data))
                if not chunk:raise EOFError
                data.extend(chunk)
            return bytes(data)
        def frame():
            n=int.from_bytes(read(4),"big")
            assert 14<=n<=1514
            return read(n)
        def send(data):peer.sendall(struct.pack(">I",len(data))+data)
        args=cmd.copy()
        args[args.index("-netdev")+1]=f"socket,id=lan,fd={dev.fileno()}"
        with (out/"raw.log").open("wb") as stream, subprocess.Popen(args,pass_fds=(dev.fileno(),),stdout=stream) as proc:
            try:
                discover=frame()
                assert discover[282:285]==bytes([53,1,1])
                def reply(kind):
                    boot=bytearray(discover[42:282])
                    boot[0]=2;boot[16:20]=client
                    return packet(boot+bytes([53,1,kind,54,4])+server+bytes([51,4,0,0,1,0,255]),True)
                send(reply(2))
                assert frame()[282:285]==bytes([53,1,3])
                send(reply(5))
                fields=bytes.fromhex("000108000604")
                send(broadcast+host+word(2054)+fields+word(1)+host+server+bytes(6)+client)
                assert frame()[:42]==host+guest+word(2054)+fields+word(2)+guest+client+host+server
                ping=packet(b"P")
                for i in (24,40):
                    bad=bytearray(ping);bad[i]^=1;send(bad)
                send(packet(b"E"))
                r=frame()
                assert r[42:45]==b'E\x00\x14' and r[45:49]==client and r[61:65]==bytes(4)
                assert checksum(r[14:34])==checksum(client+server+word(17)+word(31)+r[34:65])==bytes(2)
                print("PASS raw DHCP + ARP reply, bad IPv4/UDP checksums ignored, valid response checksums")
            finally:
                proc.terminate()
                proc.wait(timeout=2)

raw_test()
