/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Raspberry Pi Debug Probe's CDC selector; it is never a physical baud rate. */
#define UART_AUTOBAUD_REQUEST 9728u

/* Core 1 only. PIO observes RX without changing its GPIO function or direction.
 * Polling is bounded; silence and a stuck line never stall the target worker.
 * Varied data (or repeated 0x55) must provide single-bit low intervals. */
bool uart_autobaud_start(uint32_t now);
void uart_autobaud_stop(void);
uint32_t uart_autobaud_poll(uint32_t now);
