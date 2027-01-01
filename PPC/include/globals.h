/*
    Copyright © 2019-2026 Michal Schulz <michal.schulz@gmx.de>
    https://github.com/michalsc

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#pragma once
#define DIRECT_JIT_BYTES (64u << 20)
#define DIRECT_TB_MUL 1u
#ifdef __cplusplus
extern "C" {
#endif
extern void *direct_jit_base;
#ifdef __cplusplus
}
#endif
