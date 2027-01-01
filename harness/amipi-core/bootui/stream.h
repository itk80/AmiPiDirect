/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include "display.h"
struct BootStream { unsigned pos,n,escape; char line[UI_COLS+1]; };
/* The worker publishes the committed byte count in BE. Limit work per
 * frame, never block the first RTG frame on a chatty guest. */
static void ui_serial(struct BootDisplay *u,struct BootStream *s,
                      const volatile uint8_t *data,unsigned end){
    if(!u->base || end>0xfffc || end<s->pos)return;
    for(unsigned i=0;i<256 && s->pos<end;i++){
        unsigned ch=data[s->pos++];
        if(ch==27){s->escape=1;continue;}
        if(ch==155){s->escape=2;continue;}
        if(s->escape && ch>=32){
            if(s->escape==1 && ch=='[')s->escape=2;
            else if(ch>=64 && ch<=126)s->escape=0;
            continue;
        }
        if(ch>=32 && ch<127)s->line[s->n++]=ch;
        if(ch=='\n'||ch=='\r'||s->n==UI_COLS){
            s->escape=0;
            if(s->n){
                s->line[s->n]=0;s->n=0;
                ui_line(u,s->line);
                break;
            }
        }
    }
}
