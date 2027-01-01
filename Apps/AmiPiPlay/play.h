/* SPDX-License-Identifier: MPL-2.0 */
/*
    AmiPiPlay, the part that needs no AmigaOS (test.c runs it on the build machine, mkplay.c uses it for the QEMU rig):
    - the archive the ARM user host runs (Hardware/user_host.c): ustar with the emulator as "init", its arguments in
      "lrbench.args", the play device "dev/play", the emulator's system folder as "psys", the game under "games"
    - the archive of a game's saved files (Hardware/include/user_saves.h): made from the game's drawer of saves
      before a run, and the one that comes back after it read and checked
    - the settings: what the user can choose, how it is kept in a text file and which arguments it gives
    No C library is used: the AmigaOS program is built without one.
*/
#ifndef AMIPIPLAY_PLAY_H
#define AMIPIPLAY_PLAY_H
#include <stdint.h>

static unsigned p_len(const char *s) { unsigned n = 0; while (s[n]) n++; return n; }
static int p_lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int p_same(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return !*a && !*b; }
/* s ends with tail, letters of either case */
static int p_ends(const char *s, const char *tail)
{
    const unsigned n = p_len(s), t = p_len(tail);
    if (t > n) return 0;
    for (unsigned i = 0; i < t; i++) if (p_lower(s[n - t + i]) != p_lower(tail[i])) return 0;
    return 1;
}
static int p_contains(const char *s, const char *q)
{
    if (!*q) return 1;
    for (; *s; s++) {
        unsigned i = 0;
        while (q[i] && p_lower(s[i]) == p_lower(q[i])) i++;
        if (!q[i]) return 1;
    }
    return 0;
}
/* s appended at p, never past end - 1; always closed with 0; returns the new end of the text */
static char *p_add(char *p, const char *end, const char *s)
{
    while (*s && p < end - 1) *p++ = *s++;
    if (p < end) *p = 0;
    return p;
}

/* ---- the archive */

#define PLAY_NAME    64         /* the host keeps names shorter than this */
#define PLAY_ENTRIES 800        /* of the host's 1024: the emulator makes files of its own in a run */

struct tar { uint8_t *at; uint32_t size, capacity, entries; int error; };  /* error: 1 a name, 2 no room, 3 too many */

static void tar_octal(uint8_t *to, unsigned digits, uint32_t value)
{
    for (unsigned i = 0; i < digits; i++) to[digits - 1 - i] = '0' + ((value >> (3 * i)) & 7);
}
/* One entry: '0' a file, '5' a directory, '3' a character device (major, minor). Returns where the file's size
   bytes go (already cleared up to the block's end), or 0 with error set. */
static uint8_t *tar_entry(struct tar *t, const char *name, uint32_t size, char type, unsigned major, unsigned minor)
{
    const unsigned n = p_len(name), slash = type == '5';
    const uint32_t blocks = (size >> 9) + ((size & 511) != 0);
    uint8_t *h;
    uint32_t sum = 0;
    if (t->error) return 0;
    if (!n || n + slash >= PLAY_NAME) { t->error = 1; return 0; }
    if (t->entries >= PLAY_ENTRIES) { t->error = 3; return 0; }
    if (t->size > t->capacity || blocks + 1 > ((t->capacity - t->size) >> 9)) { t->error = 2; return 0; }
    h = t->at + t->size;
    for (uint32_t i = 0; i < 512; i++) h[i] = 0;
    if (blocks) for (uint32_t i = 0; i < 512; i++) h[blocks * 512 + i] = 0;    /* the last block's rest */
    for (unsigned i = 0; i < n; i++) h[i] = (uint8_t)name[i];
    if (slash) h[n] = '/';
    tar_octal(h + 100, 7, 0755); tar_octal(h + 108, 7, 0); tar_octal(h + 116, 7, 0);
    tar_octal(h + 124, 11, type == '0' ? size : 0); tar_octal(h + 136, 11, 0);
    h[156] = (uint8_t)type;
    h[257] = 'u'; h[258] = 's'; h[259] = 't'; h[260] = 'a'; h[261] = 'r'; h[263] = '0'; h[264] = '0';
    tar_octal(h + 329, 7, major); tar_octal(h + 337, 7, minor);
    for (unsigned i = 0; i < 8; i++) h[148 + i] = ' ';
    for (unsigned i = 0; i < 512; i++) sum += h[i];
    tar_octal(h + 148, 6, sum); h[154] = 0;
    t->size += 512 + (type == '0' ? blocks * 512 : 0);
    t->entries++;
    return h + 512;
}
/* The two empty blocks at the end; the archive's size or 0 */
static uint32_t tar_end(struct tar *t)
{
    if (t->error) return 0;
    if (t->size > t->capacity || t->capacity - t->size < 1024) { t->error = 2; return 0; }
    for (uint32_t i = 0; i < 1024; i++) t->at[t->size + i] = 0;
    return t->size += 1024;
}
/* What every archive begins with, after "init": the arguments and the play device */
static void tar_start(struct tar *t, const char *arguments)
{
    const unsigned n = p_len(arguments);
    uint8_t *to = tar_entry(t, "lrbench.args", n + 1, '0', 0, 0);
    if (to) { for (unsigned i = 0; i < n; i++) to[i] = (uint8_t)arguments[i]; to[n] = '\n'; }
    tar_entry(t, "dev", 0, '5', 0, 0);
    tar_entry(t, "dev/play", 0, '3', 241, 0);
}

struct tar_item { char name[101]; const uint8_t *data; uint32_t size; int directory; };
/* The entry at *at of an archive of saves, *at moved behind it: 1 an entry, 0 the end, -1 not an archive of saves
   (a damaged header, a link or a device, or a name that would leave the directory). */
static int tar_next(const uint8_t *a, uint32_t size, uint32_t *at, struct tar_item *it)
{
    const uint8_t *h = a + *at;
    uint32_t sum = 0, stored = 0, length = 0, n = 0, part = 0;
    if (*at > size || size - *at < 512) return *at == size ? 0 : -1;
    for (unsigned i = 0; i < 512; i++) sum += i >= 148 && i < 156 ? ' ' : h[i];
    if (sum == 8 * ' ') return 0;                               /* an empty block: the end */
    for (unsigned i = 148; i < 156 && h[i] >= '0' && h[i] <= '7'; i++) stored = stored * 8 + h[i] - '0';
    if (stored != sum || h[345]) return -1;                     /* no prefix: the names are short */
    for (unsigned i = 124; i < 135; i++) { if (h[i] < '0' || h[i] > '7') return -1; length = length * 8 + h[i] - '0'; }
    it->directory = h[156] == '5';
    if (h[156] != '0' && h[156] != 0 && !it->directory) return -1;
    if (it->directory) length = 0;
    while (n < 100 && h[n]) { it->name[n] = (char)h[n]; n++; }
    while (n && it->name[n - 1] == '/') n--;
    it->name[n] = 0;
    if (!n || it->name[0] == '/') return -1;
    for (unsigned i = 0; i <= n; i++) {                         /* every part of the path */
        const char c = it->name[i];
        if (c == ':' || c == '\\' || (c > 0 && c < ' ')) return -1;
        if (c == '/' || !c) {
            if (!part || (part == 2 && it->name[i - 1] == '.' && it->name[i - 2] == '.') ||
                (part == 1 && it->name[i - 1] == '.')) return -1;
            part = 0;
        } else part++;
    }
    if (length > size - *at - 512) return -1;
    it->data = h + 512; it->size = length;
    *at += 512 + ((length + 511) & ~511u);
    return 1;
}

/* A game's file name as the archive has it: the letters the emulator's argument line and the host take, and short
   enough for "games/" in front. A long name keeps its end too: "AGA", "CD32" and the extension are there, and the
   emulator chooses the Amiga model by them. */
static int play_plain(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '(' || c == ')';
}
static void play_safe(char out[PLAY_NAME - 8], const char *name)
{
    const unsigned n = p_len(name), most = PLAY_NAME - 9, tail = 20;
    unsigned o = 0;
    for (unsigned i = 0; i < n; i++) {
        if (n > most && i == most - tail) i = n - tail;         /* the middle of a long name is left out */
        out[o++] = play_plain(name[i]) ? name[i] : '_';
    }
    out[o] = 0;
}

/* ---- the settings */

/* One thing to choose. value[0] is the default; an empty value passes nothing to the emulator.
   how: 0 a core option ("-o option=value"), 1 the same value for two options, 2 "-j port:value" */
struct play_choice { const char *key, *label, *option, *option2; int how, page; const char *value[6], *name[6]; };
enum { P_MODEL, P_CPU, P_VIDEO, P_FILTER, P_WINDOW, P_JUMP, P_PORT1, P_PORT0, P_CHOICES };
static const struct play_choice play_choices[P_CHOICES] = {
    { "model", "Amiga model", "puae_model", 0, 0, 0,
      { "", "A500", "A600", "A1200", "CD32" }, { "Automatic", "A500", "A600", "A1200", "CD32" } },
    { "cpu", "Processor accuracy", "puae_cpu_compatibility", 0, 0, 0,
      { "", "compatible", "exact" }, { "Fast", "More compatible", "Cycle exact" } },
    { "video", "Video standard", "puae_video_standard", 0, 0, 0,
      { "", "PAL", "NTSC" }, { "Automatic", "PAL", "NTSC" } },
    { "filter", "Sound filter", "puae_sound_filter", 0, 0, 0,
      { "", "off", "on" }, { "As the Amiga", "Off", "On" } },
    { "window", "WHDLoad options window", "puae_use_whdload_prefs", 0, 0, 0,
      { "", "config" }, { "Not shown", "Shown before the game" } },
    { "jump", "Second button", "puae_retropad_options", "puae_cd32pad_options", 1, 1,
      { "", "jump" }, { "A button", "Jumps (pushes up)" } },
    { "port1", "Port 1 (joystick port)", 0, 0, 2, 1,
      { "", "j", "c", "m" }, { "As connected", "Joystick", "CD32 pad", "Mouse" } },
    { "port0", "Port 0 (mouse port)", 0, 0, 2, 1,
      { "", "j", "c", "m" }, { "As connected", "Joystick", "CD32 pad", "Mouse" } },
};
static unsigned play_values(int c) { unsigned n = 0; while (n < 6 && play_choices[c].value[n]) n++; return n; }

#define PLAY_OWN     64         /* games with settings of their own */
#define PLAY_DRAWERS 4
#define PLAY_PATH    200
#define PLAY_AS_ALL  255        /* in a game's settings: as for all games */
static const struct kick_rom { const char *name, *label; uint32_t size; unsigned major, minor; } kicks[] = {
    {"kick34005.A500", "A500   1.3 (34.5)", 262144, 34, 5},
    {"kick40063.A600", "A600   3.1 (40.63)", 524288, 40, 63},
    {"kick40068.A1200", "A1200   3.1 (40.68)", 524288, 40, 68}
};
#define KICK_COUNT ((int)(sizeof kicks / sizeof kicks[0]))
static int kick_matches(int i, const uint8_t *h, uint32_t size)
{
    return size == kicks[i].size && h[2] == 0x4e && h[3] == 0xf9 &&
        !h[12] && h[13] == kicks[i].major && !h[14] && h[15] == kicks[i].minor;
}
struct play_settings {
    char rom[KICK_COUNT][PLAY_PATH];
    char games[PLAY_DRAWERS][PLAY_PATH], emulator[PLAY_PATH], saves[PLAY_PATH];
    uint8_t all[P_CHOICES];
    struct { char name[PLAY_NAME]; uint8_t own[P_CHOICES]; } game[PLAY_OWN];
    unsigned games_n, own_n;
};

static void play_defaults(struct play_settings *s)
{
    for (unsigned i = 0; i < sizeof *s; i++) ((uint8_t *)s)[i] = 0;
    p_add(s->emulator, s->emulator + PLAY_PATH, "PROGDIR:Emulator");
    p_add(s->saves, s->saves + PLAY_PATH, "PROGDIR:WHDSaves");
}
/* The game's own settings: its index, or -1; with make, a new place for them (-1: all PLAY_OWN are taken) */
static int play_own(struct play_settings *s, const char *name, int make)
{
    for (unsigned i = 0; i < s->own_n; i++) if (p_same(s->game[i].name, name)) return (int)i;
    if (!make || s->own_n == PLAY_OWN || p_len(name) >= PLAY_NAME) return -1;
    p_add(s->game[s->own_n].name, s->game[s->own_n].name + PLAY_NAME, name);
    for (int c = 0; c < P_CHOICES; c++) s->game[s->own_n].own[c] = PLAY_AS_ALL;
    return (int)s->own_n++;
}
/* What is in force for a game (name 0: for all games) */
static unsigned play_value(const struct play_settings *s, const char *name, int c)
{
    if (name)
        for (unsigned i = 0; i < s->own_n; i++)
            if (p_same(s->game[i].name, name) && s->game[i].own[c] != PLAY_AS_ALL) return s->game[i].own[c];
    return s->all[c];
}

/* The settings file: "key=value" lines; "[game]" begins the lines of one game. Unknown lines are skipped. */
static void play_parse(struct play_settings *s, const char *text, unsigned size)
{
    int own = -1;
    play_defaults(s);
    for (unsigned at = 0; at < size;) {
        char line[PLAY_PATH + 16];
        unsigned n = 0, eq = 0;
        while (at < size && text[at] != '\n') { if (n < sizeof line - 1 && text[at] != '\r') line[n++] = text[at]; at++; }
        at++;
        line[n] = 0;
        if (line[0] == '[' && n > 2 && line[n - 1] == ']') { line[n - 1] = 0; own = play_own(s, line + 1, 1); if (own < 0) own = -2; continue; }
        while (line[eq] && line[eq] != '=') eq++;
        if (!line[eq] || own == -2) continue;
        line[eq] = 0;
        if (own < 0 && p_same(line, "games") && s->games_n < PLAY_DRAWERS && line[eq + 1])
            p_add(s->games[s->games_n], s->games[s->games_n] + PLAY_PATH, line + eq + 1), s->games_n++;
        else if (own < 0 && p_same(line, "emulator") && line[eq + 1]) p_add(s->emulator, s->emulator + PLAY_PATH, line + eq + 1);
        else if (own < 0 && p_same(line, "saves") && line[eq + 1]) p_add(s->saves, s->saves + PLAY_PATH, line + eq + 1);
        else if (own < 0 && eq >= 4 && line[0]=='k' && line[1]=='i' && line[2]=='c' && line[3]=='k') {
            for (int i = 0; i < KICK_COUNT; i++)
                if (p_same(line, kicks[i].name) && p_len(line + eq + 1) < PLAY_PATH)
                    p_add(s->rom[i], s->rom[i] + PLAY_PATH, line + eq + 1);
        }
        else for (int c = 0; c < P_CHOICES; c++)
            if (p_same(line, play_choices[c].key))
                for (unsigned v = 0; v < play_values(c); v++)
                    if (p_same(line + eq + 1, play_choices[c].name[v])) { if (own >= 0) s->game[own].own[c] = (uint8_t)v; else s->all[c] = (uint8_t)v; }
    }
}
/* The file's text into out; its length, or 0 when it does not fit */
static unsigned play_write(const struct play_settings *s, char *out, unsigned capacity)
{
    char *p = out;
    const char *end = out + capacity;
    for (unsigned i = 0; i < s->games_n; i++) { p = p_add(p, end, "games="); p = p_add(p, end, s->games[i]); p = p_add(p, end, "\n"); }
    for (int i = 0; i < KICK_COUNT; i++) if (s->rom[i][0]) {
        p = p_add(p, end, kicks[i].name); p = p_add(p, end, "=");
        p = p_add(p, end, s->rom[i]); p = p_add(p, end, "\n");
    }
    p = p_add(p, end, "emulator="); p = p_add(p, end, s->emulator); p = p_add(p, end, "\n");
    p = p_add(p, end, "saves="); p = p_add(p, end, s->saves); p = p_add(p, end, "\n");
    for (int g = -1; g < (int)s->own_n; g++) {
        if (g >= 0) { p = p_add(p, end, "["); p = p_add(p, end, s->game[g].name); p = p_add(p, end, "]\n"); }
        for (int c = 0; c < P_CHOICES; c++) {
            const unsigned v = g < 0 ? s->all[c] : s->game[g].own[c];
            if (v >= play_values(c)) continue;
            p = p_add(p, end, play_choices[c].key); p = p_add(p, end, "="); p = p_add(p, end, play_choices[c].name[v]); p = p_add(p, end, "\n");
        }
    }
    return p < end - 1 ? (unsigned)(p - out) : 0;
}

/* The emulator's argument line for a game: content is its path in the archive ("games/..."), name the game's name
   in the settings. Returns the length or 0 when it does not fit (the emulator reads 2047 bytes, 63 words). */
static unsigned play_arguments(const struct play_settings *s, const char *name, const char *content, unsigned frames,
                               char *out, unsigned capacity)
{
    char *p = out, digits[11];
    const char *end = out + capacity;
    unsigned n = 0;
    do digits[n++] = '0' + frames % 10; while (frames /= 10);
    p = p_add(p, end, "x "); p = p_add(p, end, content); p = p_add(p, end, " -n ");
    while (n && p < end - 1) *p++ = digits[--n];
    p = p_add(p, end, " -s psys");
    for (int c = 0; c < P_CHOICES; c++) {
        const struct play_choice *k = &play_choices[c];
        const char *v = k->value[play_value(s, name, c)];
        if (!*v) continue;
        if (k->how == 2) { p = p_add(p, end, c == P_PORT1 ? " -j 1:" : " -j 0:"); p = p_add(p, end, v); continue; }
        p = p_add(p, end, " -o "); p = p_add(p, end, k->option); p = p_add(p, end, "="); p = p_add(p, end, v);
        if (k->how == 1) { p = p_add(p, end, " -o "); p = p_add(p, end, k->option2); p = p_add(p, end, "="); p = p_add(p, end, v); }
    }
    return p < end - 1 && capacity <= 2048 ? (unsigned)(p - out) : 0;
}

/* ---- files: AmigaOS in the program, the C library in the tests */

struct play_io {
    void *(*open_dir)(const char *path);                                    /* 0: there is none */
    int (*next)(void *dir, char name[PLAY_PATH], int *directory, uint32_t *size);  /* 1 an entry, 0 the end */
    void (*close_dir)(void *dir);
    int (*read)(const char *path, uint8_t *to, uint32_t size);              /* 1: all size bytes are there */
    int (*make_dir)(const char *path);                                      /* 1: it is there now */
    int (*write)(const char *path, const uint8_t *from, uint32_t size);     /* 1: the whole file is there; an older one
                                                                               stays until the new one is complete */
};
/* "drawer" + "name" as AmigaOS joins them (the same works for the paths of the tests); 0: too long */
static int play_join(char out[PLAY_PATH], const char *drawer, const char *name)
{
    const unsigned n = p_len(drawer);
    char *p = p_add(out, out + PLAY_PATH, drawer);
    if (n && drawer[n - 1] != ':' && drawer[n - 1] != '/') p = p_add(p, out + PLAY_PATH, "/");
    p = p_add(p, out + PLAY_PATH, name);
    return p < out + PLAY_PATH - 1;
}
/* error 4: a file could not be read or a path is too long (which: failed); 5: the folders go too deep */
struct play_pack { struct tar tar; const struct play_io *io; char failed[PLAY_PATH]; };

static void play_file(struct play_pack *k, const char *path, const char *as, uint32_t size)
{
    uint8_t *to = tar_entry(&k->tar, as, size, '0', 0, 0);
    if (!to && !k->failed[0]) p_add(k->failed, k->failed + PLAY_PATH, path);
    if (to && size && !k->io->read(path, to, size)) { k->tar.error = 4; p_add(k->failed, k->failed + PLAY_PATH, path); }
}
/* What is in the drawer from, as "as/...". emulator: this is the emulator's drawer, whose "puae" is the archive's
   init and whose WHDSaves, if it has one, is not this game's. */
static void play_tree(struct play_pack *k, const char *from, const char *as, const struct play_settings *emulator, int depth)
{
    char name[PLAY_PATH], path[PLAY_PATH], inner[PLAY_NAME + PLAY_PATH];
    int directory;
    uint32_t size;
    void *dir = k->io->open_dir(from);
    if (!dir) return;
    while (!k->tar.error && k->io->next(dir, name, &directory, &size)) {
        if (emulator) {
            int skip = 0;
            for (int i = 0; i < KICK_COUNT; i++)
                if (emulator->rom[i][0] && p_len(name) == p_len(kicks[i].name) && p_ends(name, kicks[i].name)) skip = 1;
            if (skip) continue;
        }
        if (emulator && (p_same(name, "puae") || p_same(name, "WHDSaves"))) continue;
        p_add(p_add(p_add(inner, inner + sizeof inner, as), inner + sizeof inner, *as ? "/" : ""), inner + sizeof inner, name);
        if (!play_join(path, from, name)) { k->tar.error = 4; p_add(k->failed, k->failed + PLAY_PATH, name); break; }
        if (!directory) play_file(k, path, inner, size);
        else if (depth >= 8) k->tar.error = 5;
        else if (tar_entry(&k->tar, inner, 0, '5', 0, 0)) play_tree(k, path, inner, 0, depth + 1);
        else if (!k->failed[0]) p_add(k->failed, k->failed + PLAY_PATH, path);
    }
    k->io->close_dir(dir);
}
/* A game's name in the settings and its drawer of saves: the file's name as the archive has it, without ".lha" */
static void play_key(char out[PLAY_NAME - 8], const char *file)
{
    play_safe(out, file);
    if (p_ends(out, ".lha")) out[p_len(out) - 4] = 0;
}
/* The whole archive for a game into k->tar (at, capacity set by the caller): the emulator drawer's "puae" as init,
   its other files as psys and the game (a file, or a drawer when directory). file: the game's name in its drawer;
   frames: 0 for a game being played, else the run ends after that many pictures (tests).
   Returns the archive's size, or 0: k->tar.error says why (6: no "puae" in the emulator drawer). */
static uint32_t play_build(struct play_pack *k, const struct play_settings *s, const char *game, const char *file,
                           int directory, uint32_t game_size, unsigned frames)
{
    char name[PLAY_PATH], path[PLAY_PATH], safe[PLAY_NAME - 8], key[PLAY_NAME - 8], content[PLAY_NAME], arguments[2048];
    int is_directory, found = 0;
    uint32_t size;
    void *dir = k->io->open_dir(s->emulator);
    k->tar.size = k->tar.entries = 0; k->tar.error = 0; k->failed[0] = 0;
    while (dir && !found && k->io->next(dir, name, &is_directory, &size))
        if (!is_directory && p_same(name, "puae") && play_join(path, s->emulator, name)) { play_file(k, path, "init", size); found = 1; }
    if (dir) k->io->close_dir(dir);
    if (!found) { k->tar.error = 6; return 0; }
    play_safe(safe, file); play_key(key, file);
    p_add(p_add(content, content + PLAY_NAME, "games/"), content + PLAY_NAME, safe);
    if (!play_arguments(s, key, content, frames, arguments, sizeof arguments)) { k->tar.error = 1; return 0; }
    tar_start(&k->tar, arguments);
    tar_entry(&k->tar, "psys", 0, '5', 0, 0);
    play_tree(k, s->emulator, "psys", s, 0);
    for (int i = 0; i < KICK_COUNT && !k->tar.error; i++) if (s->rom[i][0]) {
        play_join(path, "psys", kicks[i].name);
        uint8_t *rom = tar_entry(&k->tar, path, kicks[i].size, '0', 0, 0);
        if (!rom || !k->io->read(s->rom[i], rom, kicks[i].size) || !kick_matches(i, rom, kicks[i].size)) {
            if (rom) k->tar.error = 4;
            p_add(k->failed, k->failed + PLAY_PATH, s->rom[i]);
            return 0;
        }
    }
    tar_entry(&k->tar, "games", 0, '5', 0, 0);
    if (!directory) play_file(k, game, content, game_size);
    else if (tar_entry(&k->tar, content, 0, '5', 0, 0)) play_tree(k, game, content, 0, 0);
    tar_entry(&k->tar, "psys/WHDSaves", 0, '5', 0, 0);     /* the emulator's saves directory: filled by the host */
    return tar_end(&k->tar);
}
/* The game's saved files as the archive the host takes in before a run (names as they are in the drawer, a
   drawer's entry before what is in it). Returns its size; 0: nothing saved yet, or k->tar.error says what is wrong. */
static uint32_t play_saves(struct play_pack *k, const struct play_settings *s, const char *file)
{
    char key[PLAY_NAME - 8], path[PLAY_PATH];
    k->tar.size = k->tar.entries = 0; k->tar.error = 0; k->failed[0] = 0;
    play_key(key, file);
    if (!play_join(path, s->saves, key)) return 0;
    play_tree(k, path, "", 0, 0);
    return k->tar.entries ? tar_end(&k->tar) : 0;
}

/* The saves a run left (an archive as user_saves.h describes it) into the drawer to. Checked as a whole first:
   one wrong entry and nothing is written. Returns the files written, or -1 (not right, or a file not written:
   the files already written are whole, the others are as they were). */
static int play_unpack(const struct play_io *io, const uint8_t *a, uint32_t size, const char *to)
{
    struct tar_item it;
    char path[PLAY_PATH];
    int r, files = 0;
    uint32_t at = 0;
    while ((r = tar_next(a, size, &at, &it)) > 0) if (!play_join(path, to, it.name)) return -1;
    if (r < 0 || !io->make_dir(to)) return -1;
    at = 0;
    while (tar_next(a, size, &at, &it) > 0) {
        play_join(path, to, it.name);
        if (it.directory ? !io->make_dir(path) : !io->write(path, it.data, it.size)) return -1;
        files += !it.directory;
    }
    return files;
}

/* What a game's name says about the chips it needs: 0 OCS/ECS, 1 AGA, 2 CD32 */
static int play_chips(const char *name) { return p_contains(name, "CD32") ? 2 : p_contains(name, "AGA") ? 1 : 0; }

#endif
