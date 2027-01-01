/* SPDX-License-Identifier: MPL-2.0 */
/* A DOSDriver generated only for known FFS layouts. No persistent geometry. */
static int mount_spec(char *buf, unsigned len, const struct table *t, int k, unsigned unit)
{
    if (unit < 2 || unit > 8 || k < 0 || k >= t->count || table_check(t) || len < 512) return 0;
    const struct part *p = &t->part[k];
    if ((p->flags & PART_NOMOUNT) || p->dostype != 0x444f5307 || get(p->raw, 33) != 128 ||
        get(p->raw, 36) != 1 || get(p->raw, 38) != 2 || get(p->raw, 39) || get(p->raw, 40) ||
        get(p->raw, 44) || get(p->raw, 45) < 512 || get(p->raw, 45) > 0x7fffffff ||
        get(p->raw, 46) != 0xfffffffe) return 0;
    char *end = buf + len - 1;
    char *s = text(buf, end, "FileSystem = L:FastFileSystem\nDevice = amigappc-sd.device\nUnit = ");
    s = text_number(s, end, unit);
    s = text_number(text(s,end,"\nFlags = 0\nBlockSize = 512\nSurfaces = "),end,t->heads);
    s = text_number(text(s,end,"\nBlocksPerTrack = "),end,t->sectors);
    s = text_number(text(s,end,"\nReserved = 2\nLowCyl = "),end,p->low);
    s = text_number(text(s,end,"\nHighCyl = "),end,p->high);
    s = text_number(text(s,end,"\nBuffers = 80\nBufMemType = 0\nMaxTransfer = "),end,get(p->raw,45));
    s = text(s,end,"\nMask = 0xFFFFFFFE\nDosType = 0x444F5307\nStackSize = 8192\nPriority = 10\nGlobVec = -1\nActivate = 1\n");
    return s < end ? s - buf : 0;
}
