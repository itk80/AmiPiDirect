/* SPDX-License-Identifier: MPL-2.0 */
/* AmiPiPlay's logic on the build machine: test.c DIR (an empty folder it may fill). Prints the archive's path for
   a second opinion by another tar reader (build.sh). */
#include <assert.h>
#include <stdlib.h>
#include "posix.h"
#include "abi.h"
#include "session_ui.h"

static char root[150];
static const char *in(const char *name) { static char p[4][PLAY_PATH]; static int i; i = (i + 1) & 3; snprintf(p[i], PLAY_PATH, "%s/%s", root, name); return p[i]; }
static void file(const char *name, const char *text) { assert(posix_write(in(name), (const uint8_t *)text, (uint32_t)strlen(text))); }
static int has(const char *name, const char *text)
{
    char got[256] = "";
    FILE *f = fopen(in(name), "rb");
    if (!f) return 0;
    got[fread(got, 1, 255, f)] = 0; fclose(f);
    return !strcmp(got, text);
}

int main(int argc, char **argv)
{
    assert(play_mesa_busy(0x47000003) && play_mesa_busy(0x47000105));
    assert(!play_mesa_busy(0x47fffe01) && !play_mesa_busy(0xffffffff) && !play_mesa_busy(0));
    assert(play_poll(W4_ACTIVE, 2, 2) == PLAY_WAIT);
    assert(play_poll(W4_DRAIN, 2, 2) == PLAY_STORE);
    assert(play_poll(W4_DRAIN, 258, 2) == PLAY_DETACH);
    assert(play_poll(W4_FREE, 2, 2) == PLAY_DETACH);
    assert(!play_can_start(1,0,0,0) && !play_can_start(0,0,1,0));
    assert(!play_can_start(0,0,0,1) && play_can_start(0,0,0,0));
    static struct play_settings s, again;
    static struct play_pack k;
    static uint8_t a[1 << 20], saves[1 << 16];
    static char text[8192], line[2048];
    struct tar t = { saves, 0, sizeof saves, 0, 0 };
    struct tar_item it;
    uint32_t at, size;
    char safe[PLAY_NAME - 8];
    assert(argc == 2 && strlen(argv[1]) < sizeof root);
    strcpy(root, argv[1]);

    /* names */
    play_safe(safe, "Slam Tilt [AGA] v1.2.lha"); assert(!strcmp(safe, "Slam_Tilt__AGA__v1.2.lha"));
    play_safe(safe, "AVeryLongNameOfAGameThatGoesOnAndOnAndOnAndOnForever_v1.0_AGA_CD32.lha");
    assert(strlen(safe) == PLAY_NAME - 9 && p_ends(safe, "_AGA_CD32.lha") && !strncmp(safe, "AVeryLong", 9));
    play_key(safe, "Banshee_v1.2_AGA.LHA"); assert(!strcmp(safe, "Banshee_v1.2_AGA"));
    assert(play_chips("Banshee_v1.2_AGA") == 1 && play_chips("Zool_CD32") == 2 && play_chips("Superfrog") == 0);

    /* settings: what is written is read back; a game's own values win; unknown lines do no harm */
    play_defaults(&s);
    strcpy(s.games[0], "Work:Games"); s.games_n = 1;
    snprintf(s.emulator, PLAY_PATH, "%s", in("emu")); snprintf(s.saves, PLAY_PATH, "%s", in("saves"));
    s.all[P_CPU] = 1; s.all[P_PORT1] = 2;
    assert(play_own(&s, "Game_AGA", 1) == 0); s.game[0].own[P_MODEL] = 3; s.game[0].own[P_PORT1] = 1;
    size = play_write(&s, text, sizeof text); assert(size);
    play_parse(&again, text, size); assert(!memcmp(&s, &again, sizeof s));
    play_parse(&again, "nonsense\nmodel=Nothing\n[x]\ncpu=Cycle exact\n", 43);
    assert(again.all[P_MODEL] == 0 && again.own_n == 1 && again.game[0].own[P_CPU] == 2 && again.game[0].own[P_MODEL] == PLAY_AS_ALL);
    assert(play_arguments(&s, "Other", "games/Other.lha", 0, line, sizeof line));
    assert(!strcmp(line, "x games/Other.lha -n 0 -s psys -o puae_cpu_compatibility=compatible -j 1:c"));
    assert(play_arguments(&s, "Game_AGA", "games/Game_AGA.lha", 1900, line, sizeof line));
    assert(!strcmp(line, "x games/Game_AGA.lha -n 1900 -s psys -o puae_model=A1200 -o puae_cpu_compatibility=compatible -j 1:j"));
    assert(!play_arguments(&s, "Other", "games/Other.lha", 0, line, 40));

    /* the archive of a game: the emulator, its folder, the game, the saves of this game only */
    assert(posix_make_dir(in("emu")) && posix_make_dir(in("emu/sub")) && posix_make_dir(in("saves")) && posix_make_dir(in("saves/Game_AGA")) &&
           posix_make_dir(in("saves/Game_AGA/data")) && posix_make_dir(in("saves/Other")) && posix_make_dir(in("emu/WHDSaves")));
    file("emu/puae", "ELF"); file("emu/kick40068.A1200", "rom"); file("emu/sub/key", "k");
    file("saves/Game_AGA/custom_game", "prefs"); file("saves/Game_AGA/data/highs", "1000"); file("saves/Other/x", "no");
    file("Game AGA.lha", "the game");
    k.io = &posix_io; k.tar.at = a; k.tar.capacity = sizeof a;
    size = play_build(&k, &s, in("Game AGA.lha"), "Game AGA.lha", 0, 8, 0);
    assert(size && !(size & 511) && !memcmp(a, "init", 5) && !memcmp(a + 512, "ELF", 3) && !memcmp(a + 1024, "lrbench.args", 13));
    assert(!memcmp(a + 1536, "x games/Game_AGA.lha -n 0 -s psys -o puae_model=A1200", 53));
    { unsigned saves_dirs = 0; for (uint32_t i = 0; i < size; i += 512) saves_dirs += !strcmp((char *)a + i, "psys/WHDSaves/"); assert(saves_dirs == 1); }
    { FILE *f = fopen(in("game.tar"), "wb"); assert(f && fwrite(a, 1, size, f) == size && !fclose(f)); }
    /* An explicit ROM can have any path and replaces the default exactly once. */
    for (int i = 0; i < KICK_COUNT; i++) {
        static uint8_t sample[524288] = {0,0,0x4e,0xf9};
        sample[13] = kicks[i].major; sample[15] = kicks[i].minor;
        assert(kick_matches(i, sample, kicks[i].size));
        assert(!kick_matches(i, sample, kicks[i].size-1));
        assert(!kick_matches((i+1)%KICK_COUNT, sample, kicks[(i+1)%KICK_COUNT].size));
        strcpy(s.rom[i], in("My custom image.rom"));
        assert(posix_write(s.rom[i], sample, kicks[i].size));
        size = play_write(&s, text, sizeof text); assert(size);
        play_parse(&again, text, size); assert(!strcmp(again.rom[i], s.rom[i]));
        size = play_build(&k, &again, in("Game AGA.lha"), "Game AGA.lha", 0, 8, 0);
        assert(size);
        char expected[PLAY_PATH];
        assert(play_join(expected, "psys", kicks[i].name));
        unsigned seen = 0;
        for (at = 0; at < size; at += 512) if (!strcmp((char *)a + at, expected)) {
            seen++; assert(at + 512 + kicks[i].size <= size && !memcmp(a+at+512, sample, kicks[i].size));
        }
        assert(seen == 1);
        sample[15] ^= 1;
        assert(posix_write(s.rom[i], sample, kicks[i].size));
        assert(!play_build(&k, &s, in("Game AGA.lha"), "Game AGA.lha", 0, 8, 0) && k.tar.error == 4);
        s.rom[i][0] = 0;
    }
    /* the game's saves as the host takes them in: this game's files only, a drawer before what is in it */
    k.tar.at = saves; k.tar.capacity = sizeof saves;
    size = play_saves(&k, &s, "Game AGA.lha"); assert(size && k.tar.entries == 3);
    {
        int seen = 0, drawer_first = 0;
        for (at = 0; tar_next(saves, size, &at, &it) > 0; seen++) {
            if (!strcmp(it.name, "data")) drawer_first = it.directory;
            if (!strcmp(it.name, "data/highs")) assert(drawer_first && it.size == 4 && !memcmp(it.data, "1000", 4));
            if (!strcmp(it.name, "custom_game")) assert(it.size == 5 && !memcmp(it.data, "prefs", 5));
        }
        assert(seen == 3);
        assert(play_unpack(&posix_io, saves, size, in("saves/Copy")) == 2 && has("saves/Copy/data/highs", "1000"));
    }
    /* The launcher reuses the same allocation. Copy only the live save prefix
       and make sure packing the game cannot alter the saved input. */
    k.tar.at = a;
    assert(play_saves(&k, &s, "Game AGA.lha") == size);
    assert(!memcmp(a, saves, size));
    uint8_t *prior = malloc(size);
    assert(prior);
    memcpy(prior, a, size);
    k.tar.capacity = sizeof a;
    assert(play_build(&k, &s, in("Game AGA.lha"), "Game AGA.lha", 0, 8, 0));
    assert(!memcmp(prior, saves, size));
    free(prior);
    assert(!play_saves(&k, &s, "Never played.lha") && !k.tar.error);
    k.tar.at = a;
    k.tar.capacity = 4096; assert(!play_build(&k, &s, in("Game AGA.lha"), "Game AGA.lha", 0, 8, 0) && k.tar.error == 2);
    k.tar.capacity = sizeof a; assert(!play_build(&k, &s, in("nothing.lha"), "nothing.lha", 0, 8, 0) && k.tar.error == 4);
    file("emu/a name that is much too long for the host to keep in its table of files.bin", "x");
    assert(!play_build(&k, &s, in("Game AGA.lha"), "Game AGA.lha", 0, 8, 0) && k.tar.error == 1 && strstr(k.failed, "much too long"));
    snprintf(s.emulator, PLAY_PATH, "%s", in("saves")); assert(!play_build(&k, &s, in("Game AGA.lha"), "Game AGA.lha", 0, 8, 0) && k.tar.error == 6);

    /* saves coming back: files and folders of the directory only */
    memcpy(tar_entry(&t, "custom_game", 3, '0', 0, 0), "new", 3);
    tar_entry(&t, "data", 0, '5', 0, 0);
    memcpy(tar_entry(&t, "data/highs", 4, '0', 0, 0), "2000", 4);
    size = tar_end(&t); assert(size == 512 * 5 + 1024);
    assert(play_unpack(&posix_io, saves, size, in("saves/Game_AGA")) == 2 && has("saves/Game_AGA/custom_game", "new") &&
           has("saves/Game_AGA/data/highs", "2000") && has("saves/Other/x", "no"));
    assert(play_unpack(&posix_io, saves, size, in("saves/Fresh")) == 2 && has("saves/Fresh/data/highs", "2000"));
    static const char *const bad[] = { "../x", "/x", "a/../x", "a:b", "a//b", "./x", "a\\b" };
    for (unsigned i = 0; i < sizeof bad / sizeof *bad + 3; i++) {
        t.size = t.entries = 0;
        memcpy(tar_entry(&t, "good", 4, '0', 0, 0), "good", 4);
        if (i < sizeof bad / sizeof *bad) tar_entry(&t, bad[i], 0, '0', 0, 0);
        else if (i == sizeof bad / sizeof *bad) tar_entry(&t, "link", 0, '2', 0, 0);
        else if (i == sizeof bad / sizeof *bad + 1) tar_entry(&t, "device", 0, '3', 1, 2);
        else { tar_entry(&t, "damaged", 0, '0', 0, 0); saves[512 * 2 + 3] ^= 1; }
        size = tar_end(&t);
        at = 0; assert(tar_next(saves, size, &at, &it) == 1 && tar_next(saves, size, &at, &it) == -1);
        assert(play_unpack(&posix_io, saves, size, in("saves/Bad")) == -1 && !has("saves/Bad/good", "good"));
    }
    assert(play_unpack(&posix_io, saves, 700, in("saves/Bad")) == -1);     /* cut short */
    printf("%s\n", in("game.tar"));
    return 0;
}
