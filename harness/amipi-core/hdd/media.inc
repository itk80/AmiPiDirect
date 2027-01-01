/* SPDX-License-Identifier: MPL-2.0 */
#include "extra.h"
static struct dm_tail tail;
unsigned dm_capacity(void){return tail.capacity;}
unsigned dm_extra(int create){return create?tail_create(&tail):tail.free;}
int dm_secondary(unsigned a,unsigned n,uint8_t *p,unsigned op){
    return tail_io(&tail,a,n,p,op);
}
