/* SPDX-License-Identifier: MPL-2.0
 * QEMU-only write watch. Never enable this device in a hardware image.
 * Use the MMU's existing watch hook. No second execution of the store. */
extern volatile uint32_t ppc_watch_ea,ppc_watch_hit,ppc_watch_pa;
extern int ppc_locate(const void *,uint32_t *);
struct Record42 {uint32_t pc,op,ea,pa,width,ext,dec;uint64_t before,value;};
static volatile struct Record42 ring42[32];
static unsigned count42;
static int watched42(uint64_t *frame,uint64_t elr,uint64_t esr,uint64_t *address){
    uint32_t ea=*address;
    ppc_watch_hit=0;
    int rc=PPCDataAbortBody(frame,elr,esr,address);
    if(rc || !ppc_watch_hit)return rc;
    uint32_t pa=ppc_watch_pa,pc=0;
    uint64_t phys=pa<0x200000?0x4c000000+pa:pa;
    uint32_t op=__builtin_bswap32(*(uint32_t*)elr);
    unsigned width=1u<<(op>>30),reg=op&31;
    if(!(esr&64) || (pa>=0x200000 && (pa<0x44800000||pa>=0x4bf00000)) ||
       (pa&4095)+width>4096 || (op&0x04000000) || ppc_locate((void*)elr,&pc)!=1)stop();
    volatile uint8_t *dst=(void*)AT(phys);
    uint64_t value=reg==31?0:frame[reg],before=0;
    if(width<8)value&=(1ull<<(8*width))-1;
    for(unsigned j=0;j<width;j++)before=before*256+dst[j];
    unsigned ext=cpu?cpu[418]:0,dec=cpu?cpu[420]:0;
    ring42[count42++%32]=(struct Record42){pc,op,ea,pa,width,ext,dec,before,value};
    if(count42<=32 || ((pa^ppc_watch_ea)&4095)<16){
        say("WRITE42 ");hex(pc);hex(op);hex(ea);hex(pa);hex(width);hex(before);hex(value);hex(ext);hex(dec);put(10);
    }
    for(unsigned j=0;j<width;j++)dst[j]=(uint8_t)(value>>(8*(width-1-j)));
    SET(elr_el1,elr+4);return 1;
}
