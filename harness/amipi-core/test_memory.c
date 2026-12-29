/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <assert.h>
#include "memory.h"
static uint8_t blob[1024*1024];
int main(int argc,char **argv){
    assert(argc==4);
    for(int i=1;i<argc;i++){
        FILE *f=fopen(argv[i],"rb");assert(f);
        unsigned len=fread(blob,1,sizeof blob,f);
        fclose(f);
        assert(len>=40);
        int allowed=board_memory(blob,len,66731);
        printf("DTB %s allowed=%d\n",argv[i],allowed);
        assert(allowed==(i==2));
        assert(!board_memory(blob,len-1,66731));
        assert(!board_memory(blob,len,0x16401));
    }
}
