/*
    Copyright © 2026 itk80

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#ifndef _USER_HOST_H
#define _USER_HOST_H

#include <stdint.h>
#include "config.h"

/* With a GPU (BCM2712) the buffers of the V3D device have a zone of their own after the program's block */
#ifndef USER_BO_MB
#ifdef BCM2712
#define USER_BO_MB  128
#else
#define USER_BO_MB  0
#endif
#endif
/* Beside a board (PPC_BOARD): where the program's block (USER_HOST_AT), the unpacked archive (USER_HOST_ARCHIVE_AT,
   USER_HOST_ARCHIVE_MB of room) and the zone (USER_ZONE_AT) are in the Pi's memory.
   Limit: fixed places which nothing else in that configuration uses. */
#define USER_HOST_ARCHIVE_MB 32
#if BPPC_LOW_HOST
/* The large layout of the Pi 5 (see BPPC_LOW_HOST in config.h): the board has the Pi's second block up to 0x7c000000,
   the extra memory of the PPC the first one from BPPC_EXTRA_PA, the firmware the end of the first one. What is left:
   16 MiB..BPPC_EXTRA_PA for the program and the archive, and the 56 MiB behind the board for the zone. */
#define USER_HOST_AT 0x01000000ull
#define USER_HOST_ARCHIVE_AT (USER_HOST_AT + ((uint64_t)USER_HOST_MB << 20))
#define USER_ZONE_AT (0x40000000ull + BPPC_RAM_SIZE)
#elif BPPC_EXTRA_RAM
/* The large layout of the Pi 4 (see BPPC_EXTRA_RAM in config.h): the board has the Pi's first block, the extra memory
   of the PPC the start of the second one, the firmware its end. Between the two, with 2 GB: 184 MiB. */
#define USER_HOST_AT ((uint64_t)BPPC_EXTRA_PA + BPPC_EXTRA_RAM)
#define USER_ZONE_AT (USER_HOST_AT + ((uint64_t)USER_HOST_MB << 20))
#define USER_HOST_ARCHIVE_AT (USER_ZONE_AT + ((uint64_t)USER_BO_MB << 20))
#else
#define USER_HOST_AT 0x08000000ull
#define USER_ZONE_AT (USER_HOST_AT + ((uint64_t)USER_HOST_MB << 20))
#define USER_HOST_ARCHIVE_AT (USER_ZONE_AT + ((uint64_t)USER_BO_MB << 20))
#endif
#define USER_HOST_END (USER_HOST_ARCHIVE_AT + ((uint64_t)USER_HOST_ARCHIVE_MB << 20))

/* A static little-endian AArch64 program (ELF, Linux system call numbers) run at user level under the firmware. */
int user_host_is_program(const void *image, uintptr_t size);
const void *user_host_file(const void *image, uintptr_t size, const char *name, uintptr_t *length);  /* a file of the archive, NULL if none */
int user_host_run(const void *image, uintptr_t size, uintptr_t memory);       /* its exit code, -1 if it could not be loaded or it faulted */
void user_host_keep(const void *image, uintptr_t size);     /* a program or archive, plain or gzip, for user_host_held() */
void user_host_unpack(void);                                /* a gzip one goes to USER_HOST_ARCHIVE_AT: before that memory's source is given away */
void user_host_held(int (*tick)(void));                     /* runs it if asked for; tick: this core's other duties, not 0 ends the program */
uint32_t user_host_port(unsigned r, int write, uint32_t value);     /* registers 61 (the shared memory) and 62 (asks for a run, tells how it went) */
int user_host_exception(uint64_t *ctx);                     /* from the vector of the lower level: 1 if it was the program's */

/* Kinds of programs the host keeps, one of each; one runs at a time. USER_GL is the one of the calls above: it has
   the GPU, the block at USER_HOST_AT and USER_HOST_MB megabytes. */
enum { USER_GL, USER_EMULATOR, USER_KINDS };
/* How a run stands: nothing is asked for; asked for or being loaded; it runs; it was told to end; the last run did
   not start or faulted */
enum { USER_IDLE, USER_LOADING, USER_RUNNING, USER_STOPPING, USER_ERROR };
/* Why: what user_host_start() answers and what the status says of the run before. USER_NO_MEMORY: a program with
   memory on demand ran and its pool gave out; it was ended as a stopped one is. */
enum { USER_OK, USER_BUSY, USER_NO_PROGRAM, USER_NO_ROOM, USER_NO_TABLES, USER_FAULT, USER_STOPPED, USER_NO_MEMORY };

/* The trial layout agreed for the emulator with 960 MiB for the guest (W3a): its block and its archive */
#define USER_EMULATOR_AT            0x20000000ull
#define USER_EMULATOR_MB            160
#define USER_EMULATOR_ARCHIVE_AT    0x2a000000ull
#define USER_EMULATOR_ARCHIVE_MB    32

/* A program or archive of a kind and its block: megabytes at memory, both multiples of 2 MiB */
void user_host_keep_as(int kind, const void *image, uintptr_t size, uint64_t memory, unsigned megabytes);
/* The same with memory on demand (user_pages.h): megabytes of address space (a multiple of 2 MiB), and memory for
   it from the pool of pool_megabytes at pool (a multiple of 64 KiB) as it is touched */
void user_host_keep_on_demand(int kind, const void *image, uintptr_t size, uint64_t pool, unsigned pool_megabytes, unsigned megabytes);
/* Of the run under way, or of the last one until the next starts: units of 64 KiB out of the pool now, the most
   there were, and the program's aborts that were answered with memory. NULL: not wanted. */
void user_host_units(uint32_t *now, uint32_t *most, uint32_t *faults);
/* The calendar for the programs: the seconds since 1970 as they are now, in the time the user's clock shows (a
   program here has no time zone). From then on a program's CLOCK_REALTIME is that and the time gone since; before
   the first call it is the time since the Pi started, as every other clock, and a program sees January 1970 (an
   emulated Amiga then has no valid date). 0 takes the calendar away again. Any time, from any core. */
void user_host_calendar(uint64_t seconds);
/* Asks for a run by user_host_held(): USER_OK and the run's session (a number no other run has; NULL if not wanted),
   USER_BUSY while one is asked for or runs, USER_NO_PROGRAM */
int user_host_start(int kind, uint32_t *session);
/* That run ends: before it began, or at its next system call or interrupt. A session that is over ends nothing. */
void user_host_stop(uint32_t session);
/* Not 0 once the run under way is told to end: for what the platform does on the program's behalf and may wait in
   (the play device's calls, tick), so that the wait is given up and the program is not left inside a system call */
int user_host_told(void);
/* The program's registers: whatever vector calls user_host_exception() or user_host_interrupt() keeps all of them
   around the call, q0..q31, FPCR and FPSR included (harness/direct-os4/jit/entry.S does). The host keeps none.
   Interrupts while a program runs: the platform sets user_host_irq to what deals with the interrupt's source (the
   timer: acknowledge, set the next) and does its own short work; programs then run with IRQs on, and the vector for
   IRQs of the lower level calls user_host_interrupt(), which is 1 if a program of the host was interrupted (then
   user_host_irq was called and the word to end was heard), 0 if the interrupt is not the host's. The core's other
   work (tick) is not done there: it stays with the system calls. */
extern void (*user_host_irq)(void);
int user_host_interrupt(uint64_t *ctx);
/* Where an emulator's pictures and sound go (user_play.h); NULL, or a call left NULL: taken and dropped */
struct user_play;
extern const struct user_play *user_host_play;
uint32_t user_host_status(void);    /* state | kind << 8 | why << 16 */
int user_host_code(int kind);       /* the exit code of the kind's last run; -1 it did not start or faulted, -2 it was stopped */

#endif
