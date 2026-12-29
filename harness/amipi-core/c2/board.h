/* SPDX-License-Identifier: MPL-2.0
 * BCM2711 boot contract. Only accept the known spin slots and GIC windows.
 * QEMU's low RAM boot can exercise SMP without authorizing the PPC map. */
#pragma once
#include "../memory.h"
struct board2711 {
    uint64_t slot[4];
    unsigned gicd,gicc,ram;
};

static int parse2711(const uint8_t *b,unsigned available,struct board2711 *out){
    if(available<40 || cell(b)!=0xd00dfeed)return 0;
    unsigned len=cell(b+4),st=cell(b+8),str=cell(b+12),res=cell(b+16);
    unsigned names=cell(b+32),size=cell(b+36);
    if(len<40 || len>available || len>0x200000 || st>len || str>len ||
       names>len-str || size>len-st || res<40 || (res&7))return 0;
    unsigned safe=1,ram=0;
    for(;;res+=16){
        if(res>len-16)return 0;
        if(!pair64(b+res) && !pair64(b+res+8))break;
        if(overlap(b+res,0))safe=0;
    }
    const uint8_t *end=b+st+size;
    enum { OTHER,CPUS,SOC,MEM,RSV } parent=OTHER;
    unsigned depth=0,root=0,cpu=0,seen=0,spin=0,id=4,gic=0,range=0;
    uint64_t slot=0;
    unsigned dist=0,iface=0,controllers=0;
    for(unsigned i=st;i+4<=st+size;){
        unsigned op=cell(b+i);i+=4;
        if(op==1){
            if(++depth==2){
                parent=label(b+i,end,"cpus",0)?CPUS:label(b+i,end,"soc",1)?SOC:
                       label(b+i,end,"memory",1)?MEM:label(b+i,end,"reserved-memory",0)?RSV:OTHER;
            }
            if(depth==3){
                cpu=parent==CPUS && label(b+i,end,"cpu",1);
                spin=gic=dist=iface=0;id=4;slot=0;
            }
            while(i<st+size && b[i])i++;
            i=(i+4)&~3u;
        }else if(op==2){
            if(!depth)return 0;
            if(depth==3 && cpu){
                if(id>=4 || (seen&(1u<<id)) || !spin || slot!=0xd8+8*id)return 0;
                out->slot[id]=slot;seen|=1u<<id;
            }
            if(depth==3 && gic){
                if(++controllers!=1 || dist!=0x40041000 || iface!=0x40042000)return 0;
                out->gicd=GICD_PA;out->gicc=GICC_PA;
            }
            if(--depth<2)parent=OTHER;
        }else if(op==3){
            if(i+8>st+size)return 0;
            unsigned n=cell(b+i),key=cell(b+i+4);i+=8;
            if(n>st+size-i || key>=names)return 0;
            const uint8_t *p=b+i,*k=b+str+key,*last=b+str+names;
            if(depth==1){
                if(label(k,last,"#address-cells",0) && n==4 && cell(p)==2)root|=1;
                if(label(k,last,"#size-cells",0) && n==4 && cell(p)==1)root|=2;
                if(label(k,last,"compatible",0))
                    for(unsigned j=0;j<n;j++)if((!j||!p[j-1]) && label(p+j,p+n,SOC_NAME,0))root|=4;
            }
            if(depth==2 && (parent==RSV || parent==SOC)){
                if(label(k,last,"#address-cells",0) && (n!=4 || cell(p)!=(parent==SOC?1u:2u)))return 0;
                if(label(k,last,"#size-cells",0) && (n!=4 || cell(p)!=1))return 0;
            }
            if(depth==2 && parent==SOC && label(k,last,"ranges",0)){
                if(n%16)return 0;
                for(unsigned j=0;j<n;j+=16)
                    if(cell(p+j)==0x40000000 && pair64(p+j+4)==0xff800000 &&
                       cell(p+j+12)>=0x44000)range=1;
            }
            if(depth==3 && cpu){
                if(label(k,last,"reg",0) && n==4)id=cell(p);
                if(label(k,last,"enable-method",0))spin=label(p,p+n,"spin-table",0);
                if(label(k,last,"cpu-release-addr",0) && n==8)slot=pair64(p);
            }
            if(depth==3 && parent==SOC){
                if(label(k,last,"compatible",0))gic=label(p,p+n,"arm,gic-400",0);
                if(label(k,last,"reg",0) && n>=16 && cell(p+4)>=4096 && cell(p+12)>=8192){
                    dist=cell(p);iface=cell(p+8);
                }
            }
            if(((depth==2 && parent==MEM)||(depth==3 && parent==RSV)) && label(k,last,"reg",0)){
                if(n%12)return 0;
                for(unsigned j=0;j<n;j+=12){
                    uint64_t a=pair64(p+j),count=cell(p+j+8);
                    if(count>UINT64_MAX-a)return 0;
                    if(!count)continue;
                    if(parent==RSV){
                        if((a<0x3c000000 && a+count>LOW_START) ||
                           (a<HIGH_LIMIT && a+count>0x40000000))safe=0;
                    }else{
                        if(a<=LOW_START && a+count>=0x3c000000)ram|=1;
                        if(a<=0x40000000 && a+count>=HIGH_LIMIT)ram|=2;
                    }
                }
            }
            i+=(n+3)&~3u;
        }else if(op==9){
            out->ram=safe && ram==3;
            return !depth && root==7 && seen==15 && controllers==1 && range;
        }else if(op!=4)return 0;
    }
    return 0;
}
