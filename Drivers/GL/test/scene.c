/*
    Copyright © 2026 itk80

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/*
    Test of the ring and the server on Linux. This program stands for the PPC library and the game above it: a file
    is the memory the two sides share, the ring in it is big-endian (client.h swaps on this little-endian machine) and
    the game's own data is written big-endian by hand, as it lies in an Amiga's memory.

    Usage: scene <server program> <file to create for the shared memory> [check]
    check: a real GPU is behind Mesa, so the pixels read back are compared too.
*/
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <GL/gl.h>

#define SHARED  (2u << 20)

#define gw_pause()  __asm__ volatile("yield")
#include "client.h"

static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void put_f(void *to, float v) { const uint32_t w = gw_float(v); memcpy(to, &w, 4); }
static void put_16(void *to, unsigned v) { const uint8_t b[2] = { v >> 8, v }; memcpy(to, b, 2); }

static int failures;
#define CHECK(what, ok) do { if (!(ok)) { printf("FAIL %s\n", what); failures++; } } while (0)

int main(int argc, char **argv)
{
    const int gpu = argc > 3;
    struct gw ring, *g = &ring;
    int fd, status;
    pid_t server;
    void *shared;

    if (argc < 3 || (fd = open(argv[2], O_RDWR | O_CREAT | O_TRUNC, 0600)) < 0 || ftruncate(fd, SHARED)) return 2;
    shared = mmap(NULL, SHARED, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    gw_open(g, shared, SHARED);
    if (!(server = fork())) { execl(argv[1], argv[1], argv[2], NULL); _exit(127); }

    /* the game's data, in the Amiga's byte order */
    static uint8_t texels[8], tri[60], quads[14 * 12], indices[12], pixels[4], read565[2], big[512 * 512 * 4], patch[4 * 4 * 4], all[640 * 480 * 4];
    for (int i = 0; i < 4; i++) put_16(texels + 2 * i, 0xfc00);                    /* 565: red 31, green 32, blue 0 */
    const float t[3][5] = { { -0.9f, 0.6f, 0, 0, 0 }, { -0.6f, 0.6f, 0, 1, 0 }, { -0.75f, 0.9f, 0, 0, 1 } };   /* x y z s t, 20 bytes apart */
    for (int v = 0; v < 3; v++) for (int k = 0; k < 5; k++) put_f(tri + v * 20 + k * 4, t[v][k]);
    const float q[4][2] = { { 0.6f, 0.6f }, { 0.9f, 0.6f }, { 0.9f, 0.9f }, { 0.6f, 0.9f } };
    uint8_t *quad = quads + 10 * 12;    /* an array of 14 vertices; the quad is numbers 10 to 13 */
    for (int v = 0; v < 4; v++) {       /* x y as floats, then four colour bytes: 12 bytes apart */
        put_f(quad + v * 12, q[v][0]); put_f(quad + v * 12 + 4, q[v][1]);
        memcpy(quad + v * 12 + 8, (const uint8_t[]){ 0, 255, 0, 255 }, 4);
    }
    const unsigned order[6] = { 10, 11, 12, 10, 12, 13 };      /* the quad's vertices are numbers 10 to 13 of their array */
    for (int i = 0; i < 6; i++) put_16(indices + 2 * i, order[i]);
    for (unsigned i = 0; i < sizeof(big); i += 4) memcpy(big + i, (const uint8_t[]){ 200, 100, 50, 255 }, 4);     /* 1 MiB: more than a record holds */
    for (int i = 0; i < 16; i++) memcpy(patch + 4 * i, i == 5 || i == 6 || i == 9 || i == 10 ? (const uint8_t[]){ 10, 20, 250, 255 } : (const uint8_t[]){ 255, 0, 0, 255 }, 4);

    uint32_t names[3] = { 0 };
    int32_t viewport[4];
    float fog[4];

    CHECK("Init", gw_Init(g, 640, 480, 0) == 0);
    gw_GenTextures(g, 3, names);
    const uint32_t texture = names[1], large = names[2];
    CHECK("GenTextures gives three names", names[0] && texture && large && texture != names[0] && large != texture);
    gw_BindTexture(g, GL_TEXTURE_2D, large);
    gw_TexImage2D(g, GL_TEXTURE_2D, 0, GL_RGBA, 512, 512, 0, GL_RGBA, GL_UNSIGNED_BYTE, big);          /* goes in several records */
    gw_PixelStorei(g, GL_UNPACK_ROW_LENGTH, 4); gw_PixelStorei(g, GL_UNPACK_SKIP_PIXELS, 1); gw_PixelStorei(g, GL_UNPACK_SKIP_ROWS, 1);
    gw_TexSubImage2D(g, GL_TEXTURE_2D, 0, 0, 0, 2, 2, GL_RGBA, GL_UNSIGNED_BYTE, patch);              /* the middle 2x2 of a 4x4 image */
    gw_PixelStorei(g, GL_UNPACK_ROW_LENGTH, 0); gw_PixelStorei(g, GL_UNPACK_SKIP_PIXELS, 0); gw_PixelStorei(g, GL_UNPACK_SKIP_ROWS, 0);
    gw_TexParameteri(g, GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gw_TexParameteri(g, GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gw_BindTexture(g, GL_TEXTURE_2D, texture);
    gw_TexImage2D(g, GL_TEXTURE_2D, 0, GL_RGB, 2, 2, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, texels);
    gw_TexParameteri(g, GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gw_TexParameteri(g, GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gw_MatrixMode(g, GL_PROJECTION); gw_LoadIdentity(g); gw_Ortho(g, -1, 1, -1, 1, -1, 1);
    gw_MatrixMode(g, GL_MODELVIEW);
    gw_Enable(g, GL_DEPTH_TEST); gw_Enable(g, GL_ALPHA_TEST); gw_AlphaFunc(g, GL_GREATER, 0.5f);
    gw_TexEnvi(g, GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    gw_Fogfv(g, GL_FOG_COLOR, (const float[]){ 0.1f, 0.2f, 0.3f, 1 });
    gw_GetFloatv(g, GL_FOG_COLOR, fog);
    CHECK("an array of floats goes and comes back", fog[1] == 0.2f && fog[3] == 1);
    gw_GetIntegerv(g, GL_VIEWPORT, viewport);
    CHECK("viewport", viewport[0] == 0 && viewport[2] == 640 && viewport[3] == 480);

    /* as an old game draws: a few vertices between glBegin and glEnd, many times a frame; nothing waits */
    const int frames = 200, tris = 500;
    double t0 = ms();
    for (int f = 0; f < frames; f++) {
        gw_ClearColor(g, 0, 0, 0.25f, 1); gw_Clear(g, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        gw_LoadIdentity(g); gw_Scalef(g, 0.5f, 0.5f, 1);
        gw_Enable(g, GL_TEXTURE_2D);
        for (int i = 0; i < tris; i++) {
            gw_Begin(g, GL_TRIANGLES);
            gw_Color4f(g, 1, 1, 1, 1); gw_TexCoord2f(g, 0, 0); gw_Vertex3f(g, -1, -1, 0);
            gw_Color4f(g, 1, 1, 1, 1); gw_TexCoord2f(g, 1, 0); gw_Vertex3f(g, 1, -1, 0);
            gw_Color4f(g, 1, 1, 1, 1); gw_TexCoord2f(g, 0, 1); gw_Vertex3f(g, 0, 1, 0);
            gw_End(g);
        }
        gw_Flush(g);
    }
    double t1 = ms();
    gw_Finish(g);
    double t2 = ms();
    printf("%d glBegin/glEnd triangles (11 calls each) in %d frames: written in %.1f ms (%.3f us a triangle), all drawn after %.1f ms\n",
           frames * tris, frames, t1 - t0, (t1 - t0) * 1e3 / (frames * tris), t2 - t0);

    /* the game's arrays: a triangle by glDrawArrays, a quad by glDrawElements; the vertices travel with each draw */
    gw_LoadIdentity(g);
    gw_Disable(g, GL_TEXTURE_2D);
    gw_EnableClientState(g, GL_VERTEX_ARRAY);
    gw_VertexPointer(g, 3, GL_FLOAT, 20, tri);
    gw_Color4f(g, 0, 0, 1, 1);
    t0 = ms();
    for (int i = 0; i < 20000; i++) gw_DrawArrays(g, GL_TRIANGLES, 0, 3);
    t1 = ms();
    gw_Finish(g);
    printf("20000 glDrawArrays of 3 vertices: written in %.1f ms (%.3f us a draw), all drawn after %.1f ms\n", t1 - t0, (t1 - t0) * 1e3 / 20000, ms() - t0);
    /* as Quake III draws: the arrays pointed at and locked, the colours worked out afterwards in place */
    gw_VertexPointer(g, 2, GL_FLOAT, 12, quads);
    gw_EnableClientState(g, GL_COLOR_ARRAY);
    gw_ColorPointer(g, 4, GL_UNSIGNED_BYTE, 12, quads + 8);
    { uint8_t kept[4 * 4];      /* the colours are wrong while the vertices get locked and are put right afterwards, in place */
      for (int v = 0; v < 4; v++) { memcpy(kept + 4 * v, quad + 12 * v + 8, 4); memset(quad + 12 * v + 8, 0x55, 4); }
      gw_LockArraysEXT(g, 0, 14);
      for (int v = 0; v < 4; v++) memcpy(quad + 12 * v + 8, kept + 4 * v, 4); }
    gw_DrawElements(g, GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, indices);
    gw_UnlockArraysEXT(g);
    gw_DisableClientState(g, GL_COLOR_ARRAY);
    gw_DisableClientState(g, GL_VERTEX_ARRAY);

    /* the large texture: its middle, and the corner that was replaced from the 4x4 image */
    gw_Enable(g, GL_TEXTURE_2D); gw_BindTexture(g, GL_TEXTURE_2D, large); gw_Color4f(g, 1, 1, 1, 1);
    for (int corner = 0; corner < 2; corner++) {
        const float x = corner ? -0.9f : 0.6f, s = corner ? 0.001f : 0.5f;

        gw_Begin(g, GL_QUADS);
        gw_TexCoord2f(g, s, s); gw_Vertex2f(g, x, -0.9f); gw_Vertex2f(g, x + 0.3f, -0.9f); gw_Vertex2f(g, x + 0.3f, -0.6f); gw_Vertex2f(g, x, -0.6f);
        gw_End(g);
    }
    CHECK("no OpenGL error", gw_GetError(g) == 0);
    CHECK("nothing refused so far", ring.ring->bad == 0);
    CHECK("nothing dropped by the library", ring.dropped == 0);

    struct { const char *name; int x, y; uint8_t want[3]; } spot[] = {
        { "textured triangle (glBegin, 565 texture)", 320, 200, { 255, 130, 0 } }, { "triangle (glDrawArrays)", 80, 408, { 0, 0, 255 } },
        { "quad (glDrawElements, colour array)", 560, 420, { 0, 255, 0 } }, { "background", 20, 20, { 0, 0, 64 } },
        { "1 MiB texture sent in pieces", 560, 60, { 200, 100, 50 } }, { "2x2 taken from inside a 4x4 image", 80, 60, { 10, 20, 250 } } };
    gw_ReadPixels(g, 0, 0, 640, 480, GL_RGBA, GL_UNSIGNED_BYTE, all);       /* 1.2 MiB: more than one answer holds */
    for (unsigned i = 0; i < sizeof(spot) / sizeof(*spot); i++) {
        const uint8_t *same = all + (spot[i].y * 640 + spot[i].x) * 4;

        memset(pixels, 0xee, 4);
        gw_ReadPixels(g, spot[i].x, spot[i].y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        printf("pixel %3d,%3d: %3d %3d %3d %3d  %s\n", spot[i].x, spot[i].y, pixels[0], pixels[1], pixels[2], pixels[3], spot[i].name);
        CHECK("glReadPixels gave the pixel back", pixels[3] != 0xee);
        CHECK("the whole image read in pieces has the same pixel", !memcmp(same, pixels, 4));
        if (gpu) CHECK(spot[i].name, pixels[0] == spot[i].want[0] && abs(pixels[1] - spot[i].want[1]) <= 2 && pixels[2] == spot[i].want[2]);
    }
    gw_ReadPixels(g, 320, 200, 1, 1, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, read565);
    printf("the first pixel read as 565: bytes %02x %02x\n", read565[0], read565[1]);
    if (gpu) CHECK("565 comes back in the Amiga's byte order", read565[0] == 0xfc && (read565[1] & 0xe0) == 0x00);

    /* what the server must refuse: a draw of vertices that were not sent, an image shorter than its size, a wrong length */
    gw_EnableClientState(g, GL_VERTEX_ARRAY);
    gw_VertexPointer(g, 3, GL_FLOAT, 20, tri);
    gw_arrays(g, 0, 3);
    gw_draw(g, GL_TRIANGLES, 6, 0, 0, 0, 0);
    gw_Finish(g);
    CHECK("a draw of vertices that were not sent is refused", GW_W(ring.ring->bad) == OP_Draw);
    gw_draw(g, GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, 0, indices, 6);          /* names vertices 10 to 12, only 0 to 2 are there */
    gw_DisableClientState(g, GL_VERTEX_ARRAY);
    { uint32_t *p = gw_begin(g, OP_TexImage, 11); const uint32_t head[9] = { GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0 };
      for (int i = 0; i < 9; i++) p[1 + i] = GW_W(head[i]);
      p[10] = 0; gw_end(g); gw_wait(g); }
    CHECK("an image with fewer pixels than its size is refused", GW_W(ring.ring->bad) == OP_TexImage);
    { uint32_t *p = gw_begin(g, OP_Viewport, 3); p[1] = p[2] = 0; gw_end(g); gw_wait(g); }
    CHECK("a record of the wrong length is refused", GW_W(ring.ring->bad) == OP_Viewport);
    CHECK("the server goes on after refusing", gw_GetError(g) == 0);

    gw_Exit(g);
    waitpid(server, &status, 0);
    CHECK("the server left with 0", WIFEXITED(status) && WEXITSTATUS(status) == 0);
    printf(failures ? "FAIL gl ring: %d checks\n" : gpu ? "PASS gl ring: calls, arrays and pixels through the ring, drawn by the GPU\n"
                                                        : "PASS gl ring: calls and arrays through the ring (no GPU: pixels not compared)\n", failures);
    return failures != 0;
}
