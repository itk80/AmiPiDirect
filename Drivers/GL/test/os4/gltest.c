/* SPDX-License-Identifier: MPL-2.0 */
/*
    GLTest: AmigaOS 4 shell. The first OpenGL picture from an AmigaOS program through the new driver: the program
    keeps the ring in memory of its own, tells the firmware where it is, asks it to start the server (Mesa on the
    ARM) and writes OpenGL calls with client.h, as the library will. It checks pixels read back and prints times.
    Needs a firmware with the user-level host and the server as its program (registers 61 and 62 of the monitor port).
*/
#include <exec/execbase.h>
#include <exec/exectags.h>
#include <exec/memory.h>
#include <utility/tagitem.h>
#include <dos/dos.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <stdint.h>

void *memcpy(void *to, const void *from, unsigned long n) { char *t = to; const char *f = from; while (n--) *t++ = *f++; return to; }
void *memset(void *to, int c, unsigned long n) { char *t = to; while (n--) *t++ = c; return to; }

#ifdef GL_LIFETIME_TEST
static unsigned sampling, before, gaps, samples, ended;
static void check_owner(void);
#define gw_pause() check_owner()
#define gw_gone() ended
#endif
#include "client.h"

#define RING_BYTES 0x200000u
static volatile uint32_t *const port = (volatile uint32_t *)0x00f70400;
static struct DOSIFace *d;
static int failures;

static void say(const char *s) { d->PutStr(d, s); }
static void number(uint32_t v) { char b[11]; int n = 10; b[10] = 0; do b[--n] = '0' + v % 10; while (v /= 10); say(b + n); }
static void check(const char *what, int ok) { if (!ok) { say("FAIL "); say(what); say("\n"); failures++; } }
static uint32_t ms(void) { struct DateStamp t; d->DateStamp(d, &t); return (uint32_t)t.ds_Minute * 60000u + (uint32_t)t.ds_Tick * 20u; }

#ifdef GL_LIFETIME_TEST
/* Keep sampling until the first Init reply, including the time spent
   loading the server. A new run counter means there will be no reply. */
static void check_owner(void) {
    if (!sampling) return;
    unsigned v=port[62];
    samples++;
    if ((v^before)&0xff00) ended=1;
    else if (!(v&6)) gaps++;
}
#endif
static struct gw ring;
static float tri[3][5] = { { -1, -1, 0, 0, 0 }, { 1, -1, 0, 1, 0 }, { 0, 1, 0, 0, 1 } };
static uint16_t texels[4] = { 0xfc00, 0xfc00, 0xfc00, 0xfc00 };     /* 5-6-5 as the Amiga has it: r31 g32 b0 */

int _start(char *args, int length, struct ExecBase *sys)
{
    struct ExecIFace *e = (struct ExecIFace *)sys->MainInterface;
    struct Library *dos = e->OpenLibrary(e, "dos.library", 50);
    struct gw *g = &ring;
    struct DMAEntry where[2];
    uint32_t name = 0, t0, t1, t2;
    uint8_t in[4] = { 0 }, out[4] = { 0 };
    uint8_t *memory;
    (void)args; (void)length;

    /* The tag-list forms: AmigaOS takes variable arguments in a row on the caller's stack, which the compiler these
       tests are built with does not do (the first six words would stay in registers and be lost). */
    static const struct TagItem ring_tags[] = { { AVT_Type, MEMF_SHARED }, { AVT_Contiguous, TRUE }, { AVT_Lock, TRUE },
                                                { AVT_Alignment, 4096 }, { AVT_ClearWithValue, 0 }, { TAG_END, 0 } };

    d = dos ? (struct DOSIFace *)e->GetInterface(e, dos, "main", 1, 0) : 0;
    if (!d) return 20;
    if (port[0] != 0x41504d4e || (port[62] >> 24) != 'G' || !(port[62] & 1)) {
        say("GLTest: this firmware has no user-level host with a program\n");
        return 10;
    }
    if (port[62] & 6) { say("GLTest: the host's program is running already\n"); return 10; }
    memory = e->AllocVecTagList(e, RING_BYTES, ring_tags);
    if (!memory) { say("GLTest: no memory for the ring\n"); return 20; }
    if (e->StartDMA(e, memory, RING_BYTES, 0) != 1) { say("GLTest: the ring is not one piece of physical memory\n"); return 20; }
    e->GetDMAList(e, memory, RING_BYTES, 0, where);
    port[61] = (uint32_t)where[0].PhysicalAddress;
    if (port[61] != (uint32_t)where[0].PhysicalAddress) { say("GLTest: the firmware did not take the ring's address\n"); return 20; }
    gw_open(g, memory, RING_BYTES);
#ifdef GL_LIFETIME_TEST
    unsigned tail = 0;
    before = port[62];
    sampling = 1;
#endif
    port[62] = 0x474c524e;      /* the server starts and finds the ring */

    t0 = ms();
    check("Init", gw_Init(g, 640, 480, 0) == 0);
#ifdef GL_LIFETIME_TEST
    sampling=0;
    say("idle samples before Init: "); number(gaps); say(" / "); number(samples); say("\n");
    check("launch busy", !gaps && samples);
    if (ended) {
        say("server exited at startup\n");
        if (!(port[62]&6)) { e->EndDMA(e, memory, RING_BYTES, 0); e->FreeVec(e, memory); }
        return 20;
    }
#endif
    t1 = ms();
    say("server ready after "); number(t1 - t0); say(" ms\n");
    gw_GenTextures(g, 1, &name);
    gw_BindTexture(g, 0x0DE1, name);
    gw_TexImage2D(g, 0x0DE1, 0, 0x1907, 2, 2, 0, 0x1907, 0x8363, texels);          /* RGB, UNSIGNED_SHORT_5_6_5 */
    gw_TexParameteri(g, 0x0DE1, 0x2801, 0x2600); gw_TexParameteri(g, 0x0DE1, 0x2800, 0x2600);   /* nearest */
    gw_Viewport(g, 0, 0, 640, 480);
    gw_MatrixMode(g, 0x1701); gw_LoadIdentity(g); gw_Ortho(g, -1, 1, -1, 1, -1, 1);
    gw_MatrixMode(g, 0x1700); gw_LoadIdentity(g); gw_Scalef(g, 0.5f, 0.5f, 1);
    gw_Enable(g, 0x0DE1); gw_TexEnvi(g, 0x2300, 0x2200, 0x2100);                   /* modulate */
    gw_Enable(g, 0x0B71);

    t0 = ms();
    for (int f = 0; f < 200; f++) {
        gw_ClearColor(g, 0, 0, 0.25f, 1); gw_Clear(g, 0x4100);
        for (int i = 0; i < 500; i++) {     /* as an old game does: a few vertices per glBegin */
            gw_Begin(g, 4);
            gw_Color4f(g, 1, 1, 1, 1); gw_TexCoord2f(g, 0, 0); gw_Vertex3f(g, -1, -1, 0);
            gw_Color4f(g, 1, 1, 1, 1); gw_TexCoord2f(g, 1, 0); gw_Vertex3f(g, 1, -1, 0);
            gw_Color4f(g, 1, 1, 1, 1); gw_TexCoord2f(g, 0, 1); gw_Vertex3f(g, 0, 1, 0);
            gw_End(g);
        }
        gw_Flush(g);
    }
    t1 = ms();
    gw_Finish(g);
    t2 = ms();
    say("100000 glBegin/glEnd triangles in 200 frames: written in "); number(t1 - t0); say(" ms, drawn after "); number(t2 - t0); say(" ms\n");

    gw_ReadPixels(g, 320, 200, 1, 1, 0x1908, 0x1401, in);
    gw_ReadPixels(g, 20, 20, 1, 1, 0x1908, 0x1401, out);
    say("pixel inside: "); number(in[0]); say(" "); number(in[1]); say(" "); number(in[2]); say(" "); number(in[3]);
    say(", outside: "); number(out[0]); say(" "); number(out[1]); say(" "); number(out[2]); say(" "); number(out[3]); say("\n");
    check("pixels", in[0] == 255 && in[1] >= 128 && in[1] <= 131 && in[2] == 0 && out[0] == 0 && out[1] == 0 && out[2] == 64);

    gw_EnableClientState(g, 0x8074); gw_EnableClientState(g, 0x8078);
    gw_VertexPointer(g, 3, 0x1406, 20, tri); gw_TexCoordPointer(g, 2, 0x1406, 20, &tri[0][3]);
    t0 = ms();
    for (int f = 0; f < 200; f++) {
        gw_Clear(g, 0x4100);
        for (int i = 0; i < 500; i++) gw_DrawArrays(g, 4, 0, 3);
        gw_Flush(g);
    }
    t1 = ms();
    gw_Finish(g);
    t2 = ms();
    say("100000 glDrawArrays of a triangle in 200 frames: written in "); number(t1 - t0); say(" ms, drawn after "); number(t2 - t0); say(" ms\n");

    check("no OpenGL error", gw_GetError(g) == 0);
    check("nothing refused", g->ring->bad == 0);
    check("nothing dropped by the library", g->dropped == 0);
    number(g->write); say(" bytes of calls written\n");
    gw_Exit(g);
#ifdef GL_LIFETIME_TEST
    for (unsigned i=0; i<200000; i++) {
        unsigned v=port[62];
        if ((v^before)&0xff00) break;
        if (!(v&6)) tail++;
    }
    say("idle samples before completion: "); number(tail); say("\n");
    check("exit busy", !tail);
#endif
    for (t0 = ms(); (port[62] & 6) && ms() - t0 < 5000; ) d->Delay(d, 5);     /* the server has left before the ring goes */
    if (port[62] & 6) { say("GLTest: the server did not leave, the ring stays\n"); return 20; }
    e->EndDMA(e, memory, RING_BYTES, 0);
    e->FreeVec(e, memory);
    say(failures ? "FAIL\n" : "PASS an AmigaOS program drew with OpenGL through Mesa on the ARM\n");
    return failures ? 10 : 0;
}
