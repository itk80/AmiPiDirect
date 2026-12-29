/* SPDX-License-Identifier: MPL-2.0 */
/*
    HDMIGrab width height [step]: AmigaOS 4 on AmiPi603 with a Pi 5 or CM5. Writes what the HDMI output shows in the
    upper left width x height pixels, every step-th pixel each way (default 2), to RAM:hdmi.ppm: read through the
    firmware's test register (monitor port, register 60). Pictures the firmware puts on the screen itself are not
    in the Amiga's own screen memory, so a screenshot taken on the Amiga does not have them; this does.
    Limit: pixel by pixel while the picture goes on changing.
*/
#include <exec/execbase.h>
#include <dos/dos.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <stdint.h>

static uint32_t number(const char **p, const char *end)
{
    uint32_t v = 0;
    while (*p < end && **p == ' ') ++*p;
    while (*p < end && **p >= '0' && **p <= '9') v = v * 10 + *(*p)++ - '0';
    return v;
}

static int text(char *to, uint32_t v)
{
    char t[12]; int n = 0, m = 0;
    do t[n++] = '0' + v % 10, v /= 10; while (v);
    while (n) to[m++] = t[--n];
    to[m++] = ' ';
    return m;
}

int _start(char *args, int length, struct ExecBase *sys)
{
    struct ExecIFace *e = (struct ExecIFace *)sys->MainInterface;
    struct Library *dos = e->OpenLibrary(e, "dos.library", 50);
    struct DOSIFace *d = dos ? (struct DOSIFace *)e->GetInterface(e, dos, "main", 1, 0) : 0;
    volatile uint32_t *port = (volatile uint32_t *)0x00f70400;
    const char *p = args, *end = args + length;
    static uint8_t row[4096 * 3];
    static char head[40] = "P6 ";
    uint32_t width, height, step;
    int n = 3;
    BPTR file;

    if (!d) return 20;
    width = number(&p, end), height = number(&p, end), step = number(&p, end);
    if (!step) step = 2;
    if (!width || !height || width > 4096 || height > 4096 || port[0] != 0x41504d4e) { d->PutStr(d, "HDMIGrab width height [step]\n"); return 10; }
    if (!(file = d->Open(d, "RAM:hdmi.ppm", MODE_NEWFILE))) return 10;
    n += text(head + n, width / step); n += text(head + n, height / step); n += text(head + n, 255);
    head[n - 1] = '\n';
    d->Write(d, file, head, n);
    for (uint32_t y = 0; y + step <= height; y += step) {
        for (uint32_t x = 0, i = 0; x + step <= width; x += step, i += 3) {
            uint32_t v;
            port[60] = x << 16 | y;
            v = port[60];
            row[i] = v >> 16, row[i + 1] = v >> 8, row[i + 2] = v;
        }
        d->Write(d, file, row, width / step * 3);
    }
    d->Close(d, file);
    return 0;
}
