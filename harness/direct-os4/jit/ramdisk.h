/* SPDX-License-Identifier: MPL-2.0 */
static int ram_read(uint8_t *dst,unsigned sector,unsigned sectors,const uint8_t *base,unsigned pages){
    if(!sectors||sectors>8||sector>8388608-sectors||pages>0x16c00)return 3;
    for(unsigned i=0;i<sectors;i++,sector++,dst+=512){
        unsigned entry=dma32(base+(sector>>3)*4);
        if(entry>pages)return 3;
        if(!entry){for(unsigned j=0;j<512;j++)dst[j]=0;}
        else memcpy(dst,base+0x400000+(entry-1)*4096+(sector&7)*512,512);
    }
    return 0;
}
