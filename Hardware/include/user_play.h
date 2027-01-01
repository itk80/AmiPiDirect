/*
    Copyright © 2026 itk80

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#ifndef _USER_PLAY_H
#define _USER_PLAY_H

#include <stdint.h>

/*
    The play device of the user host: how an emulator hands over its pictures and its sound and asks what the
    player does. To the program it is the character device 241:0 of its archive (dev/play) with three ioctl calls;
    the host checks what they name and passes it to the platform (user_host_play). The program is little-endian: so
    are these structures, the pixels (PLAY_XRGB8888: bytes B, G, R, unused) and the samples (16 bits, left then
    right).

    The pixels and the samples are the program's and stay as they are only until the call returns: what the platform
    wants to keep it copies. The platform sets the pace: it may keep the picture call until the display has taken
    the picture, and the sound call until there is room. While it waits it keeps asking user_host_told() and gives
    the wait up when that is not 0 (the run is told to end; the display or the sound may be gone), and it never waits
    without asking: a program left inside a call cannot be stopped.
    Without the device (Linux, a measuring run) the program goes on without output.

    Input is asked for once a picture (PLAY_INPUT) and is in the Amiga's own terms, as the platform reads them from
    the machine: the two ports' sticks, the mouse's movement since the last asking, and the keys pressed and released
    since then as the keyboard's raw codes, in their order. The call does not wait.

    PLAY_INPUT2 gives the same 32 bytes first and after them all the buttons of a CD32 pad in each port and what is
    plugged into the port. A program asks PLAY_INPUT2 and, on a host that answers -EINVAL, goes on with PLAY_INPUT;
    it uses one of the two, since keys and the mouse's movement are "since the last asking" of either.
*/
#define PLAY_DEVICE_MAJOR   241
#define PLAY_PICTURE        0x50000001u     /* struct play_picture; 0, or what the platform's call gave */
#define PLAY_SOUND          0x50000002u     /* struct play_sound; the frames taken */
#define PLAY_INPUT          0x50000003u     /* struct play_input, filled in; 0 */
#define PLAY_INPUT2         0x50000005u     /* struct play_input2, filled in; 0 */
#define PLAY_SAVES          0x50000004u     /* the path of the directory whose files are kept between runs (user_saves.h),
                                               once, before anything in it is read; 0, or below 0: what the platform had
                                               for it could not be taken, and the program should end */

enum { PLAY_0RGB1555, PLAY_XRGB8888, PLAY_RGB565 };     /* the numbers libretro has for them */

struct play_picture {
    uint64_t pixels;        /* the program's address of the first line */
    uint32_t width, height; /* in pixels, 4096 at most */
    uint32_t pitch;         /* bytes from one line to the next */
    uint32_t format;
};

struct play_sound {
    uint64_t samples;       /* the program's address of the first frame */
    uint32_t frames;        /* pairs of samples */
    uint32_t rate;          /* frames a second */
    uint32_t unused[2];
};

enum { PLAY_UP = 1, PLAY_DOWN = 2, PLAY_LEFT = 4, PLAY_RIGHT = 8, PLAY_FIRE = 16, PLAY_FIRE2 = 32 };  /* a stick */
enum { PLAY_MOUSE_LEFT = 1, PLAY_MOUSE_RIGHT = 2, PLAY_MOUSE_MIDDLE = 4 };
#define PLAY_KEYS 24

struct play_input {
    uint8_t stick[2];       /* the Amiga's port 0 (where the mouse goes) and port 1 (the joystick's): PLAY_UP... */
    uint8_t buttons;        /* of the mouse: PLAY_MOUSE_... */
    uint8_t keys;           /* how many of key[] */
    int16_t x, y;           /* the mouse's movement since the last asking, to the right and down */
    uint8_t key[PLAY_KEYS]; /* raw key codes (0x00..0x67), bit 7: released */
};

/* A controller: bits 0-5 as a stick's (on a CD32 pad fire is red and the second fire blue), then the pad's others */
enum { PLAY_GREEN = 64, PLAY_YELLOW = 128, PLAY_PLAY = 256, PLAY_REVERSE = 512, PLAY_FORWARD = 1024 };
enum { PLAY_PORT_UNKNOWN, PLAY_PORT_JOYSTICK, PLAY_PORT_CD32, PLAY_PORT_MOUSE };     /* unknown: as with PLAY_INPUT */

struct play_input2 {
    struct play_input first;    /* bytes 0-31, as PLAY_INPUT gives them: stick[i] is pad[i] & 0x3f */
    uint16_t pad[2];            /* the controller in port 0 and in port 1 */
    uint8_t kind[2];            /* what is in each port: PLAY_PORT_... */
    uint8_t zero[10];           /* 48 bytes in all */
};
_Static_assert(sizeof(struct play_input) == 32 && sizeof(struct play_input2) == 48, "the play device's input");

/* The platform's side, in the firmware's own byte order and with its view of the program's memory */
struct user_play {
    int (*picture)(const void *pixels, uint32_t width, uint32_t height, uint32_t pitch, uint32_t format);
    int (*sound)(const void *samples, uint32_t frames, uint32_t rate);     /* the frames taken */
    void (*input)(struct play_input *input);    /* given all 0: fills in what there is */
    void (*input2)(struct play_input2 *input);  /* in place of input when there is one, for both of the program's
                                                   calls: given all 0, fills in pad[], kind[] and, of first, the
                                                   mouse and the keys (the host makes first.stick[] from pad[]) */
};

#endif
