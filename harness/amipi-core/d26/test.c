/* SPDX-License-Identifier: MPL-2.0 */
#include "probe.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    assert(!jit26(0xfffffff1ffffffffull) && jit26(0xfffffff200000000ull));
    assert(jit26(0xfffffff203ffffffull) && !jit26(0xfffffff204000000ull));
    assert(phase26(1002)==32 && phase26(1898)==928);
    puts("PASS D26 JIT aliases and demo window");
}
