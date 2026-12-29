/* SPDX-License-Identifier: MPL-2.0
 * CPU0 samples real CIA-A/Paula. CPU1 consumes one event at a time.
 * Byte fields only: CPU0 is LE, CPU1 BE. */
#pragma once
struct Pad {
    unsigned joy, buttons, initialized, moved, keys, dropped, polls, error;
    uint8_t fifo[64], in, out;
};
static inline void enqueue_raw(struct Pad *p,unsigned raw){
    if(raw>=0xf8)return; /* protocol, not a key */
    if(((p->in+1)&63)==p->out){p->dropped++;return;}
    p->fifo[p->in]=raw;
    p->in=(p->in+1)&63;
    p->keys++;
}
static inline void capture(struct Pad *p,unsigned serial){
    unsigned raw=(~serial)&255;
    enqueue_raw(p,(raw>>1)|((raw&1)<<7));
}
static inline void publish(struct Pad *p,volatile uint8_t *m,unsigned joy,unsigned buttons){
    if(!p->initialized){p->joy=joy;p->initialized=1;}
    if(__atomic_load_n(m,__ATOMIC_ACQUIRE))return;
    if(p->out!=p->in){
        m[4]=p->fifo[p->out];p->out=(p->out+1)&63;
        m[1]=0;m[2]=1;
        __atomic_store_n(m,1,__ATOMIC_RELEASE);
    }else if(p->joy!=joy || p->buttons!=buttons){
        m[4]=joy-p->joy;m[5]=(joy>>8)-(p->joy>>8);m[6]=buttons;
        m[1]=0;m[2]=3;
        p->joy=joy;p->buttons=buttons;p->moved++;
        __atomic_store_n(m,2,__ATOMIC_RELEASE);
    }
}
