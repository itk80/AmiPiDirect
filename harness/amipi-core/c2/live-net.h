/* SPDX-License-Identifier: MPL-2.0
 * CPU0 must keep servicing SD and input even without a lease.
 * A running guest with its interface enabled owns DHCP exclusively. */
enum net4_action { NET4_WAIT, NET4_GUEST, NET4_DISPATCH, NET4_RESTART };
static enum net4_action net4_step(bool enabled, bool linked, uint64_t now){
    if(enabled)return NET4_GUEST;
    if(!linked){
        if(!ip && !offer && !attempts)return NET4_WAIT;
    }else if(ip ? now<expire : (attempts<4 || now<retry)){
        return NET4_DISPATCH;
    }
    ip=offer=attempts=0;
    retry=expire=0;
    xid++;
    return linked?NET4_RESTART:NET4_WAIT;
}
