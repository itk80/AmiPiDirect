/* SPDX-License-Identifier: MPL-2.0 */
#ifndef CM4_RESET4_H
#define CM4_RESET4_H
#include <stdint.h>
#include <stdbool.h>
enum reset4_action { RUN4, HOLD4, REBOOT4 };
struct reset4_state { uint64_t edge,quiet; bool init,low,armed,pending,fired; };
/* Independent of CIA availability. Sample after each synchronous SD service. */
static inline enum reset4_action reset4_step(struct reset4_state *s,uint64_t now,
    uint64_t hz,bool low,bool busy){
    if(!s->init || low!=s->low){
        s->init=true;s->edge=now;s->low=low;
    }
    if(!s->armed){
        if(!low && now-s->edge>=hz/4)s->armed=true;
        return RUN4;
    }
    if(low){
        if(now-s->edge>=hz/200)s->pending=true;
        s->quiet=now;
        return HOLD4;
    }
    if(!s->pending)return RUN4;
    if(busy)s->quiet=now;
    if(!s->fired && now-s->edge>=hz/5 && now-s->quiet>=hz/2){
        s->fired=true;
        return REBOOT4;
    }
    return HOLD4;
}
#endif
