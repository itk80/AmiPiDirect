/* SPDX-License-Identifier: MPL-2.0 */
#include "board.h"
extern unsigned card2711(void);
extern int loader34(unsigned,uint8_t *,uint8_t *);
void loader_log(const char *tag,unsigned n){
    char short_tag[14]; unsigned i=0;
    while(i<13 && tag[i]){short_tag[i]=tag[i];i++;}
    short_tag[i]=0;value(short_tag,n);
}
#ifdef CM4_RUN
#include "run.inc"
#else
static void probe2711(const uint8_t *dtb){
    struct board2711 b={0};
    if(!parse2711(dtb,0x200000,&b)){report("FDT FAIL");return;}
    if(!b.ram || !screen.base){report("RAM MAP BLOCK");return;}
    report("RAM MAP OK");
    unsigned sectors=card2711();
    if(!sectors){report("SD RDB FAIL");return;}
    report("RDB OK");
    /* Private staging only. No jump, no writes. Keep DTB and DMA intact. */
    if((uintptr_t)dtb<0x02a00000 && (uintptr_t)dtb+cell(dtb+4)>0x01000000){
        report("DTB OVERLAP");return;
    }
    uint8_t *ram=(void*)0x01000000;
    for(unsigned i=0;i<0x01800000;i++)ram[i]=0;
    int rc=loader34(sectors,ram,(void*)0x02800000);
    if(rc)value("LOADER ERROR",rc);
    else report("OS4 STAGED");
}
#endif
