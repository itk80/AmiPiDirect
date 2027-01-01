/* SPDX-License-Identifier: MPL-2.0
 * Only the Maker FAT32 layout. The live chain and config.txt are immutable
 * throughout staging. Units, mount checks and physical I/O belong to firmware.h. */
#include "fw-pins.h"
enum { FSZ=2001, FBASE=4032, FLAST=254018, FMAX=16*1024*1024 };
struct bootfs {
    U8 fat[FSZ*512],mirror[FSZ*512],root[16*512],used[FLAST],config[4096],trial[4096];
    unsigned sector[16],pages,gen,revisions,incomplete;
    U8 *live,*test,*ini,*cfg,*prev,*history,*empty,*data;
};
static unsigned f16(const U8 *p){return p[0]+256u*p[1];}
static unsigned f32(const U8 *p){return f16(p)+(f16(p+2)<<16);}
static void fset(U8 *p,unsigned v){for(int i=0;i<4;i++)p[i]=v>>(8*i);}
static unsigned firstc(U8 *p){return f16(p+26)+(f16(p+20)<<16);}
static unsigned fsize32(U8 *p){return f32(p+28);}
static unsigned fblocks(unsigned n){return (n+511)/512;}
static void fentry(U8 *p,unsigned a,unsigned n){
    p[20]=a>>16;p[21]=a>>24;p[26]=a;p[27]=a>>8;fset(p+28,n);
}
static unsigned fnext(struct bootfs *b,unsigned a){return f32(b->fat+4*a)&0xfffffff;}
static int fmark(struct bootfs *b,unsigned a){
    if(a<2||a>=FLAST||b->used[a])return 0;
    b->used[a]=1;return 1;
}
static int fget(struct bootfs *b,U8 *p,U8 *buf){
    unsigned a=firstc(p),n=fblocks(fsize32(p));
    while(n){
        unsigned k=1;
        while(k<n && fnext(b,a+k-1)==a+k)k++;
        if(!fsector(FBASE+a,k,buf,0))return 0;
        buf+=512*k;n-=k;a=fnext(b,a+k-1);
    }
    return 1;
}
static int fput(unsigned l,unsigned n,U8 *p){
    U8 check[512];
    if(!fsector(l,n,p,1))return 0;
    for(unsigned i=0;i<n;i++)if(!fsector(l+i,1,check,0)||!mem_eq(check,p+i*512,512))return 0;
    return 1;
}
static int fdir(struct bootfs *b,U8 *p){
    unsigned i=(unsigned)(p-b->root)/512;
    return i<b->pages && fput(b->sector[i],1,b->root+512*i);
}
static int fdigest(const U8 *,size_t,const char *);
/* Preserve prior pairs until the owner archives them off-card. */
static void fname(U8 *p,unsigned gen,unsigned rev,int config){
    mem_copy(p,config?(gen==5?"TRIED5  TXT":"TRIED4  TXT"):(gen==5?"PREV5   GZ ":"PREV4   IMG"),11);
    if(rev){p[6]='0'+rev/10;p[7]='0'+rev%10;}
}
static int fscan(struct bootfs *b,unsigned gen){
    U8 s[512];
    if(!fsector(0,1,s,0)||f16(s+510)!=0xaa55||f16(s+11)!=512||s[13]!=1||
       f16(s+14)!=32||s[16]!=2||f32(s+32)!=258048||f32(s+36)!=FSZ||
       f32(s+44)!=2||f16(s+48)!=1||f16(s+50)!=6||f16(s+40)||
       !mem_eq(s+71,"DIRECT     FAT32   ",19))return 0;
    if(!fsector(32,FSZ,b->fat,0)||!fsector(32+FSZ,FSZ,b->mirror,0)||
       !mem_eq(b->fat,b->mirror,FSZ*512))return 0;
    b->gen=gen;
    for(unsigned a=2;a<0xffffff8;a=fnext(b,a)){
        if(b->pages==16||!fmark(b,a))return 0;
        unsigned i=b->pages++;
        b->sector[i]=FBASE+a;
        if(!fsector(FBASE+a,1,b->root+512*i,0))return 0;
    }
    for(unsigned i=0;i<b->pages*512;i+=32){
        U8 *p=b->root+i;
        if(!*p){
            if(i%512<=448 && !p[32] && (!i||p[-21]!=15)){
                unsigned end=i+64;
                if(end==b->pages*512||!b->root[end])b->empty=p;
            }
            break;
        }
        if(*p==229||p[11]==15||p[11]==8)continue;
        /* macOS may add hidden folders. Their chains are allocated, never
         * candidates for staging. No path lookup descends into a folder. */
        if((p[11]&0x18)==16){
            unsigned sub=firstc(p);
            if(sub>=FLAST)return 0;
            while(sub<0xffffff8){if(!fmark(b,sub))return 0;sub=fnext(b,sub);}
            continue;
        }
        if((p[11]&0x18)||fsize32(p)>258048*512u)return 0;
        unsigned a=firstc(p),n=fblocks(fsize32(p));
        if(!n){if(a)return 0;continue;}
        while(n--){if(!fmark(b,a))return 0;a=fnext(b,a);}
        if(a<0xffffff8)return 0;
        U8 **field=NULL;
        if(mem_eq(p,gen==5?"DIRECT  GZ ":"D2711   IMG",11))field=&b->live;
        if(mem_eq(p,"CONFIG  TXT",11))field=&b->cfg;
        if(mem_eq(p,"TRYBOOT TXT",11))field=&b->ini;
        if(mem_eq(p,gen==5?"TRIAL5  GZ ":"TRY04   IMG",11))field=&b->test;
        for(unsigned r=0;r<100;r++){
            U8 name[11];fname(name,gen,r,0);
            if(mem_eq(p,name,11)){
                if(r!=b->revisions)return 0;
                b->prev=p;b->revisions++;
            }
            fname(name,gen,r,1);
            if(mem_eq(p,name,11)){
                if(!b->prev||b->prev+32!=p||r+1!=b->revisions){b->incomplete=1;continue;}
                b->history=p;
            }
        }
        if(field){if(*field)return 0;*field=p;}
    }
    if(!b->live||!b->cfg||fsize32(b->live)>FMAX||fsize32(b->cfg)>4096||
       !fget(b,b->cfg,b->config))return 0;
    unsigned hits=0,len=fsize32(b->cfg);
    if(!fdigest(b->config,len,"fcad1944416455735e4b8124aff2a5f2c246ab75d400f66f88b5dc181ed10ade"))return 0;
    mem_copy(b->trial,b->config,len);
    for(unsigned i=0;i+17<=len;i++)
        if((!i||b->trial[i-1]=='\n')&&mem_eq(b->trial+i,gen==5?"kernel=direct.gz\n":"kernel=d2711.img\n",17)){
            mem_copy(b->trial+i+7,gen==5?"trial5.gz":"try04.img",9);hits++;
        }
    return hits==(gen==5?2u:1u);
}
static int fdigest(const U8 *buf,size_t n,const char *hex){
    U8 h[32];
    if(sha256_vector(1,&buf,&n,h))return 0;
    for(unsigned j=0;j<64;j++)
        if("0123456789abcdef"[(h[j/2]>>(j%2?0:4))&15]!=hex[j])return 0;
    return 1;
}
static int ftrial(struct bootfs *b,const struct fw_target *t){
    return b->ini && b->test && b->ini==b->test+32 &&
        (b->ini-b->root)/512==(b->test-b->root)/512 &&
        fsize32(b->ini)==fsize32(b->cfg) && fsize32(b->test)==t->size &&
        fget(b,b->ini,b->data)&&mem_eq(b->data,b->trial,fsize32(b->cfg)) &&
        fget(b,b->test,b->data)&&fdigest(b->data,t->size,t->sha);
}
static int fstage(struct bootfs *b,const struct fw_target *t){
    if(b->ini||b->test||!b->empty||b->incomplete||b->revisions>=100||(b->prev&&b->history!=b->prev+32)||
       !fdigest(b->data,t->size,t->sha))return 0;
    unsigned n=fblocks(t->size),m=fblocks(fsize32(b->cfg)),a=128;
    /* Write only FAT sectors which were entirely free. */
    unsigned pages=(n+m+127)/128;
    for(;a+128*pages<=FLAST;a+=128){
        unsigned i=0;
        while(i<128*pages&&!f32(b->fat+4*(a+i)))i++;
        if(i==128*pages)break;
        a+=128*(i/128);
    }
    if(a+128*pages>FLAST)return 0;
    for(unsigned i=t->size;i<n*512;i++)b->data[i]=0;
    if(!fsector(FBASE+a,n,b->data,1)||!fsector(FBASE+a,n,b->data,0)||
       !fdigest(b->data,t->size,t->sha)||!fput(FBASE+a+n,m,b->trial))return 0;
    for(unsigned i=0;i<n+m;i++)
        fset(b->fat+4*(a+i),(i+1==n||i+1==n+m)?0xfffffff:a+i+1);
    /* FSInfo counts are advisory. Invalidate stale formatter hints. */
    for(unsigned j=1;j<=7;j+=6){
        U8 s[512];
        if(!fsector(j,1,s,0)||f32(s)!=0x41615252||f32(s+484)!=0x61417272)return 0;
        fset(s+488,~0u);fset(s+492,~0u);
        if(!fput(j,1,s))return 0;
    }
    for(int k=1;k>=0;k--)if(!fput(32+FSZ*k+a/128,pages,b->fat+a*4))return 0;
    U8 *p=b->empty;
    mem_copy(p,b->live,32);mem_copy(p+32,b->cfg,32);
    mem_copy(p,b->gen==5?"TRIAL5  GZ ":"TRY04   IMG",11);
    mem_copy(p+32,"TRYBOOT TXT",11);
    fentry(p,a,t->size);fentry(p+32,a+n,fsize32(b->cfg));
    return fdir(b,p);
}
/* One directory sector per write. On a two-sector layout detach the trial
 * before changing the live entry so no interruption creates cross-links. */
static int fpromote(struct bootfs *b,const struct fw_target *t){
    if(b->incomplete||b->revisions>=100||(b->prev&&b->history!=b->prev+32)||!ftrial(b,t))return 0;
    U8 *p=b->test,*live=b->live;
    unsigned old=firstc(live),size=fsize32(live),now=firstc(p);
    int split=(live-b->root)/512!=(p-b->root)/512;
    fname(b->ini,b->gen,b->revisions,1);
    if(split){*p=229;if(!fdir(b,p))return 0;}
    fentry(live,now,t->size);
    if(split&&!fdir(b,live))return 0;
    fentry(p,old,size);
    fname(p,b->gen,b->revisions,0);
    return fdir(b,p);
}
