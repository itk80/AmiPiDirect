/* SPDX-License-Identifier: MPL-2.0
 * CPU0 owns CIA-A. Read ICR only once, including during the USB panel.
 * A floating bus must never trigger a handshake write. */
static bool cia_key(unsigned *acked){
    unsigned icr;
    if(rp_cycle(&ps,0xbfed01,1,false,&icr))return false;
    if(icr==255)return false;
    if(icr&8){
        unsigned serial,cra;
        if(rp_cycle(&ps,0xbfec01,1,false,&serial) ||
           rp_cycle(&ps,0xbfee01,1,false,&cra))return false;
        if(cra==255)return false;
        unsigned pulse=(cra&0xaf)|64;
        if(rp_cycle(&ps,0xbfee01,1,true,&pulse))return false;
        pause_us(90);
        pulse&=~64;
        if(rp_cycle(&ps,0xbfee01,1,true,&pulse))return false;
        if(acked)(*acked)++;
        else capture(&pad,serial);
    }
    return true;
}
