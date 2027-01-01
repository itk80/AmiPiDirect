/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* Register numbers at 0xf70400. All multi-byte values are big endian. */
enum { W4_PINS=46, W4_VIDEO, W4_PRIOR_SIZE=48, W4_PRIOR_CRC, W4_CMD=50, W4_STATUS, W4_CODE, W4_SESSION, W4_DATA, W4_SIZE_REG,
       W4_CRC, W4_GEN, W4_PHASE };
enum { W4_FREE, W4_LOAD, W4_ACTIVE, W4_DRAIN };
enum { W4_BEGIN=1, W4_START, W4_CANCEL, W4_CHECKPOINT, W4_REWIND, W4_RELEASE, W4_IMPORT };
#define W4_ID 0x57340001u
#define W4_OOM 7
#define W4_LIMIT (42u<<20)
