/* SPDX-License-Identifier: MPL-2.0
 * CM5 clock policy based on bcm2712_vpu_boost_arm_clock in our MPL fork.
 * Request once at boot. Never override thermal or supply protection. */
#pragma once
struct ClockLog { unsigned samples, data[120]; };
static inline unsigned target_hz(unsigned max){
    return max>2400000000u?2400000000u:max;
}
static inline void clock_add(struct ClockLog *log,unsigned hz,unsigned flags,unsigned mc){
    log->data[log->samples%120]=(hz/1000000u)<<16 | ((flags&255)<<8) | ((mc/1000)&255);
    log->samples++;
}
static inline unsigned clock_at(const struct ClockLog *log,unsigned i){
    return log->data[((log->samples>120?log->samples-120:0)+i)%120];
}
