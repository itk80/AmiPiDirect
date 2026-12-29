# SPDX-License-Identifier: MPL-2.0
"""The first boot stage for BCM2711 on QEMU's Pi 4: entry in EL2, the tree,
the framebuffer of the mailbox, MMU and timer. And no instruction a Cortex-A72
does not have."""
import re
import subprocess
import sys

elf, image, dtb = sys.argv[1:]
EXPECTED = """AMIPI D14 EL1
AMIPI D14 EL1
EL 00000002
MIDR 410FD083
CPU 80000000
ACT 00000000
FB 3C100000
FB E 3C196000
DTB 08000000
RES 00000000
LEN 00001000
RAM 00000000
LEN 3C000000
HDMI OK
MMU OK
TIMER OK
D14 PASS
"""
code = subprocess.run(["aarch64-linux-gnu-objdump", "-d", "--no-show-raw-insn", elf],
                      check=True, capture_output=True, text=True).stdout
late = re.findall(r"\t((?:ldapr|ldapur|stlur|ldadd|ldclr|ldeor|ldset|swp|cas|pac|aut|retaa|sqrdml)\w*)", code)
assert not late, sorted(set(late))
cmd = ["qemu-system-aarch64", "-M", "raspi4b", "-display", "none", "-serial", "stdio",
       "-kernel", image, "-dtb", dtb]
with subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True) as proc:
    try:
        got = "".join(proc.stdout.readline() for _ in EXPECTED.splitlines())
    finally:
        proc.kill()
assert got.replace("\r", "") == EXPECTED, got
print("PASS BCM2711 first stage on QEMU raspi4b, ARMv8.0 code only")
