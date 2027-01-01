/* SPDX-License-Identifier: MPL-2.0
 * Exercise the card gate up to the first loader call, without guest mappings. */
#include <stdlib.h>
#include "attach.c"
static unsigned capacity = 0x3b18000u;
static int expected;
unsigned __real_direct_emmc_open(unsigned *info) { return capacity; }
int loader34(unsigned sectors, uint8_t *ram, uint8_t *buf) {
    exit(expected && sectors == capacity ? EXIT_SUCCESS : EXIT_FAILURE);
}
int main(void) {
    unsigned info[4] = {262144, capacity, 1, 0};
    if (__wrap_direct_emmc_open(info)) return 1;
    info[2] = 0;
    info[0] = 0;
    if (__wrap_direct_emmc_open(info)) return 1;
    info[0] = 262144;
    info[1] -= 2048;
    if (__wrap_direct_emmc_open(info)) return 1;
    info[1] = capacity;
    expected = 1;
    __wrap_direct_emmc_open(info);
    return 1;
}
