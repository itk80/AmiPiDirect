/*
    Copyright © 2026 itk80

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#ifndef _USER_SAVES_H
#define _USER_SAVES_H

#include <stdint.h>

/*
    What a program of the user host keeps between runs: the files of one directory (an emulator's saved games and
    settings), handed over as a tar archive (ustar) in memory the platform gives. The host reads and writes no disk;
    the platform (the PPC side, through DOS) fills the buffer before a run and stores what a run left in it.

    The program's own archive is never changed. What the program writes, makes or removes goes to a layer of its own
    inside the program's block and is gone with the run; only the directory the program names as its saves
    (PLAY_SAVES of user_play.h) is taken from this buffer at the start and put back into it:

      before START   the platform sets buffer, capacity, size, crc and generation, and state = USER_SAVES_NONE;
                     size 0 is "nothing saved yet". From START until the run is over the buffer is the host's to
                     write; the platform only reads it (below)
      at its start   the program names the directory; the archive is checked (size, crc, every entry: files and
                     directories only; names inside the directory: no slash in front, no ".." part, no colon) and
                     its files are there: USER_SAVES_IMPORTED. Not right: USER_SAVES_ERROR with the reason, the
                     program is told so (the emulator ends with code 3 without starting the game) and nothing is
                     exported in this run
      an export      when the run ends by itself or is stopped, and at a checkpoint the platform asks for
                     (user_host_saves_checkpoint(): made at the program's next system call). Only if something in
                     the directory changed. First its size is worked out: if it does not fit, USER_SAVES_ERROR /
                     USER_SAVES_FULL and the buffer, size, crc and generation are as they were (a later export may
                     fit again). Else USER_SAVES_EXPORTING while the buffer is written, and after that size, crc,
                     session, generation + 1 and USER_SAVES_EXPORTED
      no export      after a fault of the program, or a run that did not start: the buffer stays as it was

    generation says which content the buffer has: the platform stores a content when generation is not the one it
    stored last. While the program runs, an export may begin at any time, so a reader takes what it read as whole
    only if state was not USER_SAVES_EXPORTING and generation was the same before and after its reading, and crc
    fits the size bytes it read; else it reads again. After the run is over nothing changes any more.

    A file the program has open for writing at an export goes in as it was when it was opened, a new one not at all:
    no half-written file is exported. Names in the archive are taken from the directory ("custom_game",
    "game/highs"); a directory has an entry of its own, before the entries of what is in it. Files only the
    program's own archive has in that directory are not in the buffer's first content but in every export.

    All fields are in the firmware's byte order. The words from size on are written by the host's core during a
    run; state last.
*/
#define USER_SAVES_MB   8       /* the capacity proposed for a start; the platform's to choose */

enum { USER_SAVES_NONE, USER_SAVES_IMPORTED, USER_SAVES_EXPORTING, USER_SAVES_EXPORTED, USER_SAVES_ERROR };
enum { USER_SAVES_OK, USER_SAVES_BAD /* not an archive of saves: size, crc, an entry */,
       USER_SAVES_FULL /* more than fits: the buffer at an export, the program's layer or table at an import */ };

struct user_saves {
    void *buffer;                   /* the platform's memory, as the firmware sees it */
    uint32_t capacity;              /* of the buffer, bytes */
    volatile uint32_t size;         /* of the archive in it, a multiple of 512; 0: none */
    volatile uint32_t crc;          /* user_saves_crc() of those bytes */
    volatile uint32_t session;      /* the run (user_host_start's session) that exported it; else the platform's */
    volatile uint32_t generation;   /* + 1 at every export */
    volatile uint32_t state;        /* USER_SAVES_NONE... */
    volatile uint32_t error;        /* USER_SAVES_OK... of the last import or export */
};

/* CRC-32 as zlib and PNG have it (reflected 0xEDB88320, start and end inverted) */
static inline uint32_t user_saves_crc(const void *data, uint32_t size)
{
    static const uint32_t nibble[16] = { 0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
                                         0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c };
    const uint8_t *p = data;
    uint32_t crc = ~0u;

    while (size--) {
        crc ^= *p++;
        crc = nibble[crc & 15] ^ (crc >> 4);
        crc = nibble[crc & 15] ^ (crc >> 4);
    }
    return ~crc;
}

/* The platform's: the saves of the next run, NULL for none (what the program writes there is then gone with the run) */
extern struct user_saves *user_host_saves;
/* From any core: an export at the program's next system call, if something changed */
void user_host_saves_checkpoint(void);

#endif
