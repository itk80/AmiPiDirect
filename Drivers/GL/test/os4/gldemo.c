/* SPDX-License-Identifier: MPL-2.0 */
/*
    GLDemo [seconds]: AmigaOS 4. A window on the Workbench screen with a turning cube: lit, textured, drawn by Mesa
    on the ARM and the Pi's GPU from OpenGL calls this program writes with client.h. Runs for the given number of
    seconds (20) or until the window is closed, then prints the frame count.
    Limit: the picture comes back as pixels through the ring and is put into the window with WritePixelArray, so the
    frame rate here is that of the copy, not of the GPU.
*/
#include <exec/execbase.h>
#include <exec/exectags.h>
#include <exec/memory.h>
#include <utility/tagitem.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <graphics/gfx.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <interfaces/intuition.h>
#include <interfaces/graphics.h>
#include <stdint.h>

void *memcpy(void *to, const void *from, unsigned long n) { char *t = to; const char *f = from; while (n--) *t++ = *f++; return to; }
void *memset(void *to, int c, unsigned long n) { char *t = to; while (n--) *t++ = c; return to; }

#include "client.h"

#define RING_BYTES 0x200000u
#define W 640
#define H 480
static volatile uint32_t *const port = (volatile uint32_t *)0x00f70400;
static struct DOSIFace *d;
static struct gw ring;
static uint8_t frame[W * H * 4];
static uint16_t texels[64 * 64];

static void say(const char *s) { d->PutStr(d, s); }
static void number(uint32_t v) { char b[11]; int n = 10; b[10] = 0; do b[--n] = '0' + v % 10; while (v /= 10); say(b + n); }
static uint32_t ms(void) { struct DateStamp t; d->DateStamp(d, &t); return (uint32_t)t.ds_Minute * 60000u + (uint32_t)t.ds_Tick * 20u; }

/* one face: its normal, four corners with texture coordinates */
static void face(struct gw *g, float nx, float ny, float nz, const float c[4][3])
{
    static const float t[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };

    gw_Normal3f(g, nx, ny, nz);
    for (int i = 0; i < 4; i++) { gw_TexCoord2f(g, t[i][0], t[i][1]); gw_Vertex3f(g, c[i][0], c[i][1], c[i][2]); }
}

int _start(char *args, int length, struct ExecBase *sys)
{
    struct ExecIFace *e = (struct ExecIFace *)sys->MainInterface;
    struct Library *dos = e->OpenLibrary(e, "dos.library", 50);
    struct Library *ib = e->OpenLibrary(e, "intuition.library", 50), *gb = e->OpenLibrary(e, "graphics.library", 54);
    struct IntuitionIFace *in = ib ? (struct IntuitionIFace *)e->GetInterface(e, ib, "main", 1, 0) : 0;
    struct GraphicsIFace *gfx = gb ? (struct GraphicsIFace *)e->GetInterface(e, gb, "main", 1, 0) : 0;
    struct gw *g = &ring;
    struct DMAEntry where[2];
    struct Window *w;
    uint8_t *memory;
    uint32_t seconds = 0, frames = 0, t0, now;
    int closed = 0;
    static const float light[4] = { 0.4f, 0.6f, 1, 0 }, white[4] = { 1, 1, 1, 1 }, dim[4] = { 0.25f, 0.25f, 0.3f, 1 };
    static const float fx[2][4][3] = { { { 1, -1, 1 }, { 1, -1, -1 }, { 1, 1, -1 }, { 1, 1, 1 } }, { { -1, -1, -1 }, { -1, -1, 1 }, { -1, 1, 1 }, { -1, 1, -1 } } };
    static const float fy[2][4][3] = { { { -1, 1, 1 }, { 1, 1, 1 }, { 1, 1, -1 }, { -1, 1, -1 } }, { { -1, -1, -1 }, { 1, -1, -1 }, { 1, -1, 1 }, { -1, -1, 1 } } };
    static const float fz[2][4][3] = { { { -1, -1, 1 }, { 1, -1, 1 }, { 1, 1, 1 }, { -1, 1, 1 } }, { { 1, -1, -1 }, { -1, -1, -1 }, { -1, 1, -1 }, { 1, 1, -1 } } };

    /* The tag-list forms: AmigaOS takes variable arguments in a row on the caller's stack, which the compiler these
       tests are built with does not do (the first six words would stay in registers and be lost). */
    static const struct TagItem ring_tags[] = { { AVT_Type, MEMF_SHARED }, { AVT_Contiguous, TRUE }, { AVT_Lock, TRUE },
                                                { AVT_Alignment, 4096 }, { AVT_ClearWithValue, 0 }, { TAG_END, 0 } };
    static const struct TagItem window_tags[] = { { WA_Title, (ULONG)"OpenGL: Mesa on the ARM, V3D" }, { WA_InnerWidth, W },
        { WA_InnerHeight, H }, { WA_Left, 80 }, { WA_Top, 60 }, { WA_DragBar, TRUE }, { WA_DepthGadget, TRUE },
        { WA_CloseGadget, TRUE }, { WA_Activate, TRUE }, { WA_IDCMP, IDCMP_CLOSEWINDOW }, { TAG_END, 0 } };

    d = dos ? (struct DOSIFace *)e->GetInterface(e, dos, "main", 1, 0) : 0;
    if (!d || !in || !gfx) return 20;
    for (int i = 0; i < length && args[i] >= '0' && args[i] <= '9'; i++) seconds = seconds * 10 + (uint32_t)(args[i] - '0');
    if (!seconds) seconds = 20;
    if (port[0] != 0x41504d4e || (port[62] >> 24) != 'G' || !(port[62] & 1) || (port[62] & 6)) {
        say("GLDemo: no user-level host with a program in this firmware, or its program runs already\n");
        return 10;
    }
    memory = e->AllocVecTagList(e, RING_BYTES, ring_tags);
    if (!memory || e->StartDMA(e, memory, RING_BYTES, 0) != 1) { say("GLDemo: no ring\n"); return 20; }
    e->GetDMAList(e, memory, RING_BYTES, 0, where);
    port[61] = (uint32_t)where[0].PhysicalAddress;
    if (port[61] != (uint32_t)where[0].PhysicalAddress) { say("GLDemo: the firmware did not take the ring's address\n"); return 20; }
    w = in->OpenWindowTagList(in, NULL, window_tags);
    if (!w) { say("GLDemo: no window\n"); return 20; }
    gw_open(g, memory, RING_BYTES);
    port[62] = 0x474c524e;
    if (gw_Init(g, W, H, 0) != 0) say("GLDemo: Init failed\n");

    for (int y = 0; y < 64; y++)        /* a board of two colours, 5-6-5 */
        for (int x = 0; x < 64; x++)
            texels[y * 64 + x] = ((x >> 3) ^ (y >> 3)) & 1 ? 0xffff : 0xfd20;
    {
        uint32_t name = 0;
        gw_GenTextures(g, 1, &name);
        gw_BindTexture(g, 0x0DE1, name);
        gw_TexImage2D(g, 0x0DE1, 0, 0x1907, 64, 64, 0, 0x1907, 0x8363, texels);
        gw_TexParameteri(g, 0x0DE1, 0x2801, 0x2601); gw_TexParameteri(g, 0x0DE1, 0x2800, 0x2601);
    }
    gw_Viewport(g, 0, 0, W, H);
    gw_MatrixMode(g, 0x1701); gw_LoadIdentity(g);
    gw_Frustum(g, -0.4, 0.4, 0.3, -0.3, 1, 20);         /* top and bottom swapped: rows come back top first */
    gw_FrontFace(g, 0x0900);
    gw_MatrixMode(g, 0x1700);
    gw_Enable(g, 0x0B71); gw_Enable(g, 0x0DE1); gw_TexEnvi(g, 0x2300, 0x2200, 0x2100);
    gw_Enable(g, 0x0B50); gw_Enable(g, 0x4000); gw_Enable(g, 0x0BA1);          /* lighting, light 0, normalize */
    gw_Lightfv(g, 0x4000, 0x1201, white); gw_Lightfv(g, 0x4000, 0x1200, dim);
    gw_Enable(g, 0x0B57); gw_ColorMaterial(g, 0x0408, 0x1602);
    gw_ShadeModel(g, 0x1D01);

    for (t0 = now = ms(); !closed && now - t0 < seconds * 1000; now = ms()) {
        const float a = (float)(now - t0) * 0.09f;
        struct IntuiMessage *m;

        gw_ClearColor(g, 0.05f, 0.07f, 0.2f, 1); gw_Clear(g, 0x4100);
        gw_LoadIdentity(g);
        gw_Lightfv(g, 0x4000, 0x1203, light);
        gw_Translatef(g, 0, 0, -5); gw_Rotatef(g, a, 0.3f, 1, 0.2f); gw_Rotatef(g, a * 0.7f, 1, 0, 0);
        gw_Begin(g, 7);
        gw_Color4f(g, 1, 0.5f, 0.4f, 1); face(g, 1, 0, 0, fx[0]); face(g, -1, 0, 0, fx[1]);
        gw_Color4f(g, 0.4f, 1, 0.5f, 1); face(g, 0, 1, 0, fy[0]); face(g, 0, -1, 0, fy[1]);
        gw_Color4f(g, 0.5f, 0.6f, 1, 1); face(g, 0, 0, 1, fz[0]); face(g, 0, 0, -1, fz[1]);
        gw_End(g);
        gw_ReadPixels(g, 0, 0, W, H, 0x1908, 0x1401, frame);
        gfx->WritePixelArray(gfx, frame, 0, 0, W * 4, PIXF_R8G8B8A8, w->RPort, w->BorderLeft, w->BorderTop, W, H);
        frames++;
        while ((m = (struct IntuiMessage *)e->GetMsg(e, w->UserPort))) {
            if (m->Class == IDCMP_CLOSEWINDOW) closed = 1;
            e->ReplyMsg(e, (struct Message *)m);
        }
    }
    number(frames); say(" frames in "); number(now - t0); say(" ms, OpenGL error "); number(gw_GetError(g));
    say(", refused "); number(g->ring->bad); say(", dropped "); number(g->dropped); say("\n");
    gw_Exit(g);
    for (t0 = ms(); (port[62] & 2) && ms() - t0 < 5000; ) d->Delay(d, 5);
    in->CloseWindow(in, w);
    if (port[62] & 2) { say("GLDemo: the server did not leave, the ring stays\n"); return 20; }
    e->EndDMA(e, memory, RING_BYTES, 0);
    e->FreeVec(e, memory);
    return 0;
}
