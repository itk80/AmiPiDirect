/* SPDX-License-Identifier: MPL-2.0 */
#include "fat4.h"
#include <assert.h>
#include <string.h>
static uint8_t disk[8][512];
static int read4(unsigned a,unsigned n,uint8_t *p){
    if(n!=1||a>=8)return 0;
    memcpy(p,disk[a],512);return 1;
}
int main(void){
    uint8_t *b=disk[1],*e=disk[3];
    disk[0][510]=b[510]=85;disk[0][511]=b[511]=170;
    disk[0][450]=6;disk[0][454]=1;disk[0][458]=7;
    b[12]=2;b[13]=b[14]=b[16]=b[22]=1;b[17]=16;b[19]=7;
    assert(boot4(8,read4)==AUTO4);
    memcpy(e,"AMIPIBT CFG",11);e[26]=2;e[28]=6;
    memcpy(disk[4],"nvme\r\n",6);
    assert(boot4(8,read4)==NVME4);
    b[17]=b[22]=0;b[36]=1;b[44]=2;e[26]=3;
    assert(boot4(8,read4)==NVME4);
    memcpy(disk[4],"emmc\r\n",6);assert(boot4(8,read4)==EMMC4);
    memcpy(disk[4],"auto\r\n",6);assert(boot4(8,read4)==AUTO4);
    e[26]=255;assert(boot4(8,read4)==EMMC4);
    disk[0][458]=8;assert(boot4(8,read4)==EMMC4);
}
