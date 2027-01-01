/* SPDX-License-Identifier: MPL-2.0
 * D49 virt only. Last 16 MiB alias the other VM's first 16 MiB. */
static unsigned w5_access(unsigned i,unsigned v,unsigned wr){
    volatile unsigned *box=(void*)AT(0x7fe00000);
    if(wr && i==57 && box[5]==1){
        unsigned pa=video_translate(v);
        v=0;
        if(pa>=0x44800000 && pa<0x4bf00000){
            memcpy((void*)AT(0x7fe01000),(void*)AT(pa&~4095u),4096);
            v=0x40e01000|(pa&4095);
        }
    }
    box[1]=i;box[2]=v;box[3]=wr;
    __atomic_store_n(box,1,__ATOMIC_RELEASE);
    while(__atomic_load_n(box,__ATOMIC_ACQUIRE)){}
    return box[4];
}
