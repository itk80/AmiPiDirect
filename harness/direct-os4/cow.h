/* SPDX-License-Identifier: MPL-2.0
 * RAM-only synchronous APSD overlay. Discarded when the VM exits. */
#pragma once
#define COW_LIMIT 32768u
static uint16_t *cow_index;
static uint8_t *cow_data;
static unsigned cow_used, cow_hits;
#if defined(CM4_RUN) && defined(D17)
/* The first 384 KiB of the old 16 MiB index hold slots followed by LBA tags.
 * At most half the slots are live. Resolve each collision again during insertion. */
static unsigned cow_slot(unsigned lba,int insert){
    uint32_t *tag=(uint32_t *)(cow_index+2*COW_LIMIT);
    unsigned i=(lba*2654435761u)&(2*COW_LIMIT-1);
    while(cow_index[i] && tag[i]!=lba)i=(i+1)&(2*COW_LIMIT-1);
    if(insert)tag[i]=lba;
    return i;
}
#else
#define cow_slot(lba,insert) (lba)
#endif
static int cow_put(uint32_t lba, unsigned count,const uint8_t *data)
{
#if defined(CM4_RUN) && defined(D17)
    if (!cow_index || !count || count>8 || lba>0x80000000u-count) return 7;
#elif defined(D17)
    /* D17 submit checks the actual drive size before accessing this table. */
    if (!cow_index || !count || count>8 || lba>0x2000000u-count) return 7;
#else
    if (!cow_index || !count || count>8 || lba>8388608u-count) return 7;
#endif
    unsigned extra=0;
    for (unsigned i=0;i<count;i++) extra+=!cow_index[cow_slot(lba+i,0)];
    if (extra>COW_LIMIT-cow_used) return 3;
    for (unsigned i=0;i<count;i++) {
        unsigned slot=cow_slot(lba+i,1);
        unsigned idx=cow_index[slot];
        if (!idx) cow_index[slot]=idx=++cow_used;
        memcpy(cow_data+(idx-1)*512,data+i*512,512);
    }
    return 0;
}
static void cow_get(uint32_t lba,unsigned count,uint8_t *data)
{
    if (!cow_index) return;
    for (unsigned i=0;i<count;i++) {
        unsigned idx=cow_index[cow_slot(lba+i,0)];
        if (idx) {
            memcpy(data+i*512,cow_data+(idx-1)*512,512);
            cow_hits++;
        }
    }
}
#ifndef DIRECT_CORE
static void cow_start(void)
{
    cow_index=calloc(8388608,sizeof *cow_index);
    cow_data=calloc(COW_LIMIT,512);
    if (!cow_index || !cow_data) exit(1);
    const char *path=getenv("LAB_SEED");
    if (path) {
        FILE *f=fopen(path,"rb");
        uint8_t record[516];
        if (!f) exit(1);
        for (;;) {
            size_t n=fread(record,1,sizeof record,f);
            if (!n && feof(f)) break;
            if (n!=sizeof record || cow_put(dma32(record),1,record+4)) exit(1);
        }
        fclose(f);
    }
    fprintf(stderr,"COW seed=%u\n",cow_used);
}

#endif
/* Opt-in local console for the test guest. Qtest pushes input and drains
 * output using the opposite end of the two queues. */
struct ByteQueue { unsigned in,out; uint8_t bytes[32768]; };
static struct ByteQueue rx;
#ifndef DIRECT_CORE
static struct ByteQueue tx, keys;
#endif
static unsigned queue_op(struct ByteQueue *q,bool write,unsigned v)
{
    if (write) {
        if (q->in-q->out<sizeof q->bytes) q->bytes[q->in++%sizeof q->bytes]=v;
        return 0;
    }
    return q->in==q->out ? 0xffffffffu : q->bytes[q->out++%sizeof q->bytes];
}
