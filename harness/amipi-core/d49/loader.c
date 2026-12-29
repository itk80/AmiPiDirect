/* SPDX-License-Identifier: MPL-2.0
 * QEMU virt only. Feed the Direct FFS loader through bounded semihosting
 * reads. The file is bind-mounted read-only and the PPC has no file names. */
#include <stdint.h>
extern int loader34(unsigned, uint8_t *, uint8_t *);
extern int __real_handoff_test(void);
static long disk;
static long host(long op, uint64_t a, uint64_t b, uint64_t c)
{
    uint64_t args[]={a,b,c};
    register long x0 asm("x0")=op;
    /* SYS_WRITE0 uses a string pointer directly, other calls use a block. */
    register uint64_t *x1 asm("x1")=op==4?(uint64_t *)a:args;
    asm volatile("hlt #0xf000":"+r"(x0):"r"(x1):"memory");
    return x0;
}
int direct_emmc_read(unsigned first,unsigned count,uint8_t *buf)
{
    if(!count || count>8 || first>8388608-count)return 0;
    return !host(10,disk,(262144ull+first)*512,0) &&
           !host(6,disk,(uintptr_t)buf,count*512);
}
void loader_log(const char *msg,unsigned n)
{
    host(4,(uintptr_t)msg,0,0);
    char digits[13]=" 0x00000000\n";
    for(unsigned i=0;i<8;i++)digits[10-i]="0123456789abcdef"[(n>>(4*i))&15];
    host(4,(uintptr_t)digits,0,0);
}
int __wrap_handoff_test(void)
{
    static const char name[]="/work/private/AmiPi603-card.img";
    disk=host(1,(uintptr_t)name,1,sizeof(name)-1);
    if(disk<0)return 48;
    int rc=loader34(8388608,(void*)0x44800000,(void*)0x69000000);
    host(2,disk,0,0);
    if(rc){loader_log("FAIL D49 loader",rc);return 49;}
    rc=__real_handoff_test();
    if(rc)loader_log("FAIL D49 BootArea",rc);
    return rc;
}
