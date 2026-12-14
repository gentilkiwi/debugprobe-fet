/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "probe.h"

enum probe_led {
    PROBE_LED_UART_RX = 1u << 2,
    PROBE_LED_UART_TX = 1u << 3,
    PROBE_LED_USB = 1u << 4
};

/* GPIO ownership stays on core 0, outside target timing and UART interrupts. */
void status_led_init(void);
void status_led_poll(bool usb_ready, uint32_t status);
/* Core 1 publishes complete states; core 0 rejects stale USB generations. */
void status_led_publish(uint32_t epoch, uint32_t status);
uint32_t status_led_read(uint32_t epoch);
