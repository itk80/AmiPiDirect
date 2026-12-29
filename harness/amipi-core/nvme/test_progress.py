# SPDX-License-Identifier: MPL-2.0
from progress import status
s = "N3 total 01d20000\nN3 copy LBA 00080000\nN3 ms 00006151\n"
assert status(s) == "copy 256 of 14912 MiB (1.7%), elapsed 24.913 s"
assert status(s + "N3 verify LBA 00000000\nN3 ms 000000ff").startswith("verify 0 ")
assert status(s + "N3 compare error").startswith("Error")
assert status(s + "N3 VERIFIED").startswith("Clone verified")
assert status(s + "N3 VERIFIED\nEMMC OS4 READY").startswith("Fallback")
assert status(s + "NVME OS4 READY").startswith("NVMe")
