/*
    Copyright © 2026 itk80

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#ifndef _USER_PAGES_H
#define _USER_PAGES_H

#include <stdint.h>

/*
    Memory on demand for a program of the ARM host (W3g): what user_host.c asks of the platform.

    Such a program (user_host_keep_on_demand) has a block of address space and a pool of memory smaller than it.
    Memory leaves the pool in units of USER_UNIT, each when the program or the firmware first touches something in
    it, cleared by the host before anybody sees it; all of it is back when the run is over. The host keeps the
    books (which unit of the block has which unit of the pool); the platform has the translation tables.

    1. Aborts. A data or instruction abort of the program (EL0) comes to user_host_exception() as its system calls
       do, with ESR_EL1 and FAR_EL1 as the processor left them. When that returns 1 and the run goes on, the
       instruction is run again.
    2. The three functions below. They are called on the core the program runs on, from user_host_exception() and
       from the run's start and end (user_host_held), never from an interrupt.
    3. Tables: a block of N MiB needs N / 2 tables of the last level in the program's tree and as many for the
       view, and what leads to them. They are needed again and again: user_pages_hide() is called at the start and
       at the end of every run.

    The firmware reads and writes the program's memory (system calls, the files it writes, pictures and sound it
    hands over) through the view: the block as the program has it, in one piece of the firmware's own address
    space, so that a buffer of the program that lies across units is in one piece for the firmware too. The host
    touches the view only where it has made sure of the unit.

    The program's image is not copied when the run starts: its bytes come from the archive into a unit when the
    unit leaves the pool. The archive has to stay as it is for the whole run (it has to anyway: the program's files
    are read from it).

    When the pool or the tables give out, the program is ended as a stopped one is (what it had saved and closed
    is exported), the status says USER_NO_MEMORY or USER_NO_TABLES, and the firmware goes on.

    A platform without the three (they are weak here) runs programs with their blocks in one piece only.
*/
#define USER_UNIT 0x10000ull

/* size bytes of the firmware's own address space with nothing in them: where the view of a block of that size is.
   NULL: there is none. */
void *user_pages_view(uint64_t size) __attribute__((weak));

/* One unit of memory (at `memory`, a multiple of USER_UNIT):
   - in the program's tree at address, in pages of 4 KiB, as a block in one piece is mapped (for EL0, to read, write
     and execute; cached; not global; not executable for the firmware),
   - for the firmware alone at view (to read and write; cached).
   0, or below 0 when there are no tables for it; then nothing of the unit stays mapped. */
int user_pages_show(uint64_t tree, uint64_t address, void *view, uint64_t memory) __attribute__((weak));

/* Everything in size bytes at address (multiples of 2 MiB) out of the tree, pages or blocks, and the same range at
   view out of the firmware's space. Nothing of either stays in a translation cache, and the tables can be used
   again: any number of runs needs no more tables than one. */
void user_pages_hide(uint64_t tree, uint64_t address, void *view, uint64_t size) __attribute__((weak));

#endif
