/* SPDX-License-Identifier: MPL-2.0 */
#include "rdb6.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv){
    static uint8_t buf[167*512];
    uint8_t *a=buf+512,*w=buf+1024,*p=buf+166*512;
    if(argc==2){
        FILE *f=fopen(argv[1],"rb");assert(f&&fread(buf,512,167,f)==167);fclose(f);
    }else{
        put3(buf,0x5244534b);put3(buf+4,64);put3(buf+28,1);put3(buf+64,40960);
        put3(buf+132,4095);put3(buf+144,512);put3(buf+152,165);fix6(buf);
        put3(a,0x50415254);put3(a+4,64);put3(a+16,2);put3(a+36,0x03444830);
        put3(a+164,8);put3(a+168,8191);fix6(a);
        memcpy(w,a,512);put3(w+16,~0u);put3(w+36,0x03444831);
        put3(w+140,16);put3(w+148,32);put3(w+164,8192);put3(w+168,40959);
        put3(w+192,0x444f5307);fix6(w);
    }
    assert(prepare6(buf,p));
    p[0]=1;assert(!prepare6(buf,p));p[0]=0;
    present6(0,167,buf);
    assert(valid6(buf,0x5244534b)&&valid6(w,0x50415254));
    assert(get3(w+16)==~0u&&get3(p)==0&&get3(buf+152)==165);
    assert(get3(buf+140)+1==SPAN5/512 && get3(buf+64)==SPAN5/512);
    assert(LENGTH5/512==40960 && SPAN5/512-1==1953032);
    assert(!writable5(START5+LENGTH5-1,2)&&writable5(START5+LENGTH5,128));
    assert(writable5(START5+SPAN5-1,1)&&!writable5(START5+SPAN5,1));
}
