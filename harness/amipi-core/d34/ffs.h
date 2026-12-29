/* SPDX-License-Identifier: MPL-2.0
 * Read-only DH0, DOS7, 512-byte blocks. No raw writes, links or assigns.
 * All metadata is decoded bytewise on both LE test hosts and BE CPU1. */
#pragma once
#include <stdint.h>
typedef uint8_t u8;
typedef uint32_t u32;
static u32 rd(const u8 *p){return (u32)p[0]<<24|(u32)p[1]<<16|(u32)p[2]<<8|p[3];}
static u32 half34(const u8 *p){return p[0]*256u+p[1];}
static void put34(u8 *p,u32 x){p[0]=x>>24;p[1]=x>>16;p[2]=x>>8;p[3]=x;}
static void copy34(u8 *p,const u8 *q,u32 n){while(n--)*p++=*q++;}
static u32 fold(u32 c){return c>='a'&&c<='z'?c-32:c;}
static int same34(const u8 *p,const char *name,u32 n){
    for(u32 i=0;i<n;i++)if(!name[i]||fold(p[i])!=fold((u8)name[i]))return 0;
    return !name[n];
}
static int sum34(const u8 *p,u32 n){
    if(n<16||n>128)return 0;
    u32 s=0;for(u32 i=0;i<n;i++)s+=rd(p+4*i);
    return !s;
}
struct volume34 {u32 first,blocks,root;};
static int mount34(struct volume34 *v,u32 sectors){
    u8 p[512];u32 i;
    for(i=0;i<16;i++){
        if(i>=sectors||!direct_emmc_read(i,1,p))return 0;
        if(rd(p)==0x5244534b && rd(p+16)==512 && sum34(p,rd(p+4)))break;
    }
    if(i==16)return 0;
    u32 part=rd(p+28);
    for(i=0;i<32 && part<sectors;i++){
        if(!direct_emmc_read(part,1,p)||rd(p)!=0x50415254||rd(p+4)<49||!sum34(p,rd(p+4)))return 0;
        part=rd(p+16);
        if(p[36]!=3||!same34(p+37,"DH0",3))continue;
        u8 *e=p+128;
        if(rd(e)<16||rd(e+4)!=128||rd(e+16)!=1||rd(e+64)!=0x444f5307)return 0;
        uint64_t cyl=(uint64_t)rd(e+12)*rd(e+20);
        u32 lo=rd(e+36),hi=rd(e+40);
        if(!cyl||cyl>sectors||hi<lo||hi>=sectors/cyl)return 0;
        v->first=cyl*lo;v->blocks=cyl*(hi-lo+1);v->root=v->blocks/2;
        return v->first && v->blocks>16 && direct_emmc_read(v->first,1,p)&&rd(p)==0x444f5307;
    }
    return 0;
}
static int meta34(const struct volume34 *v,u32 a,u8 *p,u32 type){
    return a>=2 && a<v->blocks && direct_emmc_read(v->first+a,1,p) &&
        rd(p)==type && sum34(p,128) && (a==v->root||rd(p+4)==a);
}
static u32 find34(const struct volume34 *v,u32 dir,const char *name,u8 *p){
    if(!meta34(v,dir,p,2)||rd(p+508)!=(dir==v->root?1:2))return 0;
    u32 n=0;
    while(name[n])if(++n>107)return 0;
    u32 h=n;
    for(u32 j=0;j<n;j++)h=(h*13+fold((u8)name[j]))&2047;
    u32 key=rd(p+24+(h%72)*4);
    for(unsigned i=0;key&&i<256;i++){
        if(!meta34(v,key,p,2)||rd(p+500)!=dir)return 0;
        if(p[328]==n && same34(p+329,name,n))return key;
        key=rd(p+496);
    }
    return 0;
}
static u32 file34(const struct volume34 *v,const char *path,u8 *out,u32 cap){
    u8 p[512],tail[512];
    u32 d=v->root;
    for(unsigned depth=0;;depth++){
        char part[108];u32 n=0;
        if(depth>=8)return 0;
        while(path[n]&&path[n]!='/'&&path[n]!=':'){
            if(n==107)return 0;
            part[n]=path[n];n++;
        }
        part[n]=0;
        if(!n||!(d=find34(v,d,part,p)))return 0;
        if(!path[n])break;
        path+=n+1;
    }
    if(rd(p+508)!=0xfffffffdu)return 0;
    u32 len=rd(p+324),left=len;
    if(!len||len>cap)return 0;
    while(left){
        u32 count=rd(p+8);
        if(!count||count>72||count>(left+511)/512)return 0;
        for(u32 j=0;j<count;){
            u32 a=rd(p+308-j*4),run=1;
            if(a<2||a>=v->blocks)return 0;
            if(left<512){
                if(!direct_emmc_read(v->first+a,1,tail))return 0;
                copy34(out,tail,left);left=0;j++;
            }else{
                while(run<8&&j+run<count&&run<left/512&&a+run<v->blocks&&rd(p+308-(j+run)*4)==a+run)run++;
                if(!direct_emmc_read(v->first+a,run,out))return 0;
                out+=run*512;left-=run*512;j+=run;
            }
        }
        u32 next=rd(p+504);
        if(!left)return next?0:len;
        if(!meta34(v,next,p,16)||rd(p+508)!=0xfffffffdu)return 0;
    }
    return 0;
}
