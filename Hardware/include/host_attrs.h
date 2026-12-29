/*
    Copyright © 2019 Michal Schulz <michal.schulz@gmx.de>
    https://github.com/michalsc

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/
#define MMU_NG          0x800
#define MMU_ACCESS      0x400
#define MMU_ISHARE      0x300
#define MMU_ALLOW_EL0   0x040
#define MMU_ATTR(x)     (((x) & 7) << 2)
#define MMU_ATTR_CACHED         MMU_ATTR(1)
#define MMU_ATTR_UNCACHED       MMU_ATTR(2)
