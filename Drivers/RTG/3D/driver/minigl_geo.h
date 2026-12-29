/* SPDX-License-Identifier: MPL-2.0 */
/* OS4 opt-in preprocessing of packed GL_FLOAT arrays. The caller retains
 * ownership and supplies a fallback for older firmware and unsupported state. */
#pragma once
#include "../../../../Hardware/include/pi5_geo.h"
#define GEO_PORT(off) (*(volatile uint32_t *)(0x00f70000u + (off)))

static inline void geo_touch(uint32_t ea, unsigned bytes, int output)
{
    volatile unsigned char *p = (volatile unsigned char *)ea;
    for (unsigned i = 0; i < bytes; i += 4096) {
        if (output) p[i] = 0;
        else (void)p[i];
    }
    if (output) p[bytes-1] = 0;
    else (void)p[bytes-1];
}

/* Requires valid disjoint input and scratch allocations. The first call
 * may have to populate PPC TLB entries, so keep faults outside Disable. */
static inline unsigned geo_prepare(struct ExecIFace *exec, const struct GeoPacket *p)
{
    if (GEO_PORT(GEO_CAP) != GEO_ID) return GEO_NONE;
    if (p->version != GEO_ID || !p->count || p->count > GEO_LIMIT || p->lights > 4)
        return GEO_INVALID;
    for (int attempt = 0; ; attempt++) {
        exec->Disable(exec);
        __asm__ volatile("sync" ::: "memory");
        GEO_PORT(GEO_EXEC) = (uint32_t)p;
        __asm__ volatile("eieio" ::: "memory");
        unsigned result = GEO_PORT(GEO_EXEC);
        __asm__ volatile("sync" ::: "memory");
        exec->Enable(exec);
        if (result != GEO_MISSING || attempt) return result;
        geo_touch((uint32_t)p, sizeof *p, 0);
        geo_touch(p->xyz, p->count*12, 0);
        geo_touch(p->eye, p->count*12, 1);
        if (p->lights) {
            geo_touch(p->normal, p->count*12, 0);
            geo_touch(p->rgba, p->count*16, 1);
        }
    }
}

/* Explicit MiniGL path. Enter with GL_MODELVIEW selected and the display
 * locked. Projection, clipping, viewport and rasterization stay in MiniGL.
 * Leaves the modelview and client bindings set for drawing this batch.
 * Call only after a successful geo_prepare, with persistent scratch arrays. */
static inline void geo_bind(struct GLContextIFace *gl, const struct GeoPacket *p)
{
    gl->GLLoadIdentity(gl);
    gl->SetState(gl,GL_LIGHTING,0);
    gl->GLDisableClientState(gl,GL_NORMAL_ARRAY);
    gl->GLEnableClientState(gl,GL_VERTEX_ARRAY);
    gl->GLVertexPointer(gl,3,GL_FLOAT,0,(const void *)p->eye);
    if (p->lights) {
        gl->GLColorPointer(gl,4,GL_FLOAT,0,(const void *)p->rgba);
        gl->GLEnableClientState(gl,GL_COLOR_ARRAY);
    } else {
        gl->GLDisableClientState(gl,GL_COLOR_ARRAY);
    }
}
