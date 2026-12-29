/* SPDX-License-Identifier: MPL-2.0
 * Host file selected by the harness. PPC can only select sectors, never paths. */
#include "../dma.h"
#define DIRECT_CORE 1
extern void *memcpy(void*,const void*,size_t);
#include "../cow.h"
extern unsigned direct_sr(volatile uint8_t*,unsigned);
#ifdef D12
#ifdef D17
#include "emmc.h"
extern unsigned direct_emmc_open(unsigned *);
extern int direct_emmc_read(unsigned,unsigned,uint8_t *);
static unsigned sectors;
#else
#include "ramdisk.h"
#endif
#else
static long semi(long op,uint64_t a,uint64_t b,uint64_t c){
    uint64_t args[]={__builtin_bswap64(a),__builtin_bswap64(b),__builtin_bswap64(c)};
    register long x0 asm("x0")=op;
    register uint64_t *x1 asm("x1")=args;
    asm volatile("hlt #0xf000":"+r"(x0):"r"(x1):"memory");
    return x0;
}
static long handle;
#endif
static void disk_init(void){
#ifndef D12
    static const char path[]="/work/private/AmiPi603-card.img";
    handle=semi(1,(uintptr_t)path,1,sizeof(path)-1);
    say("Disk ");hex(handle);put(10);
    if(handle<0)stop();
#else
#ifdef D17
    unsigned info[4];
    sectors=direct_emmc_open(info);
#ifdef N5
    say("NVME start size err cmd ");
#else
    say("EMMC start size err cmd ");
#endif
    for(unsigned i=0;i<4;i++)hex(info[i]);
    put(10);
#if defined(N0) && defined(D19)
    if(!sectors)stop(); /* D42 overlay is indexed by tag, not by LBA */
#else
    if(!sectors || sectors>0x2000000)stop();
#endif
#ifdef N3
    say("System RDB OK\n");
#else
    say("EMMC RDB OK\n");
#endif
#ifdef D19
    (void)cow_put;(void)cow_get;(void)cow_hits;
#ifdef N5
#ifdef N8
    say("APSD NVME ASYNC FUA VERIFY\n");
#else
    say("APSD NVME RW FLUSH VERIFY\n");
#endif
#elif defined(N3)
    say("APSD system COW\n");
#else
    say("APSD eMMC RW\n");
#endif
#else
    cow_index=(void*)AT(0x6a000000);
    cow_data=(void*)AT(0x65000000);
    for(unsigned i=0;i<sectors;i++)cow_index[i]=0;
#endif
#else
    say("RAM pages ");hex(*(uint32_t*)AT(0x68200000));put(10);
#endif
#endif
#ifndef D17
    for(const char*s="version\n?\n";*s;s++)queue_op(&rx,true,*s);
    cow_index=(void*)AT(0x64000000);
    cow_data=(void*)AT(0x65000000);
    const uint8_t *seed=(void*)AT(0x66000000);
    unsigned n=dma32(seed);
    if(n>COW_LIMIT)stop();
    for(unsigned i=0;i<n;i++,seed+=516)
        if(cow_put(dma32(seed+4),1,seed+8))stop();
#endif
}
static void group(uint32_t pa,uint8_t*p){memcpy(p,AT(pa),64);}
static unsigned lba,count,buffer,status,reads,writes;
#ifdef D56
static unsigned batch56=DIRECT_MAX, fault56;
#endif
#ifdef D58
static int submit(unsigned);
#include "../../amipi-core/d58/async.inc"
#endif
static int submit(unsigned op){
#ifdef D58
    /* 3 stages a write, 4 scatters a retained read. Never guest opcodes. */
    unsigned staged=op>2;
    if(staged)op=op==3?2:1;
    if(!in_drive(sectors,lba,count))return 2;
    uint8_t *data=q58.bytes;
#else
#ifdef D17
    if((op!=1&&op!=2)||!in_drive(sectors,lba,count))return 2;
#else
    if((op!=1&&op!=2)||!count||count>8||lba>8388608-count)return 2;
#endif
#ifdef D56
    static uint8_t data[DIRECT_MAX*512] __attribute__((aligned(64)));
#else
    uint8_t data[4096];
#endif
#endif
    unsigned len=count*512;
    if(buffer<0x1000000||buffer>0xffffffffu-(len-1))return 3;
#ifdef D58
    if(!staged)
#endif
    if(op==1){
#ifdef D12
#ifdef D17
        if(!direct_emmc_read(lba,count,data))return 3;
#else
#ifdef D15
        unsigned disk_base=*(unsigned*)AT(0x68200004);
#else
        unsigned disk_base=0x69000000;
#endif
        if(ram_read(data,lba,count,(void*)AT(disk_base),*(uint32_t*)AT(0x68200000)))return 3;
#endif
#else
        if(semi(10,handle,(262144ull+lba)*512,0)||semi(6,handle,(uintptr_t)data,len))return 3;
#endif
        cow_get(lba,count,data);
    }
#ifdef D58
    enum { pages=1+sizeof(q58.bytes)/4096 };
#else
    enum { pages=1+sizeof(data)/4096 };
#endif
    unsigned pa[pages],size[pages],chunks=0;
    for(unsigned i=0;i<len;){
        unsigned va=buffer+i,n=4096-(va&4095);
        if(n>len-i)n=len-i;
        pa[chunks]=dma_page(direct_sr(cpu,16),direct_sr(cpu,va>>28),va,group);
        if(!pa[chunks]){
#ifdef D56
            fault56=va;
#endif
            return 4;
        }
        size[chunks++]=n;i+=n;
    }
    for(unsigned j=0,i=0;j<chunks;i+=size[j++]){
        if(op==1)memcpy(AT(pa[j]),data+i,size[j]);
        else memcpy(data+i,AT(pa[j]),size[j]);
    }
#ifdef D58
    if(staged)return 0;
#endif
    if(op==2){
#ifdef D19
        extern int direct_emmc_write(unsigned,unsigned,uint8_t *);
        if(!direct_emmc_write(lba,count,data))return 3;
        writes++;return 0;
#else
        writes++;return cow_put(lba,count,data);
#endif
    }
    reads++;return 0;
}
static unsigned prompts;
static void console(unsigned v){
    static unsigned i;
    const char prompt[]="D6> ";
    put(v);
    if(v!=prompt[i]) { i=v=='D';return; }
    if(!prompt[++i]){
        i=0;
        ++prompts;
#ifdef D49_DISK
        say("\nD49 disk ");hex(reads);hex(writes);hex(cow_hits);put(10);
#endif
#ifndef D10
        if(prompts==3){
            say("\nD9 END ");hex(reads);hex(writes);hex(cow_hits);put(10);
            semi(0x20,0x20026,0,0);
        }
#endif
    }
}
static unsigned disk(unsigned off,unsigned v,int wr){
#ifdef D58
    if((off>=36 && off<=68) || (off>=0xa0 && off<=0xac))return port58(off,v,wr);
    if(wr && !off){
        fault56=0;
        if(v>=0x101 && v<=0x103){
            unsigned start=d56_now();
            status=submit58(v);
            if(v==0x102){
                unsigned dt=d56_now()-start;
                d56_ticks[3]+=dt;
                if(dt>d56_ticks[4])d56_ticks[4]=dt;
            }
            return 0;
        }
        if(v!=1 && v!=2){status=2;return 0;}
        if(state58()!=IDLE58){status=9;return 0;}
    }
#endif
#ifdef D56
    if(off==0xc0){
        if(wr && (v==0xd5600008 || v==0xd5600040 || v==(0xd5600000|DIRECT_MAX)))batch56=v&255;
        return 0x44353601;
    }
    if(!wr && off==0xc4){
        uint64_t hz;
        __asm__ volatile("mrs %0,cntfrq_el0":"=r"(hz));
        return hz;
    }
    if(!wr && off>=0xc8 && off<=0xdc)return __atomic_load_n(&d56_ticks[(off-0xc8)/4],__ATOMIC_RELAXED);
    if(!wr && off==0xbc)return __atomic_load_n(&d56_ticks[6],__ATOMIC_RELAXED);
    if(wr && off==0){
        fault56=0;
        if(v==2){
            unsigned start=d56_now();
            status=submit(v);
            unsigned dt=d56_now()-start;
            d56_ticks[3]+=dt;
            if(dt>d56_ticks[4])d56_ticks[4]=dt;
            return 0;
        }
    }
#endif
    if(wr){
        switch(off){
        case 0:
            status=submit(v);
            if(reads<3||status||!(reads%512)){say("SD ");hex(reads);hex(lba);hex(status);put(10);}
            break;
        case 4:lba=v;break;
        case 8:count=v;break;
        case 12:buffer=v;break;
        case 0xe4:console(v);break;
        }
        return 0;
    }
    switch(off){
        case 0:return status;
        case 4:return lba;
        case 8:return count;
        case 12:return buffer;
#ifdef D17
        case 16:return sectors;
#else
        case 16:return 8388608;
#endif
        case 20:return 0x41505344;
#ifdef D56
        case 28:return batch56;
        case 32:return fault56;
#else
        case 28:return 8;
#endif
        case 0xe0:return queue_op(&rx,false,0);
        default:return 0;
    }
}
