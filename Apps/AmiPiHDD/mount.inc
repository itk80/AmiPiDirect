/* SPDX-License-Identifier: MPL-2.0 */
#include "mount.h"
static int automount_extra(struct app *a)
{
    const char *dir = "RAM:AmiPiMount.tmp";
    BPTR lock = a->d->CreateDir(a->d, dir);
    if (!lock) return 5;
    a->d->UnLock(a->d, lock);
    int rc = 0;
    for (int j = 0; j < a->drives; j++) {
        const struct drive *v = &a->drive[j];
        if (v->device != sd_name || v->unit < 2) continue;
        a->current = j;
        drive_load(a);
        if (a->refused || a->mounts >= MOUNTS) continue;
        int stale = 0;
        for (int i = 0; i < a->mounts; i++)
            if (on_drive(a,&a->mount[i]) && part_of(a,&a->mount[i]) < 0) stale = 1;
        if (stale) continue;
        for (int k = 0; k < a->disk.count; k++) {
            char spec[512], cmd[96];
            int len = mount_spec(spec,sizeof(spec),&a->disk,k,v->unit);
            const char *name = a->disk.part[k].name;
            if (!len || mounted(a,k) || name_taken(a,name)) continue;
            text(text(cmd,cmd+95,"C:Mount RAM:AmiPiMount.tmp/"),cmd+95,name);
            const char *path = cmd + 8;
            BPTR f = a->d->Open(a->d,path,MODE_NEWFILE);
            if (!f) { rc=5; continue; }
            int ok = a->d->Write(a->d,f,spec,len)==len;
            ok &= a->d->Close(a->d,f)!=0;
            if (!ok || command(a,cmd)) rc=5;
            a->d->Delete(a->d,path);
            mounts_read(a);
            if (!mounted(a,k)) rc=5;
        }
    }
    a->d->Delete(a->d,dir);
    return rc;
}
