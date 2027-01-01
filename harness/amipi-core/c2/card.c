/* SPDX-License-Identifier: MPL-2.0
 * BCM2711 EMMC2, CPU0 owns the polled port before and after DHCP. */
#include <stdint.h>
#include "../platform.h"
static unsigned dm_total;
#define N3_CAPTURE_CAPACITY(n) (dm_total=(n))
#include "../hdd/firstboot.h"
#if defined(CM4_RW)
#define FB_WRITABLE 1
#else
#define FB_WRITABLE 0
#endif
#include "../../../Hardware/boards/sdcard.c"
#if defined(CM4_DM) && defined(CM4_RW)
#include "../hdd/media.inc"
#include "../hdd/fat.h"
#endif
#include "write.h"
#ifdef CM4_RW
static struct media4 disk4;
#ifdef CM4_DM
int boot_io4(unsigned a,unsigned n,uint8_t *p,unsigned wr){
    return disk4.enabled && disk4.start==262144 && n<=8 && fat_transfer(a,n,p,wr,transfer);
}
int dm_store4(unsigned a,uint8_t *p){
    if(!disk4.enabled || a>=4096 || !layout4(disk4.start,disk4.size))return 0;
    disk4.enabled=transfer(disk4.start+a,1,p,1);
    return disk4.enabled;
}
#endif
int write2711(unsigned first,unsigned count,uint8_t *src){
    return store4(&disk4,first,count,src,transfer);
}
#endif
extern void loader_log(const char *,unsigned);
void kprintf(const char *fmt,...){(void)fmt;}
static volatile uint32_t clockmsg[8] __attribute__((section(".dma"),aligned(64)));
uint32_t get_clock_rate(uint32_t id){
    volatile uint32_t *mb=(void*)MAILBOX_PA;
    const uint32_t req[]={32,0,0x30002,8,4,id,0,0};
    for(unsigned i=0;i<8;i++)clockmsg[i]=req[i];
    uint32_t token=(uint32_t)(uintptr_t)clockmsg|0xc0000008u;
    asm volatile("dsb sy":::"memory");
    uint64_t start=now_us();
    while(mb[14]>>31)if(now_us()-start>100000)return 0;
    mb[8]=token;
    while(now_us()-start<300000){
        if((mb[6]&0x40000000)||mb[0]!=token)continue;
        asm volatile("dsb sy":::"memory");
        if(clockmsg[1]!=0x80000000u||clockmsg[4]!=0x80000008u||clockmsg[5]!=id)return 0;
        loader_log("EMMC2 HZ",clockmsg[6]);
        return clockmsg[6];
    }
    return 0;
}
int direct_emmc_read(unsigned first,unsigned count,uint8_t *dst){
    if(!dst||!in_drive(drive_size,first,count))return 0;
    return transfer(drive_start+first,count,dst,0);
}
unsigned start2711(void){return drive_start;}
unsigned card2711(void){
#ifdef CM4_RW
    disk4.enabled=0;
#endif
    loader_log("EMMC2 CAPS",rd(CAPS));
    if(!card_init()||!block_addressed||!drive_start||drive_size<4096){
        loader_log("SD CMD",active_cmd);
        loader_log("SD ERROR",io_error);
        loader_log(phase?phase:"SD INIT",base_clock);
        return 0;
    }
    if(!layout4(drive_start,drive_size) || !transfer(0,1,scratch,0) ||
       !direct_mbr(scratch,dm_total,drive_size)){loader_log("SD MBR FAIL",drive_size);return 0;}
    loader_log(mmc?"EMMC LBA":"SD LBA",drive_start);
    loader_log("SECTORS",drive_size);
    for(unsigned i=0;i<16;i++){
        if(!direct_emmc_read(i,1,scratch))return 0;
        if(!valid_rdb(scratch))continue;
#ifdef CM4_RW
        if(!layout4(drive_start,drive_size))return 0;
        /* Read-back cannot prove durability with a volatile eMMC cache. */
        if(mmc && (!transfer_data(CMD(8,READ1),0,1,512,scratch,0) || (scratch[33]&1))){
            loader_log("CACHE BLOCK",1);return 0;
        }
#ifdef CM4_DM
        tail_init(&tail,dm_total,drive_start,drive_size,transfer);
#endif
        disk4=(struct media4){drive_start,drive_size,1,0};
#endif
        return drive_size;
    }
    return 0;
}
