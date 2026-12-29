/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
#include <stddef.h>

enum { PS32_SIZE = 655690, STARTUP_WORDS = 250 };
enum result { READY, BAD_IMAGE, BUS_ERROR };
struct sink {
    int (*begin)(void);
    int (*put)(uint32_t word);
    int (*finish)(void);
    void (*abort)(void);
};
enum result configure_ps32(const struct sink *, const uint8_t *, size_t);
uint32_t crc_byte(uint32_t crc, uint8_t b);
