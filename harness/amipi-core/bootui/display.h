/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
#include "art.h"
enum { UI_COLS=79, UI_ROWS=9 };
struct BootDisplay {
    volatile uint8_t *base;
    unsigned pitch,bytes,w,h,x,y,rows,total,phase,zoom;
    char text[UI_ROWS][UI_COLS+1];
#ifdef UI_AUDIO_SERVICE
    void (*service)(void);
#endif
};
#define UI_BG 0x0c1729u
#define UI_BOX 0x12283du
#define UI_INK 0xf4f7fbu
#define UI_CYAN 0x2ed3f2u
#define UI_MUTED 0xb3bfd1u
#define UI_BAR 0xc40d1du
#define UI_ERR 0xff3a46u
static inline unsigned ui_color(unsigned rgb,unsigned bytes){
    return bytes==4?0xff000000|rgb:((rgb>>8)&0xf800)|((rgb>>5)&0x7e0)|((rgb>>3)&31);
}
/* All drawing uses a 1920x1080 canvas fitted inside the validated pitch. */
static void ui_rect(struct BootDisplay *u,unsigned x,unsigned y,unsigned w,unsigned h,unsigned rgb){
    if(x>=1920 || y>=1080 || w>1920-x || h>1080-y)return;
    unsigned end=u->x+(x+w)*u->w/1920,bottom=u->y+(y+h)*u->h/1080;
    x=u->x+x*u->w/1920;y=u->y+y*u->h/1080;
    unsigned color=ui_color(rgb,u->bytes);
    for(;y<bottom;y++){
#ifdef UI_AUDIO_SERVICE
        if(u->service && !(y&7))u->service();
#endif
        volatile uint8_t *row=u->base+y*u->pitch;
        if(u->bytes==2)for(unsigned j=x;j<end;j++)((volatile uint16_t*)row)[j]=color;
        else for(unsigned j=x;j<end;j++)((volatile uint32_t*)row)[j]=color;
    }
}
static unsigned ui_mix(unsigned a,unsigned b,unsigned t){
    unsigned r=((a>>16)*(15-t)+(b>>16)*t)/15;
    unsigned blue=((a&255)*(15-t)+(b&255)*t)/15;
    unsigned g=((a>>8&255)*(15-t)+(b>>8&255)*t)/15;
    return (r<<16)|(g<<8)|blue;
}
static void ui_type(struct BootDisplay *u,unsigned x,unsigned y,const char *s,unsigned fg,unsigned bg){
    unsigned colors[16];
    for(unsigned i=0;i<16;i++)colors[i]=ui_mix(bg,fg,i);
    unsigned z=u->zoom;
    for(;*s && x+16*z<=1920;s++,x+=16*z){
        unsigned c=(uint8_t)*s;
        if(c<33||c>126)continue;
        const unsigned char *p=boot_alpha+(c-32)*240;
        /* Average the source samples that map to one pixel on SD/HD.
         * The full-size path draws each nonempty sample only once. */
        for(unsigned j=0;j<30;j++)for(unsigned k=0;k<16;k++){
            unsigned a=p[j*8+k/2],t=k&1?a&15:a>>4;
            if(u->w*z<1920){
                unsigned xx=(x+k*z)*u->w/1920, yy=(y+j*z)*u->h/1080;
                if((x+(k+1)*z)*u->w/1920==xx || (y+(j+1)*z)*u->h/1080==yy)continue;
                unsigned n=0,sum=0;
                for(int r=j;r>=0 && (y+r*z)*u->h/1080==yy;r--)
                    for(int l=k;l>=0 && (x+l*z)*u->w/1920==xx;l--){
                        unsigned b=p[r*8+l/2];
                        sum+=l&1?b&15:b>>4;
                        n++;
                    }
                t=(sum+n/2)/n;
            }
            if(t)ui_rect(u,x+k*z,y+j*z,z,z,colors[t]);
        }
    }
}
static int ui_has(const char *s,const char *key){
    for(;*s;s++){
        unsigned i=0;
        while(key[i] && (s[i]>='a' && s[i]<='z'?s[i]-32:s[i])==key[i])i++;
        if(!key[i])return 1;
    }
    return 0;
}
static void ui_progress(struct BootDisplay *u,unsigned phase,unsigned bad){
    if(phase>u->phase)u->phase=phase;
    ui_rect(u,240,290,1440,5,0x2a3a52);
    ui_rect(u,240,290,288*u->phase,5,bad?UI_ERR:UI_CYAN);
}
/* Only platform reports can update these six cells. Guest serial output
 * is untrusted text and belongs exclusively to the scrolling log. */
static void ui_cell(struct BootDisplay *u,unsigned slot,const char *label,unsigned color){
    unsigned z=u->zoom,n=z==1?3:2;
    unsigned width=1440/n,height=z==1?54:66;
    unsigned x=240+(slot%n)*width,y=344+(slot/n)*height;
    ui_rect(u,x,y,width-6,height-6,UI_BOX);
    ui_rect(u,x,y,5,height-6,color);
    ui_type(u,x+22,y+(height-6-30*z)/2,label,color,UI_BOX);
}
static unsigned ui_capacity(struct BootDisplay *u){return u->zoom==1?9:3;}
static void ui_start(struct BootDisplay *u,volatile uint8_t *p,unsigned w,unsigned h,unsigned pitch,unsigned bytes){
    if(!p||w<640||h<360||w>8192||h>4320||(bytes!=2&&bytes!=4)||
       pitch<w*bytes||pitch>65536||((uintptr_t)p|pitch)%bytes)return;
#ifdef UI_AUDIO_SERVICE
    u->service=0;
#endif
    u->base=p;u->pitch=pitch;u->bytes=bytes;
    u->w=w;u->h=h;u->x=u->y=u->total=u->rows=u->phase=0;
    ui_rect(u,0,0,1920,1080,UI_BG);
    if(w*9>h*16)u->w=h*16/9;
    else u->h=w*9/16;
    u->zoom=u->w<1024 && sizeof(BOOT_VERSION)<=19?2:1;
    u->x=(w-u->w)/2;u->y=(h-u->h)/2;
    unsigned x=0,y=0;
    for(unsigned i=0;i<sizeof brand_runs/sizeof *brand_runs;i++){
        unsigned n=brand_runs[i]>>6,color=brand_rgb[brand_runs[i]&63];
        if(color!=UI_BG)ui_rect(u,240+x,78+y,n,1,color);
        x+=n;if(x==680){x=0;y++;}
    }
    static const char label[]="IMG " BOOT_VERSION;
    _Static_assert(sizeof label<=46,"image version too long");
    ui_type(u,1680-16*(sizeof label-1)*u->zoom,166-15*u->zoom,label,UI_MUTED,UI_BG);
    ui_progress(u,1,0);
    ui_cell(u,0,"HDMI  ...",UI_MUTED);
    ui_cell(u,1,"RAM  ...",UI_MUTED);
    ui_cell(u,2,"DISK  ...",UI_MUTED);
    ui_cell(u,3,"PPC  ...",UI_MUTED);
    ui_cell(u,4,"ETHERNET  ...",UI_MUTED);
#ifdef DIRECT_WIFI
    ui_cell(u,5,"WIFI  ...",UI_MUTED);
#else
    ui_cell(u,5,"WIFI  OFF",UI_MUTED);
#endif
    unsigned top=u->zoom==1?486:570;
    ui_rect(u,240,top,1440,994-top,UI_BOX);
    ui_rect(u,240,top,1440,66,UI_BAR);
    ui_type(u,276,top+32-15*u->zoom,">_",UI_INK,UI_BAR);
    ui_type(u,276+54*u->zoom,top+32-15*u->zoom,"Boot log",UI_INK,UI_BAR);
    ui_type(u,1620-64*u->zoom,top+32-15*u->zoom,"HDMI",UI_INK,UI_BAR);
}
static void ui_row(struct BootDisplay *u,unsigned r){
    unsigned id=u->total-u->rows+r;
    const char *s=u->text[id%UI_ROWS];
    unsigned z=u->zoom,y=(z==1?580:662)+r*42*z;
    char num[]={(char)('0'+(id+1)/100%10),(char)('0'+(id+1)/10%10),(char)('0'+(id+1)%10),0};
    unsigned bad=ui_has(s,"FAIL")||ui_has(s,"ERROR")||ui_has(s,"TIMEOUT")||ui_has(s,"REJECT");
    ui_rect(u,270,y,1380,30*z,UI_BOX);
    ui_type(u,276,y,num,UI_MUTED,UI_BOX);
    ui_rect(u,276+72*z,y+5*z,3*z,21*z,bad?UI_ERR:0x30516b);
    ui_type(u,276+102*z,y,s,bad?0xff5564:ui_has(s,"OK")?0x2ed3f2:UI_INK,UI_BOX);
    if(bad)ui_progress(u,0,1);
#ifdef UI_AUDIO_SERVICE
    /* A scroll repaints the whole log. Feed audio between rows. */
    if(u->service)u->service();
#endif
}
static void ui_line(struct BootDisplay *u,const char *s){
    if(!u->base||!*s)return;
    if(ui_has(s,"TIMER"))ui_progress(u,2,0);
    if(ui_has(s,"LOADER")||ui_has(s,"RDB")||ui_has(s,"DH0"))ui_progress(u,3,0);
    if(ui_has(s,"START") && ui_has(s,"PPC"))ui_progress(u,4,0);
    if(ui_has(s,"PPC") && ui_has(s,"ENTRY"))ui_progress(u,5,0);
    while(*s){
        char *d=u->text[u->total++%UI_ROWS];
        for(unsigned k=0;k<(u->zoom==2?36:UI_COLS) && *s;k++)*d++=*s++;
        *d=0;
        if(u->rows<ui_capacity(u)){u->rows++;ui_row(u,u->rows-1);}
        else for(unsigned r=0;r<u->rows;r++)ui_row(u,r);
    }
}

static inline void ui_report(struct BootDisplay *u,const char *s){
    if(!u->base)return;
    unsigned slot=0;
    const char *label=s;
    if(ui_has(s,"HDMI OK") || ui_has(s,"HDMI FAIL"))slot=0;
    else if(ui_has(s,"HEAPS OK")){slot=1;label="RAM OK";}
    else if(ui_has(s,"RAM MAP") || ui_has(s,"HEAP CHECK"))slot=1;
    else if(ui_has(s,"APSD") || ui_has(s,"LOADER FAIL") || ui_has(s,"RDB FAIL") ||
            ui_has(s,"NV4 FLUSH") || ui_has(s,"AMIPI LOADER"))slot=2;
    else if(ui_has(s,"START PPC") || ui_has(s,"SPIN ") || ui_has(s,"PSCI ")){
        slot=3;
        label=ui_has(s,"FAIL")?"PPC FAIL":ui_has(s,"OK")?"PPC STARTED":"PPC START";
    }else if(ui_has(s,"GENET ") || ui_has(s,"GEM ") || ui_has(s,"NO GENET")){
        slot=4;
        label=ui_has(s,"GEM NO LINK")?"ETHERNET NO LINK":
              ui_has(s,"GEM FAIL ")?s:ui_has(s,"OK")?"ETHERNET HW OK":ui_has(s,"RETRY")?"ETHERNET RETRY":"ETHERNET FAIL";
    }else if(ui_has(s,"WIFI "))slot=5;
    else {ui_line(u,s);return;}
    char short_label[21];unsigned j=0;
    while(j<20 && label[j]){short_label[j]=label[j];j++;}
    short_label[j]=0;
    unsigned fail=ui_has(s,"FAIL") || ui_has(s,"BLOCK") || ui_has(label,"FAIL") ||
                  (slot==5 && !ui_has(s,"OK") && !ui_has(s,"PROBE"));
    ui_cell(u,slot,short_label,fail?0xff7580:UI_CYAN);
    ui_line(u,s);
}
