/* SPDX-License-Identifier: MPL-2.0 */
/*
    GLRun: AmigaOS 4 shell. Asks the firmware to run the program of its user-level host (the archive that came with
    the ROM) and prints the host's state before and after. "GLRun STATE" only prints the state.
    The register is number 62 of the firmware's monitor port.
*/
#include <exec/execbase.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <stdint.h>

static volatile uint32_t *const port = (volatile uint32_t *)0x00f70400;

static void say(struct DOSIFace *d, const char *what, uint32_t v)
{
    char line[80], *p = line;

    while (*what) *p++ = *what++;
    for (int i = 28; i >= 0; i -= 4) *p++ = "0123456789abcdef"[(v >> i) & 15];
    *p++ = '\n'; *p = 0;
    d->PutStr(d, line);
}

int _start(char *args, int length, struct ExecBase *sys)
{
    struct ExecIFace *e = (struct ExecIFace *)sys->MainInterface;
    struct Library *dos = e->OpenLibrary(e, "dos.library", 50);
    struct DOSIFace *d = dos ? (struct DOSIFace *)e->GetInterface(e, dos, "main", 1, 0) : 0;

    if (!d) return 20;
    if (port[0] != 0x41504d4e || (port[62] >> 24) != 'G') {
        say(d, "GLRun: this firmware has no user-level host: ", port[62]);
        return 10;
    }
    say(d, "host: ", port[62]);
    if (length < 5 || (args[0] | 32) != 's') {
        port[62] = 0x474c524e;
        say(d, "asked: ", port[62]);
    }
    return 0;
}
