/* SPDX-License-Identifier: MPL-2.0
 * D6: synchronous APSD subset from Drivers/microSD/os4_device.c.
 * Only the first RDB slice of a private image is visible. No host writes.
 */
static FILE *sd_image;
static uint32_t sd_lba, sd_count, sd_buffer, sd_status, sd_fault;
static unsigned sd_events, sd_reads, sd_writes;
#include "dma.h"
#include "cow.h"
static PowerPCCPU *sd_cpu;
static void sd_group(uint32_t pa,uint8_t *bytes)
{
    cpu_physical_memory_read(pa,bytes,64);
}

static uint32_t sd_submit(uint32_t op)
{
    uint8_t bytes[4096];
    if (op==2 && !cow_index) { sd_writes++; return 7; }
    if ((op!=1 && op!=2) || !sd_count || sd_count>8 || sd_lba>8388608u-sd_count)
        return 2;
    unsigned len=sd_count*512;
    if (sd_buffer<0x01000000 || sd_buffer>0x4c000000-len) return 3;
    if (op==1 && (fseeko(sd_image,((off_t)262144+sd_lba)*512,SEEK_SET) ||
        fread(bytes,1,len,sd_image)!=len)) return 3;
    if (op==1) cow_get(sd_lba,sd_count,bytes);
    unsigned chunks=0;
    uint32_t pages[2],sizes[2];
    for (unsigned pos=0;pos<len;) {
        uint32_t va=sd_buffer+pos;
        unsigned chunk=MIN(len-pos,4096-(va&4095));
        uint32_t pa=dma_page(sd_cpu->env.spr[SPR_SDR1],sd_cpu->env.sr[va>>28],va,sd_group);
        if (!pa) {
            sd_fault=va;
            return 4;
        }
        pages[chunks]=pa;
        sizes[chunks++]=chunk;
        pos+=chunk;
    }
    unsigned pos=0;
    for (unsigned i=0;i<chunks;i++) {
        if (op==2) cpu_physical_memory_read(pages[i],bytes+pos,sizes[i]);
        else cpu_physical_memory_write(pages[i],bytes+pos,sizes[i]);
        pos+=sizes[i];
    }
    if (op==2) { sd_writes++; return cow_put(sd_lba,sd_count,bytes); }
    sd_reads++;
    return 0;
}

static uint32_t sd_access(unsigned off,unsigned size,bool write,uint32_t v)
{
    if (size!=4) return 0;
    if (cow_index) {
        if (off==0xfc) return queue_op(&keys,write,v);
        if (off==0xe0) return queue_op(&rx,write,v);
        if (off==0xe4) return queue_op(&tx,write,v);
        if (off==0xe8) return tx.in-tx.out;
        if (off==0xec) return cow_hits;
        if (off==0xf0) return cow_used;
        if (off==0xf4) return sd_writes;
        if (off==0xf8) return sd_reads;
    }
    if (write) {
        switch (off) {
        case 4: sd_lba=v; break;
        case 8: sd_count=v; break;
        case 12: sd_buffer=v; break;
        case 0:
            sd_status=sd_submit(v);
            if (sd_events++<128 || v==2 || !(sd_events%256))
                fprintf(stderr,"APSD %x %u %u %08x %u reads=%u writes=%u\n",
                        v,sd_lba,sd_count,sd_buffer,sd_status,sd_reads,sd_writes);
            break;
        }
        return 0;
    }
    switch (off) {
    case 0: return sd_status;
    case 4: return sd_lba;
    case 8: return sd_count;
    case 12: return sd_buffer;
    case 16: return 8388608;
    case 20: return 0x41505344;
    case 28: return 8;
    case 32: return sd_fault;
    default: return 0;
    }
}

static void sd_start(PowerPCCPU *cpu)
{
    uint8_t mbr[512], tag[4];
    sd_cpu=cpu;
    sd_image=fopen("/work/private/AmiPi603-card.img","rb");
    if (!sd_image || fread(mbr,1,512,sd_image)!=512 || mbr[466]!=0x76 ||
        memcmp(mbr+470,"\0\0\4\0\0\0\200\0",8) ||
        fseeko(sd_image,262144LL*512,SEEK_SET) || fread(tag,1,4,sd_image)!=4 ||
        memcmp(tag,"RDSK",4)) {
        fprintf(stderr,"unexpected APSD image\n");
        exit(1);
    }
    if (getenv("LAB_COW")) cow_start();
    fprintf(stderr,"APSD RDSK read-only\n");
}
