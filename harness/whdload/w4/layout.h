/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#ifdef W4_MODEL
#define W4_POOL 0x60000000ull
#elif defined(CORE_2711)
#define W4_POOL 0x00600000ull
#else
#define W4_POOL 0x00400000ull
#endif
#if defined(CORE_2711) || (defined(W4_MODEL) && USER_HOST_MB==78)
#define W4_MB 78
#else
#define W4_MB 80
#endif
#define W4_POOL_BYTES (W4_MB<<20)
#define W4_SAVES 0x7c600000ull
#define W4_ARCHIVE 0x7ce00000ull
#include "abi.h"
#define W4_MAX W4_LIMIT
_Static_assert(W4_ARCHIVE+W4_MAX==0x7f800000ull,"W4 archive");
