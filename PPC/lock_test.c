/* SPDX-License-Identifier: MPL-2.0 */
#include <pthread.h>
#include "spinlock.h"
#include "globals.h"

_Static_assert(sizeof(spinlock_t) == 64 && _Alignof(spinlock_t) == 64, "TLSF lock layout");
_Static_assert(DIRECT_JIT_BYTES == 32 * (2u << 20) && DIRECT_TB_MUL == 1, "Direct host layout");
static spinlock_t lock;
static unsigned count;
static void *worker(void *unused)
{
    (void)unused;
    for (unsigned i = 0; i < 25000; i++) {
        spinlock_acquire(&lock);
        ++count;
        spinlock_release(&lock);
    }
    return 0;
}
int main(void)
{
    pthread_t workers[4];
    spinlock_init(&lock);
    for (unsigned i = 0; i < 4; i++)
        if (pthread_create(&workers[i], 0, worker, 0)) return 1;
    for (unsigned i = 0; i < 4; i++)
        if (pthread_join(workers[i], 0)) return 2;
    return count != 100000;
}
