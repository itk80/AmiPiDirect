/*
    Copyright © 2026 itk80

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#ifndef _USER_SESSION_H
#define _USER_SESSION_H

#include <stdint.h>

/*
    Which run of the user host is asked for, and whether it is told to end. One core runs the programs, any core
    asks and tells; nothing here waits.

    All of it is one word, and each of asking, telling and ending changes it in one atomic step, so there is no
    moment between two steps for another core to come into:

        bits 8..31  the count of runs so far
        bit 7       the run asked for or under way is told to end
        bits 0..6   its kind + 1; 0: nothing is asked for

    A run's session is that word without bit 7: never 0, and no other run has it until the count has gone round
    (16 million runs; an asking that is refused takes no number). A stop names a session and is taken only while
    that very session is the one in the word: a stop about a run that is over, about one not asked for yet, or a
    number made up, changes nothing, and the run's end takes the word about it away with it.

    Checked on its own by harness/whdload/w3a/session-test.c, which puts other cores' steps in at USER_SESSION_AT.
*/
struct user_session {
    volatile uint32_t go;
};

#ifndef USER_SESSION_AT
#define USER_SESSION_AT(point)      /* for the test: between two steps of one call */
#endif

/* The session asked for or under way, 0 if none */
static inline uint32_t user_session_now(const struct user_session *s)
{
    const uint32_t go = __atomic_load_n(&s->go, __ATOMIC_SEQ_CST);

    return go & 0x7f ? go & ~0x80u : 0;
}

/* Asks for a run of a kind (0..125): its session, 0 if one is asked for or under way */
static inline uint32_t user_session_start(struct user_session *s, int kind)
{
    uint32_t idle, session;

    do {    /* again only if a whole other run went by between the look and the step */
        idle = __atomic_load_n(&s->go, __ATOMIC_SEQ_CST);
        if (idle & 0x7f)
            return 0;
        session = (idle & ~0xffu) + 0x100 + (uint32_t)(kind + 1);
        USER_SESSION_AT(1);
    } while (!__atomic_compare_exchange_n(&s->go, &idle, session, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
    USER_SESSION_AT(2);
    return session;
}

/* Tells that session to end, if it is the one asked for or under way */
static inline void user_session_stop(struct user_session *s, uint32_t session)
{
    uint32_t now = session;

    if ((session & 0x7f) && !(session & 0x80))
        __atomic_compare_exchange_n(&s->go, &now, session | 0x80, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}

/* Is that session, asked for or under way, told to end */
static inline int user_session_told(const struct user_session *s, uint32_t session)
{
    return (session & 0x7f) && __atomic_load_n(&s->go, __ATOMIC_SEQ_CST) == (session | 0x80);
}

/* For the core that runs it: the run is over, the next asking is taken */
static inline void user_session_end(struct user_session *s)
{
    __atomic_fetch_and(&s->go, ~0xffu, __ATOMIC_SEQ_CST);
}

#endif
