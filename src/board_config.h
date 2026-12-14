/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include "pico.h"

/* Official Debug Probe and Pico/Pico 2 signal layouts, fixed 3.3 V I/O. */
#ifdef RASPBERRYPI_DEBUG_PROBE
#define PROBE_PIN_TCK     12u
#define PROBE_PIN_TDIO    14u
#define PROBE_PIN_TDIO_IN 13u
#define PROBE_HAS_JTAG    0
#define PROBE_HAS_RESET   0
#define PROBE_HAS_SWO     0
#else
#define PROBE_PIN_TCK     2u
#define PROBE_PIN_TDIO    3u
#define PROBE_PIN_TDIO_IN PROBE_PIN_TDIO
#define PROBE_HAS_JTAG    1
#define PROBE_HAS_RESET   1
#define PROBE_HAS_SWO     1
#endif

#define PROBE_UART        uart1
#define PROBE_UART_IRQ    UART1_IRQ
#define PROBE_PIN_UART_TX 4u
#define PROBE_PIN_UART_RX 5u

/* Dedicated trace input on Pico/Pico 2; not exposed on the miniature board. */
#define PROBE_SWO_UART uart0
#define PROBE_SWO_IRQ  UART0_IRQ
#define PROBE_PIN_SWO  13u

/* SWD and SBW use the official DEBUG connector; JTAG shares clock and TMS. */
#define PROBE_PIN_JTAG_TCK PROBE_PIN_TCK
#define PROBE_PIN_JTAG_TMS PROBE_PIN_TDIO
#define PROBE_PIN_SWDIO_IN PROBE_PIN_TDIO_IN
#define PROBE_PIN_JTAG_TDI 6u
#define PROBE_PIN_JTAG_TDO 7u

/* MSP430 TEST and Arm nTRST share one control pin; reset uses the other. */
#define PROBE_PIN_DEBUG_NTRST  8u
#define PROBE_PIN_DEBUG_NRESET 1u
#define PROBE_PIN_MSP430_TEST  PROBE_PIN_DEBUG_NTRST
#define PROBE_JTAG_DEFAULT_HZ  500000u

/* FR2476 UART/BSL P1.4/P1.5 are also its JTAG TCK/TMS. Set to 0 only when
 * application UART wiring uses a different target peripheral/pin pair. */
#ifndef PROBE_JTAG_UART_SHARED_TARGET_PINS
#define PROBE_JTAG_UART_SHARED_TARGET_PINS 1
#endif

#define PROBE_ENTRY_PIO_HZ 2000000u
#define PROBE_UART_BUFFER  1024u
