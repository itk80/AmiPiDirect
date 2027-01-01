/* SPDX-License-Identifier: MPL-2.0
 * After cold reset CIA-A PA0 may still select the ROM overlay.
 * Check the first Copper word before and after releasing it. */
static unsigned aga4_probe,aga4_pins;
static bool chip_select4(void){
    unsigned pra,ddr,v=0;
    if(!cia4(0,false,&pra)||!cia4(2,false,&ddr))return false;
    aga4_pins=pra<<24|ddr<<16;
    if(!display40(LIST40,list40(0))||!fetch40(LIST40,&v))return false;
    aga4_probe=v<<16;
    if(v!=list40(0)){
        pra&=0xfe;ddr|=1;
        if(!cia4(0,true,&pra)||!cia4(2,true,&ddr))return false;
        if(!display40(LIST40,list40(0))||!fetch40(LIST40,&v))return false;
    }
    aga4_probe|=v;
    if(!cia4(0,false,&pra)||!cia4(2,false,&ddr))return false;
    aga4_pins|=pra<<8|ddr;
    return v==list40(0);
}
static void step_aga4(uint64_t t){
    static bool started;
    if(!started){
        started=true;
        if(!chip_select4()){splash40.err=~0u;return;}
    }
    paint40(t);
}
