/* SPDX-License-Identifier: MPL-2.0 */
if(a>=0xf50000 && a<=0xf5000c){
    static unsigned calls;
    static const unsigned offset[]={0,0,2,2,4,4,8,12};
    static const unsigned width[]={1,1,2,2,4,4,4,4};
    static const unsigned value[]={0x18,0x18,0xef18,0xef18,0xabcdef18,0xabcdef18,1,0};
    unsigned k=calls++;
    say("D42 MMIO ");hex(k);hex(a);hex(v);put(10);
    if(k>7 || offset[k]+0xf50000!=a || size!=width[k] ||
       write!=(k>=6 || !(k&1)) || (write && (v & (0xffffffffu>>(32-8*size)))!=value[k])){
        say("FAIL D42\n");semi(0x20,0x20026,1,0);
    }
    if(!write)f[r]=value[k];
    if(k==6)*(volatile uint32_t*)AT(0x46000000)=42;
    if(k==7){say("PASS D42 IRQ RFI MMIO DMA ICBI BAT TLBIE\n");semi(0x20,0x20026,0,0);}
    SET(elr_el1,pc+4);return;
}
