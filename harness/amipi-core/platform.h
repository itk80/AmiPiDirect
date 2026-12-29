/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#ifdef CORE_2711
/* BCM2711 (Pi 4, CM4): devices in the last 64 MiB below 4 GiB. The PL011 pins
   are PiStorm data lines, so the UART is for a bare board and QEMU only. */
#define UART_PA 0xfe201000
#define GICD_PA 0xff841000
#define GICC_PA 0xff842000
#define MAILBOX_PA 0xfe00b880
#define SOC_NAME "brcm,bcm2711"
#define CORE_BASE 0
#elif defined(CORE_2712)
#define MAILBOX_PA 0x107c013880ull
#define SOC_NAME "brcm,bcm2712"
#define UART_PA 0x107d001000
#define GICD_PA 0x107fff9000
#define GICC_PA 0x107fffa000
#define CORE_BASE 0
#else
#define UART_PA 0x09000000
#define GICD_PA 0x08000000
#define GICC_PA 0x08010000
#define CORE_BASE 0x40000000
#define MAILBOX_PA 0x107c013880ull
#define SOC_NAME "brcm,bcm2712"
#endif
#define DISPLAY_INFO 0x68201000
