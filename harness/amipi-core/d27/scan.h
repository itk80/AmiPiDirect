/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#define SCAN_ID 0x52544731u /* RTG1 */
#define SCAN_PORT 0x60u
static inline unsigned scan_read(unsigned off,unsigned seq,unsigned cpu2,int wr){
    if(wr || !cpu2)return 0;
    if(off==SCAN_PORT)return SCAN_ID;
    if(off==SCAN_PORT+4)return seq;
    return 0;
}
