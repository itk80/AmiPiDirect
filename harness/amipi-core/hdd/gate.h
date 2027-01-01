/* SPDX-License-Identifier: MPL-2.0
 * A private transaction on one RDB. Input comes from the APSD single
 * sector commands. Preserve the writer's exact shadow/root/cleanup order.
 * The original sectors stay on the medium until a validated END. */
#pragma once
#include <stdint.h>
enum { DM_AREA=4096, DM_LIMIT=12288 };
struct dm_work {
    uint8_t view[DM_AREA][512];
    uint8_t log[DM_LIMIT][512];
    uint16_t at[DM_LIMIT];
};
struct dm {
    struct dm_work *work;
    unsigned unit,size,active,used,last,result,failed;
    int (*io)(unsigned,unsigned,uint8_t *,int);
    unsigned (*extra)(int);
};
static unsigned dm_word(const uint8_t *p){
    return (unsigned)p[0]<<24|(unsigned)p[1]<<16|(unsigned)p[2]<<8|p[3];
}
static int dm_valid(const uint8_t *p,unsigned id,unsigned min){
    unsigned n=dm_word(p+4),sum=0;
    if(dm_word(p)!=id || n<min || n>128)return 0;
    for(unsigned i=0;i<n;i++)sum+=dm_word(p+4*i);
    return !sum;
}
/* Direct loader requires DH0 DOS7, single-sector blocks. Reject ambiguous
 * roots and any layout that places a partition inside the protected area. */
static int dm_layout(struct dm *g,unsigned *start,unsigned *length){
    uint8_t *p=g->work->view[0];
    if(!dm_valid(p,0x5244534b,40)||dm_word(p+16)!=512)return 0;
    unsigned n=dm_word(p+28),seen=0;
    unsigned low[32],end[32],k=0;
    for(;n!=~0u;k++){
        if(k>=32 || !n || n>=DM_AREA)return 0;
        p=g->work->view[n];
        if(!dm_valid(p,0x50415254,49))return 0;
        n=dm_word(p+16);
        const uint8_t *e=p+128;
        uint64_t cyl=(uint64_t)dm_word(e+12)*dm_word(e+20);
        unsigned lo=dm_word(e+36),hi=dm_word(e+40);
        if(!cyl||cyl>g->size||lo>hi||hi>=g->size/cyl||lo*cyl<DM_AREA)return 0;
        low[k]=lo*cyl;end[k]=(hi+1)*cyl;
        for(unsigned j=0;j<k;j++)if(low[k]<end[j]&&end[k]>low[j])return 0;
        if((dm_word(p+36)&0xffdfdfff)==0x03444830){
            if(seen++||dm_word(e)<16||dm_word(e+4)!=128||dm_word(e+16)!=1||
               dm_word(e+64)!=0x444f5307 || (!g->unit && (dm_word(p+20)&3)!=1))return 0;
            *start=low[k];*length=end[k]-low[k];
        }
    }
    return g->unit!=0 || seen==1;
}
static void dm_expire(struct dm *g,unsigned now){
    if(g->active && now-g->last>=60){g->active=0;g->result=2;}
}
static int dm_stage(struct dm *g,unsigned unit,unsigned lba,unsigned n,const uint8_t *src,unsigned now){
    dm_expire(g,now);
    if(!g->active || g->unit!=unit)return 0;
    if(lba>=DM_AREA||n!=1||g->used==DM_LIMIT){g->active=0;g->result=2;return 0;}
    struct dm_work *w=g->work;
    w->at[g->used]=lba;
    for(unsigned j=0;j<512;j++)w->view[lba][j]=w->log[g->used][j]=src[j];
    g->used++;g->last=now;
    return 1;
}
static void dm_read(struct dm *g,unsigned unit,unsigned first,unsigned n,uint8_t *p,unsigned now){
    dm_expire(g,now);
    if(!g->active||g->unit!=unit)return;
    for(unsigned i=0;i<n && first+i<DM_AREA;i++)
        for(unsigned j=0;j<512;j++)p[i*512+j]=g->work->view[first+i][j];
}
static int dm_command_run(struct dm *g,unsigned v,unsigned now){
    if((v>>16)!=0x444d || g->failed || !g->io)return 0;
    unsigned op=(v>>8)&255,u=v&255;
    if(op==4)return !u&&!g->active&&g->extra&&g->extra(1);
    if(u==1||u>8||u!=g->unit)return 0;
    if(op==1){
        if(g->active||g->size<8192)return 0;
        for(unsigned i=0;i<DM_AREA;i+=8)
            if(!g->io(i,8,g->work->view[i],0))return 0;
        g->used=0;g->last=now;g->active=1;return 1;
    }
    if(!g->active || (op!=2 && op!=3))return 0;
    g->active=0;
    if(op==3)return 1;
    unsigned a=0,b=0,c=0,d=0;
    if(!dm_layout(g,&a,&b))return 0;
    /* Re-read the original, then validate each intermediate root as well. */
    struct dm_work *w=g->work;
    for(unsigned i=0;i<DM_AREA;i+=8)if(!g->io(i,8,w->view[i],0))return 0;
    if(!u && (!dm_layout(g,&c,&d)||a!=c||b!=d))return 0;
    for(unsigned i=0;i<g->used;i++){
        unsigned l=w->at[i];
        for(unsigned j=0;j<512;j++)w->view[l][j]=w->log[i][j];
        if(!l && (!dm_layout(g,&c,&d)||(!u&&(a!=c||b!=d))))return 0;
    }
    uint8_t check[512];
    for(unsigned i=0;i<g->used;i++){
        unsigned l=w->at[i];
        if(!g->io(l,1,w->log[i],1)||!g->io(l,1,check,0))goto failed;
        for(unsigned j=0;j<512;j++)if(check[j]!=w->log[i][j])goto failed;
    }
    return 1;
failed:
    g->failed=1;return 0;
}
static unsigned dm_port(struct dm *g,unsigned i,unsigned value,int wr,unsigned now){
    dm_expire(g,now);
    if(wr && i==42)return g->result=dm_command_run(g,value,now)?0:2;
    if(i==43)return g->result;
    if(!g->io||g->failed)return 0;
    if(i==40)return 0x444d0101u|(g->extra?2:0);
    if(i==41&&g->extra)return g->extra(0);
    return 0;
}
