/* SPDX-License-Identifier: MPL-2.0 */
/* The launcher's archive made on the build machine, with the launcher's own code (play.h), for the QEMU rig:
     mkplay build SETTINGS GAME OUT.tar FRAMES   SETTINGS: a settings file (emulator= and saves= are folders here);
                                                 FRAMES: the run's length in pictures, 0 for no end
     mkplay prior SETTINGS GAME OUT.tar          the game's saved files as the host takes them in before a run
     mkplay saves IN.tar DRAWER                  what a run exported, into the game's drawer of saves */
#include <stdlib.h>
#include "posix.h"

int main(int argc, char **argv)
{
    static struct play_settings s;
    static struct play_pack k;
    static char text[65536];
    if ((argc == 6 && !strcmp(argv[1], "build")) || (argc == 5 && !strcmp(argv[1], "prior"))) {
        FILE *f = fopen(argv[2], "rb");
        const size_t n = f ? fread(text, 1, sizeof text, f) : 0;
        struct stat st;
        const char *file = strrchr(argv[3], '/') ? strrchr(argv[3], '/') + 1 : argv[3];
        uint32_t size;
        if (!f || stat(argv[3], &st)) { fprintf(stderr, "mkplay: no settings or no game\n"); return 1; }
        fclose(f);
        play_parse(&s, text, (unsigned)n);
        k.io = &posix_io; k.tar.capacity = 42u << 20; k.tar.at = malloc(k.tar.capacity);
        size = argc == 6 ? play_build(&k, &s, argv[3], file, S_ISDIR(st.st_mode), (uint32_t)st.st_size, (unsigned)atoi(argv[5]))
                         : play_saves(&k, &s, file);
        if (!size && argc == 5 && !k.tar.error) { printf("nothing saved yet\n"); return 0; }
        if (!size) { fprintf(stderr, "mkplay: error %d %s\n", k.tar.error, k.failed); return 1; }
        f = fopen(argv[4], "wb");
        if (!f || fwrite(k.tar.at, 1, size, f) != size || fclose(f)) return 1;
        printf("%s: %u bytes, %u entries\n", argv[4], size, k.tar.entries);
        return 0;
    }
    if (argc == 4 && !strcmp(argv[1], "saves")) {
        FILE *f = fopen(argv[2], "rb");
        static uint8_t a[8u << 20];
        const size_t n = f ? fread(a, 1, sizeof a, f) : 0;
        const int files = f ? play_unpack(&posix_io, a, (uint32_t)n, argv[3]) : -1;
        printf("%d files\n", files);
        return files < 0;
    }
    fprintf(stderr, "usage: mkplay build SETTINGS GAME OUT.tar FRAMES | mkplay prior SETTINGS GAME OUT.tar | mkplay saves IN.tar DRAWER\n");
    return 2;
}
