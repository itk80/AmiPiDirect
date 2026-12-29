/*
    Copyright © 2026 itk80

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/*
    The PPC side of the ring test under the firmware: a bare PowerPC program (no system) that writes OpenGL calls
    with client.h, as the library for AmigaOS will, into the memory the firmware shares with the server. The server
    with Mesa runs beside it on another core. Under QEMU there is no GPU, so nothing is drawn; what is checked is
    that every call arrives, answers come back and nothing is refused.
*/
#include <stdint.h>

#define SHARED      ((void *)0x02000000)    /* USER_SHARED_AT of the firmware's host */
#define SHARED_SIZE 0x200000u
#define UART        ((volatile uint32_t *)0xf2201000)   /* the Pi's PL011, as the PPC sees it in real mode */

void *memcpy(void *to, const void *from, unsigned long n) { char *t = to; const char *f = from; while (n--) *t++ = *f++; return to; }
void *memset(void *to, int c, unsigned long n) { char *t = to; while (n--) *t++ = c; return to; }

/* memory for buffer objects: handed out once, never taken back (the test makes two small ones) */
static uint8_t arena[1024];
static uint32_t arena_used;
#define gw_alloc(n) (arena_used + (n) <= sizeof(arena) ? (void *)(arena + (arena_used += (n)) - (n)) : (void *)0)
#define gw_free(p) ((void)(p))

#include "client.h"

/* The UART's registers are little-endian */
static void put(char c) { while (__builtin_bswap32(UART[6]) & 0x20) ; UART[0] = __builtin_bswap32((uint32_t)c); }
static void say(const char *s) { while (*s) put(*s++); }
static void number(uint32_t v) { char b[11]; int n = 10; b[10] = 0; do b[--n] = '0' + v % 10; while (v /= 10); say(b + n); }

static int failures;
static void check(const char *what, int ok) { if (!ok) { say("ppc: FAIL "); say(what); say("\r\n"); failures++; } }

static struct gw ring;
static uint8_t big[256 * 256 * 4], back[16 * 16 * 4];
static float tri[3][5] = { { -0.9f, 0.6f, 0, 0, 0 }, { -0.6f, 0.6f, 0, 1, 0 }, { -0.75f, 0.9f, 0, 0, 1 } };
static uint16_t texels[4] = { 0xfc00, 0xfc00, 0xfc00, 0xfc00 }, indices[3] = { 0, 1, 2 };

int main(void)
{
    struct gw *g = &ring;
    uint32_t names[2] = { 0, 0 };
    int32_t viewport[4] = { -1, -1, -1, -1 };
    float fog[4] = { 0, 0, 0, 0 };
    static const float colour[4] = { 0.1f, 0.2f, 0.3f, 1 };
    const int frames = 20, tris = 100;

    say("ppc: writing OpenGL calls\r\n");
    gw_open(g, SHARED, SHARED_SIZE);
    check("Init", gw_Init(g, 640, 480, 0) == 0);
    gw_GenTextures(g, 2, names);
    check("GenTextures gives two names", names[0] && names[1] && names[0] != names[1]);
    gw_BindTexture(g, 0x0DE1, names[0]);
    gw_TexImage2D(g, 0x0DE1, 0, 0x1907, 2, 2, 0, 0x1907, 0x8363, texels);          /* RGB, UNSIGNED_SHORT_5_6_5 */
    gw_BindTexture(g, 0x0DE1, names[1]);
    gw_TexImage2D(g, 0x0DE1, 0, 0x1908, 256, 256, 0, 0x1908, 0x1401, big);         /* RGBA bytes, 256 KiB: two records */
    gw_MatrixMode(g, 0x1701); gw_LoadIdentity(g); gw_Ortho(g, -1, 1, -1, 1, -1, 1);
    gw_MatrixMode(g, 0x1700);
    gw_Enable(g, 0x0DE1); gw_Enable(g, 0x0B71);
    gw_Fogfv(g, 0x0B66, colour);
    gw_GetFloatv(g, 0x0B66, fog);
    check("an array of floats goes and comes back", fog[1] == 0.2f && fog[3] == 1);
    gw_GetIntegerv(g, 0x0BA2, viewport);
    check("viewport", viewport[0] == 0 && viewport[2] == 640 && viewport[3] == 480);

    for (int f = 0; f < frames; f++) {
        gw_ClearColor(g, 0, 0, 0.25f, 1); gw_Clear(g, 0x4100);
        gw_LoadIdentity(g); gw_Scalef(g, 0.5f, 0.5f, 1);
        for (int i = 0; i < tris; i++) {
            gw_Begin(g, 4);
            gw_Color4f(g, 1, 1, 1, 1); gw_TexCoord2f(g, 0, 0); gw_Vertex3f(g, -1, -1, 0);
            gw_Color4f(g, 1, 1, 1, 1); gw_TexCoord2f(g, 1, 0); gw_Vertex3f(g, 1, -1, 0);
            gw_Color4f(g, 1, 1, 1, 1); gw_TexCoord2f(g, 0, 1); gw_Vertex3f(g, 0, 1, 0);
            gw_End(g);
        }
        gw_Flush(g);
    }
    gw_EnableClientState(g, 0x8074);
    gw_VertexPointer(g, 3, 0x1406, 20, tri);
    for (int i = 0; i < 1000; i++) gw_DrawArrays(g, 4, 0, 3);
    gw_DrawElements(g, 4, 3, 0x1403, indices);
    gw_DisableClientState(g, 0x8074);
    /* display lists by name, values through pointers, an evaluator, selection, a texture of one row, pixels and bits */
    {
        static const uint8_t list_names[2] = { 0, 1 };
        static const float line[2][3] = { { -1, 0, 0 }, { 1, 0, 0 } };
        static const int32_t ambient[4] = { 0x7fffffff, 0, 0, 0x7fffffff };
        static const double equation[4] = { 0, 1, 0, 0.5 };
        static uint8_t stipple[128], row[16], got[16];
        static uint32_t hits[16];
        float f[4] = { 9, 9, 9, 9 };
        int32_t i[4] = { 0, 0, 0, 0 };
        double plane[4] = { 0, 0, 0, 0 };
        const uint32_t lists = gw_GenLists(g, 2);
        int same = 1;

        gw_LoadIdentity(g);
        gw_NewList(g, lists, 0x1300); gw_Color4f(g, 1, 0, 0, 1); gw_EndList(g);
        gw_NewList(g, lists + 1, 0x1300); gw_Color4f(g, 0, 1, 0, 1); gw_EndList(g);
        gw_ListBase(g, lists);
        gw_CallLists(g, 2, 0x1401, list_names);
        gw_GetFloatv(g, 0x0B00, f);
        check("glCallLists ran two lists in turn", f[0] == 0 && f[1] == 1);
        gw_Lightiv(g, 0x4000, 0x1200, ambient);
        gw_GetLightfv(g, 0x4000, 0x1200, f);
        check("glLightiv and glGetLightfv", f[0] > 0.99f && f[1] < 0.01f && f[3] > 0.99f);   /* whole numbers go to -1..1, 0 to a little above 0 */
        gw_ClipPlane(g, 0x3000, equation);
        gw_GetClipPlane(g, 0x3000, plane);
        check("glGetClipPlane", plane[1] == 1 && plane[3] == 0.5);
        gw_GetTexLevelParameteriv(g, 0x0DE1, 0, 0x1000, i);
        check("glGetTexLevelParameteriv", i[0] == 256);
        memset(stipple, 0xaa, sizeof(stipple));
        gw_PolygonStipple(g, stipple);
        gw_Map1f(g, 0x0D97, 0, 1, 3, 2, line);
        gw_Enable(g, 0x0D97); gw_MapGrid1f(g, 4, 0, 1); gw_EvalMesh1(g, 0x1B01, 0, 4); gw_Disable(g, 0x0D97);
        gw_GetMapiv(g, 0x0D97, 0x0A01, i);
        check("glMap1f and glGetMapiv", i[0] == 2);
        gw_SelectBuffer(g, 16, hits);
        gw_RenderMode(g, 0x1C02);
        gw_InitNames(g); gw_PushName(g, 7);
        gw_Begin(g, 4); gw_Vertex3f(g, -1, -1, 0); gw_Vertex3f(g, 1, -1, 0); gw_Vertex3f(g, 0, 1, 0); gw_End(g);
        check("selection: one hit, with its name", gw_RenderMode(g, 0x1C00) == 1 && hits[0] == 1 && hits[3] == 7);
        for (int k = 0; k < 16; k++) row[k] = 16 * k + 3;
        gw_TexImage1D(g, 0x0DE0, 0, 0x1908, 4, 0, 0x1908, 0x1401, row);
        gw_GetTexImage(g, 0x0DE0, 0, 0x1908, 0x1401, got);
        for (int k = 0; k < 16; k++) same &= got[k] == row[k];
        check("glTexImage1D and glGetTexImage", same);
        gw_RasterPos4f(g, 0, 0, 0, 1);
        gw_DrawPixels(g, 2, 2, 0x1908, 0x1401, row);
        gw_Bitmap(g, 8, 2, 0, 0, 8, 0, stipple);
    }
    {   /* what the library does itself for arrays: one vertex of them inside glBegin, arrays given in one piece,
           indices with a base, the arrays put aside and brought back, buffer objects. Each draws the whole
           picture green; one pixel is read back. */
        static const float both[5][6] = { { 1, 0, 0, 9, 9, 9 },     /* GL_C3F_V3F; the first is not used */
            { 0, 1, 0, -1, -1, 0 }, { 0, 1, 0, 1, -1, 0 }, { 0, 1, 0, 1, 1, 0 }, { 0, 1, 0, -1, 1, 0 } };
        static const uint16_t quad[4] = { 1, 2, 3, 4 }, low[4] = { 0, 1, 2, 3 };
        static const int off[] = { 0x0B50, 0x0DE1, 0x0DE0, 0x0B42, 0x0B71, 0x3000, 0x0BE2, 0x0BC0, 0x0C11, 0x0B44, 0x0B60 };
        uint8_t px[4];
        uint32_t name[2] = { 0, 0 };
        int32_t size = 0;
        const void *where = 0;

        gw_PushAttrib(g, 0x000fffff);
        for (unsigned k = 0; k < sizeof(off) / sizeof(*off); k++) gw_Disable(g, off[k]);
        gw_PolygonMode(g, 0x0408, 0x1B02);
        gw_MatrixMode(g, 0x1701); gw_LoadIdentity(g); gw_MatrixMode(g, 0x1700); gw_LoadIdentity(g);
        /* is there a GPU that draws? (under QEMU there is none: the calls go through, the pixels stay as they were) */
        gw_ClearColor(g, 0, 0, 1, 1);
        gw_Clear(g, 0x4000);
        gw_ReadPixels(g, 8, 8, 1, 1, 0x1908, 0x1401, px);
        const int drawn = px[2] == 255;
        if (!drawn) say("ppc: nothing draws here: pixels not compared\r\n");
        gw_ClearColor(g, 0, 0, 0, 0);

        gw_Clear(g, 0x4000);
        gw_InterleavedArrays(g, 0x2A24, 0, both);
        gw_GetPointerv(g, 0x808E, &where);
        check("glInterleavedArrays and glGetPointerv", where == (const void *)&both[0][3]);
        gw_Begin(g, 7); for (int k = 1; k <= 4; k++) gw_ArrayElement(g, k); gw_End(g);
        gw_ReadPixels(g, 8, 8, 1, 1, 0x1908, 0x1401, px);
        check("glArrayElement drew green", !drawn || (px[0] == 0 && px[1] == 255 && px[2] == 0));

        gw_Clear(g, 0x4000);
        gw_PushClientAttrib(g, 2);
        gw_DisableClientState(g, 0x8074);
        gw_PopClientAttrib(g);
        gw_DrawElementsBaseVertex(g, 7, 4, 0x1403, low, 1);
        gw_ReadPixels(g, 8, 8, 1, 1, 0x1908, 0x1401, px);
        check("glPopClientAttrib and glDrawElementsBaseVertex drew green", !drawn || (px[0] == 0 && px[1] == 255 && px[2] == 0));

        gw_Clear(g, 0x4000);
        gw_GenBuffers(g, 2, name);
        gw_BindBuffer(g, 0x8892, name[0]);
        gw_BufferData(g, 0x8892, sizeof(both), 0, 0x88E4);
        gw_BufferSubData(g, 0x8892, 0, sizeof(both), both);
        gw_InterleavedArrays(g, 0x2A24, 0, 0);
        gw_BindBuffer(g, 0x8892, 0);
        gw_BindBuffer(g, 0x8893, name[1]);
        gw_BufferData(g, 0x8893, sizeof(quad), quad, 0x88E4);
        gw_GetBufferParameteriv(g, 0x8893, 0x8764, &size);
        check("buffer objects: two names, a size", name[0] && name[1] && name[0] != name[1] && size == sizeof(quad) && gw_MapBuffer(g, 0x8893, 0x88B8));
        gw_DrawElements(g, 7, 4, 0x1403, 0);
        gw_ReadPixels(g, 8, 8, 1, 1, 0x1908, 0x1401, px);
        check("arrays and indices in buffer objects drew green", !drawn || (px[0] == 0 && px[1] == 255 && px[2] == 0));
        gw_DeleteBuffers(g, 2, name);
        gw_DisableClientState(g, 0x8074); gw_DisableClientState(g, 0x8076);
        gw_PopAttrib(g);
    }
    memset(back, 0xee, sizeof(back));
    gw_ReadPixels(g, 0, 0, 16, 16, 0x1908, 0x1401, back);
    check("glReadPixels gave pixels back", back[3] != 0xee && back[sizeof(back) - 1] != 0xee);
    check("no OpenGL error", gw_GetError(g) == 0);
    check("nothing refused", g->ring->bad == 0);
    check("nothing dropped by the library", g->dropped == 0);
    /* said before the server is told to leave, so that the two do not write to the UART at once */
    say("ppc: "); number(g->write); say(" bytes of calls written\r\n");
    say(failures ? "ppc: FAIL\r\n" : "ppc: PASS a PowerPC wrote OpenGL calls, the server beside it answered\r\n");
    gw_Exit(g);
    return 0;
}
