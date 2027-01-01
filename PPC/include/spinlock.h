/*
    Copyright © 2019-2025 Michal Schulz <michal.schulz@gmx.de>
    https://github.com/michalsc

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#pragma once

/* Keep the allocator's lock on its own cache line and its layout stable. */
typedef struct __attribute__((aligned(64))) {
    unsigned char busy;
} spinlock_t;

static inline void spinlock_init(spinlock_t *s)
{
    __atomic_store_n(&s->busy, 0, __ATOMIC_RELAXED);
}

static inline void spinlock_acquire(spinlock_t *s)
{
    for (;;) {
        if (!__atomic_test_and_set(&s->busy, __ATOMIC_ACQUIRE)) return;
        while (__atomic_load_n(&s->busy, __ATOMIC_RELAXED)) {
#ifdef __aarch64__
            __asm__ volatile ("yield");
#endif
        }
    }
}

static inline void spinlock_release(spinlock_t *s)
{
    __atomic_clear(&s->busy, __ATOMIC_RELEASE);
}
