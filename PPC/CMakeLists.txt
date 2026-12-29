# SPDX-License-Identifier: MPL-2.0
# The PowerPC part of AmiPiDirect (engine, MMU and what they stand on) as libdirect_ppc.a.
# Alone: sh PPC/build.sh. From the platform's CMakeLists.txt: add_subdirectory(PPC), target direct_ppc.
# INTEGRATION.md says what the library needs and what it gives.
cmake_minimum_required(VERSION 3.20)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(direct_ppc LANGUAGES C)
  enable_testing()
endif()
if(NOT CMAKE_CXX_COMPILER)      # the C++ compiler of the C compiler in use
  string(REGEX REPLACE "gcc(-[0-9]+)?$" "g++\\1" CMAKE_CXX_COMPILER "${CMAKE_C_COMPILER}")
endif()
enable_language(CXX)

set(PPC_MAX_BLOCKS 65536 CACHE STRING "Blocks of translated code: 65536 or 16384, as in D42")
option(PPC_COUNTERS "ppc_count() and ppc_sample(), for measurements" OFF)

# The member names matter: the linker scripts of D42 place the tables of *blocks.c.o
add_library(direct_ppc STATIC engine.c blocks.c translate.c glue.cpp start-direct.cpp
  src/PPC_MMU.cpp src/tlsf.c src/globals.c src/support.c)
# include/ first, then this directory.
target_include_directories(direct_ppc PRIVATE include .)
target_compile_definitions(direct_ppc PRIVATE PPC_ENGINE_OWN=1 RASPI NDEBUG PPC_MAX_BLOCKS=${PPC_MAX_BLOCKS}
  PPC_SO_PROPAGATION=1 PPC_SYSTEM_MODE=1 PPC_SYSTEM_PVR=0x00070101
  PPC_TLB_WAYS=8 PPC_TLB_SETS_LOG2=12 PPC_ITLB_SETS_LOG2=9 PPC_TLB_SPARSE_INVALIDATE=1
  $<$<BOOL:${PPC_COUNTERS}>:PPC_COUNTERS=1>)
# x12 and v19-v26 are never touched by compiled code: see INTEGRATION.md
target_compile_options(direct_ppc PRIVATE $<$<COMPILE_LANGUAGE:C>:-std=gnu2x> $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++23 -fno-rtti>
  -mbig-endian -ffreestanding -O3 -march=armv8-a+crc -mtune=cortex-a72 -fomit-frame-pointer -fno-exceptions
  -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-stack-protector -fno-pic -fno-pie -fno-semantic-interposition
  -falign-functions=32 -Wall -Wextra -Werror -ffixed-x12 -mno-outline-atomics -ffunction-sections -fdata-sections)
foreach(i RANGE 19 26)
  target_compile_options(direct_ppc PRIVATE -ffixed-q${i} -ffixed-v${i} -ffixed-d${i})
endforeach()

if(PPC_MAX_BLOCKS EQUAL 65536 AND NOT PPC_COUNTERS)
  add_test(NAME ppc_d42 COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/check.sh $<TARGET_FILE:direct_ppc>)
endif()
