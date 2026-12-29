/* SPDX-License-Identifier: MPL-2.0 */
#include "bus.h"

uint32_t crc_byte(uint32_t crc, uint8_t b)
{
    crc ^= b;
    for (unsigned i = 0; i < 8; ++i)
        crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    return crc;
}

/* BCM2712 PIO stream. The backend owns timing and must bound every wait. */
enum result configure_ps32(const struct sink *io, const uint8_t *src, size_t len)
{
    if (!src || len != PS32_SIZE) return BAD_IMAGE;
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < len; ++i) crc = crc_byte(crc, src[i]);
    if (~crc != 0x90e4e21du) return BAD_IMAGE;
    if (!io->begin()) goto fail;
    for (size_t i = 0; i < len; i += 4) {
        uint32_t word = 0;
        for (size_t j = 0; j < 4; ++j)
            word = (word << 8) | (i+j < len ? src[i+j] : 0);
        if (!io->put(word)) goto fail;
    }
    for (unsigned i = 0; i < STARTUP_WORDS; ++i)
        if (!io->put(0)) goto fail;
    if (io->finish()) return READY;
fail:
    io->abort();
    return BUS_ERROR;
}
