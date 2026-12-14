/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "swo.h"
#include "board_config.h"
#include "usb/cmsis_dap_protocol.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/uart.h"
#include "pico/stdlib.h"

#if PROBE_HAS_SWO
static uint8_t trace_data[SWO_BUFFER_SIZE];
static volatile uint32_t trace_head, trace_tail, trace_tick;
static volatile uint8_t trace_errors;
static volatile bool capturing;
static bool enabled;
static uint32_t configured_baud;

static void __no_inline_not_in_flash_func(swo_rx_irq)(void) {
    uint32_t value, head;
    unsigned count = 0;
    bool received = false;

    /* A continuously active input must not hold core 1 inside this handler.
     * The FIFO level/timeout interrupt schedules any remaining bytes. */

    while (capturing && (count < 32u) && uart_is_readable(PROBE_SWO_UART)) {
        value = uart_get_hw(PROBE_SWO_UART)->dr;
        count++;

        if (value & UART_UARTDR_OE_BITS) {
            trace_errors |= DAP_SWO_BUFFER_OVERRUN;
        }

        if (value & (UART_UARTDR_BE_BITS | UART_UARTDR_PE_BITS | UART_UARTDR_FE_BITS)) {
            trace_errors |= DAP_SWO_STREAM_ERROR;
        } else {
            head = trace_head;

            if ((uint32_t)(head - trace_tail) < sizeof(trace_data)) {
                trace_data[head % sizeof(trace_data)] = (uint8_t)value;
                trace_head = head + 1u;
                received = true;
            } else {
                trace_errors |= DAP_SWO_BUFFER_OVERRUN;
            }
        }
    }

    if (received) {
        trace_tick = time_us_32();
    }

    value = uart_get_hw(PROBE_SWO_UART)->rsr;

    if (value & UART_UARTRSR_OE_BITS) {
        trace_errors |= DAP_SWO_BUFFER_OVERRUN;
    }

    if (value & (UART_UARTRSR_BE_BITS | UART_UARTRSR_PE_BITS | UART_UARTRSR_FE_BITS)) {
        trace_errors |= DAP_SWO_STREAM_ERROR;
    }

    uart_get_hw(PROBE_SWO_UART)->rsr = 0;
}

static void clear_trace(void) {
    trace_head = 0;
    trace_tail = 0;
    trace_tick = 0;
    trace_errors = 0;
}

static void stop_capture(void) {
    if (enabled) {
        uart_set_irqs_enabled(PROBE_SWO_UART, false, false);
        irq_set_enabled(PROBE_SWO_IRQ, false);
        hw_clear_bits(&uart_get_hw(PROBE_SWO_UART)->cr, UART_UARTCR_RXE_BITS);

        if (capturing) {
            swo_rx_irq();
        }
    }

    capturing = false;
}

static bool trace_mode(bool enable) {
    bool ret = true;
    bool was_enabled;
    uint32_t saved;

    saved = save_and_disable_interrupts();
    stop_capture();
    was_enabled = enabled;
    enabled = false;
    configured_baud = 0;
    clear_trace();
    restore_interrupts(saved);

    if (was_enabled) {
        uart_deinit(PROBE_SWO_UART);
    }

    /* UART format/divider writes can wait for character periods. The SWO IRQ
     * stays disabled while other IRQs, especially the target UART, may run. */
    gpio_init(PROBE_PIN_SWO);
    gpio_set_dir(PROBE_PIN_SWO, GPIO_IN);
    gpio_disable_pulls(PROBE_PIN_SWO);

    if (enable) {
        ret = uart_init(PROBE_SWO_UART, 115200u) != 0;

        if (ret) {
            hw_clear_bits(&uart_get_hw(PROBE_SWO_UART)->cr, UART_UARTCR_RXE_BITS | UART_UARTCR_TXE_BITS);
            uart_set_hw_flow(PROBE_SWO_UART, false, false);
            uart_set_fifo_enabled(PROBE_SWO_UART, true);
            uart_set_format(PROBE_SWO_UART, 8, 1, UART_PARITY_NONE);
            gpio_set_function(PROBE_PIN_SWO, GPIO_FUNC_UART);
            enabled = true;
        }
    }

    return ret;
}

static void trace_reset(void) {
    trace_mode(false);
}

static uint32_t trace_baudrate(uint32_t requested) {
    uint32_t ret = 0, saved;
    bool resume;

    saved = save_and_disable_interrupts();
    resume = capturing;
    stop_capture();
    configured_baud = 0;
    restore_interrupts(saved);

    if (enabled && requested) {
        ret = uart_set_baudrate(PROBE_SWO_UART, requested);
        configured_baud = ret;

        if (resume && ret) {
            saved = save_and_disable_interrupts();
            capturing = true;
            hw_set_bits(&uart_get_hw(PROBE_SWO_UART)->cr, UART_UARTCR_RXE_BITS);
            irq_set_enabled(PROBE_SWO_IRQ, true);
            uart_set_irqs_enabled(PROBE_SWO_UART, true, false);
            restore_interrupts(saved);
        }
    }

    return ret;
}

static bool trace_control(bool start) {
    bool ret = true;
    uint32_t saved;

    if (start && !capturing) {
        ret = enabled && configured_baud;

        if (ret) {
            uart_set_fifo_enabled(PROBE_SWO_UART, false);
            uart_set_fifo_enabled(PROBE_SWO_UART, true);
            uart_get_hw(PROBE_SWO_UART)->rsr = 0;
            saved = save_and_disable_interrupts();
            clear_trace();
            capturing = true;
            hw_set_bits(&uart_get_hw(PROBE_SWO_UART)->cr, UART_UARTCR_RXE_BITS);
            irq_set_enabled(PROBE_SWO_IRQ, true);
            uart_set_irqs_enabled(PROBE_SWO_UART, true, false);
            restore_interrupts(saved);
        }
    } else if (!start) {
        saved = save_and_disable_interrupts();
        stop_capture();
        restore_interrupts(saved);
    }

    return ret;
}

static void trace_snapshot(struct swo_capture *capture, bool clear_errors) {
    const uint32_t saved = save_and_disable_interrupts();

    capture->status = trace_errors | (capturing ? DAP_SWO_CAPTURE_ACTIVE : 0u);
    capture->count = trace_head - trace_tail;
    capture->index = trace_head;
    capture->timestamp = trace_tick;

    if (clear_errors) {
        trace_errors = 0;
    }

    restore_interrupts(saved);
}

static size_t trace_read(uint8_t *data, size_t capacity, struct swo_capture *capture) {
    size_t ret, i;
    uint32_t tail;

    trace_snapshot(capture, true);
    ret = capture->count < capacity ? capture->count : capacity;
    tail = trace_tail;

    /* The IRQ producer cannot overwrite unread slots. Keep the old tail until
     * copying finishes so the entire copy can run with interrupts enabled. */

    for (i = 0; i < ret; i++) {
        data[i] = trace_data[(tail + i) % sizeof(trace_data)];
    }

    __dmb();
    trace_tail = tail + (uint32_t)ret;
    return ret;
}
#endif

const struct swo_io *swo_uart_init(void) {
    const struct swo_io *ret = NULL;
#if PROBE_HAS_SWO
    static const struct swo_io io = {trace_reset, trace_mode, trace_baudrate, trace_control, trace_snapshot, trace_read};

    irq_set_enabled(PROBE_SWO_IRQ, false);
    irq_set_exclusive_handler(PROBE_SWO_IRQ, swo_rx_irq);
    ret = &io;
#endif
    return ret;
}
