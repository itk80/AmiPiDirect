/* SPDX-License-Identifier: MPL-2.0 */
/* All moves stay on SYS:. Never remove the original during a trial. */
#define READY "SYS:DirectUpdate/Ready"
#define TRIAL "SYS:DirectUpdate/Trial"
#define GOOD "SYS:DirectUpdate/Accepted"
#define BACK "SYS:DirectUpdate/Restoring"
#define DONE "SYS:DirectUpdate/Recovered"
#ifndef INCLUDED
#define INCLUDED(p) 1
#endif
#define EACH for(const struct item *p=items;p->live;++p) if(!INCLUDED(p)){}else

static int recover(void){
    if (!exists(BACK)) {
        const char *from=exists(TRIAL)?TRIAL:GOOD;
        if(!exists(from)||!move(from,BACK)) return 0;
    }
    EACH {
        if (exists(p->old)) {
            if (exists(p->live) && !move(p->live,p->bad)) return 0;
            if (!move(p->old,p->live)) return 0;
        }
        if (!exists(p->live)) return 0;
    }
    return move(BACK,DONE);
}
static int stage(void){
    if (exists(READY)||exists(TRIAL)||exists(GOOD)||exists(BACK)||exists(DONE)) return 0;
    EACH if (!exists(p->live)||exists(p->old)||exists(p->bad)||!valid(p,p->next)) return 0;
    return mark_ready();
}
static int boot(void){
    if (exists(BACK)||exists(TRIAL)) return recover();
    if (!exists(READY)) return 1;
    EACH if (!exists(p->live)||exists(p->old)||exists(p->bad)) return 0;
    /* A rejected payload must not strand the intact installation at startup. */
    EACH if (!valid(p,p->next)) return move(READY,DONE);
    if (!move(READY,TRIAL)) return 0;
    EACH {
        if (!move(p->live,p->old)||!move(p->next,p->live)||!valid(p,p->live))
            return recover();
    }
    return 1;
}
static int confirm(void){
    if (!exists(TRIAL)) return !exists(BACK);
    EACH if (!exists(p->old)||!valid(p,p->live)) return 0;
    return desktop_ready() && move(TRIAL,GOOD);
}

static int request_rollback(void){
    if (!exists(GOOD)||exists(BACK)||exists(DONE)||exists(READY)||exists(TRIAL)) return 0;
    EACH if (!exists(p->old)||exists(p->bad)) return 0;
    return move(GOOD,BACK);
}
