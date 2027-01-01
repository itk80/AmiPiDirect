/*
    Copyright © 2019 Michal Schulz <michal.schulz@gmx.de>
    https://github.com/michalsc

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#ifndef _SUPPORT_H
#define _SUPPORT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdarg.h>

#include <stdbool.h>
#include <stddef.h>

/* Live PPC registers survive calls through the bridge. GCC 15 can still
 * use v22 in vectorized MMU code with the -ffixed options alone. */
#if defined(__aarch64__) && defined(__ARM_NEON) && !defined(__clang__)
typedef unsigned char direct_simd __attribute__((vector_size(16)));
#define DIRECT_RESERVE(n) register direct_simd direct_live_##n asm("q" #n)
DIRECT_RESERVE(19);
DIRECT_RESERVE(20);
DIRECT_RESERVE(21);
DIRECT_RESERVE(22);
DIRECT_RESERVE(23);
DIRECT_RESERVE(24);
DIRECT_RESERVE(25);
DIRECT_RESERVE(26);
#undef DIRECT_RESERVE
#endif

#define TRUE 1
#define FALSE 0

#define xstr(s) str(s)
#define str(s) #s

#define _abs(x) ((x) < 0 ? -(x) : (x))

typedef struct {
    uint64_t hi;
    uint64_t lo;
} uint128_t;

#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__

#define L16(x) ((((x) & 0xff00) >> 8) | (((x) & 0x00ff) << 8))
#define L32(x) (((L16(x)) << 16) | L16(((x) >> 16) & 0xffff))
#define L64(x) (((L32(x)) << 32) | L32(((x) >> 32) & 0xffffffff))

static inline uint64_t BE64(uint64_t x) { return x; }
static inline uint32_t BE32(uint32_t x) { return x; }
static inline uint16_t BE16(uint16_t x) { return x; }

static inline uint64_t LE64(uint64_t x) { return __builtin_bswap64(x); }
static inline uint32_t LE32(uint32_t x) { return __builtin_bswap32(x); }
static inline uint16_t LE16(uint16_t x) { return __builtin_bswap16(x); }

#else

#define L16(x) (x)
#define L32(x) (x)
#define L64(x) (x)

static inline uint64_t BE64(uint64_t x) { return __builtin_bswap64(x); }
static inline uint32_t BE32(uint32_t x) { return __builtin_bswap32(x); }
static inline uint16_t BE16(uint16_t x) { return __builtin_bswap16(x); }

static inline uint64_t LE64(uint64_t x) { return x; }
static inline uint32_t LE32(uint32_t x) { return x; }
static inline uint16_t LE16(uint16_t x) { return x; }

#endif



static inline uint32_t rd32le(uintptr_t iobase) {
    return LE32(*(volatile uint32_t *)(iobase));
}

static inline uint32_t rd32be(uintptr_t iobase) {
    return BE32(*(volatile uint32_t *)(iobase));
}

static inline uint16_t rd16le(uintptr_t iobase) {
    return LE16(*(volatile uint16_t *)(iobase));
}

static inline uint16_t rd16be(uintptr_t iobase) {
    return BE16(*(volatile uint16_t *)(iobase));
}

static inline uint8_t rd8(uintptr_t iobase) {
    return *(volatile uint8_t *)(iobase);
}

static inline void wr32le(uintptr_t iobase, uint32_t value) {
    *(volatile uint32_t *)(iobase) = LE32(value);
}

static inline void wr32be(uintptr_t iobase, uint32_t value) {
    *(volatile uint32_t *)(iobase) = BE32(value);
}

static inline void wr16le(uintptr_t iobase, uint16_t value) {
    *(volatile uint16_t *)(iobase) = LE16(value);
}

static inline void wr16be(uintptr_t iobase, uint16_t value) {
    *(volatile uint16_t *)(iobase) = BE16(value);
}

static inline void wr8(uintptr_t iobase, uint8_t value) {
    *(volatile uint8_t *)(iobase) = value;
}

static inline void dsb() {
    __asm__ volatile ("dsb sy");
}

static inline void dmb() {
    __asm__ volatile ("dmb sy");
}

void kprintf(const char *, ...);
void arm_flush_cache(uintptr_t, uint32_t);
void arm_icache_invalidate(uintptr_t, uint32_t);
void arm_dcache_invalidate(uintptr_t, uint32_t);
size_t strlen(const char *);
void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);
void bzero(void *, size_t);
extern void *tlsf;
#define likely(x)       __builtin_expect(!!(x), 1)
#define unlikely(x)     __builtin_expect(!!(x), 0)
#define __used__        __attribute__((used))

#ifdef __cplusplus
}
#endif

#endif /* _SUPPORT_H */
