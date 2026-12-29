#include "emmc.h"
/* SPDX-License-Identifier: MPL-2.0
 * D17 CM5 only, CPU1 owns the polled port. Build with section GC so
 * the legacy async worker and guest ports are not linked. */
#ifdef N5
#include "../../amipi-core/nvme/system5.inc"
#else
#ifdef N3
static unsigned total3;
#define N3_CAPTURE_CAPACITY(n) (total3=(n))
#endif
#include "../../../Hardware/boards/sdcard.c"
#ifdef DIRECT_CARD
#define MEDIA_OK (block_addressed && (drive_size==0x800000 || drive_size==0x1400000) && drive_start==0x40000)
#else
#define MEDIA_OK mmc
#endif
unsigned direct_emmc_open(unsigned *info){
    base_clock=PI5_SD_CLOCK;
    int ok=card_init();
    info[0]=drive_start;info[1]=drive_size;info[2]=io_error;info[3]=active_cmd;
    if(!ok || !MEDIA_OK || !drive_start || drive_size<4096)return 0;
    for(unsigned i=0;i<16;i++){
        if(!transfer(drive_start+i,1,scratch,0))return 0;
        if(valid_rdb(scratch))return drive_size;
    }
    return 0;
}
#ifdef N0
#include "../../amipi-core/nvme/block.h"
#ifdef N3
#include "../../amipi-core/nvme/client.inc"
#endif
static int emmc0(void *ctx,uint64_t first,unsigned n,uint8_t *dst){
    (void)ctx;
    if(first>UINT32_MAX-drive_start || n-1>UINT32_MAX-drive_start-first)return 0;
#ifdef N3
    if(selected3)return io3(READ3,drive_start+(unsigned)first,n,dst);
#endif
    return transfer(drive_start+(unsigned)first,n,dst,0);
}
int direct_emmc_read(unsigned first,unsigned n,uint8_t *dst){
    struct block0 d={drive_size,512,DIRECT_MAX,0,emmc0};
    return read0(&d,first,n,dst,(uint64_t)n*512);
}
#else
int direct_emmc_read(unsigned first,unsigned n,uint8_t *dst){
    if(!in_drive(drive_size,first,n))return 0;
    return transfer(drive_start+first,n,dst,0);
}

#endif
#ifdef D19
int direct_emmc_write(unsigned first,unsigned n,uint8_t *src){
    if(!MEDIA_OK || !drive_start || !in_drive(drive_size,first,n))return 0;
    return transfer(drive_start+first,n,src,1);
}
#endif

#ifdef D57
int direct_verify57(unsigned first,unsigned n,uint8_t *src){
    if(!MEDIA_OK || !block_addressed || !in_drive(drive_size,first,n))return 0;
    return transfer_data(n>1 ? CMD(18,READN) : CMD(17,READ1),
                         drive_start+first,n,512,src,2);
}
#endif
#endif /* !N5 */
