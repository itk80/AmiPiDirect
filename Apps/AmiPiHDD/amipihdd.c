/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AmiPiHDD: the disks of an AmiPi Direct system under AmigaOS 4.1. The partitions of the card and of USB disks
 * (add, change, delete, format), copies of the partition table, and CD images as a drive.
 *
 * What keeps it safe:
 *  - nothing is written until "Write changes", and then only after a requester which names what is lost;
 *  - the partition the machine starts from is never changed (table_keeps);
 *  - a table is changed so that a power cut at any moment leaves a whole table (table.h), every block is read
 *    back, and a copy of what is replaced is put in SYS:Storage/AmiPiHDD first;
 *  - right before the first write the disk is read again: it must be as it was shown, and a USB disk must be the
 *    only one connected (which USB disk AmigaOS has a partition of cannot be told here);
 *  - what AmigaOS has mounted of the disk is taken out of use (Inhibit) before the first write, except the
 *    partitions which keep their files; the one AmigaOS started from is never taken out of use;
 *  - partitions are not mounted by this program: after a change the Amiga is restarted, then the new ones are
 *    formatted here;
 *  - the table of the card is written only through the firmware's gate (README.txt); without it the card is shown
 *    and left alone.
 *
 * No C library and no linear varargs: tag lists are arrays.
 */
#include "table.h"

#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <dos/filehandler.h>
#include <exec/execbase.h>
#include <exec/errors.h>
#include <exec/exectags.h>
#include <exec/lists.h>
#include <exec/io.h>
#include <devices/trackdisk.h>
#include <devices/newstyle.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <intuition/classes.h>
#include <classes/window.h>
#include <gadgets/layout.h>
#include <gadgets/button.h>
#include <gadgets/string.h>
#include <gadgets/integer.h>
#include <gadgets/chooser.h>
#include <gadgets/checkbox.h>
#include <gadgets/listbrowser.h>
#include <images/label.h>
#include <images/bevel.h>
#include <libraries/asl.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <interfaces/intuition.h>
#include <interfaces/listbrowser.h>
#include <interfaces/asl.h>

/* The compiler asks for these two for structure initialisers and copies; there is no C library here */
void *memset(void *p, int c, size_t n)
{
    for (volatile uint8_t *d = p; n--; ) *d++ = c;
    return p;
}
void *memcpy(void *to, const void *from, size_t n)
{
    const uint8_t *s = from;
    for (volatile uint8_t *d = to; n--; ) *d++ = *s++;
    return to;
}

static const char version[] __attribute__((used)) = "$VER: AmiPiHDD 1.0 (29.12.2026)";
static const char sd_name[] = "amigappc-sd.device", usb_name[] = "amigappc-usb.device";
static volatile uint32_t *const monitor = (volatile uint32_t *)0x00f70400;
#define COPIES "SYS:Storage/AmiPiHDD"
#define CD_TREE "Installation-Files/Extras/DiskImage"
#define CD_UNIT "4"                     /* the unit of ICD0, as the add-on's DEVS:DOSDrivers/ICD0 has it */

/* ponytail: 24 disks, 64 mounted partitions, the first 64 units of the USB driver; raise when a machine has more */
enum { DRIVES = 24, MOUNTS = 64, USB_PROBE = 64, ROWS = 2 * PARTS + 1, WIPE = 16, CHUNK = 128 };
enum { GID_DISK = 1, GID_LIST, GID_ADD, GID_CHANGE, GID_DELETE, GID_FORMAT, GID_APPLY, GID_UNDO, GID_NEW, GID_SAVE,
       GID_RESTORE, GID_CD, GID_EJECT, GID_EXTEND, GID_OK, GID_CANCEL };

struct drive { const char *device; uint32_t unit, blocks; char label[72]; };
struct mount { char dos[32], device[40]; uint32_t unit, first, blocks; };
struct row { int part; struct gap gap; };                               /* part -1: free space */
struct form { char name[32]; uint32_t mib, max; int system, boot, volume; int32_t pri; const char *systems[SYSTEMS + 2]; };

struct app {
    struct ExecIFace *e;
    struct DOSIFace *d;
    struct IntuitionIFace *in;
    struct ListBrowserIFace *lb;
    struct AslIFace *asl;
    struct IOStdReq *io, *probe;         /* the chosen disk; looking at units */
    struct Window *win;
    Object *window, *chooser, *state, *note, *list;
    Class *window_class, *layout, *button, *string, *integer, *chooser_class, *check, *label;
    struct List nodes;
    struct drive drive[DRIVES];
    const char *labels[DRIVES + 1];
    struct mount mount[MOUNTS];
    struct row row[ROWS];
    struct table disk, want, saved;
    const char *refused;                /* why the table on the disk is not one to change */
    const char *closed;                 /* why nothing is written to this disk */
    uint8_t *now, *a, *b;               /* the table's area as it is, and the two pictures of a change */
    BPTR cd;
    uint32_t caps;
    int open, drives, current, mounts, rows, trial, holds;
    char held[MOUNTS][36];              /* what this program took out of use and may give back */
    char sys[32], state_text[200], note_text[200], line[700], path[512];
};

static uint8_t sector[2048], check[BLOCK];

/* ---- small things ---- */

static uint32_t tag_set(struct app *a, Object *gadget, uint32_t tag, uint32_t value)
{
    struct TagItem tags[] = { { tag, value }, { TAG_END, 0 } };
    if (gadget) a->in->RefreshSetGadgetAttrsA(a->in, (struct Gadget *)gadget, a->win, 0, tags);
    return 0;
}

static void say(struct app *a, const char *words)
{
    text(a->note_text, a->note_text + sizeof(a->note_text) - 1, words);
    tag_set(a, a->note, GA_Text, (uint32_t)a->note_text);
}

/* 1 for the first button, 0 for the last */
static int ask(struct app *a, const char *body, const char *buttons)
{
    struct EasyStruct es = { sizeof(es), 0, (CONST_STRPTR)"AmiPiHDD", (CONST_STRPTR)"%s", (CONST_STRPTR)buttons, 0, 0 };
    const char *args[1] = { body };
    return a->in->EasyRequestArgs(a->in, a->win, &es, 0, args) == 1;
}

static int exists(struct app *a, const char *name)
{
    BPTR lock = a->d->Lock(a->d, name, SHARED_LOCK);
    if (lock) a->d->UnLock(a->d, lock);
    return lock != 0;
}

/* A command of the system, without a console. Its return code */
static int command(struct app *a, const char *words)
{
    BPTR in = a->d->Open(a->d, "NIL:", MODE_OLDFILE), out = a->d->Open(a->d, "NIL:", MODE_NEWFILE);
    struct TagItem tags[] = { { SYS_Input, (uint32)in }, { SYS_Output, (uint32)out }, { TAG_END, 0 } };
    int rc = in && out ? a->d->System(a->d, words, tags) : 20;
    if (in) a->d->Close(a->d, in);
    if (out) a->d->Close(a->d, out);
    return rc;
}

/* A file of the user's choice into a->path. 0 if none */
static int choose(struct app *a, const char *title, int save, const char *drawer)
{
    struct TagItem tags[] = { { ASLFR_Window, (uint32)a->win }, { ASLFR_SleepWindow, TRUE }, { ASLFR_TitleText, (uint32)title },
        { ASLFR_DoSaveMode, save }, { ASLFR_RejectIcons, TRUE }, { ASLFR_InitialDrawer, (uint32)drawer }, { TAG_END, 0 } };
    struct FileRequester *r = a->asl ? a->asl->AllocAslRequest(a->asl, ASL_FileRequest, tags) : 0;
    char *end = a->path + sizeof(a->path) - 1, *t = a->path;
    int ok = 0;

    if (r && a->asl->AslRequest(a->asl, r, 0) && r->fr_File && r->fr_File[0]) {
        t = text(t, end, r->fr_Drawer ? (const char *)r->fr_Drawer : "");
        if (t > a->path && t[-1] != ':' && t[-1] != '/') t = text(t, end, "/");
        t = text(t, end, (const char *)r->fr_File);
        ok = t < end;
    }
    if (r) a->asl->FreeAslRequest(a->asl, r);
    return ok;
}

/* ---- the disk ---- */

static int disk_io(struct app *a, int write, uint32_t block, uint32_t count, void *data)
{
    const uint64_t at = (uint64_t)block * BLOCK;
    const int wide = (at + (uint64_t)count * BLOCK - 1) >> 32 != 0;

    a->io->io_Command = wide ? (write ? NSCMD_TD_WRITE64 : NSCMD_TD_READ64) : (write ? CMD_WRITE : CMD_READ);
    a->io->io_Offset = (uint32_t)at; a->io->io_Actual = (uint32_t)(at >> 32);
    a->io->io_Length = count * BLOCK; a->io->io_Data = data; a->io->io_Flags = 0;
    return !a->e->DoIO(a->e, (struct IORequest *)a->io) && a->io->io_Actual == count * BLOCK;
}

static int disk_simple(struct app *a, uint32_t what)
{
    a->io->io_Command = what; a->io->io_Length = 0; a->io->io_Data = 0; a->io->io_Flags = 0; a->io->io_Actual = 0;
    return !a->e->DoIO(a->e, (struct IORequest *)a->io);
}

/* One block, and what the disk has afterwards */
static int disk_put(struct app *a, uint32_t block, const uint8_t *data)
{
    return disk_io(a, 1, block, 1, (void *)data) && disk_io(a, 0, block, 1, check) && bytes_same(check, data, BLOCK);
}

/* A unit of a driver: -1 if it does not open, 0 without a disk, 1 with a disk of *blocks blocks of 512 bytes */
static int unit_look(struct app *a, const char *device, uint32_t unit, uint32_t *blocks)
{
    struct DriveGeometry g;
    int disk;

    if (a->e->OpenDevice(a->e, device, unit, (struct IORequest *)a->probe, 0)) return -1;
    bytes_zero((uint8_t *)&g, sizeof(g));
    a->probe->io_Command = TD_GETGEOMETRY; a->probe->io_Data = &g; a->probe->io_Length = sizeof(g); a->probe->io_Flags = 0;
    disk = !a->e->DoIO(a->e, (struct IORequest *)a->probe) && g.dg_SectorSize == BLOCK && g.dg_TotalSectors;
    *blocks = g.dg_TotalSectors;
    a->e->CloseDevice(a->e, (struct IORequest *)a->probe);
    return disk;
}

/* How many USB disks are connected now */
static int usb_now(struct app *a)
{
    uint32_t blocks;
    int n = 0, got;
    for (uint32_t unit = 0; unit < USB_PROBE && (got = unit_look(a, usb_name, unit, &blocks)) >= 0; unit++) n += got;
    return n;
}

/* A unit of a driver into the list if a disk is there. 0 if the unit does not open */
static int drive_try(struct app *a, const char *device, uint32_t unit)
{
    struct drive *v = &a->drive[a->drives];
    uint32_t blocks = 0;
    const int got = a->drives == DRIVES ? -1 : unit_look(a, device, unit, &blocks);

    /* ponytail: a disk under 2 MiB is not listed, there is no room on it for a table and a partition */
    if (got == 1 && blocks >= 2 * AREA) {
        char *end = v->label + sizeof(v->label) - 1, *t = v->label;
        v->device = device; v->unit = unit; v->blocks = blocks;
        if (device == usb_name) t = text_number(text(t, end, "USB disk "), end, unit);
        else if (!unit) t = text(t, end, "System disk");
        else t = text_number(text(t, end, "Further disk "), end, unit - 1);
        t = text(t, end, ", ");
        size_text(t, end, (uint64_t)v->blocks * BLOCK);
        a->labels[a->drives++] = v->label;
    }
    return got >= 0;
}

/* What AmigaOS has mounted from disks, and the device the system started from */
static void mounts_read(struct app *a)
{
    static char names[MOUNTS][32];
    int n = 0;
    BPTR lock;
    struct DosList *dl = a->d->LockDosList(a->d, LDF_DEVICES | LDF_READ);

    while ((dl = a->d->NextDosEntry(a->d, dl, LDF_DEVICES)) && n < MOUNTS) {
        const uint8_t *name = BADDR(dl->dol_Name);
        unsigned i = 0;
        if (!name || !name[0] || name[0] > 30) continue;
        for (; i < name[0]; i++) names[n][i] = name[1 + i];
        names[n][i] = ':'; names[n][i + 1] = 0;
        n++;
    }
    a->d->UnLockDosList(a->d, LDF_DEVICES | LDF_READ);
    a->mounts = 0;
    for (int i = 0; i < n; i++) {
        struct FileSystemData *fsd = a->d->GetDiskFileSystemData(a->d, names[i]);
        struct mount *m = &a->mount[a->mounts];
        if (!fsd) continue;                             /* not a file system on a disk */
        if (fsd->fsd_DeviceName && fsd->fsd_Environment && fsd->fsd_Environment->de_TableSize >= 10) {
            const uint32_t *env = (const uint32_t *)fsd->fsd_Environment, cyl = env[3] * env[5];
            names[i][31] = 0;
            text(m->dos, m->dos + sizeof(m->dos) - 1, names[i]);
            text(m->device, m->device + sizeof(m->device) - 1, (const char *)fsd->fsd_DeviceName);
            m->unit = fsd->fsd_DeviceUnit; m->first = env[9] * cyl; m->blocks = (env[10] - env[9] + 1) * cyl;
            a->mounts++;
        }
        a->d->FreeDiskFileSystemData(a->d, fsd);
    }
    a->sys[0] = 0;
    if ((lock = a->d->Lock(a->d, "SYS:", SHARED_LOCK))) {
        a->d->DevNameFromLock(a->d, lock, a->sys, sizeof(a->sys), DN_DEVICEONLY);
        a->d->UnLock(a->d, lock);
    }
}

static int on_drive(const struct app *a, const struct mount *m)
{
    const struct drive *v = &a->drive[a->current];
    /* the USB driver gives the system other unit numbers than the ones opened here: any USB disk counts */
    return name_same(m->device, v->device) && (v->device == usb_name || m->unit == v->unit);
}

/* The mounted partition which is number i of the table on the disk, with the place and the size the table has:
   0 if AmigaOS has not mounted it, or has it from a table of before */
static const struct mount *mounted(const struct app *a, int i)
{
    const uint32_t first = a->disk.part[i].low * a->disk.cyl_blocks;
    const uint32_t blocks = (a->disk.part[i].high - a->disk.part[i].low + 1) * a->disk.cyl_blocks;
    for (int k = 0; k < a->mounts; k++)
        if (on_drive(a, &a->mount[k]) && a->mount[k].first == first && a->mount[k].blocks == blocks) return &a->mount[k];
    return 0;
}

/* Which partition of the table on the disk a mount of this disk is, -1 if none: AmigaOS has it from another table */
static int part_of(const struct app *a, const struct mount *m)
{
    for (int i = 0; i < a->disk.count; i++) if (mounted(a, i) == m) return i;
    return -1;
}

/* Number i of the table on the disk is a partition the machine starts from: the one the firmware reads the kernel
   from (DH0 of the system disk), and the one AmigaOS started from */
static int precious(const struct app *a, int i)
{
    const struct drive *v = &a->drive[a->current];
    const struct mount *m = mounted(a, i);
    return (v->device == sd_name && !v->unit && name_same(a->disk.part[i].name, "DH0")) || (m && name_same(m->dos, a->sys));
}

/* Whether number i of the table on the disk keeps its files in the changed table */
static int stays(const struct app *a, int i)
{
    for (int k = 0; k < a->want.count; k++)
        if (a->want.part[k].from == i) return part_kept(&a->disk, &a->want.part[k]);
    return 0;
}

static int changed(const struct app *a)
{
    if (a->want.count != a->disk.count) return 1;
    for (int i = 0; i < a->want.count; i++) {
        const struct part *p = &a->want.part[i], *old = &a->disk.part[i];
        if (p->from != i || !part_kept(&a->disk, p) || !name_same(p->name, old->name) || p->flags != old->flags ||
            p->pri != old->pri) return 1;
    }
    return 0;
}

/* The firmware's gate: a command, then its answer. 1 if the firmware did it */
static int gate(struct app *a, unsigned code, unsigned unit)
{
    monitor[DM_COMMAND] = dm_command(code, unit);
    for (int i = 0; i < 1500; i++) {                    /* half a minute */
        const uint32_t status = monitor[DM_STATUS];
        if (status != DM_BUSY) return status == DM_OK;
        a->d->Delay(a->d, 1);
    }
    return 0;
}

static int is_card(const struct app *a) { return a->drive[a->current].device == sd_name; }
static void show(struct app *a);

/* which USB disk a mounted partition is on is not known here: with two of them one could be taken for the other */
static const char one_usb[] = "More than one USB disk is connected. Leave only the one to change connected and restart.";

/* The chosen disk: its table, its mounted partitions, and whether it may be written */
static void drive_load(struct app *a)
{
    const struct drive *v = &a->drive[a->current];
    int ok;

    if (a->open) a->e->CloseDevice(a->e, (struct IORequest *)a->io);
    a->open = !a->e->OpenDevice(a->e, v->device, v->unit, (struct IORequest *)a->io, 0);
    ok = a->open;
    bytes_zero(a->now, AREA * BLOCK);
    for (uint32_t at = 0; ok && at < AREA; at += CHUNK) ok = disk_io(a, 0, at, CHUNK, a->now + at * BLOCK);
    a->closed = 0;
    a->refused = ok ? table_read(a->now, AREA, &a->disk) : "The disk cannot be read.";
    if (!a->refused && (uint64_t)a->disk.cylinders * a->disk.cyl_blocks > v->blocks) a->refused = "The partition table is for a larger disk.";
    if (a->refused) a->disk.count = a->disk.fs_count = 0;
    a->want = a->disk;
    if (!ok) a->closed = a->refused;
    else if (disk_simple(a, TD_PROTSTATUS) && a->io->io_Actual) a->closed = "The disk is write-protected.";
    else if (is_card(a) && !(a->caps & DM_GATE))
        a->closed = "This firmware of AmiPi Direct keeps the partition table of the card closed: it is shown, not changed.";
    else if (!is_card(a) && usb_now(a) != 1) a->closed = one_usb;
    mounts_read(a);
}

/* Before anything is written: AmigaOS's mounts as they are now, the partition it started from among them, a USB
   disk alone, and the disk still as it was read. 0 with the reason in the note */
static int ready(struct app *a)
{
    static uint8_t chunk[CHUNK * BLOCK];
    const struct drive *v = &a->drive[a->current];
    uint32_t blocks = 0;
    int known = 0, ok;

    mounts_read(a);
    for (int i = 0; i < a->mounts; i++) known |= name_same(a->mount[i].dos, a->sys);
    if (!known) { say(a, "Which partition AmigaOS started from cannot be told: nothing is written."); return 0; }
    if (!is_card(a) && usb_now(a) != 1) { say(a, one_usb); return 0; }
    ok = unit_look(a, v->device, v->unit, &blocks) == 1 && blocks == v->blocks;
    for (uint32_t at = 0; ok && at < AREA; at += CHUNK)
        ok = disk_io(a, 0, at, CHUNK, chunk) && bytes_same(chunk, a->now + at * BLOCK, CHUNK * BLOCK);
    if (ok) return 1;
    drive_load(a);
    show(a);
    say(a, "The disk is not as it was when it was read. It is read again: look at it, then repeat.");
    return 0;
}

/* ---- the window ---- */

static void show(struct app *a)
{
    struct gap gaps[PARTS + 1];
    const int free_runs = a->refused ? 0 : table_gaps(&a->want, gaps, PARTS + 1);
    char *end = a->state_text + sizeof(a->state_text) - 1, *t = a->state_text;
    uint64_t free_blocks = 0;
    struct Node *node;

    a->rows = 0;
    for (int i = 0; i < a->want.count; i++) a->row[a->rows++].part = i;
    for (int i = 0; i < free_runs; i++) {
        a->row[a->rows].part = -1; a->row[a->rows++].gap = gaps[i];
        free_blocks += (uint64_t)(gaps[i].high - gaps[i].low + 1) * a->want.cyl_blocks;
    }
    for (int i = 1; i < a->rows; i++) {                 /* in the order they lie on the disk */
        const struct row r = a->row[i];
        const uint32_t low = r.part < 0 ? r.gap.low : a->want.part[r.part].low;
        int k = i;
        for (; k > 0 && (a->row[k - 1].part < 0 ? a->row[k - 1].gap.low : a->want.part[a->row[k - 1].part].low) > low; k--)
            a->row[k] = a->row[k - 1];
        a->row[k] = r;
    }
    tag_set(a, a->list, LISTBROWSER_Labels, ~0u);
    a->lb->FreeListBrowserList(a->lb, &a->nodes);
    for (int i = 0; i < a->rows; i++) {
        const struct row *r = &a->row[i];
        const struct part *p = r->part < 0 ? 0 : &a->want.part[r->part];
        char size[16], type[24], volume[40], state[64];
        const uint32_t cyls = p ? p->high - p->low + 1 : r->gap.high - r->gap.low + 1;

        size_text(size, size + sizeof(size) - 1, (uint64_t)cyls * a->want.cyl_blocks * BLOCK);
        type[0] = volume[0] = state[0] = 0;
        if (!p) text(state, state + sizeof(state) - 1, "free");
        else {
            const struct mount *m = p->from >= 0 ? mounted(a, p->from) : 0;
            dostype_text(type, type + sizeof(type) - 1, p->dostype);
            if (m && part_kept(&a->disk, p)) {
                BPTR lock = a->d->Lock(a->d, m->dos, SHARED_LOCK);
                if (lock && a->d->NameFromLock(a->d, lock, volume, sizeof(volume))) {
                    for (char *c = volume; *c; c++) if (*c == ':') *c = 0;
                } else text(volume, volume + sizeof(volume) - 1, "(not formatted)");
                if (lock) a->d->UnLock(a->d, lock);
            }
            text(state, state + sizeof(state) - 1,
                 p->from == NEW ? "new, not written" : p->from == BACK ? "from the copy, not written" :
                 !part_kept(&a->disk, p) ? "changed: its files will be lost" :
                 precious(a, p->from) ? "the system starts from it" : m ? "in use" : "not mounted");
        }
        struct TagItem tags[] = {
            { LBNA_Column, 0 }, { LBNCA_CopyText, TRUE }, { LBNCA_Text, (uint32_t)(p ? p->name : "") },
            { LBNA_Column, 1 }, { LBNCA_CopyText, TRUE }, { LBNCA_Text, (uint32_t)volume },
            { LBNA_Column, 2 }, { LBNCA_CopyText, TRUE }, { LBNCA_Text, (uint32_t)type },
            { LBNA_Column, 3 }, { LBNCA_CopyText, TRUE }, { LBNCA_Text, (uint32_t)size },
            { LBNA_Column, 4 }, { LBNCA_CopyText, TRUE }, { LBNCA_Text, (uint32_t)state },
            { TAG_END, 0 } };
        if ((node = a->lb->AllocListBrowserNodeA(a->lb, 5, tags))) a->e->AddTail(a->e, &a->nodes, node);
    }
    tag_set(a, a->list, LISTBROWSER_Labels, (uint32_t)&a->nodes);
    if (a->refused) t = text(t, end, a->refused);
    else {
        t = text(text_number(t, end, a->want.count), end, a->want.count == 1 ? " partition, " : " partitions, ");
        size_text(t, end, free_blocks * BLOCK);
        while (*t) t++;
        t = text(t, end, changed(a) ? " free. The changes are NOT written yet." : " free.");
    }
    tag_set(a, a->state, GA_Text, (uint32_t)a->state_text);
}

/* The row chosen in the list, 0 if none */
static const struct row *chosen(struct app *a)
{
    uint32 selected = ~0u;
    a->in->GetAttr(a->in, LISTBROWSER_Selected, a->list, &selected);
    return selected < (uint32_t)a->rows ? &a->row[selected] : 0;
}

static Object *object(struct app *a, Class *class, struct TagItem *tags) { return a->in->NewObjectA(a->in, class, 0, tags); }

static Object *text_line(struct app *a, const char *words)
{
    struct TagItem tags[] = { { GA_ReadOnly, TRUE }, { GA_Underscore, 0 }, { GA_Text, (uint32_t)words }, { BUTTON_BevelStyle, BVS_NONE },
        { BUTTON_Transparent, TRUE }, { BUTTON_Justification, BCJ_LEFT }, { TAG_END, 0 } };
    return object(a, a->button, tags);
}

static Object *push(struct app *a, uint32_t id, const char *words)
{
    struct TagItem tags[] = { { GA_ID, id }, { GA_RelVerify, TRUE }, { GA_Text, (uint32_t)words }, { TAG_END, 0 } };
    return object(a, a->button, tags);
}

static Object *labelled(struct app *a, const char *words)
{
    struct TagItem tags[] = { { LABEL_Text, (uint32_t)words }, { TAG_END, 0 } };
    return object(a, a->label, tags);
}

static Object *row_of(struct app *a, Object *one, Object *two, Object *three, Object *four, Object *five)
{
    Object *all[5] = { one, two, three, four, five };
    struct TagItem tags[6], *t = tags;
    for (int i = 0; i < 5; i++) if (all[i]) *t++ = (struct TagItem){ LAYOUT_AddChild, (uint32_t)all[i] };
    *t = (struct TagItem){ TAG_END, 0 };
    return object(a, a->layout, tags);
}

/* The values of a partition (or only a volume name) in a window of their own. 1 if the user says OK */
static int dialog(struct app *a, const char *title, struct form *f)
{
    char range[48], *end = range + sizeof(range) - 1;
    struct TagItem name_tags[] = { { GA_ID, 0 }, { GA_TabCycle, TRUE }, { STRINGA_MaxChars, 31 }, { STRINGA_TextVal, (uint32_t)f->name }, { TAG_END, 0 } };
    struct TagItem size_tags[] = { { GA_ID, 0 }, { GA_TabCycle, TRUE }, { INTEGER_Number, f->mib }, { INTEGER_Minimum, 1 },
        { INTEGER_Maximum, f->max }, { INTEGER_MaxChars, 10 }, { TAG_END, 0 } };
    struct TagItem system_tags[] = { { GA_ID, 0 }, { CHOOSER_PopUp, TRUE }, { CHOOSER_LabelArray, (uint32_t)f->systems }, { CHOOSER_Selected, f->system }, { TAG_END, 0 } };
    struct TagItem boot_tags[] = { { GA_ID, 0 }, { GA_Text, (uint32_t)"The system may start from it" }, { GA_Selected, f->boot }, { TAG_END, 0 } };
    struct TagItem pri_tags[] = { { GA_ID, 0 }, { GA_TabCycle, TRUE }, { INTEGER_Number, f->pri }, { INTEGER_Minimum, -128 },
        { INTEGER_Maximum, 127 }, { INTEGER_MaxChars, 5 }, { TAG_END, 0 } };
    Object *name = object(a, a->string, name_tags), *size = 0, *system = 0, *boot = 0, *pri = 0, *window = 0, *main;
    struct TagItem tags[24], *t = tags;
    int result = 0;

    text(text_number(text(range, end, "Size in MB (1 to "), end, f->max), end, ")");
    *t++ = (struct TagItem){ LAYOUT_Orientation, LAYOUT_ORIENT_VERT };
    *t++ = (struct TagItem){ LAYOUT_SpaceOuter, TRUE };
    *t++ = (struct TagItem){ LAYOUT_AddChild, (uint32_t)name };
    *t++ = (struct TagItem){ CHILD_Label, (uint32_t)labelled(a, f->volume ? "Volume name" : "Device name") };
    if (!f->volume) {
        size = object(a, a->integer, size_tags); system = object(a, a->chooser_class, system_tags);
        boot = object(a, a->check, boot_tags); pri = object(a, a->integer, pri_tags);
        *t++ = (struct TagItem){ LAYOUT_AddChild, (uint32_t)size };
        *t++ = (struct TagItem){ CHILD_Label, (uint32_t)labelled(a, range) };
        *t++ = (struct TagItem){ LAYOUT_AddChild, (uint32_t)system };
        *t++ = (struct TagItem){ CHILD_Label, (uint32_t)labelled(a, "File system") };
        *t++ = (struct TagItem){ LAYOUT_AddChild, (uint32_t)boot };
        *t++ = (struct TagItem){ LAYOUT_AddChild, (uint32_t)pri };
        *t++ = (struct TagItem){ CHILD_Label, (uint32_t)labelled(a, "Start priority") };
    }
    *t++ = (struct TagItem){ LAYOUT_AddChild, (uint32_t)row_of(a, push(a, GID_OK, "OK"), push(a, GID_CANCEL, "Cancel"), 0, 0, 0) };
    *t = (struct TagItem){ TAG_END, 0 };
    main = object(a, a->layout, tags);
    struct TagItem window_tags[] = { { WA_Title, (uint32_t)title }, { WA_DragBar, TRUE }, { WA_CloseGadget, TRUE },
        { WA_DepthGadget, TRUE }, { WA_Activate, TRUE }, { WA_InnerWidth, 380 }, { WINDOW_Position, WPOS_CENTERSCREEN },
        { WINDOW_Layout, (uint32_t)main }, { TAG_END, 0 } };
    if (name && main && (f->volume || (size && system && boot && pri))) window = object(a, a->window_class, window_tags);
    if (window) {
        uint32 open = WM_OPEN, mask = 0, value = 0;
        int16 code = 0;
        struct wmHandle handle = { WM_HANDLEINPUT, &code };
        int running = a->in->IDoMethodA(a->in, window, (Msg)&open) != 0;

        a->in->GetAttr(a->in, WINDOW_SigMask, window, &mask);
        while (running) {
            uint32 result_code;
            if (a->e->Wait(a->e, mask | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) break;
            while ((result_code = a->in->IDoMethodA(a->in, window, (Msg)&handle)) != WMHI_LASTMSG) {
                if ((result_code & WMHI_CLASSMASK) == WMHI_CLOSEWINDOW) running = 0;
                else if ((result_code & WMHI_CLASSMASK) == WMHI_GADGETUP && (result_code & WMHI_GADGETMASK) == GID_CANCEL) running = 0;
                else if ((result_code & WMHI_CLASSMASK) == WMHI_GADGETUP && (result_code & WMHI_GADGETMASK) == GID_OK) {
                    a->in->GetAttr(a->in, STRINGA_TextVal, name, &value);
                    text(f->name, f->name + sizeof(f->name) - 1, value ? (const char *)value : "");
                    if (!f->volume) {
                        a->in->GetAttr(a->in, INTEGER_Number, size, &value); f->mib = value;
                        a->in->GetAttr(a->in, CHOOSER_Selected, system, &value); f->system = value;
                        a->in->GetAttr(a->in, GA_Selected, boot, &value); f->boot = value != 0;
                        a->in->GetAttr(a->in, INTEGER_Number, pri, &value); f->pri = (int32_t)value;
                    }
                    result = 1; running = 0;
                }
            }
        }
        a->in->DisposeObject(a->in, window);            /* the window takes its layout and gadgets with it */
    }
    return result;
}

/* ---- changes of the table, in memory ---- */

static int name_taken(void *context, const char *name)
{
    /* a device, a volume or an assign of that name */
    struct app *a = context;
    struct DosList *dl = a->d->LockDosList(a->d, LDF_ALL | LDF_READ);
    const int found = a->d->FindDosEntry(a->d, dl, name, LDF_ALL) != 0;
    a->d->UnLockDosList(a->d, LDF_ALL | LDF_READ);
    return found;
}

/* The file system of a form as a type; 0 with the reason in the note if it is not to be had */
static uint32_t form_type(struct app *a, const struct form *f, uint32_t as_it_is)
{
    const uint32_t type = f->system < SYSTEMS ? systems[f->system].type : as_it_is;
    /* a partition for SFS in the table of the disk the firmware presents stopped the start of AmigaOS in a trial of
       AmiPi Direct (docs/N6-N7.md): on the card it stays off until a trial on the hardware shows it is safe */
    if (is_card(a) && !a->trial && type != as_it_is && (type >> 8) == 0x534653) {
        say(a, "On the card SFS is switched off until it is tried on this hardware. Use FFS, or SFS on a USB disk.");
        return 0;
    }
    return type;
}

static void form_systems(struct form *f, uint32_t type, char *other, char *end)
{
    int i = 0;
    f->system = SYSTEMS;
    for (; i < SYSTEMS; i++) { f->systems[i] = systems[i].name; if (systems[i].type == type) f->system = i; }
    if (f->system == SYSTEMS) {                         /* a type this program has no name for: it can stay */
        dostype_text(text(other, end, "As it is: "), end, type);
        f->systems[i++] = other;
    }
    f->systems[i] = 0;
}

static const char may_start[] = "With a higher priority than the present system partition, AmigaOS starts from this one once it has a system.";

static int can_change(struct app *a)
{
    if (a->refused) { say(a, "This disk has no partition table to change. \"New table\" makes one."); return 0; }
    if (a->closed) { say(a, a->closed); return 0; }
    return 1;
}

static void add(struct app *a)
{
    const struct row *r = chosen(a);
    struct gap gap = { 0, 0 }, gaps[PARTS + 1];
    struct form f = { .system = 0 };
    char other[32];
    uint32_t type;
    int index;

    if (!can_change(a)) return;
    if (r && r->part < 0) gap = r->gap;
    else {                                              /* no free space chosen: the largest */
        const int n = table_gaps(&a->want, gaps, PARTS + 1);
        for (int i = 0; i < n; i++) if (!gap.high || gaps[i].high - gaps[i].low > gap.high - gap.low) gap = gaps[i];
        if (!n) { say(a, "The disk has no free space. Make a partition smaller or delete one first."); return; }
    }
    name_free(&a->want, name_taken, a, f.name);
    f.max = f.mib = mib_of_cyl(&a->want, gap.high - gap.low + 1);
    if (!f.max) f.max = f.mib = 1;
    form_systems(&f, systems[0].type, other, other + sizeof(other) - 1);
    if (!dialog(a, "New partition", &f) || !(type = form_type(a, &f, 0))) return;
    if ((index = table_add(&a->want, &gap, f.mib >= f.max ? 0xffffffffu : cyl_of_mib(&a->want, f.mib), f.name, type)) < 0) {
        say(a, "The table is full."); return;
    }
    a->want.part[index].flags = f.boot ? PART_BOOTABLE : 0;
    a->want.part[index].pri = f.pri;
    const char *why = name_taken(a, f.name) ? "AmigaOS has a device of this name already." : table_check(&a->want);
    if (why) { table_delete(&a->want, index); say(a, why); return; }
    say(a, f.boot ? may_start : "");
    show(a);
}

/* The partition chosen in the list, as a number of the changed table; -1 with the reason in the note */
static int chosen_part(struct app *a, int may_be_precious)
{
    const struct row *r = chosen(a);
    if (!r || r->part < 0) { say(a, "Choose a partition in the list first."); return -1; }
    if (!may_be_precious && a->want.part[r->part].from >= 0 && precious(a, a->want.part[r->part].from)) {
        say(a, "The system starts from this partition: it stays as it is."); return -1;
    }
    return r->part;
}

static void change(struct app *a)
{
    int k;
    struct form f = { .system = 0 };
    char other[32];
    uint32_t type, room, cyls;

    if (!can_change(a) || (k = chosen_part(a, 0)) < 0) return;
    struct part *p = &a->want.part[k];
    room = a->want.hi_cyl;
    for (int i = 0; i < a->want.count; i++)
        if (i != k && a->want.part[i].low > p->low && a->want.part[i].low - 1 < room) room = a->want.part[i].low - 1;
    cyls = p->high - p->low + 1;
    text(f.name, f.name + sizeof(f.name) - 1, p->name);
    f.mib = mib_of_cyl(&a->want, cyls); f.max = mib_of_cyl(&a->want, room - p->low + 1);
    if (!f.mib) f.mib = 1;
    if (f.max < f.mib) f.max = f.mib;
    f.boot = (p->flags & PART_BOOTABLE) != 0; f.pri = p->pri;
    form_systems(&f, p->dostype, other, other + sizeof(other) - 1);
    const uint32_t shown = f.mib;
    if (!dialog(a, "Change the partition", &f) || !(type = form_type(a, &f, p->dostype))) return;
    a->saved = a->want;                                 /* to go back to if the values are refused */
    if (f.mib != shown) table_resize(&a->want, k, f.mib >= f.max ? room - p->low + 1 : cyl_of_mib(&a->want, f.mib));
    const int renamed = !name_same(f.name, p->name);
    text(p->name, p->name + sizeof(p->name) - 1, f.name);
    p->dostype = type; p->pri = f.pri;
    p->flags = (p->flags & ~(uint32_t)PART_BOOTABLE) | (f.boot ? PART_BOOTABLE : 0);
    const char *why = renamed && name_taken(a, f.name) ? "AmigaOS has a device of this name already." : table_check(&a->want);
    if (why) { a->want = a->saved; say(a, why); return; }
    say(a, !part_kept(&a->disk, p) && p->from >= 0 ? "The size or file system is changed: this partition loses its files when the changes are written." :
           f.boot ? may_start : "");
    show(a);
}

static void delete(struct app *a)
{
    int k;
    if (!can_change(a) || (k = chosen_part(a, 0)) < 0) return;
    table_delete(&a->want, k);
    say(a, "Nothing is deleted on the disk until \"Write changes\".");
    show(a);
}

/* ---- writing ---- */

/* The copy of the table as it is on the disk, in a file. 1 if all of it is written */
static int copy_write(struct app *a, const char *name)
{
    const int32 length = (a->refused ? AREA : a->disk.high + 1) * BLOCK;      /* without a table: all of its area */
    BPTR f = a->d->Open(a->d, name, MODE_NEWFILE);
    int ok = 0;
    if (f) { ok = a->d->Write(a->d, f, a->now, length) == length; ok &= a->d->Close(a->d, f) != 0; }
    return ok;
}

/* The copy made before every write: SYS:Storage/AmiPiHDD/card-0-<blocks>.rdb, the one before it as .old */
static int copy_keep(struct app *a)
{
    const struct drive *v = &a->drive[a->current];
    char name[96], old[104], *end = name + sizeof(name) - 1, *t;
    BPTR lock = a->d->CreateDirTree(a->d, COPIES);
    if (lock) a->d->UnLock(a->d, lock);
    t = text_number(text(text(text(name, end, COPIES "/"), end, is_card(a) ? "card" : "usb"), end, "-"), end, v->unit);
    text(text_number(text(t, end, "-"), end, v->blocks), end, ".rdb");
    text(text(old, old + sizeof(old) - 1, name), old + sizeof(old) - 1, ".old");
    if (exists(a, name)) { a->d->Delete(a->d, old); a->d->Rename(a->d, name, old); }
    return copy_write(a, name);
}

static void release(struct app *a)
{
    while (a->holds) a->d->Inhibit(a->d, a->held[--a->holds], DOSFALSE);
}

/* A mounted partition goes out of use before it is written over. 0, with all given back, if AmigaOS refuses */
static int hold(struct app *a, const struct mount *m)
{
    if (name_same(m->dos, a->sys)) {
        release(a);
        say(a, "AmigaOS started from this disk: what it started from stays as it is. Nothing is written.");
        return 0;
    }
    if (a->d->Inhibit(a->d, m->dos, DOSTRUE)) {
        text(a->held[a->holds], a->held[a->holds] + 35, m->dos);
        a->holds++;
        return 1;
    }
    release(a);
    text(text(a->line, a->line + sizeof(a->line) - 1, m->dos), a->line + sizeof(a->line) - 1,
         " is in use and AmigaOS does not let it go. Close what uses it; nothing is written.");
    say(a, a->line);
    return 0;
}

/* All that AmigaOS has mounted from this disk goes out of use: the whole disk is written over. 0 if it cannot */
static int hold_all(struct app *a)
{
    for (int i = 0; i < a->mounts; i++) if (on_drive(a, &a->mount[i]) && !hold(a, &a->mount[i])) return 0;
    return 1;
}

static void apply(struct app *a)
{
    static uint8_t zero[WIPE * BLOCK];
    const struct drive *v = &a->drive[a->current];
    char *end = a->line + sizeof(a->line) - 1, *t = a->line;
    struct plan plan;
    const char *why;
    uint32_t block, n = 0;
    int image, lost = 0, ok = 1;

    if (!can_change(a)) return;
    if (!changed(a)) { say(a, "Nothing is changed."); return; }
    for (int i = 0; i < a->disk.count; i++)
        if (precious(a, i) && !table_keeps(&a->disk, &a->want, i)) { say(a, "The partition the system starts from stays as it is."); return; }
    if ((why = table_images(a->now, &a->disk, &a->want, a->a, a->b, &plan))) { say(a, why); return; }

    t = text(t, end, "Write the new partition table to this disk?\n");
    t = text(t, end, v->label);
    for (int i = 0; i < a->disk.count; i++) if (!stays(a, i)) {
        t = text(t, end, lost++ ? ", " : "\n\nThese partitions and ALL FILES on them will be lost:\n");
        t = text(t, end, a->disk.part[i].name);
    }
    if (!lost) t = text(t, end, "\n\nNo partition on the disk loses its files.");
    /* SFS on the card only with TRIAL, also when it comes back from a copy (see form_type) */
    for (int i = 0; i < a->want.count; i++) {
        const struct part *p = &a->want.part[i];
        if (is_card(a) && !a->trial && (p->dostype >> 8) == 0x534653 && !(p->from >= 0 && part_kept(&a->disk, p))) {
            say(a, "On the card SFS is switched off until it is tried on this hardware: a partition here asks for it.");
            return;
        }
    }
    if (!ask(a, a->line, "Write|Cancel") || !ready(a)) return;

    /* out of use: every mount of this disk except the partitions which keep their files where they are */
    for (int i = 0; i < a->mounts; i++) {
        const int part = on_drive(a, &a->mount[i]) ? part_of(a, &a->mount[i]) : -1;
        if (on_drive(a, &a->mount[i]) && (part < 0 || !stays(a, part)) && !hold(a, &a->mount[i])) return;
    }
    if (!copy_keep(a)) {
        release(a);
        say(a, "The copy of the old table cannot be put in " COPIES ": nothing is written.");
        return;
    }
    if (is_card(a) && !gate(a, DM_BEGIN, v->unit)) {
        release(a);
        say(a, "The firmware did not open the partition table of the card: nothing is written.");
        return;
    }
    /* the start of what is new first: a file system of an earlier partition there must not be taken for this one */
    for (int i = 0; ok && i < a->want.count; i++) {
        const struct part *p = &a->want.part[i];
        const uint64_t size = (uint64_t)(p->high - p->low + 1) * a->want.cyl_blocks;
        if (p->from == NEW || (p->from >= 0 && !part_kept(&a->disk, p)))
            ok = disk_io(a, 1, p->low * a->want.cyl_blocks, size < WIPE ? (uint32_t)size : WIPE, zero);
    }
    for (; ok && plan_step(&plan, n, &block, &image); n++) {
        /* block 0 puts a set of blocks in force: they are on the disk before it, and it is before what follows */
        if (!block) ok = disk_simple(a, CMD_UPDATE);
        ok = ok && disk_put(a, block, (image ? a->b : a->a) + block * BLOCK);
        if (ok && !block) ok = disk_simple(a, CMD_UPDATE);
    }
    disk_simple(a, CMD_UPDATE);
    if (is_card(a) && !gate(a, ok ? DM_END : DM_ABORT, v->unit)) ok = 0;
    a->holds = 0;                                       /* what lost its files stays out of use until the restart */
    drive_load(a);
    show(a);
    say(a, ok ? "Written and read back. Restart the Amiga now; after that, format the new partitions here." :
                "The change stopped. The table on the disk is whole and is shown here; restart the Amiga before going on.");
}

static void undo(struct app *a)
{
    a->want = a->disk;
    say(a, "");
    show(a);
}

/* An empty table on a disk which has none (or one this program cannot change) */
static void new_table(struct app *a)
{
    const struct drive *v = &a->drive[a->current];
    char *end = a->line + sizeof(a->line) - 1;
    int ok = 1;

    if (a->closed) { say(a, a->closed); return; }
    if (!a->refused) { say(a, "This disk has a partition table. Delete its partitions instead."); return; }
    if (is_card(a) && !v->unit) { say(a, "The system disk keeps its table."); return; }
    text(text(text(a->line, end, "Make an empty Amiga partition table on this disk?\n"), end, v->label), end,
         "\n\nEVERYTHING on this disk will be lost: the partitions of any system and all their files.");
    if (!ask(a, a->line, "Make the table|Cancel") || !ready(a) || !hold_all(a)) return;
    if (!copy_keep(a)) { release(a); say(a, "The copy of the start of the disk cannot be put in " COPIES ": nothing is written."); return; }
    if (!table_new(a->a, v->blocks)) { release(a); say(a, "The disk is too small."); return; }
    if (is_card(a) && !gate(a, DM_BEGIN, v->unit)) { release(a); say(a, "The firmware did not open this disk: nothing is written."); return; }
    bytes_zero(a->a + BLOCK, 15 * BLOCK);
    for (uint32_t i = 15; ok && i; i--) ok = disk_put(a, i, a->a + i * BLOCK);
    ok = ok && disk_simple(a, CMD_UPDATE) && disk_put(a, 0, a->a);                      /* block 0 last */
    disk_simple(a, CMD_UPDATE);
    if (is_card(a) && !gate(a, ok ? DM_END : DM_ABORT, v->unit)) ok = 0;
    a->holds = 0;
    drive_load(a);
    show(a);
    say(a, ok ? "The disk has an empty table. Add partitions, write them, restart the Amiga, then format them here." :
                "The table could not be written. Restart the Amiga before going on.");
}

static void save(struct app *a)
{
    if (a->refused) { say(a, "This disk has no partition table to copy."); return; }
    if (!choose(a, "Save a copy of the partition table as", 1, COPIES)) return;
    say(a, copy_write(a, a->path) ? "The copy of the table is saved." : "The copy could not be written.");
}

/* A copy of a table: its partitions become the change to write. On a disk whose table is damaged, the copy itself */
static void restore(struct app *a)
{
    BPTR f;
    int32 got = 0;
    const char *why;

    if (a->closed) { say(a, a->closed); return; }
    if (!choose(a, "The copy of the partition table to bring back", 0, COPIES)) return;
    bytes_zero(a->b, AREA * BLOCK);
    if ((f = a->d->Open(a->d, a->path, MODE_OLDFILE))) { got = a->d->Read(a->d, f, a->b, AREA * BLOCK); a->d->Close(a->d, f); }
    if (got < BLOCK || got % BLOCK || (why = table_read(a->b, AREA, &a->saved))) { say(a, "This file is not a copy of a partition table."); return; }
    if ((uint64_t)a->saved.cylinders * a->saved.cyl_blocks > a->drive[a->current].blocks) { say(a, "The copy is of a larger disk."); return; }
    if (!a->refused) {
        if (!table_restore(&a->disk, &a->saved, &a->want)) { a->want = a->disk; say(a, "The copy is of another disk."); return; }
        show(a);
        say(a, "The partitions of the copy are shown. \"Write changes\" puts them on the disk.");
        return;
    }
    if (is_card(a) && !a->drive[a->current].unit) { say(a, "The system disk keeps its table."); return; }
    if (!ask(a, "The table on this disk cannot be read. Write the copy in its place?\n\nPartitions the copy does not have are lost.", "Write the copy|Cancel") || !ready(a) || !hold_all(a)) return;
    if (!copy_keep(a)) { release(a); say(a, "The copy of the start of the disk cannot be put in " COPIES ": nothing is written."); return; }
    int ok = !is_card(a) || gate(a, DM_BEGIN, a->drive[a->current].unit);
    if (!ok) release(a);
    for (uint32_t i = a->saved.high; ok && i; i--) ok = disk_put(a, i, a->b + i * BLOCK);
    ok = ok && disk_simple(a, CMD_UPDATE) && disk_put(a, 0, a->b);                      /* block 0 last */
    disk_simple(a, CMD_UPDATE);
    if (is_card(a) && !gate(a, ok ? DM_END : DM_ABORT, a->drive[a->current].unit)) ok = 0;
    a->holds = 0;
    drive_load(a);
    show(a);
    say(a, ok ? "The copy is on the disk. Restart the Amiga now." : "The copy could not be written.");
}

/* AmigaOS has a partition of this disk mounted which the table on the disk does not have: it works from a table
   of before, and what it writes there would not land where the table says */
static int stale(struct app *a)
{
    for (int i = 0; i < a->mounts; i++) if (on_drive(a, &a->mount[i]) && part_of(a, &a->mount[i]) < 0) {
        say(a, "AmigaOS still works from an earlier table of this disk: restart the Amiga first.");
        return 1;
    }
    return 0;
}

static void format(struct app *a)
{
    int k;
    struct form f = { .volume = 1 };
    char device[36], type[24], *end = a->line + sizeof(a->line) - 1, *t = a->line;
    const struct mount *m;
    BPTR lock;

    if (a->refused) { say(a, "This disk has no partition table."); return; }
    if (changed(a)) { say(a, "Write the changes and restart the Amiga first, or undo them."); return; }
    if (!is_card(a) && a->closed) { say(a, a->closed); return; }
    if ((k = chosen_part(a, 0)) < 0 || stale(a)) return;
    if (!(m = mounted(a, k))) { say(a, "AmigaOS does not know this partition yet: restart the Amiga first."); return; }
    text(device, device + sizeof(device) - 1, m->dos);
    text(f.name, f.name + sizeof(f.name) - 1, a->disk.part[k].name);
    if ((lock = a->d->Lock(a->d, device, SHARED_LOCK))) {       /* the name it has now */
        char now_name[40];
        if (a->d->NameFromLock(a->d, lock, now_name, sizeof(now_name))) {
            for (char *c = now_name; *c; c++) if (*c == ':') *c = 0;
            text(f.name, f.name + sizeof(f.name) - 1, now_name);
        }
        a->d->UnLock(a->d, lock);
    }
    if (!dialog(a, "Format: the name of the volume", &f)) return;
    for (const char *c = f.name; *c; c++) if (*c == ':' || *c == '/') f.name[0] = 0;
    if (!f.name[0] || f.name[30]) { say(a, "A volume name has 1 to 30 characters, without : and /."); return; }
    dostype_text(type, type + sizeof(type) - 1, a->disk.part[k].dostype);
    t = text(text(text(text(t, end, "Format "), end, device), end, " as "), end, type);
    t = text(text(text(t, end, " with the name \""), end, f.name), end, "\"?\n\nALL FILES on this partition will be lost.");
    if (!ask(a, a->line, "Format|Cancel") || !ready(a) || stale(a)) return;
    /* the same partition under the same name as before the questions, and not the one AmigaOS started from */
    if (!(m = mounted(a, k)) || !name_same(m->dos, device) || name_same(device, a->sys)) {
        say(a, "The disk or its use changed meanwhile: nothing is formatted."); return;
    }
    if (!a->d->Inhibit(a->d, device, DOSTRUE)) { say(a, "The partition is in use and AmigaOS does not let it go. Close what uses it."); return; }
    const int ok = a->d->Format(a->d, device, f.name, a->disk.part[k].dostype, 0) != 0;
    const int32 error = a->d->IoErr(a->d);
    a->d->Inhibit(a->d, device, DOSFALSE);
    if (ok) say(a, "Formatted.");
    else {
        t = text(a->line, end, "Not formatted: ");
        a->d->Fault(a->d, error, 0, t, (int32)(end - t));
        say(a, a->line);
    }
    show(a);
}

/* ---- CD images ---- */

static int cd_sector(void *context, uint32_t number, uint8_t *to)
{
    struct app *a = context;
    return a->d->ChangeFilePosition(a->d, a->cd, (int64)number * 2048, OFFSET_BEGINNING) && a->d->Read(a->d, a->cd, to, 2048) == 2048;
}

/* A directory of the CD into SYS:, as the add-on's own installer does: what is there already stays. 1 if all went */
static int cd_copy(struct app *a, const struct iso_entry *dir, char *path, char *tail, int depth)
{
    struct iso_entry e;
    uint32_t offset = 0;
    int got;

    while ((got = iso_next(cd_sector, a, dir, &offset, &e)) == 1) {
        char *end = text(tail, a->path + sizeof(a->path) - 1, e.name);
        if (name_same(e.name, "InstallDiskImage") || end >= a->path + sizeof(a->path) - 2) continue;
        if (e.dir) {
            BPTR lock = a->d->CreateDirTree(a->d, path);
            if (!lock) lock = a->d->Lock(a->d, path, SHARED_LOCK);     /* it was there already */
            if (!lock) return 0;
            a->d->UnLock(a->d, lock);
            end[0] = '/'; end[1] = 0;
            if (depth > 6 || !cd_copy(a, &e, path, end + 1, depth + 1)) return 0;
        }
        else if (!exists(a, path)) {
            BPTR f = a->d->Open(a->d, path, MODE_NEWFILE);
            int ok = f != 0;
            for (uint32_t done = 0; ok && done < e.size; done += 2048) {
                const int32 part = e.size - done < 2048 ? (int32)(e.size - done) : 2048;
                ok = cd_sector(a, e.extent + done / 2048, sector) && a->d->Write(a->d, f, sector, part) == part;
            }
            if (f && !a->d->Close(a->d, f)) ok = 0;
            if (!ok) { a->d->Delete(a->d, path); return 0; }
        }
    }
    return !got;
}

static int addon_there(struct app *a)
{
    return exists(a, "DEVS:diskimage.device") && exists(a, "C:MountDiskImage") &&
           (exists(a, "DEVS:DOSDrivers/ICD0") || exists(a, "SYS:Storage/DOSDrivers/ICD0"));
}

static void cd_mount(struct app *a)
{
    char *end = a->line + sizeof(a->line) - 1;

    if (!addon_there(a)) {
        struct iso_entry dir;
        int ok;
        if (!ask(a, "CD images are mounted by the DiskImage add-on of AmigaOS 4.1, which is not installed.\n"
                    "It is on the AmigaOS 4.1 CD. Choose your image of that CD (an ISO file) and it is installed from there.",
                 "Choose the CD image|Cancel") || !choose(a, "The image of the AmigaOS 4.1 CD", 0, "")) return;
        if (!(a->cd = a->d->Open(a->d, a->path, MODE_OLDFILE))) { say(a, "The file cannot be opened."); return; }
        ok = iso_find(cd_sector, a, CD_TREE, &dir) && dir.dir;
        if (ok) {
            say(a, "Installing the DiskImage add-on...");
            ok = cd_copy(a, &dir, a->path, text(a->path, a->path + 8, "SYS:"), 0);
        }
        a->d->Close(a->d, a->cd);
        if (!ok || !addon_there(a)) { say(a, "The add-on could not be installed from this file: is it the AmigaOS 4.1 CD?"); return; }
        say(a, "The DiskImage add-on is installed.");
    }
    if (!choose(a, "The CD image to mount", 0, "")) return;
    for (const char *c = a->path; *c; c++) if (*c == '"' || *c == '*') { say(a, "The name of the file has \" or * in it: rename it first."); return; }
    if (!name_taken(a, "ICD0")) { command(a, "C:Mount ICD0:"); mounts_read(a); }
    text(text(text(a->line, end, "C:MountDiskImage UNIT " CD_UNIT " INSERT \""), end, a->path), end, "\"");
    say(a, command(a, a->line) ? "The image was not taken: is it a CD image?" : "The image is in ICD0: and shows on the Workbench as a CD.");
}

static void cd_eject(struct app *a)
{
    if (!addon_there(a)) { say(a, "No CD image is mounted."); return; }
    say(a, command(a, "C:MountDiskImage UNIT " CD_UNIT " EJECT") ? "No image was taken out." : "The CD image is taken out of ICD0:.");
}

/* A new disk from the space of the card which no disk uses: the firmware makes it, it shows after a restart */
static void extend(struct app *a)
{
    char *end = a->line + sizeof(a->line) - 1, *t = a->line;
    uint32_t free;

    if (!(a->caps & DM_EXTEND)) { say(a, "This firmware of AmiPi Direct cannot make a new disk from the free space of the card yet."); return; }
    if ((free = monitor[DM_FREE]) < 2 * AREA) { say(a, "The card has no free space outside its disks."); return; }
    t = text(t, end, "Make a new disk of ");
    size_text(t, end, (uint64_t)free * BLOCK);
    while (*t) t++;
    text(t, end, " from the free space of the card?\n\nNothing on the disks there are now is changed. The new disk shows here after a restart.");
    if (!ask(a, a->line, "Make the disk|Cancel")) return;
    say(a, gate(a, DM_NEW_DISK, 0) ? "The disk is made. Restart the Amiga: it shows here, ready for a partition table." :
                                     "The firmware did not make the disk: nothing is changed.");
}

/* ---- the program ---- */

static void run(struct app *a)
{
    static struct ColumnInfo columns[] = { { 14, "Device", 0 }, { 22, "Volume", 0 }, { 22, "File system", 0 }, { 12, "Size", 0 },
                                           { 30, "State", 0 }, { -1, (CONST_STRPTR)~0, -1 } };
    Class *browser = 0;
    struct IntuitionIFace *in = a->in;
    struct ClassLibrary *libs[9] = { in->OpenClass(in, "window.class", 52, &a->window_class),
        in->OpenClass(in, "gadgets/layout.gadget", 52, &a->layout), in->OpenClass(in, "gadgets/button.gadget", 52, &a->button),
        in->OpenClass(in, "gadgets/string.gadget", 52, &a->string), in->OpenClass(in, "gadgets/integer.gadget", 52, &a->integer),
        in->OpenClass(in, "gadgets/chooser.gadget", 52, &a->chooser_class), in->OpenClass(in, "gadgets/checkbox.gadget", 52, &a->check),
        in->OpenClass(in, "images/label.image", 52, &a->label), in->OpenClass(in, "gadgets/listbrowser.gadget", 52, &browser) };
    int ok = 1;

    for (int i = 0; i < 9; i++) ok &= libs[i] != 0;
    a->lb = ok ? (struct ListBrowserIFace *)a->e->GetInterface(a->e, (struct Library *)libs[8], "main", 1, 0) : 0;
    a->e->NewList(a->e, &a->nodes);
    if (a->lb) {
        struct TagItem list_tags[] = { { GA_ID, GID_LIST }, { GA_RelVerify, TRUE }, { LISTBROWSER_ColumnInfo, (uint32_t)columns },
            { LISTBROWSER_ColumnTitles, TRUE }, { LISTBROWSER_Labels, (uint32_t)&a->nodes }, { LISTBROWSER_ShowSelected, TRUE },
            { LISTBROWSER_MinVisible, 8 }, { TAG_END, 0 } };
        struct TagItem disk_tags[] = { { GA_ID, GID_DISK }, { GA_RelVerify, TRUE }, { CHOOSER_PopUp, TRUE }, { CHOOSER_LabelArray, (uint32_t)a->labels },
            { CHOOSER_Selected, 0 }, { TAG_END, 0 } };
        Object *rows[3];

        a->chooser = object(a, a->chooser_class, disk_tags);
        a->state = text_line(a, "");
        a->note = text_line(a, "");
        a->list = object(a, browser, list_tags);
        rows[0] = row_of(a, push(a, GID_ADD, "Add..."), push(a, GID_CHANGE, "Change..."), push(a, GID_DELETE, "Delete"),
                         push(a, GID_FORMAT, "Format..."), 0);
        rows[1] = row_of(a, push(a, GID_APPLY, "Write changes"), push(a, GID_UNDO, "Undo changes"), push(a, GID_SAVE, "Save table..."),
                         push(a, GID_RESTORE, "Bring table back..."), push(a, GID_NEW, "New table"));
        rows[2] = row_of(a, push(a, GID_CD, "Mount CD image..."), push(a, GID_EJECT, "Take CD image out"),
                         push(a, GID_EXTEND, "New disk from free space"), 0, 0);
        struct TagItem main_tags[] = { { LAYOUT_Orientation, LAYOUT_ORIENT_VERT }, { LAYOUT_SpaceOuter, TRUE }, { LAYOUT_DeferLayout, TRUE },
            { LAYOUT_AddChild, (uint32_t)a->chooser }, { CHILD_Label, (uint32_t)labelled(a, "Disk") }, { CHILD_WeightedHeight, 0 },
            { LAYOUT_AddChild, (uint32_t)a->state }, { CHILD_WeightedHeight, 0 },
            { LAYOUT_AddChild, (uint32_t)a->list },
            { LAYOUT_AddChild, (uint32_t)rows[0] }, { CHILD_WeightedHeight, 0 },
            { LAYOUT_AddChild, (uint32_t)rows[1] }, { CHILD_WeightedHeight, 0 },
            { LAYOUT_AddChild, (uint32_t)rows[2] }, { CHILD_WeightedHeight, 0 },
            { LAYOUT_AddChild, (uint32_t)a->note }, { CHILD_WeightedHeight, 0 },
            { TAG_END, 0 } };
        Object *main = object(a, a->layout, main_tags);
        struct TagItem window_tags[] = { { WA_Title, (uint32_t)"AmiPiHDD" }, { WA_DragBar, TRUE }, { WA_CloseGadget, TRUE },
            { WA_DepthGadget, TRUE }, { WA_SizeGadget, TRUE }, { WA_Activate, TRUE }, { WA_InnerWidth, 640 },
            { WINDOW_Position, WPOS_CENTERSCREEN }, { WINDOW_Layout, (uint32_t)main }, { TAG_END, 0 } };
        a->window = a->chooser && a->list && rows[0] && rows[1] && rows[2] && main ? object(a, a->window_class, window_tags) : 0;
    }
    if (a->window) {
        uint32 open = WM_OPEN, mask = 0;
        int16 code = 0;
        struct wmHandle handle = { WM_HANDLEINPUT, &code };
        int running = 1;

        a->win = (struct Window *)in->IDoMethodA(in, a->window, (Msg)&open);
        in->GetAttr(in, WINDOW_SigMask, a->window, &mask);
        if (!a->win) running = 0;
        else if (!a->drives) say(a, "No disk of AmiPi Direct is found: is this an AmiPi Direct system?");
        else { drive_load(a); show(a); say(a, a->closed ? a->closed : ""); }
        while (running) {
            uint32 result;
            if (a->e->Wait(a->e, mask | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) running = 0;
            while (running && (result = in->IDoMethodA(in, a->window, (Msg)&handle)) != WMHI_LASTMSG) {
                if ((result & WMHI_CLASSMASK) == WMHI_CLOSEWINDOW) running = 0;
                else if ((result & WMHI_CLASSMASK) == WMHI_GADGETUP && a->drives) {
                    switch (result & WMHI_GADGETMASK) {
                        case GID_DISK: {
                            uint32 selected = a->current;
                            in->GetAttr(in, CHOOSER_Selected, a->chooser, &selected);
                            if (selected >= (uint32)a->drives || (int)selected == a->current) break;
                            if (changed(a) && !ask(a, "The changes of this disk are not written. Drop them?", "Drop them|Stay")) {
                                tag_set(a, a->chooser, CHOOSER_Selected, a->current);
                                break;
                            }
                            a->current = selected;
                            drive_load(a); show(a); say(a, a->closed ? a->closed : "");
                            break;
                        }
                        case GID_ADD: add(a); break;
                        case GID_CHANGE: change(a); break;
                        case GID_DELETE: delete(a); break;
                        case GID_FORMAT: format(a); break;
                        case GID_APPLY: apply(a); break;
                        case GID_UNDO: undo(a); break;
                        case GID_NEW: new_table(a); break;
                        case GID_SAVE: save(a); break;
                        case GID_RESTORE: restore(a); break;
                        case GID_CD: cd_mount(a); break;
                        case GID_EJECT: cd_eject(a); break;
                        case GID_EXTEND: extend(a); break;
                    }
                    /* what was clicked in this window while a requester or a write was on is not acted on */
                    while (in->IDoMethodA(in, a->window, (Msg)&handle) != WMHI_LASTMSG) ;
                }
            }
        }
        in->DisposeObject(in, a->window);               /* the window takes its layout and gadgets with it */
    }
    if (a->lb) {
        a->lb->FreeListBrowserList(a->lb, &a->nodes);
        a->e->DropInterface(a->e, (struct Interface *)a->lb);
    }
    for (int i = 0; i < 9; i++) if (libs[i]) in->CloseClass(in, libs[i]);
}

#include "mount.inc"

int _start(char *args, int length, struct ExecBase *sys)
{
    struct ExecIFace *e = (struct ExecIFace *)sys->MainInterface;
    struct Process *me = (struct Process *)e->FindTask(e, 0);
    struct Message *workbench = 0;
    static struct app app;
    int rc = 20;
    (void)version;

    for (int i = 0; i + 5 <= length; i++) {
        char w[6] = { args[i] & ~32, args[i + 1] & ~32, args[i + 2] & ~32, args[i + 3] & ~32, args[i + 4] & ~32, 0 };
        if (name_same(w, "TRIAL")) app.trial = 1;
    }
    int auto_extra = 0;
    if (me->pr_CLI && args && length >= 9) {
        char word[10] = {0};
        int i=0;
        while (i<9) { word[i]=args[i]; i++; }
        while (i<length && (unsigned char)args[i]<=32) i++;
        auto_extra = i==length && name_same(word,"AUTOMOUNT");
    }
    if (!me->pr_CLI) { e->WaitPort(e, &me->pr_MsgPort); workbench = e->GetMsg(e, &me->pr_MsgPort); }
    struct Library *dos = e->OpenLibrary(e, "dos.library", 53), *intuition = e->OpenLibrary(e, "intuition.library", 52),
                   *asl = e->OpenLibrary(e, "asl.library", 50);
    app.e = e;
    app.d = dos ? (struct DOSIFace *)e->GetInterface(e, dos, "main", 1, 0) : 0;
    app.in = intuition ? (struct IntuitionIFace *)e->GetInterface(e, intuition, "main", 1, 0) : 0;
    app.asl = asl ? (struct AslIFace *)e->GetInterface(e, asl, "main", 1, 0) : 0;
    struct MsgPort *port = e->AllocSysObject(e, ASOT_PORT, 0);
    struct TagItem io_tags[] = { { ASOIOR_Size, sizeof(struct IOStdReq) }, { ASOIOR_ReplyPort, (uint32)port }, { TAG_END, 0 } };
    struct TagItem memory[] = { { AVT_Type, MEMF_SHARED }, { TAG_END, 0 } };
    app.io = port ? e->AllocSysObject(e, ASOT_IOREQUEST, io_tags) : 0;
    app.probe = port ? e->AllocSysObject(e, ASOT_IOREQUEST, io_tags) : 0;
    app.now = e->AllocVecTagList(e, 3 * AREA * BLOCK, memory);

    if (app.d && app.in && app.io && app.probe && app.now) {
        APTR requesters = me->pr_WindowPtr;
        me->pr_WindowPtr = (APTR)-1;                    /* an unformatted partition is no reason for a requester */
        app.a = app.now + AREA * BLOCK; app.b = app.a + AREA * BLOCK;
        /* unit 0 of either driver opens whenever the driver is there: without it the others are not asked */
        if (drive_try(&app, sd_name, 0)) for (uint32_t unit = 2; unit < 9; unit++) drive_try(&app, sd_name, unit);
        /* the port is looked at only where the card's driver is: that is an AmiPi system */
        if (app.drives && monitor[0] == 0x41504d4e) app.caps = dm_caps(monitor[DM_CAPS]);
        if (auto_extra) rc = automount_extra(&app);
        else {
            for (uint32_t unit = 0; unit < USB_PROBE && drive_try(&app, usb_name, unit); unit++) ;
            app.labels[app.drives] = 0;
            if (!app.drives) app.labels[0] = "(none)", app.labels[1] = 0;
            run(&app);
            rc=0;
        }
        if (app.open) e->CloseDevice(e, (struct IORequest *)app.io);
        me->pr_WindowPtr = requesters;
    }
    if (app.now) e->FreeVec(e, app.now);
    if (app.probe) e->FreeSysObject(e, ASOT_IOREQUEST, app.probe);
    if (app.io) e->FreeSysObject(e, ASOT_IOREQUEST, app.io);
    if (port) e->FreeSysObject(e, ASOT_PORT, port);
    if (app.asl) e->DropInterface(e, (struct Interface *)app.asl);
    if (app.in) e->DropInterface(e, (struct Interface *)app.in);
    if (app.d) e->DropInterface(e, (struct Interface *)app.d);
    if (asl) e->CloseLibrary(e, asl);
    if (intuition) e->CloseLibrary(e, intuition);
    if (dos) e->CloseLibrary(e, dos);
    if (workbench) { e->Forbid(e); e->ReplyMsg(e, workbench); }
    return rc;
}
