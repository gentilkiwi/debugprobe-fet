/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include "probe.h"
#include "pico/util/queue.h"

struct uart_format {
    uint32_t baud;
    uint8_t data_bits, parity, stop_bits;
};
/* parity: 0 none, 1 odd, 2 even; stop_bits is 1 or 2. */
extern queue_t uart_to_host, uart_from_host;
void uart_bridge_queues_init(void);                /* core 0, before launch */
uint32_t uart_bridge_led_status(void);             /* core 0: activity snapshot, no UART access */
void uart_bridge_init(void);                       /* all remaining UART calls: core 1 */
void uart_bridge_send_break(uint16_t duration_ms); /* core 1: ordered control */
bool uart_bridge_control(struct probe *probe, const struct uart_format *format);
struct uart_format uart_bridge_console_format(void);
void uart_bridge_poll(void);
void uart_bridge_bsl(bool enabled);
void uart_bridge_debug_hold(bool hold);
void uart_bridge_flush(void);
/* Immutable callbacks, or NULL after rolling back an unsuccessful allocation. */
const struct probe_io *sbw_platform_init(void);
