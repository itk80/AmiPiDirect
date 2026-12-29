/* SPDX-License-Identifier: MPL-2.0
 * Small time-driven model, shared between virt EL1 tests and QEMU PPC.
 * Time is in ns from a virtual clock. Only CIA-A timer A counts E-clock.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>

struct ClassicBus {
    uint8_t cia[16], custom[512];
    uint16_t latch, counter, intena, intreq;
    uint8_t mask, pending, buttons;
    uint64_t ticks, frame;
#ifdef DIRECT_RTG_VBL
    uint64_t last_scan_ns;
    uint32_t last_scan;
    bool scan_active;
#endif
};

/* JOY0DAT contains two independent wrapping quadrature counters. */
static inline void bus_mouse(struct ClassicBus *s,int dx,int dy,unsigned buttons)
{
    s->custom[10]+=dy;
    s->custom[11]+=dx;
    s->buttons=buttons&7;
}

static inline uint64_t e_ticks(uint64_t ns)
{
    return ns/1000000000 * 709379 + ns%1000000000 * 709379/1000000000;
}

static inline void bus_reset(struct ClassicBus *s, uint64_t ns)
{
    *s = (struct ClassicBus){.latch=65535, .counter=65535,
        .ticks=e_ticks(ns), .frame=ns/20000000};
    s->cia[0] = s->cia[1] = 255;
}

#ifdef DIRECT_RTG_VBL
/* CPU2 publishes a completed scan, not the physical HDMI blanking edge.
   Keep CIA E-clock and the PAL frame counter independent of RTG. */
static inline void bus_scan(struct ClassicBus *s,uint64_t ns,uint32_t seq)
{
    if(seq!=s->last_scan){
        s->last_scan=seq;
        s->last_scan_ns=ns;
        s->scan_active=true;
        s->intreq|=32;
    }
}
#endif

static inline void bus_sync(struct ClassicBus *s, uint64_t ns)
{
    uint64_t t = e_ticks(ns), elapsed = t-s->ticks;
    s->ticks = t;
    uint64_t frame = ns/20000000;
#ifdef DIRECT_RTG_VBL
    if(s->scan_active){
        s->frame=frame;
        if(ns-s->last_scan_ns>=30000000){
            s->scan_active=false;
            s->intreq|=32;
        }
    }
#endif
    if (frame != s->frame) {
        s->intreq |= 32;
        s->frame = frame;
    }
    if (s->cia[14] & 1) {
        if (elapsed > s->counter) {
            elapsed -= s->counter + 1;
            s->pending |= 1;
            s->counter = s->latch;
            if (s->cia[14] & 8) s->cia[14] &= ~1;
            else s->counter -= elapsed % (s->latch + 1u);
        } else s->counter -= elapsed;
    }
    if (s->pending & s->mask) s->intreq |= 8;
}

static inline unsigned bus_ipl(const struct ClassicBus *s)
{
    uint16_t req = s->intreq & s->intena;
    if (!(s->intena & 0x4000)) return 0;
#ifdef D30
    if(req&0x780)return 4;
#endif
    return req & (32|64) ? 3 : req & 8 ? 2 : 0;
}

static inline uint8_t cia_read(struct ClassicBus *s, unsigned reg)
{
    /* Input pins on the mouse and drive ports float high. */
    if (reg == 0) return (s->cia[0] & s->cia[2]) | ((uint8_t)~s->cia[2] & ~(unsigned)((s->buttons&1)<<6));
    if (reg == 4) return s->counter;
    if (reg == 5) return s->counter >> 8;
    if (reg == 13) {
        uint8_t v = s->pending | ((s->mask & s->pending) ? 128 : 0);
        s->pending = 0;
        return v;
    }
    return s->cia[reg];
}

static inline void cia_write(struct ClassicBus *s, unsigned reg, uint8_t v)
{
    if (reg == 4) s->latch = (s->latch & 0xff00) | v;
    if (reg == 5) {
        s->latch = (s->latch & 255) | ((uint16_t)v << 8);
        if (!(s->cia[14] & 1)) s->counter = s->latch;
    }
    if (reg == 13) {
        if (v & 128) s->mask |= v & 31;
        else s->mask &= ~v;
    }
    if (reg == 14 && (v & 16)) {
        s->counter = s->latch;
        v &= ~16;
    }
    s->cia[reg] = v;
}

static inline void setclear(uint16_t *reg, uint16_t v)
{
    if (v & 0x8000) *reg |= v & 0x7fff;
    else *reg &= ~v;
}

/* Return false for unsupported cycles. No silent retries. */
static inline bool bus_cycle(struct ClassicBus *s, uint64_t ns, uint32_t a,
                             unsigned size, bool write, uint32_t *value)
{
    if (!value || ns/20000000 < s->frame || e_ticks(ns)<s->ticks) return false;
    bus_sync(s, ns);
    if ((a & 0xfffff0ffu) == 0xbfe001 && size == 1) {
        unsigned reg = a >> 8 & 15;
        if (write) cia_write(s,reg,*value);
        else *value = cia_read(s,reg);
        return true;
    }
    unsigned off = a - 0xdff000;
    if ((size!=1 && size!=2 && size!=4) || off > 512-size || (size>1 && (off&1)))
        return false;
    if (write) {
        if (size==2 && off==0x9a) setclear(&s->intena,*value);
        if (size==2 && off==0x9c) setclear(&s->intreq,*value);
        for (unsigned i=0;i<size;i++) s->custom[off+i] = *value >> (8*(size-1-i));
    } else {
        unsigned dots = ns%20000000 * (312u*227u) / 20000000;
        uint32_t beam = 0xa0000000u | (dots/227 << 8) | (dots%227);
        for (unsigned i=0;i<4;i++) s->custom[4+i] = beam >> (24-8*i);
        /* POTGOR active-low right and middle buttons. */
        s->custom[0x16] = 0x55 ^ ((s->buttons&2)<<1) ^ ((s->buttons&4)>>2);
        s->custom[0x17] = 0;
        s->custom[0x1c] = s->intena>>8;
        s->custom[0x1d] = s->intena;
        s->custom[0x1e] = s->intreq>>8;
        s->custom[0x1f] = s->intreq;
        *value = 0;
        for (unsigned i=0;i<size;i++) *value = *value<<8 | s->custom[off+i];
    }
    return true;
}

/* A late reply must not apply a write or acknowledge a pending IRQ. */
enum bus_result { BUS_OK, BUS_TIMEOUT, BUS_INVALID };
static inline enum bus_result bus_reply(struct ClassicBus *s, uint64_t now,
    uint64_t deadline, uint32_t addr, unsigned size, bool write, uint32_t *v)
{
    if (now>deadline) return BUS_TIMEOUT;
    return bus_cycle(s,now,addr,size,write,v) ? BUS_OK : BUS_INVALID;
}

/* PPC-owned Classic interrupt gate. Register semantics follow the project
 * board model in fork/emu68/src/boards/blizzardppc.c (MPL-2.0). */
struct BusGate { uint8_t routing, mask; };

static inline void gate_write(struct BusGate *g, unsigned reg, uint8_t value)
{
    uint8_t *p=reg==5 ? &g->routing : &g->mask;
    unsigned bits=value & (reg==5 ? 3 : 0x47);
    if (value&128) *p |= bits;
    else *p &= ~bits;
}

static inline unsigned gate_read(struct BusGate *g, unsigned reg, unsigned level)
{
    if (reg==5) return 0x50 | g->routing;
    if (g->routing&1) level=0;
    return g->mask | ((7 ^ level)<<3);
}

static inline bool gate_line(struct BusGate *g, unsigned level)
{
    return !g->routing && !(g->mask&64) && level>(unsigned)(7^(g->mask&7));
}
