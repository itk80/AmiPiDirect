/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include "../d14_fdt.h"
static unsigned char dtb[0x200000];
static void probe(const char *file,int pi4){
    FILE *f=fopen(file,"rb");
    assert(f);
    unsigned n=fread(dtb,1,sizeof dtb,f);
    assert(n && feof(f));
    fclose(f);
    assert(compatible(dtb,n,"raspberrypi,4-model-b")==pi4);
    assert(compatible(dtb,n,"raspberrypi,4-compute-module")==!pi4);
    assert(!compatible(dtb,20,"raspberrypi,4-model-b"));
}
int main(void){
    probe("/inputs/bcm2711-rpi-4-b.dtb",1);
    probe("/inputs/bcm2711-rpi-cm4.dtb",0);
    puts("PASS Pi 4B and CM4 have distinct root compatible strings");
}
