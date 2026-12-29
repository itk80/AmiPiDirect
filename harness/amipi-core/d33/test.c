/* SPDX-License-Identifier: MPL-2.0 */
#include <exec/execbase.h>
#include <interfaces/exec.h>
#include <stdint.h>
#include "../d27/scan.h"
static volatile uint32_t regs[64] __attribute__((section(".mock_port"),aligned(4)));
static unsigned usb,comp,held,found,queries;
static void lock(struct ExecIFace *e){held++;}
static void unlock(struct ExecIFace *e){held--;}
static struct SignalSemaphore *find(struct ExecIFace *e, CONST_STRPTR name){
    queries++;
    return found?(void*)e:0;
}
static struct ExecIFace exec={.Forbid=lock,.Permit=unlock,.FindSemaphore=find};
static struct ExecBase sys;
int open_usb(char *args,int len,struct ExecBase *s){usb++;return 20;}
int install_composite(char *args,int len,struct ExecBase *s){comp++;return 5;}
extern int _start(char *,int,struct ExecBase *);
int test_init(void){
    sys.MainInterface=(void*)&exec;
    regs[SCAN_PORT/4]=0x54454d50; /* stock firmware temperature */
    regs[0xa0/4]=0x43353635;
    if(_start("",0,&sys)||queries||usb||comp)return 1;
    regs[SCAN_PORT/4]=SCAN_ID;
    if(_start("",0,&sys)!=5||held||usb!=1||comp!=1)return 2;
    found=1;
    if(_start("",0,&sys)!=20||held||usb!=2||comp!=1)return 3;
    found=0;
    regs[0xa0/4]=0;
    if(_start("",0,&sys)!=20||held||usb!=3||comp!=1)return 4;
    return 0;
}
__asm__(".text\n.globl test_start\ntest_start:\n bl test_init\n li 0,1\n sc\n");
