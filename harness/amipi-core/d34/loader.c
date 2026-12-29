/* SPDX-License-Identifier: MPL-2.0
 * Direct OS4 Classic loader. CPU1 only, before handing any page to the JIT.
 * Disk offsets, PPC addresses and host pointers are separate domains. */
#include <stddef.h>
#include <stdint.h>
extern int direct_emmc_read(unsigned,unsigned,uint8_t *);
extern int sha256_vector(size_t,const uint8_t **,const size_t *,uint8_t *);
extern void loader_log(const char *,unsigned);
#include "ffs.h"

enum { TEXT34=0x44800000, RO34=0x45000000, RW34=0x45080000,
       END34=0x46000000, MAXFILE=2097152, MAXMOD=128, DESC34=230 };
static u8 *image, *filebuf;
static u32 cursor[3], targets[1024], lengths[1024], records, config;
static u8 table[MAXMOD+1][DESC34], layout[32768];
static struct volume34 disk;
static u8 *phys(u32 a){return image+(a-TEXT34);}
static u32 reserve(u32 bank,u32 bytes,u32 align){
    static const u32 end[]={RO34,RW34,END34};
    if(align<4)align=4;
    if(align>0x800000||(align&(align-1)))return 0;
    u32 a=(cursor[bank]+align-1)&~(align-1);
    if(a>end[bank]||bytes>end[bank]-a)return 0;
    cursor[bank]=a+bytes;return a;
}
static int relocate(u8 *p,u32 op,u32 val,u32 addr){
    u32 rel=val-addr;
    switch(op){
    case 1:put34(p,val);break;
    case 4:case 5:case 6:
        if(op==6)val+=32768;
        if(op!=4)val>>=16;
        p[0]=val>>8;p[1]=val;break;
    case 26:put34(p,rel);break;
    case 10:case 11:{
        u32 limit=op==10?1u<<25:1u<<15,mask=2*limit-4;
        if((rel&3)||rel+limit>=2*limit)return 0;
        put34(p,(rd(p)&~mask)|(rel&mask));break;
    }
    default:return 0;
    }
    return 1;
}
static int elf34(const u8 *b,u32 len,int kernel){
    if(len<52||rd(b)!=0x7f454c46||half34(b+4)!=0x0102||half34(b+18)!=20)return 0;
    u32 kind=half34(b+16),off=rd(b+32),n=half34(b+48);
    if((kind!=1&&kind!=2)||!n||n>1024||off>len||40*n>len-off||half34(b+46)!=40)return 0;
    const u8 *sh=b+off;
    if(kernel && (kind!=2||n!=16||rd(b+24)!=0x0100db80))return 0;
    for(u32 i=0;i<n;i++){
        const u8 *s=sh+i*40;
        u32 type=rd(s+4),flags=rd(s+8),pos=rd(s+16),size=rd(s+20),a=0;
        targets[i]=0;
        if(type!=8 && (pos>len||size>len-pos))return 0;
        if(kernel){
            if(i==1)a=TEXT34+128;
            else if(i==3)a=RO34;
            else if(i==6||i==8||i==10||i==11)a=RW34+(rd(s+12)-rd(sh+6*40+12));
            else continue;
            if(a<TEXT34||a>=END34||size>END34-a)return 0;
        }else{
            if(!(flags&2))continue;
            a=reserve(flags&4?0:flags&1?2:1,size,rd(s+32));
            if(!a)return 0;
        }
        targets[i]=a;
        if(type!=8)copy34(phys(a),b+pos,size);
    }
    for(u32 i=0;i<n;i++){
        const u8 *s=sh+i*40;
        u32 type=rd(s+4),link=rd(s+24),dst=rd(s+28),size=rd(s+20);
        if(type==9)return 0;
        if(type!=4)continue;
        if(dst>=n||link>=n||rd(s+36)!=12||size%12)return 0;
        if(!targets[dst])continue;
        const u8 *sym=sh+link*40,*to=sh+dst*40;
        if(rd(sym+4)!=2)return 0;
        for(u32 j=0;j<size;j+=12){
            const u8 *r=b+rd(s+16)+j;
            u32 k=rd(r+4)>>8,op=r[7],width=op>=4&&op<=6?2:4;
            if(k>=rd(sym+20)/16)return 0;
            const u8 *y=b+rd(sym+16)+k*16;
            u32 src=half34(y+14);
            if(src>=n||!targets[src])return 0;
            u32 value=targets[src]+rd(y+4)+rd(r+8)-(kind==2?rd(sh+src*40+12):0);
            u32 at=rd(r)-(kind==2?rd(to+12):0);
            if(at>rd(to+20)||width>rd(to+20)-at)return 0;
            u32 a=targets[dst]+at;
            if(!relocate(phys(a),op,value,a))return 0;
        }
    }
    return 1;
}
struct reader34 {const u8 *p;u32 pos,len;};
static u32 next34(struct reader34 *r,u32 width){
    if(r->pos>r->len||r->len-r->pos<width){r->pos=r->len+1;return ~0u;}
    const u8 *p=r->p+r->pos;r->pos+=width;return width==4?rd(p):half34(p);
}
static int hunk34(const u8 *b,u32 len){
    struct reader34 r={b,4,len};
    if(next34(&r,4))return 0;
    u32 n=next34(&r,4);
    if(!n||n>1024||next34(&r,4)||next34(&r,4)!=n-1)return 0;
    for(u32 i=0;i<n;i++){
        u32 words=next34(&r,4);
        if(words>(END34-RW34)/4)return 0;
        lengths[i]=words*4;targets[i]=reserve(2,words*4,4);
        if(!targets[i])return 0;
    }
    for(u32 i=0;i<n;i++){
        u32 type=next34(&r,4),words=next34(&r,4);
        if(type<1001||type>1003||words>lengths[i]/4)return 0;
        if(type!=1003){
            if(r.pos>len||len-r.pos<words*4)return 0;
            copy34(phys(targets[i]),b+r.pos,words*4);r.pos+=words*4;
        }
        for(;;){
            u32 tag=next34(&r,4);
            if(tag==1010)break;
            if(tag!=1004&&tag!=1015&&tag!=1020)return 0;
            u32 width=tag==1004?4:2,count;
            while((count=next34(&r,width))){
                u32 dst=next34(&r,width);
                if(dst>=n||count>len/width)return 0;
                for(u32 j=0;j<count;j++){
                    u32 x=next34(&r,width);
                    if(x>lengths[i]||lengths[i]-x<4)return 0;
                    u8 *p=phys(targets[i]+x);put34(p,rd(p)+targets[dst]);
                }
            }
            r.pos=(r.pos+3)&~3u;
        }
    }
    return r.pos==len;
}
static int kernel34(u32 n){
    static const u8 expected[32]={
        0xcf,0xca,0x24,0xc0,0x8d,0xf1,0x18,0xbe,0xa7,0x00,0x15,0x53,0xa3,0xf3,0xc4,0xf3,
        0xaa,0x95,0xdd,0x78,0x7c,0x95,0x27,0xc4,0x01,0x92,0xaf,0x46,0x53,0x55,0x6f,0x3f};
    const u8 *buf=filebuf;const size_t size=n;u8 hash[32];
    if(sha256_vector(1,&buf,&size,hash))return 0;
    for(unsigned i=0;i<32;i++)if(hash[i]!=expected[i])return 0;
    if(!elf34(buf,n,1))return 0;
    u8 *area=phys(RW34+0x530);
    put34(area,TEXT34+0xdb80);put34(area+4,TEXT34+0xd45c);put34(area+8,TEXT34+0xd4a0);
    put34(area+16,709379);
    const u32 params[]={65536,0x200000,0,0,TEXT34,0x800000,0,0,0x5f00000};
    for(u32 j=0;j<9;j++)put34(area+36+j*4,params[j]);
    for(u32 j=0;j<256;j++)area[72+j]=0;
    put34(phys(RO34+0xd8d),RW34-RO34);
    return 1;
}
static int add34(const char *name,u32 len,u32 bytes){
    if(records>=MAXMOD||!len||len>=192||bytes<4)return 0;
    u32 start[3],type=rd(filebuf),flag;
    for(unsigned k=0;k<3;k++)if(!(start[k]=reserve(k,0,4)))return 0;
    if(type==0x7f454c46){
        if(!elf34(filebuf,bytes,0))return 0;
        flag=4;
    }else if(type==1011){
        if(!hunk34(filebuf,bytes))return 0;
        flag=1;
    }else{
        u32 a=reserve(2,bytes,4);if(!a)return 0;
        copy34(phys(a),filebuf,bytes);flag=2;
    }
    u8 *d=table[records++];
    for(u32 j=0;j<DESC34;j++)d[j]=0;
    copy34(d,(const u8*)name,len);
    if(same34(d,"Kickstart/diskboot.config",len)){
        if(config||flag!=2)return 0;
        config=records;
    }
    for(unsigned k=0;k<3;k++){
        u32 n=cursor[k]-start[k];
        put34(d+(k==0?202:k==1?196:206),n);
        if(n)put34(d+(k==0?210:k==1?192:214),start[k]);
    }
    d[201]=flag;return 1;
}
static int finish34(void){
    if(!config)return 0;
    u32 bytes=(records+1)*DESC34,base=(cursor[1]+3)&~3u;
    u32 address=reserve(2,bytes,4);
    if(!address)return 0;
    for(u32 i=0;i<DESC34;i++)table[records][i]=0;
    copy34(phys(address),(const u8*)table,bytes);
    u32 used=(cursor[2]-RO34+65535)&~65535u;
    u8 *a=phys(RW34+0x530);
    put34(a+60,used);put34(a+64,0x1000000-used);
    put34(a+328,address);put34(a+332,address);put34(a+336,records);
    const u8 *d=table[config-1];
    u32 name=base+26,data=(name+16+3)&~3u,n=rd(d+206),end=(data+n+4)&~3u;
    if(end>RW34)return 0;
    u8 *p=phys(base);
    p[0]=0x4a;p[1]=0xfc;put34(p+2,base);put34(p+6,end);p[11]=1;
    put34(p+14,name);put34(p+18,name);put34(p+22,data);
    copy34(phys(name),(const u8*)"diskboot.config",16);
    copy34(phys(data),phys(rd(d+214)),n);
    return 1;
}
static int space34(u8 c){return c==' '||c=='\t'||c=='\r';}
int loader34(u32 sectors,u8 *ram,u8 *tmp){
    image=ram;filebuf=tmp;records=config=0;
    cursor[0]=TEXT34+0x70000;cursor[1]=RO34+0x10000;cursor[2]=RW34+0x200000;
    if(!mount34(&disk,sectors))return 1;
    loader_log("DH0 DOS7 ",disk.first);
    u32 len=file34(&disk,"Kickstart/KickLayout-A1200",layout,sizeof layout);
    if(!len)return 2;
    loader_log("Layout ",len);
    unsigned state=0;
    for(u32 pos=0;pos<len;){
        u32 start=pos;
        while(pos<len&&layout[pos]!='\n'&&layout[pos]!=';')pos++;
        u32 end=pos;
        while(pos<len&&layout[pos++]!='\n'){}
        while(start<end&&space34(layout[start]))start++;
        if(start==end)continue;
        u32 key=start;
        while(start<end&&!space34(layout[start]))start++;
        u32 k=start-key;
        while(start<end&&space34(layout[start]))start++;
        while(end>start&&space34(layout[end-1]))end--;
        u32 n=end-start;
        if(!n||n>=192)return 3;
        char name[192];
        for(u32 i=0;i<n;i++){
            if(layout[start+i]<33||layout[start+i]>=127)return 3;
            name[i]=layout[start+i];
        }
        name[n]=0;
        if(!state){
            if(!same34(layout+key,"LABEL",k)||!same34(layout+start,"Default",n))return 4;
            state++;continue;
        }
        if(!same34(layout+key,state==1?"EXEC":"MODULE",k))return 5;
        u32 bytes=file34(&disk,name,filebuf,MAXFILE);
        if(!bytes){loader_log(name,records);return 6;}
        if(state==1){
            if(!kernel34(bytes))return 7;
            loader_log("Kernel SHA OK ",bytes);state++;
        }else if(!add34(name,n,bytes)){loader_log(name,records);return 8;}
    }
    if(state!=2||!finish34())return 9;
    loader_log("Modules ",records);
    return 0;
}
