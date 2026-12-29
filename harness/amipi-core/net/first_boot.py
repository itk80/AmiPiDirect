# SPDX-License-Identifier: MPL-2.0
"""Read only. One known host, no scan or power/boot control."""
import argparse
import ipaddress
import json
import struct
import time
from client import query


def classify(s):
    for line in [event[1] for event in s["events"]] + s["serial"].splitlines():
        if any(tag in line for tag in (" FAIL"," OVERLAP","PCIE LOST","LEASE END")):
            return line[:120]
    if s["model"]:
        return "model"
    if not s["started"]:
        return "before CPU1"
    if "EMMC OS4 READY" not in s["serial"]:
        return "waiting for eMMC loader"
    if not s["progress"]["frames"]:
        return "loader ready, waiting for scanout"
    return "loader ready, scanout recorded"


def capture(host,port=6868):
    def get(cmd):
        return query(host,cmd,port)
    if get("ping")!="AmiPi D52":
        raise ValueError("unexpected firmware")
    for _ in range(3):
        lines=get("log").splitlines()
        data=get("timeline")
        stamps=data.pop("times")
        if len(lines)==len(stamps):
            break
    else:
        raise ValueError("unstable or truncated journal")
    data.update(events=list(zip(stamps,lines)),progress=get("progress"),
                serial=get("serial"),eth=get("eth"))
    data["status"]=classify(data)
    return data


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host",type=ipaddress.IPv4Address)
    args=parser.parse_args()
    for i in range(3):
        if i:time.sleep(1)
        try:
            record=capture(args.host)
        except (OSError,ValueError,struct.error) as exc:
            print(json.dumps({"sample":i,"error":str(exc)}),flush=True)
            raise SystemExit(1)
        print(json.dumps(record),flush=True)
