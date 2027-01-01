/* SPDX-License-Identifier: MPL-2.0 */
/* play.h's files through the C library: for test.c and mkplay.c on the build machine */
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "play.h"

struct posix_dir { DIR *d; char path[PLAY_PATH]; };
static struct posix_dir posix_dirs[16];
static void *posix_open(const char *path)
{
    for (int i = 0; i < 16; i++)
        if (!posix_dirs[i].d && (posix_dirs[i].d = opendir(path))) { snprintf(posix_dirs[i].path, PLAY_PATH, "%s", path); return &posix_dirs[i]; }
    return 0;
}
static int posix_next(void *dir, char name[PLAY_PATH], int *directory, uint32_t *size)
{
    struct posix_dir *p = dir;
    struct dirent *e;
    struct stat st;
    char path[PLAY_PATH + 258];
    while ((e = readdir(p->d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || strlen(e->d_name) >= PLAY_PATH) continue;
        snprintf(path, sizeof path, "%s/%s", p->path, e->d_name);
        if (stat(path, &st)) continue;
        strcpy(name, e->d_name); *directory = S_ISDIR(st.st_mode); *size = (uint32_t)st.st_size;
        return 1;
    }
    return 0;
}
static void posix_close(void *dir) { struct posix_dir *p = dir; closedir(p->d); p->d = 0; }
static int posix_read(const char *path, uint8_t *to, uint32_t size)
{
    FILE *f = fopen(path, "rb");
    const int ok = f && fread(to, 1, size, f) == size;
    if (f) fclose(f);
    return ok;
}
static int posix_make_dir(const char *path) { struct stat st; return !mkdir(path, 0755) || (!stat(path, &st) && S_ISDIR(st.st_mode)); }
static int posix_write(const char *path, const uint8_t *from, uint32_t size)
{
    char fresh[PLAY_PATH + 8];
    FILE *f;
    snprintf(fresh, sizeof fresh, "%s.new", path);
    if (!(f = fopen(fresh, "wb"))) return 0;
    const int whole = fwrite(from, 1, size, f) == size;
    if (fclose(f) || !whole) { remove(fresh); return 0; }
    return !rename(fresh, path);
}
static const struct play_io posix_io = { posix_open, posix_next, posix_close, posix_read, posix_make_dir, posix_write };
