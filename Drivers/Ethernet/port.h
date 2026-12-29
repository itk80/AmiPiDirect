#pragma once
#include <stdint.h>

/* PPC board registers, aligned 32-bit big-endian accesses. */
#define ETH_PORT_BASE 0x00f70300u
#define PORT_MAGIC 0x41504554u /* APET */
enum { PORT_ID, PORT_STATE, PORT_MAC_HIGH, PORT_MAC_LOW, PORT_BUFFER, PORT_LENGTH,
       PORT_COMMAND, PORT_BPS };
enum { STATE_THERE = 1, STATE_LINK = 2, STATE_FAILED = 4 };
enum { DO_START = 1, DO_SEND, DO_RECEIVE };
enum { PORT_OK, PORT_REFAULT, PORT_ERROR };
enum { MTU = 1500, HEADER = 14, FRAME = MTU + HEADER };
