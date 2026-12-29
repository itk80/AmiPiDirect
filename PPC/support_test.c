/* SPDX-License-Identifier: MPL-2.0 */
/* support.c on the build machine (AArch64 Linux): PPC/check.sh compiles the two together and runs the result.
   arm_dcache_invalidate is left out, it cannot run outside EL1. */
#include "support.h"

static uint8_t a[4096 + 64], b[4096 + 64];

int main(void)
{
    for (unsigned n = 0; n < 300; n = n * 2 + 1)                /* 0, 1, 3, 7 ... 255: lengths around word edges */
        for (unsigned off = 0; off < 9; off++) {
            for (unsigned i = 0; i < sizeof a; i++) { a[i] = i * 7 + 1; b[i] = 0xee; }
            if (memcpy(b + 16 + off, a + off, n) != b + 16 + off) return 1;
            for (unsigned i = 0; i < sizeof b; i++) {
                unsigned in = i >= 16 + off && i < 16 + off + n;
                if (b[i] != (in ? a[i - 16] : 0xee)) return 2;
            }
            if (memset(b + 16 + off, 0x5a, n) != b + 16 + off) return 3;
            bzero(b + 16 + off + n, 3);
            for (unsigned i = 0; i < sizeof b; i++) {
                unsigned at = 16 + off, want = i < at ? 0xee : i < at + n ? 0x5a : i < at + n + 3 ? 0 : 0xee;
                if (b[i] != want) return 4;
            }
        }
    if (memset(NULL, 1, 8) != NULL) return 5;                   /* a null pointer is left alone */
    bzero(NULL, 8);
    if (strlen("") != 0 || strlen("a") != 1 || strlen("PowerPC 603e") != 12) return 6;
    for (unsigned i = 0; i < sizeof a; i++) a[i] = i;
    arm_flush_cache((uintptr_t)a + 3, 4096);                    /* the data survives a flush */
    arm_icache_invalidate((uintptr_t)a + 3, 4096);
    for (unsigned i = 0; i < sizeof a; i++) if (a[i] != (uint8_t)i) return 7;
    return 0;
}
