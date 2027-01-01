/* SPDX-License-Identifier: MPL-2.0 */
/*
    AmiPiPlay for AmigaOS 4: chooses a WHDLoad game (an LHA archive or an installed drawer), packs it with the Amiga
    emulator and its files into the archive the firmware's ARM user host runs, hands it over through the monitor
    port (the platform's W4 registers: harness/whdload/w4/abi.h and client.h) and stores the saved games that come
    back in a drawer of their own for every game. The emulator is a separate program (GPL) in its own drawer; this
    program only reads it as a file. Pages: Games, Settings, Controllers, Saves, Kickstarts. The look follows PiMon.
    What does not need AmigaOS is in play.h and tested on the build machine (test.c).
*/
#include <stdint.h>
#include "play.h"
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <exec/execbase.h>
#include <exec/exectags.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <graphics/view.h>
#include <graphics/gfx.h>
#include <libraries/asl.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <interfaces/intuition.h>
#include <interfaces/graphics.h>
#include <interfaces/asl.h>
#include <interfaces/application.h>
#include <interfaces/diskfont.h>

const char version[] = "$VER: AmiPiPlay 0.5 (01.01.2027)";

static volatile uint32_t *const port = (volatile uint32_t *)0x00f70400;
static unsigned getreg(unsigned i) { return port[i]; }
static void putreg(unsigned i, unsigned v) { port[i] = v; __asm__ volatile("eieio" ::: "memory"); }
#include "client.h"                 /* the platform's: submit(), collect(), command() */

#include "session_ui.h"

/* The compiler copies and clears structures with these; there is no C library here */
void *memcpy(void *d, const void *s, __SIZE_TYPE__ n) { uint8_t *x = d; const uint8_t *y = s; while (n--) *x++ = *y++; return d; }
void *memset(void *d, int c, __SIZE_TYPE__ n) { uint8_t *x = d; while (n--) *x++ = (uint8_t)c; return d; }

static struct ExecIFace *IE;
static struct DOSIFace *ID;
static struct IntuitionIFace *II;
static struct GraphicsIFace *IG;
static struct AslIFace *IA;

static char *number(char *p, const char *end, uint32_t n)
{
    char d[11];
    unsigned count = 0;
    do { d[count++] = '0' + n % 10; n /= 10; } while (n);
    while (count && p < end - 1) *p++ = d[--count];
    *p = 0;
    return p;
}

/* ---- files through DOS (play.h's play_io) */

static void *dos_open(const char *path)
{
    struct TagItem tags[] = { { EX_StringNameInput, (uint32_t)path }, { EX_DataFields, EXF_NAME | EXF_TYPE | EXF_SIZE }, { TAG_DONE, 0 } };
    return ID->ObtainDirContext(ID, tags);
}
static int dos_next(void *dir, char name[PLAY_PATH], int *directory, uint32_t *size)
{
    struct ExamineData *e;
    while ((e = ID->ExamineDir(ID, dir))) {
        if ((!EXD_IS_FILE(e) && !EXD_IS_DIRECTORY(e)) || p_len(e->Name) >= PLAY_PATH) continue;    /* no links */
        if (EXD_IS_FILE(e) && e->FileSize > 0x7fffffff) continue;
        p_add(name, name + PLAY_PATH, e->Name);
        *directory = EXD_IS_DIRECTORY(e) != 0; *size = *directory ? 0 : (uint32_t)e->FileSize;
        return 1;
    }
    return 0;
}
static void dos_close(void *dir) { ID->ReleaseDirContext(ID, dir); }
static int dos_read(const char *path, uint8_t *to, uint32_t size)
{
    BPTR f = ID->Open(ID, path, MODE_OLDFILE);
    int ok;
    if (!f) return 0;
    ok = ID->Read(ID, f, to, size) == (int32_t)size;
    ID->Close(ID, f);
    return ok;
}
static int dos_make_dir(const char *path)
{
    BPTR l = ID->Lock(ID, path, SHARED_LOCK);
    if (!l) l = ID->CreateDir(ID, path);
    if (l) ID->UnLock(ID, l);
    return l != 0;
}
static int dos_write(const char *path, const uint8_t *from, uint32_t size)
{
    char fresh[PLAY_PATH + 8];
    BPTR f;
    int ok;
    p_add(p_add(fresh, fresh + sizeof fresh, path), fresh + sizeof fresh, ".new");
    if (!(f = ID->Open(ID, fresh, MODE_NEWFILE))) return 0;
    ok = ID->Write(ID, f, (APTR)from, size) == (int32_t)size;
    if (!ID->Close(ID, f)) ok = 0;
    if (!ok) { ID->Delete(ID, fresh); return 0; }
    ID->Delete(ID, path);           /* AmigaDOS does not rename over a file; the new one is whole by now */
    return ID->Rename(ID, fresh, path) != 0;
}
static const struct play_io dos_io = { dos_open, dos_next, dos_close, dos_read, dos_make_dir, dos_write };

/* Files and bytes below a drawer */
static void count_tree(const char *path, uint32_t *files, uint32_t *bytes, int depth)
{
    char name[PLAY_PATH], full[PLAY_PATH];
    int directory;
    uint32_t size;
    void *d = dos_open(path);
    if (!d) return;
    while (dos_next(d, name, &directory, &size)) {
        if (!directory) { ++*files; *bytes += size; }
        else if (depth < 8 && play_join(full, path, name)) count_tree(full, files, bytes, depth + 1);
    }
    dos_close(d);
}
/* A drawer with all that is in it; 1: gone */
static int delete_tree(const char *path, int depth)
{
    char name[PLAY_PATH], full[PLAY_PATH];
    int directory, ok = 1;
    uint32_t size;
    void *d = dos_open(path);
    if (!d) return 0;
    while (dos_next(d, name, &directory, &size)) {
        if (!play_join(full, path, name) || (directory && depth >= 8)) { ok = 0; continue; }
        if (directory ? !delete_tree(full, depth + 1) : !ID->Delete(ID, full)) ok = 0;
    }
    dos_close(d);
    return ok && ID->Delete(ID, path);
}

/* ---- what the program knows */

#define MAX_GAMES 8192
#define CONFIG "PROGDIR:AmiPiPlay.cfg"
#define NOTE   "T:AmiPiPlay.run"     /* the session and the game of a run, for a launcher started again meanwhile */

static struct play_settings S;
static struct game { char path[PLAY_PATH], file[108]; uint32_t size; uint8_t directory, chips; } games[MAX_GAMES];
static int games_n, order[MAX_GAMES], view[MAX_GAMES], view_n, selected = -1, top, rows_visible = 1;
static struct { char name[PLAY_NAME]; uint32_t files, bytes; } saved[256];
static int saved_n, saved_sel = -1;
static int page, filter, searching, scope;          /* scope 1: the settings shown are the selected game's own */
static char search[32];
static int host_ok, emu_ok, emu_roms, run_state;     /* run_state 1: the emulator runs, 2: its saves wait to be stored */
static uint32_t session, sel_files, sel_bytes;
static char running[PLAY_NAME - 8], message[200];
static int message_kind;                             /* 0 plain, 1 good, 2 bad */
static struct play_pack pack;
static char config_text[32768];

static void say(int kind, const char *a, const char *b, const char *c)
{
    char *p = p_add(message, message + sizeof message, a);
    if (b) p = p_add(p, message + sizeof message, b);
    if (c) p_add(p, message + sizeof message, c);
    message_kind = kind;
}

static void save_settings(void)
{
    const unsigned n = play_write(&S, config_text, sizeof config_text);
    if (!n || !dos_write(CONFIG, (const uint8_t *)config_text, n)) say(2, "The settings could not be written to ", CONFIG, 0);
}
static void load_settings(void)
{
    BPTR f = ID->Open(ID, CONFIG, MODE_OLDFILE);
    int32_t n = f ? ID->Read(ID, f, config_text, sizeof config_text) : 0;
    if (f) ID->Close(ID, f);
    play_parse(&S, config_text, n > 0 ? (unsigned)n : 0);
}
static char rom_path[KICK_COUNT][PLAY_PATH];
static int rom_ok[KICK_COUNT];
static int valid_rom(const char *path, int slot)
{
    uint8_t h[16];
    BPTR f = ID->Open(ID, path, MODE_OLDFILE);
    if (!f) return 0;
    int ok = ID->GetFileSize(ID, f) == kicks[slot].size &&
             ID->Read(ID, f, h, sizeof h) == sizeof h && kick_matches(slot, h, kicks[slot].size);
    ID->Close(ID, f);
    return ok;
}
static void look_at_emulator(void)
{
    char path[PLAY_PATH];
    uint8_t first;
    emu_ok = play_join(path, S.emulator, "puae") && dos_read(path, &first, 1);
    emu_roms = 0;
    for (int i = 0; i < KICK_COUNT; i++) {
        if (S.rom[i][0]) p_add(rom_path[i], rom_path[i] + PLAY_PATH, S.rom[i]);
        else if (!play_join(rom_path[i], S.emulator, kicks[i].name)) rom_path[i][0] = 0;
        rom_ok[i] = rom_path[i][0] && valid_rom(rom_path[i], i);
        emu_roms += rom_ok[i];
    }
}

static int has_slave(const char *path)
{
    char name[PLAY_PATH];
    int directory, found = 0;
    uint32_t size;
    void *d = dos_open(path);
    if (!d) return 0;
    while (!found && dos_next(d, name, &directory, &size)) found = !directory && p_ends(name, ".slave");
    dos_close(d);
    return found;
}
/* Games of a drawer: LHA archives, drawers with a WHDLoad slave, and the same one or two drawers deeper */
static void scan_drawer(const char *path, int depth)
{
    char name[PLAY_PATH], full[PLAY_PATH];
    int directory;
    uint32_t size;
    void *d = dos_open(path);
    if (!d) return;
    while (games_n < MAX_GAMES && dos_next(d, name, &directory, &size)) {
        struct game *g = &games[games_n];
        if (!play_join(full, path, name) || p_len(name) >= sizeof g->file) continue;
        if (directory && !has_slave(full)) { if (depth < 2) scan_drawer(full, depth + 1); continue; }
        if (!directory && !p_ends(name, ".lha")) continue;
        p_add(g->path, g->path + PLAY_PATH, full); p_add(g->file, g->file + sizeof g->file, name);
        g->size = size; g->directory = (uint8_t)directory; g->chips = (uint8_t)play_chips(name);
        games_n++;
    }
    dos_close(d);
}
static int before(int a, int b)
{
    const char *x = games[a].file, *y = games[b].file;
    while (*x && p_lower(*x) == p_lower(*y)) { x++; y++; }
    return p_lower(*x) < p_lower(*y);
}
static void make_view(void)
{
    view_n = 0;
    for (int i = 0; i < games_n; i++) {
        const struct game *g = &games[order[i]];
        if (filter && g->chips != filter - 1) continue;
        if (search[0] && !p_contains(g->file, search)) continue;
        view[view_n++] = order[i];
    }
    if (top > view_n - rows_visible) top = view_n - rows_visible;
    if (top < 0) top = 0;
}
static void scan(void)
{
    games_n = 0; selected = -1; top = 0;
    for (unsigned i = 0; i < S.games_n; i++) scan_drawer(S.games[i], 0);
    for (int i = 0; i < games_n; i++) order[i] = i;
    for (int gap = games_n / 2; gap > 0; gap /= 2)          /* Shell sort by name */
        for (int i = gap; i < games_n; i++) {
            const int t = order[i];
            int j = i;
            for (; j >= gap && before(t, order[j - gap]); j -= gap) order[j] = order[j - gap];
            order[j] = t;
        }
    make_view();
}
static void scan_saves(void)
{
    char name[PLAY_PATH], full[PLAY_PATH];
    int directory;
    uint32_t size;
    void *d = dos_open(S.saves);
    saved_n = 0; saved_sel = -1;
    if (!d) return;
    while (saved_n < 256 && dos_next(d, name, &directory, &size)) {
        if (!directory || p_len(name) >= PLAY_NAME || !play_join(full, S.saves, name)) continue;
        p_add(saved[saved_n].name, saved[saved_n].name + PLAY_NAME, name);
        saved[saved_n].files = saved[saved_n].bytes = 0;
        count_tree(full, &saved[saved_n].files, &saved[saved_n].bytes, 0);
        saved_n++;
    }
    dos_close(d);
}
static void select_game(int g)
{
    char key[PLAY_NAME - 8], path[PLAY_PATH];
    selected = g; sel_files = sel_bytes = 0;
    if (g < 0) { scope = 0; return; }
    play_key(key, games[g].file);
    if (play_join(path, S.saves, key)) count_tree(path, &sel_files, &sel_bytes, 0);
}

/* ---- the emulator's run */

static void note(int write)
{
    char text[PLAY_NAME + 12], *p = text;
    if (!write) { ID->Delete(ID, NOTE); return; }
    for (int i = 28; i >= 0; i -= 4) *p++ = "0123456789abcdef"[(session >> i) & 15];
    *p++ = ' ';
    p = p_add(p, text + sizeof text, running);
    dos_write(NOTE, (const uint8_t *)text, (uint32_t)(p - text));
}
/* A run that began before this window was opened: its game from the note, if the note is of that session */
static void take_over(void)
{
    char text[PLAY_NAME + 12];
    BPTR f = ID->Open(ID, NOTE, MODE_OLDFILE);
    int32_t n = f ? ID->Read(ID, f, text, sizeof text - 1) : 0;
    uint32_t id = 0;
    if (f) ID->Close(ID, f);
    session = getreg(W4_SESSION);
    for (int i = 0; i < 8 && i < n; i++) id = id * 16 + (text[i] <= '9' ? text[i] - '0' : text[i] - 'a' + 10);
    if (n > 9 && id == session) { text[n] = 0; p_add(running, running + sizeof running, text + 9); }
    else p_add(running, running + sizeof running, "Recovered");
    run_state = 1;
    say(0, "The emulator is running: ", running, 0);
}
static void finish(void)
{
    if ((getreg(W4_PHASE) & 255) != W4_DRAIN || getreg(W4_SESSION) != session) {
        run_state = 0;
        say(2, "This session is no longer available.", 0, 0);
        return;
    }
    const unsigned gen = getreg(W4_GEN), status = getreg(W4_STATUS), error = (getreg(W4_PHASE) >> 16) & 255;
    const int code = (int)getreg(W4_CODE);
    char count[12], to[PLAY_PATH];
    int stored = 0;
    if (gen) {
        const unsigned n = getreg(W4_SIZE_REG);
        uint8_t *p = n && n <= (USER_SAVES_MB << 20) ? IE->AllocVecTagList(IE, n, 0) : 0;
        if (!p || collect(session, p, n) != (int)n || !dos_make_dir(S.saves) || !play_join(to, S.saves, running) ||
            (stored = play_unpack(&dos_io, p, n, to)) < 0) {
            if (p) IE->FreeVec(IE, p);
            run_state = 2;
            say(2, "The saved games could not be stored in ", S.saves, ". Make room there, then press Store saves.");
            return;
        }
        IE->FreeVec(IE, p);
        putreg(W4_GEN, gen);            /* this generation is on the disk */
    }
    if (command(W4_RELEASE)) { run_state = 2; say(2, "The firmware did not end the session. Press Store saves to try again.", 0, 0); return; }
    run_state = 0; note(0);
    number(count, count + sizeof count, (uint32_t)stored);
    if ((status >> 16) == W4_OOM) say(2, running, ": the game needed more memory than the emulator has.", 0);
    else if (code && code != -2) say(2, running, ": the emulator ended with an error.", 0);
    else if (error) say(2, running, ": the emulator reported a problem with the saved games.", 0);
    else if (gen) say(1, running, code ? " was stopped. Saved files stored: " : " ended. Saved files stored: ", count);
    else say(1, running, code ? " was stopped. Nothing new to save." : " ended. Nothing new to save.", 0);
    if (selected >= 0) select_game(selected);
    scan_saves();
}
static char requested[PLAY_NAME];
static int smoke, count_only;
static unsigned calendar(void)
{
    struct DateStamp ds;
    ID->DateStamp(ID,&ds);
    if(ds.ds_Days<0 || ds.ds_Days>46000)return 0;
    return (ds.ds_Days+2922u)*86400u+ds.ds_Minute*60u+ds.ds_Tick/50u;
}
/* A GL blanker is a legitimate Mesa client. Ask OS4 to release it,
 * never reset the GL server or reclaim another application's DMA. */
static struct Library *app_lib;
static struct ApplicationIFace *app;
static uint32_t app_id;
static void allow_blanking(void)
{
    if (app_id) app->UnregisterApplicationA(app, app_id, 0);
    if (app) IE->DropInterface(IE, (struct Interface *)app);
    if (app_lib) IE->CloseLibrary(IE, app_lib);
    app_id = 0; app = 0; app_lib = 0;
}
static void inhibit_blanking(void)
{
    struct TagItem tags[] = {
        { REGAPP_NoIcon, TRUE }, { REGAPP_AllowsBlanker, FALSE },
        { REGAPP_NeedsGameMode, TRUE }, { TAG_DONE, 0 }
    };
    if (app_lib) return;
    app_lib = IE->OpenLibrary(IE, "application.library", 0);
    if (!app_lib) return;
    app = (void *)IE->GetInterface(IE, app_lib, "application", 2, 0);
    if (!app) return;
    app_id = app->RegisterApplicationA(app, "AmiPiPlay", tags);
    if (app_id) app->SendApplicationMsg(app, app_id, 0, 0, APPLIBMT_BlankerUnBlank);
}
static void start(void)
{
    static const char *const why[] = { "", "a file name is too long for the emulator: ", "the game and the emulator are larger than 42 MiB",
        "there are too many files", "this file could not be read: ", "the drawers go too deep", "there is no file \"puae\" in the emulator drawer" };
    const struct game *g = &games[selected];
    uint32_t size, prior_size;
    uint8_t *prior = 0, *archive = 0;
    for (int i = 0; i < KICK_COUNT; i++) if (S.rom[i][0] && !valid_rom(S.rom[i], i)) {
        say(2, "Check the selected ROM in Kickstarts for ", kicks[i].label, 0);
        return;
    }
    inhibit_blanking();
    for (unsigned i = 0; i < 50 && play_mesa_busy(getreg(62)); i++) ID->Delay(ID, 2);
    if (play_mesa_busy(getreg(62))) {
        say(2, "Mesa is in use. Close the 3D application and retry.", 0, 0);
        goto out;
    }
    archive = IE->AllocVecTagList(IE, W4_LIMIT, 0);
    pack.io = &dos_io;
    if (!archive) { say(2, "Not enough memory to prepare the game (42 MiB are needed).", 0, 0); goto out; }
    /* Stage saves in the unused game buffer. Keep only the bytes we will submit. */
    pack.tar.at = archive; pack.tar.capacity = USER_SAVES_MB << 20;
    prior_size = play_saves(&pack, &S, g->file);
    if (pack.tar.error) { say(2, "The game was not started, its saved games are not right: ", pack.tar.error == 2 ? "more than 8 MiB" : pack.failed, 0); goto out; }
    if (prior_size) {
        prior = IE->AllocVecTagList(IE, prior_size, 0);
        if (!prior) { say(2, "Not enough memory to keep the saved games.", 0, 0); goto out; }
        memcpy(prior, archive, prior_size);
    }
    pack.tar.capacity = W4_LIMIT;
    size = play_build(&pack, &S, g->path, g->file, g->directory, g->size, smoke ? 100 : 0);
    if (!size) say(2, "The game was not started: ", why[pack.tar.error < 7 ? pack.tar.error : 0], pack.failed);
    else if (!(session = submit_at(calendar(), archive, size, prior, prior_size)))
        say(2, "The firmware did not take the emulator: it is busy, or the data did not arrive whole.", 0, 0);
    else {
        play_key(running, g->file);
        run_state = 1; note(1);
        say(0, "Running: ", running, ". The game is on the Raspberry Pi's screen output.");
    }
out:
    if (!run_state) allow_blanking();
    if (archive) IE->FreeVec(IE, archive);
    if (prior) IE->FreeVec(IE, prior);
}

/* ---- drawing: everything goes to a bitmap off the screen, then to the window in one blit (as PiMon does) */

enum { C_FRAME, C_PANEL, C_BORDER, C_TEXT, C_MUTED, C_BLUE, C_BLUE2, C_BLUE3, C_TRACK, C_AMBER, C_RED, C_GREEN, C_SEL_BG,
       C_HEAD_BG, C_WHITE, C_OUTER, COLORS };
static const uint32_t palette[COLORS] = {
    0xeef2f7, 0xffffff, 0xd5dde8, 0x1d2733, 0x5b6b80, 0x3f6db3, 0x7d9fd6, 0xb6c8e8, 0xe3e9f1, 0x8a5a00, 0xb3261e, 0x1f6a30, 0xf2f6fc,
    0xf2f5f9, 0xffffff, 0xb8c4d3 };
static int32_t pens[COLORS];
static struct RastPort brp;
static struct BitMap *bm;
static struct TextFont *f_ui, *f_small, *f_big;
static int W, H, truecolor;

static void pen(int c)
{
    if (truecolor) {
        struct TagItem tags[] = { { RPTAG_APenColor, 0xff000000u | palette[c] }, { TAG_DONE, 0 } };
        IG->SetRPAttrsA(IG, &brp, tags);
    } else IG->SetAPen(IG, &brp, pens[c]);
}
static void box(int x, int y, int w, int h, int c) { if (w > 0 && h > 0) { pen(c); IG->RectFill(IG, &brp, x, y, x + w - 1, y + h - 1); } }
static void frame(int x, int y, int w, int h, int c, int ground)
{
    box(x, y, w, 1, c); box(x, y + h - 1, w, 1, c); box(x, y, 1, h, c); box(x + w - 1, y, 1, h, c);
    pen(ground);
    IG->WritePixel(IG, &brp, x, y); IG->WritePixel(IG, &brp, x + w - 1, y);
    IG->WritePixel(IG, &brp, x, y + h - 1); IG->WritePixel(IG, &brp, x + w - 1, y + h - 1);
}
static void card(int x, int y, int w, int h) { box(x, y, w, h, C_PANEL); frame(x, y, w, h, C_BORDER, C_PANEL); }
static int text_w(struct TextFont *f, const char *s) { IG->SetFont(IG, &brp, f); return IG->TextLength(IG, &brp, s, p_len(s)); }
/* s at x, its top at y, clipped to max_w (0: no limit); returns the x after it */
static int put(int x, int y, const char *s, struct TextFont *f, int c, int bold, int max_w)
{
    uint32_t n = p_len(s);
    IG->SetFont(IG, &brp, f);
    IG->SetSoftStyle(IG, &brp, bold ? FSF_BOLD : 0, FSF_BOLD);
    IG->SetDrMd(IG, &brp, JAM1);
    pen(c);
    if (max_w > 0) {
        struct TextExtent te;
        n = IG->TextFit(IG, &brp, s, n, &te, 0, 1, max_w, f->tf_YSize + 4);
    }
    IG->Move(IG, &brp, x, y + f->tf_Baseline);
    IG->Text(IG, &brp, s, n);
    IG->SetSoftStyle(IG, &brp, 0, FSF_BOLD);
    return brp.cp_x;
}

enum { H_TAB = 1, H_FILTER, H_ROW, H_SEARCH, H_TRACK, H_START, H_STOP, H_STORE, H_OWN, H_SCOPE, H_CHOICE, H_ADD, H_REMOVE,
       H_KICK, H_AUTO, H_EMULATOR, H_SAVES, H_RESCAN, H_SAVED, H_DELETE };
static struct { int x, y, w, h, id, arg; } hits[160];
static int hit_n, track_y, track_h;
static void hit(int x, int y, int w, int h, int id, int arg)
{
    if (hit_n < 160) { hits[hit_n].x = x; hits[hit_n].y = y; hits[hit_n].w = w; hits[hit_n].h = h; hits[hit_n].id = id; hits[hit_n].arg = arg; hit_n++; }
}
static void button(int x, int y, int w, int h, const char *label, int style, int id, int arg)
{
    /* style 0 plain, 1 filled blue, 2 red outline, 3 not to be pressed now */
    const int ground = style == 1 ? C_BLUE : C_PANEL, edge = style == 1 ? C_BLUE : style == 2 ? C_RED : C_OUTER;
    box(x, y, w, h, ground);
    frame(x, y, w, h, edge, C_PANEL);
    put(x + (w - text_w(f_ui, label)) / 2, y + (h - f_ui->tf_YSize) / 2, label, f_ui,
        style == 1 ? C_WHITE : style == 2 ? C_RED : style == 3 ? C_MUTED : C_TEXT, style != 3, 0);
    if (style != 3) hit(x, y, w, h, id, arg);
}
static int chip(int x, int y, const char *label, int on, int id, int arg)
{
    const int w = text_w(f_small, label) + 22, h = f_small->tf_YSize + 10;
    box(x, y, w, h, on ? C_BLUE : C_PANEL);
    frame(x, y, w, h, on ? C_BLUE : C_OUTER, C_PANEL);
    put(x + 11, y + 5, label, f_small, on ? C_WHITE : C_TEXT, on, 0);
    hit(x, y, w, h, id, arg);
    return x + w + 6;
}
static void scroller(int x, int y, int h, int first, int shown, int total)
{
    box(x, y, 8, h, C_TRACK);
    if (total > shown) {
        const int kh = h * shown / total < 24 ? 24 : h * shown / total;
        box(x + 1, y + (h - kh) * first / (total - shown), 6, kh, C_BLUE2);
    } else box(x + 1, y, 6, h, C_BLUE3);
    hit(x - 4, y, 16, h, H_TRACK, 0);
    track_y = y; track_h = h;
}
/* "label   value" on one line; returns the y of the next */
static int kv(int x, int y, int label_w, int w, const char *label, const char *value, int c)
{
    put(x, y, label, f_small, C_MUTED, 0, label_w - 8);
    put(x + label_w, y, value, f_ui, c, 0, w - label_w);
    return y + f_ui->tf_YSize + 8;
}
static char *size_text(char out[16], uint32_t bytes)
{
    char *p = number(out, out + 16, bytes >= (10u << 20) ? bytes >> 20 : bytes >= 10240 ? bytes >> 10 : bytes);
    p_add(p, out + 16, bytes >= (10u << 20) ? " MiB" : bytes >= 10240 ? " KiB" : " bytes");
    return out;
}

static int content_x, content_y, content_w, content_h;

static void draw_frame(void)
{
    static const char *const names[] = { "Games", "Settings", "Controllers", "Saves", "Kickstarts" };
    const int th = f_ui->tf_YSize + 16, bar = f_ui->tf_YSize + 14;
    int x = 14;
    box(0, 0, W, H, C_FRAME);
    box(0, 10 + th, W, 1, C_OUTER);
    for (int i = 0; i < 5; i++) {
        const int w = text_w(f_ui, names[i]) + 36;
        if (i == page) {
            box(x, 10, w, th + 1, C_PANEL);
            box(x, 10, w, 1, C_OUTER); box(x, 10, 1, th, C_OUTER); box(x + w - 1, 10, 1, th, C_OUTER);
        }
        put(x + 18, 10 + (th - f_ui->tf_YSize) / 2, names[i], f_ui, i == page ? C_TEXT : C_MUTED, i == page, 0);
        hit(x, 10, w, th, H_TAB, i);
        x += w + 4;
    }
    box(0, 10 + th + 1, W, H - 10 - th - 1, C_PANEL);
    /* the line at the bottom: what happened last, and whether the firmware can run the emulator */
    box(0, H - bar, W, bar, C_HEAD_BG); box(0, H - bar, W, 1, C_BORDER);
    {
        const char *state = !host_ok ? "This firmware cannot run the emulator" : run_state == 1 ? "Emulator running" :
                            run_state == 2 ? "Saves waiting" : !emu_ok ? "No emulator in its drawer" : "Ready";
        const int sw = text_w(f_small, state);
        put(W - 16 - sw, H - bar + (bar - f_small->tf_YSize) / 2, state, f_small,
            !host_ok || !emu_ok || run_state == 2 ? C_AMBER : run_state ? C_BLUE : C_GREEN, 1, 0);
        put(16, H - bar + (bar - f_small->tf_YSize) / 2, message, f_small, message_kind == 2 ? C_RED : message_kind ? C_GREEN : C_TEXT, 0, W - 48 - sw);
    }
    content_x = 16; content_y = 10 + th + 14; content_w = W - 32; content_h = H - bar - content_y - 12;
}

static void draw_games(void)
{
    static const char *const filters[4] = { "All", "OCS/ECS", "AGA", "CD32" }, *const chips[3] = { "OCS/ECS", "AGA", "CD32" };
    const int rh = f_ui->tf_YSize + 8, ch = f_small->tf_YSize + 10, list_w = content_w * 58 / 100;
    const int ly = content_y + ch + 12, lh = content_h - ch - 12, ix = content_x + list_w + 14, iw = content_w - list_w - 14;
    int x = content_x, y;
    /* the search field and the filters */
    box(x, content_y, 220, ch, C_PANEL); frame(x, content_y, 220, ch, searching ? C_BLUE : C_OUTER, C_PANEL);
    put(x + 8, content_y + 5, search[0] || searching ? search : "Search", f_small, search[0] || searching ? C_TEXT : C_MUTED, 0, 200);
    if (searching) box(x + 8 + text_w(f_small, search) + 1, content_y + 4, 1, ch - 8, C_TEXT);
    hit(x, content_y, 220, ch, H_SEARCH, 0);
    x += 232;
    for (int i = 0; i < 4; i++) x = chip(x, content_y, filters[i], filter == i, H_FILTER, i);
    {
        const int bw = text_w(f_small, "Read the drawers again") + 22;
        chip(content_x + content_w - bw, content_y, "Read the drawers again", 0, H_RESCAN, 0);
    }
    /* the list */
    card(content_x, ly, list_w, lh);
    rows_visible = (lh - 8) / rh;
    if (rows_visible < 1) rows_visible = 1;
    if (!view_n) {
        put(content_x + 16, ly + 16, !S.games_n ? "No drawer with games yet: add one on the Settings page." :
            games_n ? "No game fits the search." : "No WHDLoad games (LHA archives or installed drawers) in the drawers.", f_ui, C_MUTED, 0, list_w - 32);
    }
    for (int r = 0; r < rows_visible && top + r < view_n; r++) {
        const struct game *g = &games[view[top + r]];
        const int ry = ly + 4 + r * rh, on = view[top + r] == selected;
        char name[108];
        p_add(name, name + sizeof name, g->file);
        if (!g->directory && p_len(name) > 4) name[p_len(name) - 4] = 0;
        if (on) box(content_x + 1, ry, list_w - 14, rh, C_SEL_BG);
        put(content_x + 12, ry + 4, name, f_ui, C_TEXT, on, list_w - 170);
        put(content_x + list_w - 150, ry + 4 + (f_ui->tf_YSize - f_small->tf_YSize) / 2, chips[g->chips], f_small, C_MUTED, 0, 0);
        put(content_x + list_w - 76, ry + 4 + (f_ui->tf_YSize - f_small->tf_YSize) / 2, g->directory ? "Drawer" : "LHA", f_small, C_MUTED, 0, 0);
        hit(content_x, ry, list_w - 14, rh, H_ROW, top + r);
    }
    scroller(content_x + list_w - 11, ly + 3, lh - 6, top, rows_visible, view_n);
    /* the chosen game */
    card(ix, ly, iw, lh);
    if (selected < 0) { put(ix + 16, ly + 16, "Choose a game from the list.", f_ui, C_MUTED, 0, iw - 32); return; }
    {
        const struct game *g = &games[selected];
        const int bh = f_ui->tf_YSize + 14, lw = text_w(f_small, "Saved games") + 20;
        char key[PLAY_NAME - 8], text[40], *p;
        play_key(key, g->file);
        y = ly + 16;
        put(ix + 16, y, key, f_big, C_TEXT, 1, iw - 32);
        y += f_big->tf_YSize + 14;
        y = kv(ix + 16, y, lw, iw - 32, "Kind", g->directory ? "Installed WHDLoad drawer" : "WHDLoad archive (LHA)", C_TEXT);
        y = kv(ix + 16, y, lw, iw - 32, "Chips", g->chips == 2 ? "CD32 (by the name)" : g->chips ? "AGA (by the name)" : "OCS/ECS", C_TEXT);
        if (!g->directory) y = kv(ix + 16, y, lw, iw - 32, "Size", size_text(text, g->size), C_TEXT);
        p = number(text, text + sizeof text, sel_files); p = p_add(p, text + sizeof text, sel_files == 1 ? " file, " : " files, ");
        size_text(p, sel_bytes);
        y = kv(ix + 16, y, lw, iw - 32, "Saved games", sel_files ? text : "None yet", C_TEXT);
        y = kv(ix + 16, y, lw, iw - 32, "Settings", play_own(&S, key, 0) >= 0 ? "Its own" : "As all games", C_TEXT);
        y = kv(ix + 16, y, lw, iw - 32, "From", g->path, C_MUTED);
        y += 10;
        if (run_state == 1) button(ix + 16, y, iw - 32, bh, "Stop the emulator", 2, H_STOP, 0);
        else if (run_state == 2) button(ix + 16, y, iw - 32, bh, "Store saves", 1, H_STORE, 0);
        else button(ix + 16, y, iw - 32, bh, "Start", host_ok && emu_ok ? 1 : 3, H_START, 0);
        y += bh + 8;
        button(ix + 16, y, iw - 32, bh, "Settings for this game", 0, H_OWN, 0);
        y += bh + 12;
        if (!host_ok) put(ix + 16, y, "Needs AmiPi Direct firmware with the emulator host.", f_small, C_AMBER, 0, iw - 32);
        else if (!emu_ok) put(ix + 16, y, "Put the emulator (the file \"puae\") into its drawer: see Settings.", f_small, C_AMBER, 0, iw - 32);
    }
}

/* The choices of one page (0 the emulator's, 1 the controllers') from y on; returns the y after them */
static int draw_choices(int which, int y)
{
    const int ch = f_small->tf_YSize + 10, label_w = text_w(f_ui, "WHDLoad options window") + 24;
    char key[PLAY_NAME - 8] = "";
    int own = -1, x = content_x;
    if (selected >= 0) play_key(key, games[selected].file);
    if (scope && selected >= 0) own = play_own(&S, key, 0);
    x = chip(x, y, "All games", !scope, H_SCOPE, 0);
    if (selected >= 0) chip(x, y, key, scope, H_SCOPE, 1);
    else put(x + 6, y + 5, "Choose a game on the Games page to give it settings of its own.", f_small, C_MUTED, 0, content_w - x);
    y += ch + 14;
    for (int c = 0; c < P_CHOICES; c++) {
        const struct play_choice *k = &play_choices[c];
        const unsigned now = scope ? (own >= 0 ? S.game[own].own[c] : PLAY_AS_ALL) : S.all[c];
        if (k->page != which) continue;
        put(content_x, y + 5, k->label, f_ui, C_TEXT, 0, label_w - 8);
        x = content_x + label_w;
        if (scope) x = chip(x, y, "As all games", now == PLAY_AS_ALL, H_CHOICE, c * 16 + 15);
        for (unsigned v = 0; v < play_values(c); v++) x = chip(x, y, k->name[v], now == v, H_CHOICE, c * 16 + (int)v);
        y += ch + 10;
    }
    return y;
}
static void draw_settings(void)
{
    const int bh = f_small->tf_YSize + 10, lw = text_w(f_ui, "Emulator") + 28;
    int y = draw_choices(0, content_y) + 8, x;
    char text[60], *p;
    if (scope) return;
    box(content_x, y, content_w, 1, C_BORDER);
    y += 14;
    put(content_x, y, "Drawers", f_ui, C_TEXT, 1, 0);
    y += f_ui->tf_YSize + 10;
    for (unsigned i = 0; i < S.games_n; i++) {
        put(content_x, y + 5, "Games", f_small, C_MUTED, 0, 0);
        x = put(content_x + lw, y + 4, S.games[i], f_ui, C_TEXT, 0, content_w - lw - 120);
        chip(x + 12, y, "Remove", 0, H_REMOVE, (int)i);
        y += bh + 8;
    }
    if (S.games_n < PLAY_DRAWERS) { chip(content_x + lw, y, "Add a drawer with games...", 0, H_ADD, 0); y += bh + 8; }
    put(content_x, y + 5, "Emulator", f_small, C_MUTED, 0, 0);
    x = put(content_x + lw, y + 4, S.emulator, f_ui, C_TEXT, 0, content_w - lw - 120);
    chip(x + 12, y, "Change...", 0, H_EMULATOR, 0);
    y += bh + 4;
    p = p_add(text, text + sizeof text, emu_ok ? "Emulator found, Kickstart files: " : "No file \"puae\" there, Kickstart files: ");
    number(p, text + sizeof text, (uint32_t)emu_roms);
    put(content_x + lw, y, text, f_small, emu_ok && emu_roms ? C_GREEN : C_AMBER, 0, content_w - lw);
    y += f_small->tf_YSize + 12;
    put(content_x, y + 5, "Saves", f_small, C_MUTED, 0, 0);
    x = put(content_x + lw, y + 4, S.saves, f_ui, C_TEXT, 0, content_w - lw - 120);
    chip(x + 12, y, "Change...", 0, H_SAVES, 0);
}
static void draw_kicks(void)
{
    const int x = content_x, bh = f_ui->tf_YSize + 14;
    int y = content_y;
    put(x, y, "Kickstart ROMs", f_ui, C_TEXT, 1, content_w);
    y += bh;
    put(x, y, "Choose an uncompressed file. Auto uses the default name in the emulator drawer.", f_small, C_MUTED, 0, content_w);
    y += bh;
    for (int i = 0; i < KICK_COUNT; i++) {
        box(x, y, content_w, 1, C_BORDER);
        y += 12;
        put(x, y + 5, kicks[i].label, f_ui, C_TEXT, 1, 200);
        put(x + 210, y + 5, !rom_ok[i] ? "Missing or invalid" : S.rom[i][0] ? "Selected" : "Auto",
            f_small, rom_ok[i] ? C_GREEN : C_AMBER, 0, content_w - 450);
        button(x + content_w - 220, y, 128, bh, "Choose...", 0, H_KICK, i);
        button(x + content_w - 82, y, 82, bh, "Auto", S.rom[i][0] ? 0 : 3, H_AUTO, i);
        y += bh + 6;
        put(x, y, rom_path[i], f_small, C_TEXT, 0, content_w);
        y += bh;
    }
}
static void draw_controllers(void)
{
    static const char *const lines[] = {
        "Port 1 is the Amiga's joystick port, port 0 its mouse port.",
        "\"As connected\" takes what the firmware reports for the controller in the port.",
        "A CD32 pad has seven buttons: red, blue, green, yellow, play, reverse and forward.",
        "Which USB or Amiga controller feeds which port is the firmware's part." };
    int y = draw_choices(1, content_y) + 8;
    box(content_x, y, content_w, 1, C_BORDER);
    y += 14;
    for (unsigned i = 0; i < 4; i++) { put(content_x, y, lines[i], f_small, C_MUTED, 0, content_w); y += f_small->tf_YSize + 6; }
}
static void draw_saves(void)
{
    const int rh = f_ui->tf_YSize + 8, bh = f_ui->tf_YSize + 14, lh = content_h - bh - 12;
    card(content_x, content_y, content_w, lh);
    if (!saved_n) put(content_x + 16, content_y + 16, "No saved games yet. Each game gets a drawer of its own here after it was played.", f_ui, C_MUTED, 0, content_w - 32);
    for (int i = 0; i < saved_n && i < (lh - 8) / rh; i++) {
        const int ry = content_y + 4 + i * rh;
        char text[40], *p = number(text, text + sizeof text, saved[i].files);
        p = p_add(p, text + sizeof text, saved[i].files == 1 ? " file, " : " files, ");
        size_text(p, saved[i].bytes);
        if (i == saved_sel) box(content_x + 1, ry, content_w - 2, rh, C_SEL_BG);
        put(content_x + 12, ry + 4, saved[i].name, f_ui, C_TEXT, i == saved_sel, content_w - 240);
        put(content_x + content_w - 200, ry + 4, text, f_small, C_MUTED, 0, 190);
        hit(content_x, ry, content_w, rh, H_SAVED, i);
    }
    put(content_x, content_y + lh + 12 + (bh - f_small->tf_YSize) / 2, S.saves, f_small, C_MUTED, 0, content_w - 260);
    button(content_x + content_w - 240, content_y + lh + 12, 240, bh, "Delete these saved games...", saved_sel >= 0 && !run_state ? 2 : 3, H_DELETE, 0);
}

/* ---- the window */

static int confirm(struct Window *w, const char *msg, const char *buttons)
{
    struct EasyStruct es = { sizeof(struct EasyStruct), 0, (STRPTR)"AmiPiPlay", (STRPTR)msg, (STRPTR)buttons, 0, 0 };
    return II->EasyRequestArgs(II, w, &es, 0, 0);
}
/* A drawer chosen in the file requester into out; 1: chosen */
static int ask_path(struct Window *w, const char *title, const char *from, char out[PLAY_PATH], int drawer)
{
    struct TagItem tags[] = { { ASLFR_Window, (uint32_t)w }, { ASLFR_TitleText, (uint32_t)title }, { ASLFR_DrawersOnly, drawer },
                              { ASLFR_InitialDrawer, (uint32_t)from }, { TAG_DONE, 0 } };
    struct FileRequester *r = IA ? IA->AllocAslRequest(IA, ASL_FileRequest, tags) : 0;
    int ok = 0;
    if (!r) { say(2, "Could not open the file requester.", 0, 0); return 0; }
    if (IA->AslRequest(IA, r, 0) && r->fr_Drawer && r->fr_Drawer[0] && p_len(r->fr_Drawer) < PLAY_PATH) {
        if (drawer) { p_add(out, out + PLAY_PATH, r->fr_Drawer); ok = 1; }
        else if (r->fr_File && r->fr_File[0]) {
            ok = play_join(out, r->fr_Drawer, r->fr_File);
            if (!ok) say(2, "File path too long.", 0, 0);
        }
    }
    IA->FreeAslRequest(IA, r);
    return ok;
}
static void move_selection(int by)
{
    int at = -1;
    for (int i = 0; i < view_n; i++) if (view[i] == selected) at = i;
    at += by;
    if (at < 0) at = 0;
    if (at >= view_n) at = view_n - 1;
    if (at < 0) return;
    select_game(view[at]);
    if (at < top) top = at;
    if (at >= top + rows_visible) top = at - rows_visible + 1;
}
static int ask_drawer(struct Window *w, const char *title, const char *from, char out[PLAY_PATH])
{
    return ask_path(w, title, from, out, 1);
}
static void act(struct Window *win, int id, int arg, int my)
{
    char key[PLAY_NAME - 8] = "", path[PLAY_PATH];
    if (selected >= 0) play_key(key, games[selected].file);
    if (id != H_SEARCH) searching = 0;
    switch (id) {
    case H_KICK:
        if (!ask_path(win, kicks[arg].label, S.emulator, path, 0)) break;
        if (!valid_rom(path, arg)) { say(2, "Wrong size or ROM version. Expected ", kicks[arg].label, 0); break; }
        p_add(S.rom[arg], S.rom[arg] + PLAY_PATH, path);
        say(1, "Selected ", kicks[arg].label, 0);
        save_settings(); look_at_emulator(); break;
    case H_AUTO:
        S.rom[arg][0] = 0;
        say(0, "Using emulator drawer for ", kicks[arg].label, 0);
        save_settings(); look_at_emulator(); break;
    case H_TAB: page = arg; if (page == 4) look_at_emulator(); if (page == 3) scan_saves(); break;
    case H_FILTER: filter = arg; make_view(); break;
    case H_SEARCH: searching = 1; break;
    case H_ROW: select_game(view[arg]); break;
    case H_TRACK: if (view_n > rows_visible && track_h > 0) { top = (my - track_y) * (view_n - rows_visible) / track_h; make_view(); } break;
    case H_RESCAN: scan(); break;
    case H_START:
        say(0, "Preparing ", key, " and handing it to the firmware...");
        break;                          /* the caller shows this line first, then calls start() */
    case H_STOP: putreg(W4_SESSION, session); say(0, "Stopping the emulator...", 0, 0); break;
    case H_STORE: finish(); break;
    case H_OWN: page = 1; scope = 1; break;
    case H_SCOPE: scope = arg && selected >= 0; break;
    case H_CHOICE: {
        const int c = arg / 16, v = arg % 16;
        if (!scope) S.all[c] = (uint8_t)v;
        else {
            const int own = play_own(&S, key, 1);
            if (own < 0) { say(2, "No room for the settings of one more game.", 0, 0); break; }
            S.game[own].own[c] = v == 15 ? PLAY_AS_ALL : (uint8_t)v;
        }
        save_settings();
        break;
    }
    case H_ADD:
        if (ask_drawer(win, "A drawer with WHDLoad games", S.games_n ? S.games[S.games_n - 1] : "SYS:", path)) {
            p_add(S.games[S.games_n], S.games[S.games_n] + PLAY_PATH, path); S.games_n++;
            save_settings(); scan();
        }
        break;
    case H_REMOVE:
        for (unsigned i = (unsigned)arg; i + 1 < S.games_n; i++) memcpy(S.games[i], S.games[i + 1], PLAY_PATH);
        S.games_n--; save_settings(); scan();
        break;
    case H_EMULATOR:
        if (ask_drawer(win, "The drawer with the emulator and the Kickstart files", S.emulator, path)) {
            p_add(S.emulator, S.emulator + PLAY_PATH, path); save_settings(); look_at_emulator();
        }
        break;
    case H_SAVES:
        if (ask_drawer(win, "The drawer for saved games", S.saves, path)) {
            p_add(S.saves, S.saves + PLAY_PATH, path); save_settings(); scan_saves(); select_game(selected);
        }
        break;
    case H_SAVED: saved_sel = arg; break;
    case H_DELETE:
        if (play_join(path, S.saves, saved[saved_sel].name) &&
            confirm(win, "Delete the saved games of this game?\nThey cannot be brought back.", "Delete|Keep")) {
            if (!delete_tree(path, 0)) say(2, "Not everything could be deleted in ", path, 0);
            scan_saves(); select_game(selected);
        }
        break;
    }
}

static struct TextFont *open_font(struct DiskfontIFace *df, const char *name, int size, struct TextFont *fallback)
{
    struct TextAttr ta = { (STRPTR)name, (uint16_t)size, 0, 0 };
    struct TextFont *f = df ? df->OpenDiskFont(df, &ta) : 0;
    return f ? f : fallback;
}

static int window(void)
{
    struct Screen *scr = II->LockPubScreen(II, 0);
    struct Window *win = 0;
    struct Library *dfl;
    struct DiskfontIFace *df;
    int quit = 0, close_after = 0, settling = 0, dirty = 1, rc = 20;
    if (!scr) return 20;
    dfl = IE->OpenLibrary(IE, "diskfont.library", 50);
    df = dfl ? (struct DiskfontIFace *)IE->GetInterface(IE, dfl, "main", 1, 0) : 0;
    f_ui = IG->OpenFont(IG, scr->Font);
    if (!f_ui) goto out;
    f_small = open_font(df, (const char *)scr->Font->ta_Name, scr->Font->ta_YSize * 85 / 100, f_ui);
    f_big = open_font(df, (const char *)scr->Font->ta_Name, scr->Font->ta_YSize * 15 / 10, f_ui);
    W = 64 * f_ui->tf_YSize; if (W < 880) W = 880; if (W > scr->Width - 40) W = scr->Width - 40;
    H = 42 * f_ui->tf_YSize; if (H < 600) H = 600; if (H > scr->Height - scr->BarHeight - 60) H = scr->Height - scr->BarHeight - 60;
    {
        struct TagItem tags[] = {
            { WA_PubScreen, (uint32_t)scr }, { WA_Title, (uint32_t)"AmiPiPlay" },
            { WA_InnerWidth, W }, { WA_InnerHeight, H },
            { WA_Left, 60 }, { WA_Top, scr->BarHeight + 24 }, { WA_Activate, 1 },
            { WA_DragBar, 1 }, { WA_CloseGadget, 1 }, { WA_DepthGadget, 1 }, { WA_SmartRefresh, 1 }, { WA_RMBTrap, 1 },
            { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW | IDCMP_MOUSEBUTTONS |
                        IDCMP_VANILLAKEY | IDCMP_RAWKEY | IDCMP_EXTENDEDMOUSE },
            { TAG_DONE, 0 }
        };
        win = II->OpenWindowTagList(II, 0, tags);
    }
    if (!win) goto out;
    bm = IG->AllocBitMap(IG, W, H, IG->GetBitMapAttr(IG, win->RPort->BitMap, BMA_DEPTH), BMF_DISPLAYABLE | BMF_MINPLANES, win->RPort->BitMap);
    if (!bm) goto out;
    IG->InitRastPort(IG, &brp);
    brp.BitMap = bm;
    truecolor = IG->GetBitMapAttr(IG, bm, BMA_DEPTH) > 8;
    {
        struct TagItem exact[] = { { OBP_Precision, PRECISION_EXACT }, { TAG_DONE, 0 } };
        for (int i = 0; i < COLORS; i++)
            pens[i] = truecolor ? -1 : IG->ObtainBestPenA(IG, scr->ViewPort.ColorMap, (palette[i] >> 16 & 255) * 0x01010101u,
                                        (palette[i] >> 8 & 255) * 0x01010101u, (palette[i] & 255) * 0x01010101u, exact);
    }
    load_settings();
    look_at_emulator();
    scan();
    host_ok = port[0] == 0x41504d4e && getreg(W4_CMD) == W4_ID;
    if (host_ok && ((getreg(W4_PHASE) & 255) == W4_ACTIVE || (getreg(W4_PHASE) & 255) == W4_DRAIN)) take_over();
    if (run_state == 1) inhibit_blanking();
    int pending = 0;
    if (*requested) {
        if (!host_ok || !emu_ok || run_state) { ID->PutStr(ID,"AmiPiPlay: firmware, emulator or session unavailable.\n"); goto out; }
        for (int i=0;i<games_n;i++) if (p_same(games[i].file,requested)) {
            if (pending) { ID->PutStr(ID,"AmiPiPlay: ambiguous filename.\n"); goto out; }
            select_game(i); pending=1;
        }
        if (!pending) { ID->PutStr(ID,"AmiPiPlay: game not found.\n"); goto out; }
    }
    rc = 0;
    while (!quit) {
        struct IntuiMessage *m;
        int go = 0;
        if (dirty) {
            hit_n = 0;
            draw_frame();
            if (page == 0) draw_games(); else if (page == 1) draw_settings(); else if (page == 2) draw_controllers(); else if (page == 3) draw_saves(); else draw_kicks();
            IG->BltBitMapRastPort(IG, bm, 0, 0, win->RPort, win->BorderLeft, win->BorderTop, W, H, 0xc0);
            dirty = 0;
        }
        if (pending) {
            pending=0;
            ID->PutStr(ID,"AmiPiPlay: window ready, launching.\n");
            start();
            ID->PutStr(ID,message); ID->PutStr(ID,"\n");
            if (!run_state) { rc=20; goto out; }
            dirty=1;
        }
        /* INTUITICKS only arrive at the active window. Reading W4_PHASE
           also hands the display back to RTG when the host is done. */
        const int busy = run_state;
        if (busy == 1 || settling) ID->Delay(ID, 2);
        else IE->WaitPort(IE, win->UserPort);
        unsigned processed = 0;
        while (processed < 64 && (m = (struct IntuiMessage *)IE->GetMsg(IE, win->UserPort))) {
            processed++;
            const uint32_t cls = m->Class;
            const uint16_t code = m->Code;
            const int mx = m->MouseX - win->BorderLeft, my = m->MouseY - win->BorderTop;
            const int repeat = m->Qualifier & IEQUALIFIER_REPEAT;
            int wheel = 0;
            if (cls == IDCMP_EXTENDEDMOUSE && code == IMSGCODE_INTUIWHEELDATA) wheel = ((struct IntuiWheelData *)m->IAddress)->WheelY;
            IE->ReplyMsg(IE, (struct Message *)m);
            if (cls == IDCMP_CLOSEWINDOW) {
                if (run_state == 1) {
                    putreg(W4_SESSION, session);
                    close_after = 1;
                    continue;
                }
                quit = run_state != 2 || confirm(win, "The saved games of the last run are not stored yet.\nLeave anyway? They stay in the firmware until the next start of AmiPiPlay.", "Leave|Stay");
            } else if (cls == IDCMP_REFRESHWINDOW) {
                II->BeginRefresh(II, win);
                IG->BltBitMapRastPort(IG, bm, 0, 0, win->RPort, win->BorderLeft, win->BorderTop, W, H, 0xc0);
                II->EndRefresh(II, win, 1);
            } else if (busy == 1 || settling) {
                /* No settings, Enter or stale Start clicks during playback. */
                if (busy == 1 && cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN)
                    for (int i = 0; i < hit_n; i++)
                        if (hits[i].id == H_STOP && mx >= hits[i].x && mx < hits[i].x + hits[i].w &&
                            my >= hits[i].y && my < hits[i].y + hits[i].h)
                            putreg(W4_SESSION, session);
            } else if (cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
                for (int i = hit_n - 1; i >= 0; i--)
                    if (mx >= hits[i].x && mx < hits[i].x + hits[i].w && my >= hits[i].y && my < hits[i].y + hits[i].h) {
                        go = hits[i].id == H_START;
                        act(win, hits[i].id, hits[i].arg, my);
                        break;
                    }
                dirty = 1;
            } else if (wheel && page == 0) {
                top += wheel * 3; make_view(); dirty = 1;
            } else if (cls == IDCMP_RAWKEY && page == 0 && (code == 0x4c || code == 0x4d)) {
                move_selection(code == 0x4c ? -1 : 1); dirty = 1;
            } else if (cls == IDCMP_VANILLAKEY) {
                const unsigned n = p_len(search);
                if (searching && code == 8) { if (n) search[n - 1] = 0; }
                else if (searching && (code == 13 || code == 27)) searching = 0;
                else if (searching && code >= 32 && code < 127 && n < sizeof search - 1) { search[n] = (char)code; search[n + 1] = 0; }
                else if (!searching && play_can_start(busy,run_state,quit,repeat) && code == 13 && page == 0 && selected >= 0 && host_ok && emu_ok && !run_state) { act(win, H_START, 0, 0); go = 1; }
                if (searching || code == 8) { top = 0; make_view(); }
                dirty = 1;
            }
        }
        if (busy == 1) {
            unsigned phase = getreg(W4_PHASE) & 255;
            enum play_action action = play_poll(phase, getreg(W4_SESSION), session);
            if (action == PLAY_WAIT) continue;
            allow_blanking();
            if (action == PLAY_STORE) finish();
            else { run_state = 0; say(0, "The emulator's session is over.", 0, 0); }
            dirty = 1;
            if (*requested) { ID->PutStr(ID,message); ID->PutStr(ID,"\n"); }
            if ((*requested || close_after) && !run_state) { rc=message_kind==2?20:0; quit=1; }
            close_after = 0;
            /* Drain queued clicks and key repeats before re-arming Start. */
            settling = 2;
            continue;
        }
        if (settling && processed < 64) settling--;
        if (go && play_can_start(busy,run_state,quit,0) && selected >= 0 && host_ok && emu_ok) {
            hit_n = 0;
            draw_frame(); draw_games();
            IG->BltBitMapRastPort(IG, bm, 0, 0, win->RPort, win->BorderLeft, win->BorderTop, W, H, 0xc0);
            start();
            dirty = 1;
        }
    }
out:
    allow_blanking();
    if (bm) IG->FreeBitMap(IG, bm);
    if (win) II->CloseWindow(II, win);
    if (f_small && f_small != f_ui) IG->CloseFont(IG, f_small);
    if (f_big && f_big != f_ui) IG->CloseFont(IG, f_big);
    if (f_ui) IG->CloseFont(IG, f_ui);
    if (df) IE->DropInterface(IE, (struct Interface *)df);
    if (dfl) IE->CloseLibrary(IE, dfl);
    II->UnlockPubScreen(II, 0, scr);
    return rc;
}

int _start(char *args, int arg_length, struct ExecBase *sys)
{
    struct ExecIFace *e = (struct ExecIFace *)sys->MainInterface;
    struct Process *me = (struct Process *)e->FindTask(e, 0);
    struct Message *wb = 0;
    struct Library *dos, *il = 0, *gl = 0, *al = 0;
    int rc = 20;
    if (me->pr_CLI && args && arg_length>0) {
        int n=0;
        while (n<arg_length && args[n] && args[n]!='\n' && args[n]!='\r')n++;
        while(n && args[n-1]==' ')n--;
        if(n){
            int off=0;
            if(n>5 && args[0]=='P' && args[1]=='L' && args[2]=='A' && args[3]=='Y' && args[4]==' ')off=5;
            if(n>5 && args[0]=='T' && args[1]=='E' && args[2]=='S' && args[3]=='T' && args[4]==' '){off=5;smoke=1;}
            if(n==5 && args[0]=='C' && args[1]=='O' && args[2]=='U' && args[3]=='N' && args[4]=='T'){
                count_only=1;
                off=n;
            }
            if(!off || n-off>=PLAY_NAME)return 20;
            memcpy(requested,args+off,n-off);
            requested[n-off]=0;
        }
    }
    if (!me->pr_CLI) {
        e->WaitPort(e, &me->pr_MsgPort);
        wb = e->GetMsg(e, &me->pr_MsgPort);
    }
    IE = e;
    dos = e->OpenLibrary(e, "dos.library", 53);
    ID = dos ? (struct DOSIFace *)e->GetInterface(e, dos, "main", 1, 0) : 0;
    if (ID && count_only) {
        char count[16];
        load_settings();
        scan();
        number(count,count+sizeof count,games_n);
        ID->PutStr(ID,count);
        ID->PutStr(ID,games_n==MAX_GAMES?" entries (limit reached)\n":" entries\n");
        rc=games_n==MAX_GAMES ? 5 : 0;
        e->DropInterface(e,(struct Interface *)ID);
    } else if (ID) {
        il = e->OpenLibrary(e, "intuition.library", 50);
        gl = e->OpenLibrary(e, "graphics.library", 50);
        al = e->OpenLibrary(e, "asl.library", 50);
        II = il ? (struct IntuitionIFace *)e->GetInterface(e, il, "main", 1, 0) : 0;
        IG = gl ? (struct GraphicsIFace *)e->GetInterface(e, gl, "main", 1, 0) : 0;
        IA = al ? (struct AslIFace *)e->GetInterface(e, al, "main", 1, 0) : 0;
        if (II && IG) rc = window();
        if (IA) e->DropInterface(e, (struct Interface *)IA);
        if (IG) e->DropInterface(e, (struct Interface *)IG);
        if (II) e->DropInterface(e, (struct Interface *)II);
        if (al) e->CloseLibrary(e, al);
        if (gl) e->CloseLibrary(e, gl);
        if (il) e->CloseLibrary(e, il);
        e->DropInterface(e, (struct Interface *)ID);
    }
    if (dos) e->CloseLibrary(e, dos);
    if (wb) e->ReplyMsg(e, wb);
    return rc;
}
