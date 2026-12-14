/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "platform.h"
#include "board_config.h"
#include "status_led.h"
#include "fet_protocol.h"
#include "sbw/mspds/uart_control.h"
#include "uart_break.h"
#include "uart_autobaud.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/uart.h"
#include "pico/stdlib.h"

queue_t uart_to_host, uart_from_host;
static struct uart_format console_format = {115200, 8, 0, 1};
static volatile uint32_t last_rx;
static volatile bool received;
static bool bsl;
static bool enabled = true, native_bsl, debug_hold;
static bool autobaud, autobaud_ready;
static uint8_t native_parity;
static struct uart_break break_state;

enum uart_led_control {
    UART_LED_ENABLED = 1u,
    UART_LED_BREAK = 2u,
    UART_LED_GENERATION = 4u
};
/* Aligned native words cross cores without a lock. Only the RX IRQ writes its
 * counter; core 1 resets it with IRQs excluded. Core 0 owns the hold timers. */
static volatile uint32_t led_rx_count, led_tx_count, led_control;
static uint32_t led_generation;
static bool led_break;

static inline void led_publish(void) {
    uint32_t control = led_generation;

    if (enabled && !debug_hold) {
        control |= UART_LED_ENABLED;

        if (led_break) {
            control |= UART_LED_BREAK;
        }
    }

    __dmb();
    led_control = control;
}

uint32_t uart_bridge_led_status(void) {
    const uint32_t hold_us = 25000u;
    static const uint32_t flags[] = {PROBE_LED_UART_RX, PROBE_LED_UART_TX};
    static uint32_t generation = UINT32_MAX;
    static uint32_t seen[count_of(flags)], started[count_of(flags)];
    static bool active[count_of(flags)];
    uint32_t ret = 0;
    uint32_t control, current_generation, count[count_of(flags)], now;
    unsigned i;

    control = led_control;
    __dmb();
    count[0] = led_rx_count;
    count[1] = led_tx_count;
    __dmb();

    /* A concurrent flush/disable is reconciled on the next USB iteration. */

    if (control == led_control) {
        current_generation = control & ~(UART_LED_GENERATION - 1u);
        now = time_us_32();

        if (generation != current_generation) {
            generation = current_generation;

            for (i = 0; i < count_of(active); i++) {
                active[i] = false;
                seen[i] = 0;
            }
        }

        for (i = 0; i < count_of(active); i++) {
            if (!(control & UART_LED_ENABLED)) {
                active[i] = false;
                seen[i] = 0;
            } else {
                if (seen[i] != count[i]) {
                    active[i] = true;
                    started[i] = now;
                } else if (active[i] && ((uint32_t)(now - started[i]) >= hold_us)) {
                    active[i] = false;
                }

                seen[i] = count[i];
            }

            if (active[i]) {
                ret |= flags[i];
            }
        }

        if (control & UART_LED_BREAK) {
            ret |= PROBE_LED_UART_TX;
        }
    }

    return ret;
}

static inline void break_output(bool active) {
    const uint32_t override = active ? GPIO_OVERRIDE_LOW : GPIO_OVERRIDE_NORMAL;

    /* Override TX without changing PL011 line control or interrupting RX. */
    hw_write_masked(&io_bank0_hw->io[PROBE_PIN_UART_TX].ctrl, override << IO_BANK0_GPIO0_CTRL_OUTOVER_LSB, IO_BANK0_GPIO0_CTRL_OUTOVER_BITS);
    led_break = active;
    led_publish();
}

static void autobaud_cancel(void) {
    if (autobaud) {
        uart_autobaud_stop();
        autobaud = false;
        autobaud_ready = false;
    }
}

void uart_bridge_send_break(uint16_t duration_ms) {
    const uint16_t duration = enabled && !debug_hold ? duration_ms : 0;

    if (autobaud && duration) {
        uart_bridge_flush();
    }

    uart_break_request(&break_state, duration);

    if (!break_state.active) {
        break_output(false);
    }
}

static void __no_inline_not_in_flash_func(rx_irq)(void) {
    uint32_t value;
    uint8_t byte;
    bool activity = false;

    while (uart_is_readable(PROBE_UART)) {
        value = uart_get_hw(PROBE_UART)->dr;
        byte = (uint8_t)value;
        last_rx = time_us_32();
        received = true;
        activity = true;

        queue_try_add(&uart_to_host, &byte);
    }

    if (activity) {
        led_rx_count++;
    }
}

static void apply_format(const struct uart_format *f) {
    uint8_t parity = UART_PARITY_NONE;

    if (f->parity == 2) {
        parity = UART_PARITY_EVEN;
    } else if (f->parity == 1) {
        parity = UART_PARITY_ODD;
    }

    uart_set_baudrate(PROBE_UART, f->baud);
    uart_set_format(PROBE_UART, f->data_bits, f->stop_bits, parity);
}

static void enable(bool value) {
    bool live;
    uint32_t function;

    enabled = value;
    live = value && !debug_hold;

    function = live ? GPIO_FUNC_UART : GPIO_FUNC_SIO;

    uart_set_irqs_enabled(PROBE_UART, live && (!autobaud || autobaud_ready), false);
    gpio_set_dir(PROBE_PIN_UART_TX, GPIO_IN);
    gpio_set_dir(PROBE_PIN_UART_RX, GPIO_IN);
    gpio_set_function(PROBE_PIN_UART_TX, function);
    gpio_set_function(PROBE_PIN_UART_RX, function);
    led_publish();
}

void uart_bridge_debug_hold(bool hold) {
    bool irq_enabled;

    if (hold != debug_hold) {
        /* A pending RX interrupt must not publish bytes before the flush. */
        irq_enabled = irq_is_enabled(PROBE_UART_IRQ);
        irq_set_enabled(PROBE_UART_IRQ, false);
        debug_hold = hold;
        enable(enabled);
        uart_bridge_flush();
        irq_set_enabled(PROBE_UART_IRQ, irq_enabled);
    }
}

void uart_bridge_queues_init(void) {
    queue_init(&uart_to_host, sizeof(uint8_t), PROBE_UART_BUFFER);
    queue_init(&uart_from_host, sizeof(uint8_t), PROBE_UART_BUFFER);
}

struct uart_format uart_bridge_console_format(void) {
    const struct uart_format ret = console_format;

    return ret;
}

void uart_bridge_init(void) {
    uart_init(PROBE_UART, console_format.baud);
    gpio_set_function(PROBE_PIN_UART_TX, GPIO_FUNC_UART);
    gpio_set_function(PROBE_PIN_UART_RX, GPIO_FUNC_UART);
    uart_set_hw_flow(PROBE_UART, false, false);
    uart_set_fifo_enabled(PROBE_UART, true);
    apply_format(&console_format);
    irq_set_exclusive_handler(PROBE_UART_IRQ, rx_irq);
    irq_set_enabled(PROBE_UART_IRQ, true);
    uart_set_irqs_enabled(PROBE_UART, true, false);
    led_publish();
}

static bool uart_bridge_configure(const struct uart_format *f) {
    /* Reserved values must go through control, never become actual rates. */
    bool ret = !fet_reserved_baud(f->baud);

    if (ret) {
        ret = (f->baud >= 1200) && (f->baud <= 1000000) && (f->data_bits >= 5) && (f->data_bits <= 8) && (f->parity <= 2) && ((f->stop_bits == 1) || (f->stop_bits == 2));
    }

    if (ret && bsl) {
        ret = (f->data_bits == 8) && (f->parity == 2) && (f->stop_bits == 1);
    }

    if (ret) {
        if (autobaud) {
            uart_bridge_flush();
        }

        if (!bsl) {
            console_format = *f;
        }

        apply_format(f);
        enable(true);
    }

    return ret;
}

bool uart_bridge_control(struct probe *p, const struct uart_format *format) {
    bool ret;
    struct uart_format f;

    f = *format;

    if (f.baud == UART_AUTOBAUD_REQUEST) {
        ret = !bsl && !debug_hold && !native_parity && (f.data_bits == 8) && !f.parity && (f.stop_bits == 1);

        if (ret) {
            uart_bridge_flush();
            ret = uart_autobaud_start(time_us_32());

            if (ret) {
                autobaud = true;
                autobaud_ready = false;
                enable(true);
            }
        }
    } else if (!fet_reserved_baud(f.baud)) {
        /* Native FET BSL stays at 8E1 after subsequent ordinary rate changes. */

        if (native_bsl) {
            f.data_bits = 8;
            f.parity = 2;
            f.stop_bits = 1;
        } else if (native_parity) {
            f.parity = native_parity;
        }

        ret = uart_bridge_configure(&f);
    } else {
        ret = false;

        switch (f.baud) {
        case TI_UART_BSL_INVOKE:
        case TI_UART_BSL_ATTACH:

            if (p->owner != PROBE_OWNER_DAP) {
                if (p->owner == PROBE_OWNER_TI) {
                    probe_disconnect(p);
                }

                if ((f.baud == TI_UART_BSL_INVOKE) && !p->io.bsl_enter(p->io.ctx)) {
                    probe_disconnect(p);
                } else {
                    uart_bridge_bsl(true);
                    enable(true);
                    p->owner = PROBE_OWNER_TI;
                    p->mode = PROBE_BSL;
                    native_bsl = true;
                    native_parity = 2;
                    ret = true;
                }
            }

            break;
        case TI_UART_DISABLE_BSL:
        case TI_UART_CLOSE:

            if ((p->owner == PROBE_OWNER_TI) && (p->mode == PROBE_BSL)) {
                probe_disconnect(p);
            }

            native_bsl = false;
            native_parity = 0;
            enable(false);
            uart_bridge_flush();
            ret = true;
            break;
        case TI_UART_NO_HANDSHAKE:
        case TI_UART_PARITY_EVEN:

            if ((p->owner == PROBE_OWNER_TI) && (p->mode == PROBE_BSL)) {
                probe_disconnect(p);
            }

            native_bsl = false;
            native_parity = 0;

            if (f.baud == TI_UART_PARITY_EVEN) {
                native_parity = 2;
            }

            f = console_format;
            f.data_bits = 8;
            f.stop_bits = 1;
            f.parity = native_parity;
            ret = uart_bridge_configure(&f);
            break;
        default:
            break; /* No power switching, I2C or RTS/CTS wiring. */
        }
    }

    return ret;
}

void uart_bridge_flush(void) {
    const struct uart_format bsl_format = {9600, 8, 2, 1};
    const struct uart_format *format;
    bool irq_enabled;
    uint8_t byte;

    irq_enabled = irq_is_enabled(PROBE_UART_IRQ);
    irq_set_enabled(PROBE_UART_IRQ, false);
    autobaud_cancel();
    uart_break_request(&break_state, 0);
    break_output(false);
    led_control = led_generation;
    __dmb();
    led_rx_count = 0;
    led_tx_count = 0;

    while (queue_try_remove(&uart_from_host, &byte)) {
    }

    while (queue_try_remove(&uart_to_host, &byte)) {
    }

    /* Reinitialization clears both peripheral FIFOs, including unsent TX. */
    uart_deinit(PROBE_UART);
    format = &console_format;

    if (bsl) {
        format = &bsl_format;
    }

    uart_init(PROBE_UART, format->baud);
    uart_set_hw_flow(PROBE_UART, false, false);
    apply_format(format);
    uart_set_irqs_enabled(PROBE_UART, enabled && !debug_hold, false);
    received = false;
    led_generation += UART_LED_GENERATION;
    led_publish();
    irq_set_enabled(PROBE_UART_IRQ, irq_enabled);
}

void uart_bridge_bsl(bool selected) {
    if (!selected) {
        native_bsl = false;
        native_parity = 0;
    }

    if (selected != bsl) {
        bsl = selected;
        uart_bridge_flush();

        if (selected) {
            enable(true);
        }
    }
}

void __no_inline_not_in_flash_func(uart_bridge_poll)(void) {
    const bool before = break_state.active;
    uint32_t saved;
    uint32_t now;
    uint32_t baud;
    bool blocked;
    bool active_break;
    bool send;
    bool activity = false;
    bool irq_enabled;
    uint8_t byte;

    if (autobaud) {
        baud = uart_autobaud_poll(time_us_32());

        if (baud) {
            irq_enabled = irq_is_enabled(PROBE_UART_IRQ);
            irq_set_enabled(PROBE_UART_IRQ, false);
            console_format = (struct uart_format){baud, 8, 0, 1};

            while (queue_try_remove(&uart_to_host, &byte)) {
            }

            /* Discard RX decoded at the previous rate before enabling the IRQ.
             * Host TX stays queued until the first validated estimate arrives. */
            uart_deinit(PROBE_UART);
            uart_init(PROBE_UART, baud);
            uart_set_hw_flow(PROBE_UART, false, false);
            /* uart_init already enables the FIFO and selects 8N1. */
            received = false;
            autobaud_ready = true;
            uart_set_irqs_enabled(PROBE_UART, enabled && !debug_hold, false);
            irq_set_enabled(PROBE_UART_IRQ, irq_enabled);
        }
    }

    if (break_state.pending || before) {
        saved = save_and_disable_interrupts();
        now = time_us_32();
        blocked = ((uart_get_hw(PROBE_UART)->fr & UART_UARTFR_BUSY_BITS) != 0) || !probe_uart_tx_allowed(bsl, received, now, last_rx);
        active_break = uart_break_poll(&break_state, now, blocked);

        if (active_break != before) {
            break_output(active_break);
        }

        restore_interrupts(saved);
    }

    if (enabled && !debug_hold && (!autobaud || autobaud_ready) && !break_state.active && !break_state.pending) {
        while (uart_is_writable(PROBE_UART)) {
            /* Snapshot time and RX state with the RX ISR excluded. */
            saved = save_and_disable_interrupts();
            send = probe_uart_tx_allowed(bsl, received, time_us_32(), last_rx) && queue_try_remove(&uart_from_host, &byte);

            if (send) {
                uart_get_hw(PROBE_UART)->dr = byte;
                activity = true;
            }

            restore_interrupts(saved);

            if (!send) {
                break;
            }
        }
    }

    if (activity) {
        led_tx_count++;
    }
}
