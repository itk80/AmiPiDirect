/* SPDX-License-Identifier: MPL-2.0
 * Read-only TCG instrumentation for a single PPC vCPU, pinned D5 layout.
 */
#include <stdio.h>
#include <string.h>
#include <qemu-plugin.h>
QEMU_PLUGIN_EXPORT int qemu_plugin_version = QEMU_PLUGIN_VERSION;
static unsigned char tags[0xb00000];
static unsigned events, seen[176];
static void access_cb(unsigned cpu, qemu_plugin_meminfo_t info, uint64_t va, void *pc)
{
    static uint32_t pages[0x1c000];
    static unsigned changes;
    if (va>=0x30000000 && va<0x4c000000 && changes<65536) {
        struct qemu_plugin_hwaddr *h=qemu_plugin_get_hwaddr(info,va);
        if (h && !qemu_plugin_hwaddr_is_io(h)) {
            unsigned idx=(va-0x30000000)>>12;
            uint32_t pa=qemu_plugin_hwaddr_phys_addr(h)>>12;
            if (pages[idx]!=pa) {
                changes++;
                pages[idx]=pa;
                fprintf(stderr,"MAP %05lx %05x\n",(unsigned long)(va>>12),pa);
            }
        }
    }
    static unsigned io;
    if (va>=0xf40000 && va<0xf80000 && io++<96)
        fprintf(stderr,"BOARD %08lx %c %08lx\n",(unsigned long)pc,
                qemu_plugin_mem_is_store(info)?'W':'R',(unsigned long)va);
    static unsigned blit;
    if (va>=0xdff040 && va<0xdff076 && qemu_plugin_mem_is_store(info) && blit++<300)
        fprintf(stderr,"BL %lx %x\n",(unsigned long)va,
        qemu_plugin_mem_size_shift(info)==2 ? __builtin_bswap32(qemu_plugin_mem_get_value(info).data.u32) :
        __builtin_bswap16(qemu_plugin_mem_get_value(info).data.u16));
    static unsigned commands;
    if ((va==0xf70004 || va==0xf70008) && qemu_plugin_mem_is_store(info) && commands<8192)
        fprintf(stderr,"SECTOR %lx %u\n",(unsigned long)va,__builtin_bswap32(qemu_plugin_mem_get_value(info).data.u32));
    if (va==0xf70000 && qemu_plugin_mem_is_store(info) && commands++<65536)
        fprintf(stderr,"SDCMD %08x\n",__builtin_bswap32(qemu_plugin_mem_get_value(info).data.u32));
    if (events>=2048) return;
    if (va>=0x44800000 && va<0x45300000 && tags[va-0x44800000]) {
        unsigned char *tag=&tags[va-0x44800000];
        if (qemu_plugin_mem_is_store(info)) return;
        fprintf(stderr,"TAG %08lx %08lx %u\n",(unsigned long)pc,(unsigned long)va,*tag);
        *tag=0;
        return;
    }
    if (va>=0x452c5b90 && va<0x452c5b90+88*230) {
        unsigned i=(va-0x452c5b90)/230;
        if (pc==(void*)0x448426e8) i+=88;
        if (seen[i]++) return;
    } else if (va==0x451ddfc6) {
        if (!qemu_plugin_mem_is_store(info)) return;
    } else if (va!=4 && !(va>=0x45080678 && va<0x45080684)) return;
    events++;
    fprintf(stderr,"MEM %08lx %c %08lx %08x\n",(unsigned long)pc,
        qemu_plugin_mem_is_store(info)?'W':'R',(unsigned long)va,
        qemu_plugin_mem_size_shift(info)==2 ? __builtin_bswap32(qemu_plugin_mem_get_value(info).data.u32) : 0);
}
static void executed(unsigned cpu, void *pc)
{
    if (events++<2048) fprintf(stderr,"PC %08lx\n",(unsigned long)pc);
}
static void translate(qemu_plugin_id_t id, struct qemu_plugin_tb *tb)
{
    for (size_t i=0;i<qemu_plugin_tb_n_insns(tb);i++) {
        struct qemu_plugin_insn *insn=qemu_plugin_tb_get_insn(tb,i);
        uintptr_t pc=qemu_plugin_insn_vaddr(insn);
        if (pc<0x44800000 || pc>=0x45000000) continue;
        if (pc==0x44d0f244 || pc==0x44d0f248 || pc==0x44d10634 || pc==0x44d10638)
            qemu_plugin_register_vcpu_insn_exec_cb(insn,executed,QEMU_PLUGIN_CB_NO_REGS,(void*)pc);
        qemu_plugin_register_vcpu_mem_cb(insn,access_cb,QEMU_PLUGIN_CB_NO_REGS,QEMU_PLUGIN_MEM_RW,(void*)pc);
    }
}
QEMU_PLUGIN_EXPORT int qemu_plugin_install(qemu_plugin_id_t id, const qemu_info_t *info,
                                          int argc, char **argv)
{
    if (argc!=1 || strncmp(argv[0],"tags=",5)) return -1;
    FILE *f=fopen(argv[0]+5,"r");
    if (!f) return -1;
    unsigned a;
    while (fscanf(f,"%x",&a)==1) {
        if (a<0x44800000 || a>=0x45300000-26) { fclose(f); return -1; }
        tags[a-0x44800000+2]=2;
        tags[a-0x44800000+22]=22;
    }
    fclose(f);
    qemu_plugin_register_vcpu_tb_trans_cb(id, translate);
    return 0;
}
