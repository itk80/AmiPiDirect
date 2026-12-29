# SPDX-License-Identifier: MPL-2.0
"""Decode a saved serial log or live UDP output. Never send disk commands."""
import re
import sys


def status(log):
    total = re.search(r"N3 total ([0-9a-f]{8})", log)
    if not total:
        return "Waiting for storage"
    sectors = int(total[1], 16)
    if not sectors:
        return "No source"
    if "NVME OS4 READY" in log:
        return "NVMe loader ready; confirm desktop with Amigent Version"
    if "EMMC OS4 READY" in log or "fallback" in log:
        return "Fallback to eMMC"
    if "error" in log or "FAIL" in log:
        return "Error; inspect serial log"
    if "N3 VERIFIED" in log:
        return "Clone verified"
    samples = re.findall(r"N3 (copy|verify) LBA ([0-9a-f]{8})\nN3 ms ([0-9a-f]{8})", log)
    if not samples:
        return "Checking source and target"
    phase, pos, ms = samples[-1]
    done = int(pos, 16)
    if done >= sectors:
        raise ValueError("progress outside source")
    return (f"{phase} {done/2048:g} of {sectors/2048:g} MiB "
            f"({100*done/sectors:.1f}%), elapsed {int(ms,16)/1000:.3f} s")


if __name__ == "__main__":
    print(status(sys.stdin.read()))
