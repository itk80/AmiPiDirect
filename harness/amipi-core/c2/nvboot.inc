/* SPDX-License-Identifier: MPL-2.0 */
#define CM4_NVME 1
#define N2_WRITE 1
#define N6 1
#include "nv4.inc"
#include "nvboot.h"
static int receipt4(unsigned op,unsigned a,unsigned n,uint8_t *p){
    return op==READ3 && read0(&nv4_media,a,n,p,512);
}
static int boot4_live;
static unsigned boot4_open(void){
    unsigned diag[4]={0};
    if(nv4_start(diag)!=SPAN5 || diag[0]!=7 || !boot4_check(&nv4_media,receipt4)){
        value("NV4 BLOCK",diag[0]);return 0;
    }
    report("NV4 N6 OK");
    boot4_live=1;
    return SPAN5;
}
int loader4_read(unsigned a,unsigned n,uint8_t *p){
    if(!boot4_live || failed1 || !nv4_range(SPAN5,a,n,1) ||
       !read0(&nv4_media,START5+a,n,p,4096))return 0;
    present6(a,n,p);
    return 1;
}
static int boot4_write(unsigned a,unsigned n,uint8_t *p){
    if(!boot4_live || failed1 || !boot4_range(a,n))return 0;
    if(boot4_store(&nv4_media,a,n,p,store2,flush2))return 1;
    boot4_live=0;
    return 0;
}
