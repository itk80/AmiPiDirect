/* SPDX-License-Identifier: MPL-2.0
 * RAM-only PCIe2/RP1 model. Window and reset contract from emu68-pi5
 * support_bcm2712.c and ps_bcm2712_protocol.c. No physical addresses dereferenced. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
struct rp_board {
    uint32_t status, chip, rc_bar2[2], remap, outbound[3], buses, memory,
             rc_cmd, index, bar[3], cmd;
    unsigned train_ms, elapsed_ms, resets, reservations;
    bool broken_window, reserved, mapped;
};
static inline bool rp_windows(const struct rp_board *b){
    return (b->status&48)==48 && b->rc_bar2[0]==21 && b->rc_bar2[1]==16 &&
        b->remap==1 && b->outbound[0]==0xfff00000 &&
        b->outbound[1]==31 && b->outbound[2]==31 &&
        b->buses==0x10100 && b->memory==0xf00000 && (b->rc_cmd&6)==6 &&
        b->bar[0]==0x410000 && !b->bar[1] && b->bar[2]==0x400000 && (b->cmd&6)==6;
}
static inline bool rp_attach(struct rp_board *b,uint32_t base,uint32_t bytes){
    b->elapsed_ms=0;
    if(b->reserved || !base || bytes!=16384 || (base&16383) || base>0x40000000u-bytes)return false;
    b->mapped=false;
    if((b->status&48)!=48){
        /* Root complex reset only. Do not pulse PERST on RP1. */
        b->resets++;
        b->cmd=b->rc_cmd=0;
        b->rc_bar2[0]=21;b->rc_bar2[1]=16;b->remap=1;
        b->outbound[0]=0xfff00000;b->outbound[1]=b->outbound[2]=31;
        b->elapsed_ms=100;
        for(unsigned i=0;i<50;i++){
            if(b->elapsed_ms>=b->train_ms){b->status|=48;break;}
            b->elapsed_ms+=5;
        }
        if((b->status&48)!=48)return false;
        b->buses=0x10100;b->memory=0xf00000;b->rc_cmd=0x146;
        b->index=1u<<20;
        b->bar[0]=0x410000;b->bar[1]=0;b->bar[2]=b->broken_window?0:0x400000;
        b->cmd=0x146;
    }
    /* Reject foreign warm configurations without reprogramming the device. */
    if(!rp_windows(b) || b->chip!=0x20001927)return false;
    b->mapped=b->reserved=true;
    b->reservations++;
    return true;
}

enum { SPLIT_EN=32, KB_N=1u<<26, IDLE=16, FULL=8, ROOM=1u<<27 };
struct rp_gpio {
    unsigned out,oe,ctrl,ms,keyboard_ms,prev,level;
    bool reset_low,full,busy;
};
static inline unsigned rio_read(const struct rp_gpio *g,unsigned ipl){
    return (g->reset_low || g->ms<g->keyboard_ms?0:KB_N) |
        (g->busy?0:IDLE) | (g->full?FULL:ROOM) | (ipl&7);
}
static inline bool rio_ready(const struct rp_gpio *g){
    return (g->out&SPLIT_EN) && (rio_read(g,0)&(KB_N|ROOM|FULL))==(KB_N|ROOM);
}
static inline unsigned rio_ipl(struct rp_gpio *g,unsigned pins){
    if(!(pins&KB_N) || !(g->out&SPLIT_EN)){
        g->prev=8;return g->level=0;
    }
    unsigned pin=pins&7;
    if(g->prev==pin)g->level=pin;
    g->prev=pin;
    return g->level;
}
static inline bool rio_release(struct rp_gpio *g){
    if(g->oe!=(SPLIT_EN|0xff80) || g->out!=128)return false;
    g->out|=SPLIT_EN;
    for(unsigned i=0;i<60 && !(rio_read(g,0)&KB_N);i++)g->ms+=10;
    if(!rio_ready(g) || !(rio_read(g,0)&IDLE))return false;
    g->ctrl=2; /* DRIVE_RESET */
    g->ms+=100;
    g->ctrl=0x61; /* release RESET, request master, increment slot, prefetch */
    g->ms+=150;
    return rio_ready(g);
}
