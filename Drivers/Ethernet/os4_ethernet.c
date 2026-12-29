/* Native OS4 SANA-II Ethernet device, adapted from Drivers/WiFi/os4_wifi.c. */
#include <dos/dos.h>
#include <exec/devices.h>
#include <exec/errors.h>
#include <exec/exectags.h>
#include <exec/interfaces.h>
#include <exec/resident.h>
#include <exec/semaphores.h>
#include <devices/sana2.h>
#include <devices/timer.h>
#include <interfaces/exec.h>
#include <interfaces/utility.h>
#include <utility/hooks.h>
#include <stdint.h>
#include <stddef.h>
#include "port.h"

/* adtools gcc passes the interface pointer by itself (libcall); a stock PowerPC gcc needs it spelled out */
#if defined(__amigaos4__) && !defined(ETH_EXPLICIT_SELF)
#define SELF(i)
#else
#define SELF(i) (i),
#endif

/* The device links without a C library; the compiler asks for this one for structure initialisers */
void *memset(void *p, int c, size_t n)
{
    for (volatile uint8_t *d = p; n--; ) *d++ = c;
    return p;
}

#define DEVICE_NAME "amigappc-ethernet.device"
#define PORT ((volatile uint32_t *)ETH_PORT_BASE)

struct net_base {
    struct Device device;
    struct Unit unit;
    BPTR segment;
    struct ExecIFace *exec;
    struct Library *utility;
    struct UtilityIFace *util;
    struct SignalSemaphore lock;
    struct List readers, orphans, events;
    struct Sana2Hook *hook;
    struct Task *task, *opener;
    uint32_t startup_signal;
    int worker_ready;
    struct Sana2DeviceStats stats;
    uint8_t mac[6], configured, online;
    uint8_t rx[FRAME + 2], tx[FRAME + 2];
};

/* One command of the port with the frame buffer; the ARM side wants the buffer present in the MMU right now */
static uint32_t port(uint8_t *buffer, uint32_t length, uint32_t command)
{
    volatile uint8_t *v = buffer;
    uint32_t result = 1;
    for (int tries = 0; tries < 4 && result == 1; ++tries) {
        v[0] = v[0];
        v[FRAME - 1] = v[FRAME - 1];
        PORT[PORT_BUFFER] = (uint32_t)buffer;
        PORT[PORT_LENGTH] = length;
        PORT[PORT_COMMAND] = command;
        result = PORT[PORT_COMMAND];
    }
    return result;
}

static struct net_base *init(struct net_base *b, BPTR seg, struct ExecIFace *exec)
{
    struct Library *lib = &b->device.dd_Library;
    if (PORT[PORT_ID] != PORT_MAGIC)
        return 0;
    lib->lib_Node.ln_Name = (STRPTR)DEVICE_NAME;
    lib->lib_Node.ln_Type = NT_DEVICE;
    lib->lib_Version = 1;
    lib->lib_Revision = 1;
    lib->lib_Flags = LIBF_CHANGED | LIBF_SUMUSED;
    lib->lib_IdString = (STRPTR)DEVICE_NAME " 1.1";
    b->exec = exec;
    b->segment = seg;
    exec->InitSemaphore(SELF(exec) &b->lock);
    exec->NewList(SELF(exec) &b->readers);
    exec->NewList(SELF(exec) &b->orphans);
    exec->NewList(SELF(exec) &b->events);
    b->utility = exec->OpenLibrary(SELF(exec) "utility.library", 50);
    if (!b->utility)
        return 0;
    b->util = (struct UtilityIFace *)exec->GetInterface(SELF(exec) b->utility, "main", 1, 0);
    if (!b->util) {
        exec->CloseLibrary(SELF(exec) b->utility);
        return 0;
    }
    return b;
}

static int copy_packet(struct net_base *b, struct IOSana2Req *r, ULONG method, void *dst, void *src, unsigned n)
{
    struct SANA2CopyHookMsg msg = {method, sizeof(msg), dst, src, n};
    if (!b->hook || (n && (!dst || !src)) ||
        !b->util->CallHookPkt(SELF(b->util) &b->hook->s2h_Hook, r, &msg)) {
        r->ios2_WireError = S2WERR_BUFF_ERROR;
        return S2ERR_NO_RESOURCES;
    }
    return 0;
}

/* A received frame to the first waiting reader of its type; frames nobody waits for are dropped */
static void deliver(struct net_base *b, uint8_t *frame, unsigned n)
{
    unsigned type = (unsigned)frame[12] * 256 + frame[13];
    struct Node *node = b->readers.lh_Head;
    while (node->ln_Succ && ((struct IOSana2Req *)node)->ios2_PacketType != type)
        node = node->ln_Succ;
    if (!node->ln_Succ) {
        b->stats.UnknownTypesReceived++;
        node = b->orphans.lh_Head;
    }
    if (node->ln_Succ) {
        struct IOSana2Req *r = (struct IOSana2Req *)node;
        r->ios2_PacketType = type;
        b->exec->Remove(SELF(b->exec) node);
        int broadcast = 1;
        for (unsigned i = 0; i < 6; ++i) {
            r->ios2_DstAddr[i] = frame[i];
            r->ios2_SrcAddr[i] = frame[i + 6];
            broadcast &= frame[i] == 255;
        }
        unsigned skip = r->ios2_Req.io_Flags & SANA2IOF_RAW ? 0 : HEADER;
        r->ios2_Req.io_Flags &= ~(SANA2IOF_BCAST | SANA2IOF_MCAST);
        if (broadcast)
            r->ios2_Req.io_Flags |= SANA2IOF_BCAST;
        else if (frame[0] & 1)
            r->ios2_Req.io_Flags |= SANA2IOF_MCAST;
        r->ios2_DataLength = n - skip;
        r->ios2_Req.io_Error = copy_packet(b, r, S2_CopyToBuff, r->ios2_Data, frame + skip, n - skip);
        b->stats.PacketsReceived++;
        b->exec->ReplyMsg(SELF(b->exec) &r->ios2_Req.io_Message);
        return;
    }
}

/* The task of the device: every 10 ms hand the frames which arrived to the readers */
static void receiver(struct net_base *b)
{
    struct ExecIFace *exec = b->exec;
    struct MsgPort *reply = exec->AllocSysObject(SELF(exec) ASOT_PORT, 0);
    struct TagItem tags[] = { { ASOIOR_Size, sizeof(struct TimeRequest) }, { ASOIOR_ReplyPort, (uint32)reply }, { TAG_END, 0 } };
    struct TimeRequest *timer = reply ? exec->AllocSysObject(SELF(exec) ASOT_IOREQUEST, tags) : 0;
    int ready = timer && !exec->OpenDevice(SELF(exec) "timer.device", UNIT_MICROHZ, &timer->Request, 0);
    if (!ready) {
        if (timer) exec->FreeSysObject(SELF(exec) ASOT_IOREQUEST, timer);
        if (reply) exec->FreeSysObject(SELF(exec) ASOT_PORT, reply);
    }
    b->worker_ready = ready;
    exec->Signal(SELF(exec) b->opener, b->startup_signal);
    if (!ready) return;
    for (;;) {
        timer->Request.io_Command = TR_ADDREQUEST;
        timer->Time.Seconds = 0;
        timer->Time.Microseconds = 10000;
        exec->DoIO(SELF(exec) &timer->Request);
        exec->ObtainSemaphore(SELF(exec) &b->lock);
        for (int i = 0; i < 32 && b->online; ++i) {
            if (port(b->rx, 0, DO_RECEIVE) != 0 || !PORT[PORT_LENGTH])
                break;
            unsigned n = PORT[PORT_LENGTH];
            if (n >= HEADER && n <= FRAME) deliver(b, b->rx, n);
        }
        exec->ReleaseSemaphore(SELF(exec) &b->lock);
    }
}

static void open_unit(struct DeviceManagerInterface *self, struct IORequest *io, uint32 unit, uint32 flags)
{
    struct net_base *b = (struct net_base *)self->Data.LibBase;
    struct ExecIFace *exec = b->exec;
    io->io_Error = IOERR_OPENFAIL;
    if (unit || (flags & ~SANA2OPF_MINE) || io->io_Message.mn_Length < sizeof(struct IOSana2Req))
        return;
    exec->ObtainSemaphore(SELF(exec) &b->lock);
    if (b->device.dd_Library.lib_OpenCnt) {
        io->io_Error = IOERR_UNITBUSY;
    } else {
        PORT[PORT_COMMAND] = DO_START;
        if (PORT[PORT_COMMAND] != PORT_OK) goto done;
        uint32_t high = PORT[PORT_MAC_HIGH], low = PORT[PORT_MAC_LOW];
        b->mac[0] = high >> 24; b->mac[1] = high >> 16; b->mac[2] = high >> 8; b->mac[3] = high;
        b->mac[4] = low >> 24; b->mac[5] = low >> 16;
        if (!b->task) {
            struct TagItem tags[] = { { AT_Param1, (uint32)b }, { TAG_END, 0 } };
            int bit = exec->AllocSignal(SELF(exec) -1);
            if (bit < 0) goto done;
            b->startup_signal = 1u << bit;
            b->opener = exec->FindTask(SELF(exec) 0);
            b->task = exec->CreateTask(SELF(exec) DEVICE_NAME, 5, receiver, 16384, tags);
            if (b->task) {
                exec->Wait(SELF(exec) b->startup_signal);
                if (!b->worker_ready) b->task = 0;
            }
            exec->FreeSignal(SELF(exec) bit);
        }
        if (b->task) {
            b->device.dd_Library.lib_OpenCnt++;
            b->device.dd_Library.lib_Flags &= ~LIBF_DELEXP;
            ((struct IOSana2Req *)io)->ios2_BufferManagement = b;
            io->io_Device = &b->device;
            io->io_Unit = &b->unit;
            io->io_Error = 0;
        }
    }
done:
    exec->ReleaseSemaphore(SELF(exec) &b->lock);
}

static void drain(struct net_base *b, struct List *list, int error)
{
    struct Node *node;
    while ((node = b->exec->RemHead(SELF(b->exec) list))) {
        struct IORequest *io = (struct IORequest *)node;
        io->io_Error = error;
        b->exec->ReplyMsg(SELF(b->exec) &io->io_Message);
    }
}

/* The receiver task lives as long as the system: the device stays in memory */
static APTR expunge(struct DeviceManagerInterface *self) { (void)self; return 0; }

static APTR close_unit(struct DeviceManagerInterface *self, struct IORequest *io)
{
    struct net_base *b = (struct net_base *)self->Data.LibBase;
    b->exec->ObtainSemaphore(SELF(b->exec) &b->lock);
    if (--b->device.dd_Library.lib_OpenCnt == 0) {
        b->online = b->configured = 0;
        b->hook = 0;
        drain(b, &b->readers, IOERR_ABORTED);
        drain(b, &b->orphans, IOERR_ABORTED);
        drain(b, &b->events, IOERR_ABORTED);
    }
    io->io_Unit = 0;
    io->io_Device = 0;
    b->exec->ReleaseSemaphore(SELF(b->exec) &b->lock);
    return 0;
}

static int write_packet(struct net_base *b, struct IOSana2Req *r)
{
    unsigned n = r->ios2_DataLength;
    int raw = r->ios2_Req.io_Flags & SANA2IOF_RAW;
    if ((raw && (n < HEADER || n > FRAME)) || (!raw && n > MTU))
        return S2ERR_MTU_EXCEEDED;
    if (!(PORT[PORT_STATE] & STATE_LINK)) {
        r->ios2_WireError = S2WERR_UNIT_DISCONNECTED;
        return S2ERR_OUTOFSERVICE;
    }
    int error = copy_packet(b, r, S2_CopyFromBuff, b->tx + (raw ? 0 : HEADER), r->ios2_Data, n);
    if (error)
        return error;
    if (!raw) {
        for (unsigned i = 0; i < 6; ++i) {
            b->tx[i] = r->ios2_Req.io_Command == S2_BROADCAST ? 255 : r->ios2_DstAddr[i];
            b->tx[i + 6] = b->mac[i];
        }
        b->tx[12] = (uint8_t)(r->ios2_PacketType >> 8);
        b->tx[13] = (uint8_t)r->ios2_PacketType;
        n += HEADER;
    }
    if (port(b->tx, n, DO_SEND) != PORT_OK)
        return S2ERR_TX_FAILURE;
    b->stats.PacketsSent++;
    return 0;
}

static int queue(struct net_base *b, struct List *list, struct IOSana2Req *r, int *queued)
{
    r->ios2_Req.io_Flags &= ~IOF_QUICK;
    r->ios2_Req.io_Message.mn_Node.ln_Type = NT_MESSAGE;
    b->exec->AddTail(SELF(b->exec) list, &r->ios2_Req.io_Message.mn_Node);
    *queued = 1;
    return 0;
}

static void set_online(struct net_base *b, int online)
{
    b->online = online;
    unsigned event = online ? S2EVENT_ONLINE : S2EVENT_OFFLINE;
    struct Node *node = b->events.lh_Head;
    while (node->ln_Succ) {
        struct IOSana2Req *r = (struct IOSana2Req *)node;
        node = node->ln_Succ;
        if (r->ios2_WireError & event) {
            b->exec->Remove(SELF(b->exec) &r->ios2_Req.io_Message.mn_Node);
            r->ios2_WireError = event;
            b->exec->ReplyMsg(SELF(b->exec) &r->ios2_Req.io_Message);
        }
    }
}

static int dispatch(struct net_base *b, struct IOSana2Req *r, int *queued)
{
    switch (r->ios2_Req.io_Command) {
    case S2_DEVICEQUERY: {
        struct Sana2DeviceQuery *q = r->ios2_StatData;
        if (!q || q->SizeAvailable < 2 * sizeof(ULONG))
            return IOERR_BADLENGTH;
        unsigned n = q->SizeAvailable < sizeof(*q) ? q->SizeAvailable : sizeof(*q);
        struct Sana2DeviceQuery answer = { .SizeAvailable = q->SizeAvailable,
            .SizeSupplied = n, .AddrFieldSize = 48, .MTU = MTU, .BPS = PORT[PORT_BPS],
            .HardwareType = S2WireType_Ethernet };
        b->exec->CopyMem(SELF(b->exec) &answer, q, n);
        return 0;
    }
    case S2_GETSTATIONADDRESS:
        for (unsigned i = 0; i < 6; ++i)
            r->ios2_SrcAddr[i] = r->ios2_DstAddr[i] = b->mac[i];
        return 0;
    case S2_CONFIGINTERFACE:
        if (b->configured)
            return S2ERR_BAD_STATE;
        unsigned nonzero = 0, different = 0;
        for (unsigned i = 0; i < 6; ++i) {
            nonzero |= r->ios2_SrcAddr[i];
            different |= r->ios2_SrcAddr[i] ^ b->mac[i];
        }
        if (nonzero && different) {
            r->ios2_WireError = S2WERR_SRC_ADDRESS;
            return S2ERR_BAD_ADDRESS;
        }
        b->configured = 1;
        set_online(b, 1);
        return 0;
    case S2_SANA2HOOK: {
        struct Sana2Hook *h = r->ios2_Data;
        if (!h || r->ios2_DataLength < sizeof(*h) || !h->s2h_Methods || !h->s2h_Hook.h_Entry)
            return IOERR_BADLENGTH;
        unsigned to = 0, from = 0;
        for (const Tag *tag = h->s2h_Methods; *tag != TAG_END; ++tag) {
            to |= *tag == S2_CopyToBuff;
            from |= *tag == S2_CopyFromBuff;
        }
        if (!(to && from)) {
            r->ios2_WireError = S2WERR_FUNCTIONS_MISSING;
            return S2ERR_BAD_ARGUMENT;
        }
        b->hook = h;
        return 0;
    }
    case S2_ONLINE:
        if (!b->configured) return S2ERR_BAD_STATE;
        set_online(b, 1);
        return 0;
    case S2_OFFLINE:
        set_online(b, 0);
        drain(b, &b->readers, S2ERR_OUTOFSERVICE);
        drain(b, &b->orphans, S2ERR_OUTOFSERVICE);
        return 0;
    case S2_GETGLOBALSTATS:
        if (!r->ios2_StatData)
            return IOERR_BADADDRESS;
        b->exec->CopyMem(SELF(b->exec) &b->stats, r->ios2_StatData, sizeof(b->stats));
        return 0;
    case CMD_FLUSH:
        drain(b, &b->readers, IOERR_ABORTED);
        drain(b, &b->orphans, IOERR_ABORTED);
        drain(b, &b->events, IOERR_ABORTED);
        return 0;
    case S2_ONEVENT: {
        unsigned mask = r->ios2_WireError;
        unsigned event = b->online ? S2EVENT_ONLINE : S2EVENT_OFFLINE;
        if (!mask || (mask & ~(S2EVENT_ONLINE | S2EVENT_OFFLINE))) {
            r->ios2_WireError = S2WERR_BAD_EVENT;
            return S2ERR_NOT_SUPPORTED;
        }
        if (!(event & mask)) return queue(b, &b->events, r, queued);
        r->ios2_WireError = event;
        return 0;
    }
    case CMD_WRITE: case S2_BROADCAST: case S2_MULTICAST:
        return b->configured && b->online ? write_packet(b, r) : S2ERR_OUTOFSERVICE;
    case CMD_READ: case S2_READORPHAN:
        if (!b->online) return S2ERR_OUTOFSERVICE;
        if (!b->hook || !b->configured)
            return S2ERR_BAD_STATE;
        return queue(b, r->ios2_Req.io_Command == CMD_READ ? &b->readers : &b->orphans, r, queued);
    default:
        r->ios2_WireError = S2WERR_GENERIC_ERROR;
        return IOERR_NOCMD;
    }
}

static void begin_io(struct DeviceManagerInterface *self, struct IORequest *io)
{
    struct net_base *b = (struct net_base *)self->Data.LibBase;
    struct IOSana2Req *r = (struct IOSana2Req *)io;
    if (io->io_Message.mn_Length < sizeof(*r)) {
        io->io_Error = IOERR_BADLENGTH;
        if (!(io->io_Flags & IOF_QUICK)) b->exec->ReplyMsg(SELF(b->exec) &io->io_Message);
        return;
    }
    int queued = 0;
    b->exec->ObtainSemaphore(SELF(b->exec) &b->lock);
    if (io->io_Command != S2_ONEVENT) r->ios2_WireError = 0;
    io->io_Error = dispatch(b, r, &queued);
    b->exec->ReleaseSemaphore(SELF(b->exec) &b->lock);
    if (!queued && !(io->io_Flags & IOF_QUICK))
        b->exec->ReplyMsg(SELF(b->exec) &io->io_Message);
}

static void abort_io(struct DeviceManagerInterface *self, struct IORequest *io)
{
    struct net_base *b = (struct net_base *)self->Data.LibBase;
    struct List *lists[] = { &b->readers, &b->orphans, &b->events };
    b->exec->ObtainSemaphore(SELF(b->exec) &b->lock);
    for (int l = 0; l < 3; ++l)
        for (struct Node *n = lists[l]->lh_Head; n->ln_Succ; n = n->ln_Succ)
            if (n == &io->io_Message.mn_Node) {
                b->exec->Remove(SELF(b->exec) n);
                io->io_Error = IOERR_ABORTED;
                b->exec->ReplyMsg(SELF(b->exec) &io->io_Message);
                goto done;
            }
done:
    b->exec->ReleaseSemaphore(SELF(b->exec) &b->lock);
}

static uint32 obtain(struct DeviceManagerInterface *self)
{ return __sync_fetch_and_add(&self->Data.RefCount, 1); }
static uint32 release(struct DeviceManagerInterface *self)
{ return __sync_fetch_and_sub(&self->Data.RefCount, 1); }
static const APTR vectors[] = {
    (APTR)obtain, (APTR)release, 0, 0, (APTR)open_unit, (APTR)close_unit,
    (APTR)expunge, 0, (APTR)begin_io, (APTR)abort_io, (APTR)-1
};
static const struct TagItem manager[] = {
    { MIT_Name, (uint32)"__device" }, { MIT_VectorTable, (uint32)vectors },
    { MIT_Version, 1 }, { TAG_END, 0 }
};
static const struct TagItem * const interfaces[] = { manager, 0 };
static const struct TagItem create[] = {
    { CLT_DataSize, sizeof(struct net_base) }, { CLT_Interfaces, (uint32)interfaces },
    { CLT_InitFunc, (uint32)init }, { TAG_END, 0 }
};
const struct Resident resident = {
    RTC_MATCHWORD, (struct Resident *)&resident, (APTR)(&resident + 1),
    RTF_NATIVE | RTF_AUTOINIT, 1, NT_DEVICE, 0, (STRPTR)DEVICE_NAME,
    (STRPTR)DEVICE_NAME " 1.1", (APTR)create
};
int _start(void) { return 20; }
