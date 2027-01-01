/* SPDX-License-Identifier: MPL-2.0
 * N6 data-only unit. Addresses from SFS2 are relative to the original
 * RDB, not to the start of the namespace. Never expose the boot slice. */
#pragma once
#include "../c2/nv4.h"
#include "port.h"
enum { DATA_READY=8 };
static inline int data_range(unsigned a,unsigned n){
    return n && n<=128 && a>=NV4_DATA && a<=NV4_SPAN-n;
}
static inline int data_request(unsigned op,unsigned a,unsigned n){
    return (op==READ3 || op==WRITE3) && data_range(a,n);
}
