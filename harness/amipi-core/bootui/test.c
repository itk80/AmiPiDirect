/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifndef BOOT_VERSION
#define BOOT_VERSION "0.1.0-dev.2"
#endif
#define UI_AUDIO_SERVICE
#include "stream.h"
static unsigned calls;
static void pump(void){calls++;}
#include "aga.h"
static uint32_t fb[1920*1080];
static struct BootDisplay u;
static void pixel(FILE *f,unsigned c){
    fputc(c>>16,f);fputc(c>>8,f);fputc(c,f);
}
int main(int argc,char **argv){
    (void)argv;
    ui_start(&u,(void*)fb,640,400,1279,2);assert(!u.base);
    memset(fb,0x55,sizeof fb);
    ui_start(&u,(void*)fb,640,400,1284,2);
    for(int i=0;i<38;i++)ui_report(&u,"HEAPS OK");
    assert(u.rows==3 && u.total==38);
    for(unsigned i=0;i<400;i++)assert(fb[321*i+320]==0x55555555);
    ui_report(&u,"0123456789012345678901234567890123456789");
    assert(u.total==40 && !strcmp(u.text[39%UI_ROWS],"6789"));
    for(unsigned i=321*352;i<321*400;i++)
        if(i%321!=320)assert(fb[i]==ui_color(UI_BG,2)*65537u);
    for(unsigned i=321*400;i<321*600;i++)assert(fb[i]==0x55555555);
    ui_start(&u,(void*)fb,1920,1080,7680,4);
    /* Keep the approved dark palette on both display paths. */
    assert(fb[0]==0xff0c1729u && fb[486*1920+240]==0xffc40d1du);
    assert(fb[430*1920+260]==0xff12283du && fb[290*1920+240]==0xff2ed3f2u);
    assert(colors40[0]==0x112 && colors40[1]==0xabd && colors40[7]==0xc12);
    ui_report(&u,"AMIPI D52 EL1");ui_report(&u,"HDMI OK");ui_report(&u,"MMU OK");
    ui_report(&u,"TIMER OK");ui_report(&u,"CM5 PHY 0");ui_report(&u,"AMIPI LOADER EMMC");
    ui_report(&u,"HEAPS OK");ui_report(&u,"RAM EXTENDED");ui_report(&u,"START PPC");
    struct BootStream s={0};
    const uint8_t sample[]="DH0 DOS7  00001000\r\n\033[32mKernel SHA OK  00100000\033[0m\nModules  00000058\n";
    ui_serial(&u,&s,sample,65535);assert(!s.pos);
    while(s.pos<sizeof sample-1)ui_serial(&u,&s,sample,sizeof sample-1);
    assert(u.total==12 && u.phase==4 && !strcmp(u.text[10%UI_ROWS],"Kernel SHA OK  00100000"));
    ui_report(&u,"WIFI E5 SDIO FAIL");
    ui_report(&u,"GEM OK");
    ui_report(&u,"PSCI OK");
    unsigned idx=398*1920+1200;
    assert(fb[idx]==ui_color(0xff7580,4));
    for(unsigned j=0;j<20;j++)ui_line(&u,j==0?"WIFI RADIO OK":"SD read completed");
    assert(fb[idx]==ui_color(0xff7580,4));
    ui_report(&u,"WIFI RADIO OK");
    assert(fb[idx]==ui_color(UI_CYAN,4));
    ui_report(&u,"WIFI E5 SDIO FAIL");
    s=(struct BootStream){0};
    while(s.pos<sizeof sample-1)ui_serial(&u,&s,sample,sizeof sample-1);
    if(argc>1){
        FILE *f=fopen("hdmi.rgb","wb");assert(f);
        for(unsigned i=0;i<1920*1080;i++)pixel(f,fb[i]);
        fclose(f);f=fopen("aga.rgb","wb");assert(f);
        for(unsigned i=0;i<640*400;i++){
            unsigned index=0;
            for(unsigned k=0;k<3;k++)index|=((aga_word(i/16+16000*k)>>(15-i%16))&1)<<k;
            unsigned v=colors40[index];
            pixel(f,((v>>8)<<16|(v>>4&15)<<8|(v&15))*17);
        }
        fclose(f);
    }
    ui_report(&u,"LOADER FAIL");
    assert(fb[290*1920+240]==(0xff000000|UI_ERR));
    assert(!calls);
    u.service=pump;
    while(u.rows<ui_capacity(&u))ui_report(&u,"fill");
    calls=0;
    ui_report(&u,"scroll");
    assert(calls>=4*u.rows);
    puts("PASS boot log, wrap, ANSI, pitch, errors, PCM pump");
}
