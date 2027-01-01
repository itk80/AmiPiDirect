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
#ifdef CM4_RUN
    say("EMMC2 start size err cmd ");
#else
    say("EMMC start size err cmd ");
#endif
#endif
    for(unsigned i=0;i<4;i++)hex(info[i]);
    put(10);
#ifdef CM4_NVBOOT
    if(sectors!=1953033u*512 && sectors!=0x800000)stop(); /* QEMU models SD */
#elif defined(CM4_RUN) || defined(DIRECT_CARD)
    if(!direct_area(262144,sectors))stop();
#elif defined(N0) && defined(D19)
    if(!sectors)stop(); /* D42 overlay is indexed by tag, not by LBA */
#else
    if(!sectors || sectors>0x2000000)stop();
#endif
#ifdef N3
    say("System RDB OK\n");
#else
#ifdef CM4_RUN
    say("SD RDB OK\n");
#else
    say("EMMC RDB OK\n");
#endif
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
#ifdef CM4_RUN
    if(*(volatile unsigned*)AT(0x68230038)==__builtin_bswap32(1u)){
        cow_index=0;say("APSD RW VERIFY\n");return;
    }
    say("APSD COW\n");
    /* No Mesa in this profile. Neither allocation may alias guest RAM. */
    /* Sparse sector tags keep the diagnostic overlay independent of card size. */
    cow_index=(void*)AT(0x50800000);
    cow_data=(void*)AT(0x51800000);
#else
    cow_index=(void*)AT(0x6a000000);
    cow_data=(void*)AT(0x65000000);
#endif
#ifdef CM4_RUN
    for(unsigned i=0;i<2*COW_LIMIT;i++)cow_index[i]=0;
#else
    for(unsigned i=0;i<sectors;i++)cow_index[i]=0;
#endif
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
#if defined(CM5_DATA) || defined(CM4_DM)
#define FAT_UNIT
#include "../../amipi-core/hdd/fat.h"
extern int boot_io(unsigned,unsigned,uint8_t *,unsigned);
static uint64_t fat_until;
static int fat_rw(unsigned a,unsigned n,uint8_t *p,unsigned wr){
    if(!(a&FAT_TAG) || !fat_bounds(a^FAT_TAG,n))return 0;
    if(wr && GET(cntpct_el0)>=fat_until)return 0;
    int ok=boot_io(a^FAT_TAG,n,p,wr);
    if(!ok)fat_until=0;
    return ok;
}
#endif
#ifdef CM4_RUN
static unsigned errors4;
#endif
#ifdef D56
static unsigned batch56=DIRECT_MAX, fault56;
#endif
#ifdef D58
static int submit(unsigned);
#if defined(DIRECT_CARD) && !defined(N5) && !defined(DIRECT_COW)
#define DM_ASYNC
static int dm_async_local(unsigned,unsigned,uint8_t *,unsigned);
static unsigned dm_disk;
extern unsigned dm_capacity(void);
#ifdef CM5_DATA
#include "../../amipi-core/nvme/data-client.inc"
#define DRIVE_LIMIT (dm_disk==8?data_size():dm_disk?dm_capacity():sectors)
#else
#define DRIVE_LIMIT (dm_disk?dm_capacity():sectors)
#endif
#endif
#include "../../amipi-core/d58/async.inc"
#endif
#if defined(D49_TEST_MONITOR) || (defined(DIRECT_CARD) && defined(D58) && !defined(N5) && !defined(DIRECT_COW)) || defined(CM4_DM)
#define DIRECT_DM
#include "../../amipi-core/hdd/port.inc"
#endif
#ifdef CM4_NVME
extern unsigned nv4_info(unsigned);
extern int nv4_read(unsigned,unsigned,uint8_t *);
#define DRIVE_LIMIT (dm_disk==8?nv4_info(0):dm_disk?dm_capacity():sectors)
#endif
#ifdef DM_TAIL
#ifndef DRIVE_LIMIT
#define DRIVE_LIMIT (dm_disk?dm_capacity():sectors)
#endif
#else
#define DRIVE_LIMIT sectors
#define dm_disk 0u
#endif
static int submit(unsigned op){
#ifdef FAT_UNIT
    int fat=!dm_disk && (lba&FAT_TAG);
    if(fat && (!fat_bounds(lba^FAT_TAG,count) || count>DIRECT_MAX))return 2;
#else
    int fat=0;(void)fat;
#endif
#ifdef D58
    /* 3 stages a write, 4 scatters a retained read. Never guest opcodes. */
    unsigned staged=op>2;
    if(staged)op=op==3?2:1;
    if(!fat && !in_drive(DRIVE_LIMIT,lba,count))return 2;
    uint8_t *data=q58.bytes;
#else
#ifdef D17
    if((op!=1&&op!=2)||(!fat && !in_drive(DRIVE_LIMIT,lba,count)))return 2;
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
#ifdef DM_TAIL
#ifdef CM4_NVME
        if(dm_disk==8){if(!nv4_read(lba,count,data))return 3;}else
#endif
        if(dm_disk){if(!dm_data(lba,count,data,0))return 3;}else
#endif
#ifdef FAT_UNIT
        if(fat){if(!fat_rw(lba,count,data,0))return 3;}else
#endif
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
        if(!fat)cow_get(lba,count,data);
    }
#ifdef D58
    enum { pages=1+sizeof(q58.bytes)/4096 };
#else
    enum { pages=1+sizeof(data)/4096 };
#endif
#ifdef DIRECT_DM
    if(op==1 && lba<DM_AREA)dm_read(&dm_state,dm_disk,lba,count,data,dm_time());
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
#ifdef FAT_UNIT
        if(fat)return fat_rw(lba,count,data,1)?0:3;
#endif
#ifdef DIRECT_DM
        if(lba<DM_AREA)return dm_stage(&dm_state,dm_disk,lba,count,data,dm_time())?0:2;
#endif
#ifdef DM_TAIL
        if(dm_disk)return dm_data(lba,count,data,1)?0:3;
#endif
#ifdef CM4_RUN
        if(!cow_index){
            extern int direct_emmc_write(unsigned,unsigned,uint8_t *);
            if(!direct_emmc_write(lba,count,data))return 3;
            writes++;return 0;
        }
#endif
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
#ifdef FAT_UNIT
    if(!wr && off==72)return FAT_COUNT;
    if(!wr && off==0x84)return 0x44554600u+
#ifdef CM5_DATA
        5;
#else
        4;
#endif
    if(!wr && off>=0x90 && off<0xa0 && !(off&3))
        return *(volatile unsigned*)AT(0x68e00000u+off-0x90);
    if(off==0x8c){
        volatile unsigned *r=(void*)AT(0x68e00010u);
        if(wr && v==0x54525931 && !*r)*r=__builtin_bswap32(1u);
        return __builtin_bswap32(*r);
    }
    if(off==0x88){
        if(wr)fat_until=v==0x46575550?GET(cntpct_el0)+GET(cntfrq_el0)*60:0;
        return GET(cntpct_el0)<fat_until;
    }
#endif
#ifdef DM_TAIL
#ifdef CM4_NVME
    /* Read-only namespace or N6 window on unit 8. No alias to the SD write path. */
    if(!wr && off>=0x70 && off<=0x80 && !(off&3))return nv4_info((off-0x70)/4);
    if(!wr && nv4_info(0)){
        if(off==76)return 7;
        if(off==104)return nv4_info(0);
        if(off==36)return 0x53440110;
    }
    if(wr && !off && (v>>16)==7){
        if(!nv4_info(0) || (v&65535)!=1){status=2;return 0;}
        dm_disk=8;status=submit(1);return 0;
    }
#endif
#ifdef CM5_DATA
    if(!wr){
        if(off==0x70)return data_size();
        if(off==0x74)return data_stage();
        if(off==0x80)return data_stage()>=2?0x010802:0;
        if(data_size()){
            if(off==76)return 7;
            if(off==104)return data_size();
            if(off==36)return 0x53440113;
        }
    }
#endif
    if(!wr && off==76)return !!dm_capacity();
    if(!wr && off==80)return dm_capacity();
    if(!wr && off==36 && dm_capacity()){
#ifdef D58
        return 0x53440113;
#else
        return 0x53440110;
#endif
    }
    if(wr && !off && v!=0x103){
#ifdef D58
        if(state58()!=IDLE58){status=9;return 0;}
#endif
#ifdef CM5_DATA
        if((v>>16)==7){
            unsigned cmd=v&65535;
            if(!data_size() || (cmd!=1 && cmd!=2 && cmd!=0x101 && cmd!=0x102)
               || !data_range(lba,count)){status=2;return 0;}
            dm_disk=8;v=cmd;
        }else
#endif
        {
        if((v>>16)>1 || ((v>>16) && (!dm_capacity() || (v&65535)==0x103))){
            status=2;return 0;
        }
        dm_disk=(v>>16)?2:0;v&=65535;
        }
    }
#endif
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
#ifdef CM4_RUN
            if(status)errors4++;
#endif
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

#undef DRIVE_LIMIT
#ifndef DM_TAIL
#undef dm_disk
#endif
