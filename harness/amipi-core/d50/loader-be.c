// SPDX-License-Identifier: MPL-2.0
// Exercise the actual BE loader object under qemu-aarch64_be, without libc.
#include <stddef.h>
#include <stdint.h>
extern int sha256_vector(size_t, const uint8_t **, const size_t *, uint8_t *);
static int check(void)
{
    static const char expected[] = "5099c6a56203f9687f7d33f4bfdf576d31dc91f6b695ecea38b2770c87631135";
    static const char hex[] = "0123456789abcdef";
    _Alignas(16) uint8_t data[129 + 15], out[32];
    const size_t size = 129;
    for (unsigned offset = 0; offset < 16; ++offset) {
        const uint8_t *input = data + offset;
        for (unsigned i = 0; i < size; ++i) data[offset + i] = i;
        if (sha256_vector(1, &input, &size, out)) return 1;
        for (unsigned j = 0; j < 32; ++j)
            if (hex[out[j] >> 4] != expected[j*2] ||
                hex[out[j] & 15] != expected[j*2+1]) return 2 + offset;
    }
    return 0;
}
void _start(void)
{
    register long status asm("x0") = check();
    register long exit_nr asm("x8") = 93;
    asm volatile("svc 0" :: "r"(status), "r"(exit_nr) : "memory");
    __builtin_unreachable();
}
