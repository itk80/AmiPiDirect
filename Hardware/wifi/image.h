/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
/* Only consume the optional image when /chosen describes this exact boot.
 * Pi 4 keeps Mesa at 32 MiB. Radio starts at 60 MiB on either family. */
#define RADIO_AT 0x03c00000u
static inline unsigned wifi_be(const uint8_t *p){
    return (unsigned)p[0]<<24|(unsigned)p[1]<<16|(unsigned)p[2]<<8|p[3];
}
static inline int wifi_eq(const uint8_t *p,unsigned n,const char *s){
    for(unsigned i=0;i<n;i++){
        if(p[i]!=s[i])return 0;
        if(!s[i])return 1;
    }
    return 0;
}
static inline unsigned radio_bytes(const uint8_t *dt,unsigned max,int pi4){
    if(!dt || max<40 || wifi_be(dt)!=0xd00dfeed)return 0;
    unsigned len=wifi_be(dt+4),start=wifi_be(dt+8),str=wifi_be(dt+12);
    unsigned ns=wifi_be(dt+32),sz=wifi_be(dt+36),depth=0,chosen=0,base=0,end=0;
    if(len>max || len>0x200000 || start>len || str>len || ns>len-str || sz>len-start)return 0;
    unsigned stop=start+sz;
    for(unsigned i=start;i+4<=stop;){
        unsigned op=wifi_be(dt+i);i+=4;
        if(op==4)continue;
        if(op==1){
            if(depth==1)chosen=wifi_eq(dt+i,stop-i,"chosen");
            depth++;
            while(i<stop && dt[i])i++;
            if(i==stop)return 0;
            i=(i+4)&~3u;
        }else if(op==2){
            if(!depth)return 0;
            if(depth==2)chosen=0;
            depth--;
        }else if(op==3){
            if(i+8>stop)return 0;
            unsigned n=wifi_be(dt+i),k=wifi_be(dt+i+4);i+=8;
            if(k>=ns || n>stop-i)return 0;
            if(chosen && depth==2){
                unsigned *dest=wifi_eq(dt+str+k,ns-k,"linux,initrd-start")?&base:
                               wifi_eq(dt+str+k,ns-k,"linux,initrd-end")?&end:0;
                if(dest){
                    if(*dest || (n!=4 && n!=8) || (n==8 && wifi_be(dt+i)))return 0;
                    *dest=wifi_be(dt+i+n-4);
                }
            }
            i+=(n+3)&~3u;
        }else if(op==9 && !depth){
            if(base!=(pi4?0x02000000u:RADIO_AT) || end<=RADIO_AT || end>RADIO_AT+0x100000)return 0;
            return end-RADIO_AT;
        }else return 0;
    }
    return 0;
}
