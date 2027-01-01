#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""D14 read-only console. Supply one known address, no discovery."""
import argparse
import ipaddress
import socket
import struct


def query(host, command, port=6868):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.settimeout(1)
        sock.connect((str(ipaddress.IPv4Address(host)),port))

        def ask(request):
            for _ in range(3):
                sock.send(request)
                try:
                    reply=sock.recv(2048)
                except socket.timeout:
                    continue
                if len(reply)>=3 and reply[:1]==request[:1] and int.from_bytes(reply[1:3],"big")==len(reply)-3:
                    return reply[3:]
            raise TimeoutError("no valid D14 reply")

        if command=="diag6":return struct.unpack(">36I",ask(b"h"))
        if command=="hvs6":
            data=struct.unpack(">124I",ask(b"H"))
            return [list(data[:16])]+[list(data[i:i+18]) for i in range(16,124,18)]
        if command=="io4":
            return dict(zip(("tx","rx","drops","enabled","link","mouse","keys","pending"),struct.unpack(">8I",ask(b"O"))))
        if command=="gpu4":
            return dict(zip(("version","hz","bins","renders","errors","optional_domain_rejected"),
                            struct.unpack(">6I",ask(b"G"))))
        if command=="irq4":
            return dict(zip(("ticks","dec","external_samples","reads","writes","io",
                             "cow_hits","cow_sectors","guest_errors","sd_errors","sd_reads","irq_test","frames"),
                            struct.unpack(">13I",ask(b"K"))))
        if command=="timeline":
            raw=ask(b"T")
            if not 8<=len(raw)<=264 or len(raw)%4:
                raise ValueError("invalid timeline")
            now,flags,*times=struct.unpack(">%dI"%(len(raw)//4),raw)
            if flags&~7 or times!=sorted(times) or (times and times[-1]>now):
                raise ValueError("bad boot timestamps")
            return dict(ms=now,model=bool(flags&1),ready=bool(flags&2),
                        started=bool(flags&4),times=times)
        if command=="progress":
            raw=ask(b"B"+bytes(4))
            left,state,frames,info=struct.unpack_from(">4I",raw)
            return dict(left=left,state=state,frames=frames,temp_mc=info>>8)
        if command=="serial":
            data=bytearray()
            while len(data)<0xfffc:
                block=ask(b"J"+struct.pack(">I",len(data)))
                if len(block)>1024 or len(data)+len(block)>0xfffc:
                    raise ValueError("invalid serial length")
                data.extend(block)
                if len(block)<1024:break
            return data.decode("latin1")
        if command=="ping":
            return ask(b"P").rstrip(b"\0").decode("ascii")
        if command=="clocks":
            raw=ask(b"C")
            total,=struct.unpack_from(">I",raw)
            rows=struct.unpack(">"+str(min(total,120))+"I",raw[4:])
            return dict(samples=total,mhz=[v>>16 for v in rows],
                        flags=sorted({v>>8&255 for v in rows}),temp_c=[v&255 for v in rows])
        if command=="wakes":
            return struct.unpack(">I",ask(b"W"))[0]
        if command=="aga":
            fields="phase err bytes blits fields flips samples words palette line bank dma prior intena".split()
            data=ask(b"V")
            return dict(zip(fields,struct.unpack(">12I" if len(data)==48 else ">14I",data)))
        if command=="chip":
            fields="passes pushed bound scans exported imported races released expired errors aga_bytes aga_live aga_error".split()
            data=ask(b"Z")
            if len(data)==84:
                fields+="checked bad expected actual retired audio_pending video_pending live_check".split()
            return dict(zip(fields,struct.unpack(">%dI"%len(fields),data)))
        if command=="bus":
            fields="owner prior sent read status irq mask sectors ids reads errors result aud0 aud1 aud2 aud3".split()
            return dict(zip(fields,struct.unpack(">16I",ask(b"Y"))))
        if command=="paula":
            fields="state verified blocks left right irq starved err dma peak drop".split()
            return dict(zip(fields,struct.unpack(">11I",ask(b"A"))))
        if command=="queues":
            fields="gap_us rx_peak tx_peak rx_overrun rx_unavailable tx_busy drop".split()
            return dict(zip(fields,struct.unpack(">7I",ask(b"Q"))))
        if command=="net":
            return dict(zip("tx rx drop enabled ip".split(),struct.unpack(">5I",ask(b"N"))))
        if command=="input":
            fields="polls mouse keys dropped error active pending prompts".split()
            return dict(zip(fields,struct.unpack(">8I",ask(b"I"))))
        if command=="eth":
            ip,speed,rx,tx,served=struct.unpack(">IIIII",ask(b"E"))
            link=f"{speed} Mbps" if speed else "virtual"
            return f"IP {ipaddress.IPv4Address(ip)} link={link} RX={rx} TX={tx} requests={served}"
        if command!="log":
            raise ValueError(command)
        log=bytearray()
        while True:
            reply=ask(b"L"+struct.pack(">I",len(log)))
            total,pos=struct.unpack(">II",reply[:8])
            if pos!=len(log) or not pos<=total<=2048 or len(reply)-8>min(512,total-pos):
                raise ValueError("invalid log offset")
            log.extend(reply[8:])
            if len(log)==total:
                return log.decode("ascii").rstrip()
            if len(reply)==8:
                raise ValueError("truncated log")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host",type=ipaddress.IPv4Address)
    parser.add_argument("command",choices=["diag6","hvs6","gpu4","io4","irq4","timeline","progress","serial","ping","eth","log","input","net","queues","chip","bus","aga","paula","wakes","clocks"])
    args=parser.parse_args()
    try:
        print(query(args.host,args.command))
    except (OSError,ValueError,struct.error) as error:
        parser.exit(1,f"{error}\n")
