/* SPDX-License-Identifier: MPL-2.0 */
/* Opt-in Pi 5 path. Caller must hold a locked, flushed RGB565PC target.
 * One opaque triangle list, normalized affine coordinates, no texture,
 * depth, blending, stencil or projection. A successful call is fenced.
 * Reissue ordinary state on subsequent draws. */
#pragma once
#include "minigl_geo.h"
#include "../../../../Hardware/include/rtg3d_protocol.h"

static inline unsigned geo_qpu_query(struct ExecIFace *exec, unsigned selector)
{
    exec->Disable(exec);
    GEO_PORT(RTG3D_REG_QUERY) = selector;
    __asm__ volatile("eieio" ::: "memory");
    unsigned id = GEO_PORT(RTG3D_REG_QUERY);
    GEO_PORT(RTG3D_REG_QUERY) = 0;
    exec->Enable(exec);
    return id;
}

static inline int geo_qpu_present(struct ExecIFace *exec)
{
    return geo_qpu_query(exec,GEO_DRAW_QUERY)==GEO_DRAW_ID;
}

static inline unsigned geo_qpu_draw(struct ExecIFace *exec, const struct GeoPacket *p,
                                  unsigned offset, unsigned width, unsigned height, unsigned pitch, unsigned overlap)
{
    if (overlap>1 || p->version != GEO_DRAW_ID || !p->count || p->count > 3072 || p->count%3 ||
        !p->xyz || p->lights>4 || (p->lights && !p->normal) || p->eye || p->rgba ||
        !width || width>1920 || !height || height>1080 || pitch<width*2 ||
        ((pitch | offset)&1) || (uint64_t)offset+(uint64_t)(height-1)*pitch+width*2>RTG3D_VIDEO_BYTES)
        return RTG3D_BAD_VALUE;
    uint32_t cmd[] = {RTG3D_SET_TARGET,7,offset,width,height,pitch,RTG3D_RGB565_LE,
                      RTG3D_DRAW,7,GEO_DRAW_ID,p->count,(uint32_t)p,0,overlap,
                      RTG3D_FLUSH,2};
    for (unsigned attempt=0;;attempt++) {
        exec->Disable(exec);
        __asm__ volatile("sync" ::: "memory");
        GEO_PORT(RTG3D_REG_ADDRESS) = (uint32_t)cmd;
        __asm__ volatile("eieio" ::: "memory");
        GEO_PORT(RTG3D_REG_SUBMIT) = sizeof cmd;
        __asm__ volatile("eieio" ::: "memory");
        unsigned status = GEO_PORT(RTG3D_REG_STATUS);
        __asm__ volatile("sync" ::: "memory");
        exec->Enable(exec);
        if (attempt || RTG3D_STATUS_REASON(status)!=RTG3D_UNMAPPED ||
            RTG3D_STATUS_INDEX(status)>1) return status;
        geo_touch((uint32_t)cmd,sizeof cmd,0);
        geo_touch((uint32_t)p,sizeof *p,0);
        geo_touch(p->xyz,p->count*12,0);
        if (p->lights) geo_touch(p->normal,p->count*12,0);
    }
}
