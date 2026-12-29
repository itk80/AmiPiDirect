/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include "d14_fdt.h"
static uint8_t blob[2097152];
int main(int argc,char **argv){
    assert(argc>1);
    for(int i=1;i<argc;i++){
        FILE *f=fopen(argv[i],"rb"); assert(f);
        unsigned len=fread(blob,1,sizeof blob,f);
        fclose(f);
        assert(compatible(blob,len,"brcm,bcm2712"));
        assert(!compatible(blob,len,"brcm,bcm271"));
        assert(!compatible(blob,len,"linux,dummy-virt"));
        assert(!compatible(blob,be(blob+4)-1,"brcm,bcm2712"));
        blob[12]=0xff;
        assert(!compatible(blob,len,"brcm,bcm2712"));
        printf("PASS D14 FDT %s\n",argv[i]);
    }
}
