/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
/* Native LBA units. A backend is local to one ARM execution environment.
 * Intentionally no media write operation in N0/N1. */
struct block0 {
    uint64_t blocks;
    uint32_t bytes, max_io;
    void *context;
    int (*read)(void *,uint64_t,unsigned,uint8_t *);
};
static inline int read0(const struct block0 *d,uint64_t lba,unsigned count,
                        uint8_t *dst,uint64_t capacity){
    if(!d || !d->read || !dst || !count || count>d->max_io ||
       (d->bytes!=512 && d->bytes!=4096) || (uint64_t)count*d->bytes>capacity ||
       lba>=d->blocks || count>d->blocks-lba)return 0;
    return d->read(d->context,lba,count,dst);
}
