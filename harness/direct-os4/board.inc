/* SPDX-License-Identifier: MPL-2.0 */
#include "qemu/timer.h"
#include "classic_bus.h"
#include "sd.inc"
#if __has_include("hw/core/irq.h")
#include "hw/core/irq.h"
#else
#include "hw/irq.h"
#endif
static struct ClassicBus lab_bus;
static QEMUTimer *lab_timer;
static qemu_irq lab_line;
static unsigned lab_level, lab_mode, lab_changes;
static struct BusGate gate = {.mask=7};
static unsigned lab_ext, lab_regs;

static void lab_update(void)
{
    if (!lab_timer) return;
    unsigned level = bus_ipl(&lab_bus);
    if (level != lab_level) {
        lab_level = level;
        if (lab_changes++ < 128)
            fprintf(stderr,"IPL %u %04x %04x\n", level,lab_bus.intena,lab_bus.intreq);
    }
    unsigned ext=gate_line(&gate,level);
    if (lab_ext!=ext) {
        lab_ext=ext;
        if (lab_changes++ < 128)
            fprintf(stderr,"EXT %u %u %02x %02x\n",ext,level,gate.routing,gate.mask);
        if (lab_mode) qemu_set_irq(lab_line,ext);
    }
}
/* Amiga raw make/break code, serial wire format, one byte per IRQ. */
static void lab_key(int64_t now)
{
    static int64_t next;
    if (keys.in==keys.out || (lab_bus.pending&8) || now<next) return;
    if (!(lab_bus.mask&8) || (lab_bus.cia[14]&64)) return;
    unsigned raw=queue_op(&keys,false,0);
    lab_bus.cia[12]=~((raw<<1)|(raw>>7));
    lab_bus.pending|=8;
    lab_bus.intreq|=8;
    next=now+12000000;
    fprintf(stderr,"KBD %02x\n",raw);
}
static void lab_tick(void *opaque)
{
    int64_t now=qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
    bus_sync(&lab_bus,now);
    lab_key(now);
    lab_update();
    timer_mod(lab_timer,now+250000);
}
static void lab_start(PowerPCCPU *cpu)
{
    const char *mode=getenv("LAB_IRQ");
    if (!mode) return;
    lab_mode=!strcmp(mode,"line");
    if (getenv("LAB_MASK")) gate.mask=atoi(getenv("LAB_MASK")) & 0x47;
    lab_line=qdev_get_gpio_in(DEVICE(cpu),PPC6xx_INPUT_INT);
    lab_timer=timer_new_ns(QEMU_CLOCK_VIRTUAL,lab_tick,NULL);
    lab_tick(NULL);
}
static uint64_t lab_read(void *opaque, hwaddr off, unsigned size)
{
    if ((uintptr_t)opaque==0xf70000) return sd_access(off,size,false,0);
    uint32_t data = 0;
    if ((uintptr_t)opaque==0xf60000) {
        unsigned reg=(off&255)>>3;
        if (reg==5 || reg==6) data=gate_read(&gate,reg,bus_ipl(&lab_bus));
        else if (reg==1) data=0x3f;
        else if (reg==4) data=0x19;
        if (lab_regs++<80) fprintf(stderr,"GATE R %x %x\n",(unsigned)off,data);
        return data;
    }
    bus_cycle(&lab_bus, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL),
              (uintptr_t)opaque+off, size, false, &data);
    lab_update();
    return data;
}
#include "blit.h"
static uint16_t chip_read(uint32_t a)
{
    uint8_t buf[2];
    cpu_physical_memory_read(a,buf,2);
    return br16(buf,0);
}
static void chip_write(uint32_t a,uint16_t v)
{
    uint8_t buf[2];
    bw16(buf,0,v);
    cpu_physical_memory_write(a,buf,2);
}
static void lab_write(void *opaque, hwaddr off, uint64_t data, unsigned size)
{
    if ((uintptr_t)opaque==0xf70000 && off==0xdc && size==4 && cow_index) {
        bus_mouse(&lab_bus,(int8_t)data,(int8_t)(data>>8),data>>16);
        return;
    }
    if ((uintptr_t)opaque==0xf70000) { sd_access(off,size,true,data); return; }
    uint32_t v = data;
    if ((uintptr_t)opaque==0xf60000) {
        unsigned reg=(off&255)>>3;
        if (lab_regs++<80) fprintf(stderr,"GATE W %x %x\n",(unsigned)off,v);
        if (reg==5 || reg==6) gate_write(&gate,reg,v);
        lab_update();
        return;
    }
    bus_cycle(&lab_bus, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL),
              (uintptr_t)opaque+off, size, true, &v);
    if ((uintptr_t)opaque==0xdff000 && getenv("LAB_BLIT")) {
        uint8_t *r=lab_bus.custom;
        if (off==0x5a) r[0x41]=v;
        if (off+size==0x5a || off+size==0x60) {
            unsigned ecs=off+size==0x60;
            unsigned w=ecs?br16(r,0x5e)&2047:br16(r,0x58)&63;
            unsigned h=ecs?br16(r,0x5c)&32767:br16(r,0x58)>>6;
            static unsigned done,skip;
            if (area_blit(r,w?w:(ecs?2048:64),h?h:(ecs?32768:1024),chip_read,chip_write))
                done++;
            else skip++;
            if (!((done+skip)%128)) fprintf(stderr,"BLIT %u %u\n",done,skip);
            lab_bus.intreq|=64;
        }
    }
    static unsigned writes;
    if (lab_timer && writes++ < 128)
        fprintf(stderr,"IOW %08lx %u %08x\n",(unsigned long)((uintptr_t)opaque+off),size,v);
    lab_update();
}
static const MemoryRegionOps lab_ops = {
    .read=lab_read, .write=lab_write, .endianness=DEVICE_BIG_ENDIAN,
    .valid = {.min_access_size=1, .max_access_size=4},
};
static void lab_region(uintptr_t base, unsigned len, const char *name)
{
    MemoryRegion *mr = g_new(MemoryRegion, 1);
    memory_region_init_io(mr, NULL, &lab_ops, (void *)base, name, len);
    memory_region_add_subregion_overlap(get_system_memory(), base, mr, 50);
}
