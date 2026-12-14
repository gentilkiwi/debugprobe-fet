/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* USB CDC duration: zero cancels, 0xffff holds until explicitly cancelled.
 * Start after the UART FIFO drains and BSL pacing allows TX; RX stays active. */
struct uart_break {
    uint32_t started;
    uint16_t duration;
    bool active, pending;
};
static inline void uart_break_request(struct uart_break *b, uint16_t duration) {
    b->duration = duration;
    b->pending = duration != 0;

    if (!duration) {
        b->active = false;
    }
}

static inline bool uart_break_poll(struct uart_break *b, uint32_t now, bool tx_blocked) {
    bool ret;

    if (b->pending && (!tx_blocked || b->active)) {
        b->started = now;
        b->active = true;
        b->pending = false;
    }

    if (b->active && (b->duration != UINT16_MAX) && ((uint32_t)(now - b->started) >= (uint32_t)b->duration * 1000u)) {
        b->active = false;
    }

    ret = b->active;
    return ret;
}
