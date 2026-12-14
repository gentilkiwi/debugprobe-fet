/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "platform.h"
#include "board_config.h"
#include "status_led.h"
#include "usb/fet_protocol.h"
#include "sbw/mspds/hal_runtime.h"
#include "sbw/mspds/fet_backend.h"
#include "usb/usb_layout.h"
#include "usb/usb_cdc_control.h"
#include "usb/usb_recovery.h"
#include "usb/uart_autobaud.h"
#include "usb/dap_queue.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "pico/unique_id.h"
#include "hardware/sync.h"
#include "device/dcd.h"
#include "tusb.h"
#include <string.h>

enum job_kind {
    JOB_DAP,
    JOB_UART_FORMAT,
    JOB_UART_BREAK,
    JOB_FET,
    JOB_FET_RX_TIMEOUT
};

struct job {
    uint32_t epoch;
    uint32_t abort_epoch;
    enum job_kind kind;
    size_t size;
    union {
        uint8_t packet[FET_REQUEST_MAX];
        struct {
            struct uart_format format;
            uint32_t sequence;
            uint16_t break_ms;
        } uart;
    } data;
};
struct reply {
    uint32_t epoch;
    size_t size;
    bool completion, uart_reset;
    uint8_t packet[FET_RESPONSE_MAX];
};
/* Each phase finishes copying before the next phase reuses this storage. */
union usb_work {
    struct job job;
    struct reply reply;
};
static queue_t jobs, replies, fet_replies;
static volatile bool usb_configured;
/* Aligned 32-bit generation: core 0 writes, core 1 reads. Queues provide the
 * publication barriers for jobs/replies. No shared target state or pointers. */
static volatile uint32_t usb_epoch;
/* Core 1 publishes only after old UART queues/peripheral state are flushed. */
static volatile uint32_t uart_epoch = UINT32_MAX;
/* Published before uart_epoch; core 0 reads only after acknowledging that epoch. */
static struct uart_format restored_uart_format;
static bool uart_format_restore_pending = true;
static volatile uint32_t dap_abort_epoch;
struct worker_state {
    uint32_t epoch, abort_epoch;
};
static struct dap_queue dap_requests;
static uint32_t frontend_epoch;
static bool busy, uart_paused;
static bool fet_busy;
static struct fet_rx fet_input;
static uint32_t uart_sequence;
static volatile uint32_t applied_uart_sequence;
/* Core 1 publishes the last successful request before its completion sequence. */
static struct uart_format applied_uart_format;
static uint32_t applied_uart_epoch;
static bool uart_control_waiting;

static void frontend_sync(void) {
    const uint32_t epoch = usb_epoch;

    if (frontend_epoch != epoch) {
        frontend_epoch = epoch;
        dap_requests = (struct dap_queue){0};
        busy = false;
        uart_paused = false;
        uart_control_waiting = false;
        uart_format_restore_pending = true;
        fet_busy = false;
        fet_rx_reset(&fet_input);
    }
}

static void cancel_session(void) {
    const uint32_t saved = save_and_disable_interrupts();
    usb_epoch++;
    restore_interrupts(saved);
}

void tud_event_hook_cb(uint8_t rhport, uint32_t event, bool in_isr) {
    (void)rhport;
    (void)in_isr;

    if ((event == DCD_EVENT_BUS_RESET) || (event == DCD_EVENT_UNPLUGGED)) {
        usb_configured = false;
        cancel_session();
    }
}

static uint32_t hal_now(void *ctx) {
    uint32_t ret;

    (void)ctx;
    ret = time_us_32();
    return ret;
}

static bool hal_cancelled(void *ctx) {
    const bool ret = ((const struct worker_state *)ctx)->epoch != usb_epoch;

    return ret;
}

static bool dap_aborted(void *ctx) {
    const bool ret = dap_abort_epoch != ((const struct worker_state *)ctx)->abort_epoch;

    return ret;
}

static void hal_delay(void *ctx, uint32_t us) {
    (void)ctx;
    uart_bridge_poll();
    busy_wait_us_32(us);
}

static bool worker_uart_control(struct probe *probe, const struct job *job) {
    bool ret = true;

    if (job->kind == JOB_UART_FORMAT) {
        if (uart_bridge_control(probe, &job->data.uart.format)) {
            applied_uart_format = job->data.uart.format;
        }
    } else if (job->kind == JOB_UART_BREAK) {
        uart_bridge_send_break(job->data.uart.break_ms);
    } else {
        ret = false;
    }

    if (ret) {
        applied_uart_epoch = job->epoch;
        __dmb();
        applied_uart_sequence = job->data.uart.sequence;
    }

    return ret;
}

static void worker(void) {
    const struct probe_io *io;
    struct worker_state state;
    struct probe probe;
    static struct fet_session fet; /* Bounded stream buffer, never on the 4 KiB stack. */
    struct ti_hal_platform platform;
    struct fet_backend backend;
    struct job job;
    struct reply reply = {0};
    queue_t *destination;
    uint32_t epoch;
    uint32_t uart_generation;

    uart_bridge_init();
    io = sbw_platform_init();

    if (!io) {
        panic("Cannot initialize probe I/O");
    }

    state = (struct worker_state){.epoch = usb_epoch};
    probe_init(&probe, io);
    probe.io.swo = swo_uart_init();
    probe.io.ctx = &state;
    probe.io.now_us = hal_now;
    probe.io.delay_us = hal_delay;
    probe.io.cancelled = hal_cancelled;
    probe.io.dap_aborted = dap_aborted;
    pico_get_unique_board_id_string(probe.serial, sizeof(probe.serial));
    platform = (struct ti_hal_platform){&state, hal_now, hal_cancelled, hal_delay};
    ti_hal_init(&probe, &platform);
    backend = ti_fet_backend();
    fet_session_init(&fet, &backend);

    while (true) {
        epoch = usb_epoch;

        if (state.epoch != epoch) {
            probe_disconnect(&probe);
            fet_session_reset(&fet);
            uart_bridge_flush();
            state.epoch = epoch;
        }

        /* TI can release the physical pins while its application keeps running. */
        status_led_publish(state.epoch, (probe.owner == PROBE_OWNER_TI) || ((probe.owner == PROBE_OWNER_NONE) && probe.ti_status) ? probe.ti_status : probe.host_status);

        if (uart_epoch != state.epoch) {
            restored_uart_format = uart_bridge_console_format();
            applied_uart_format = restored_uart_format;
            __dmb();
            uart_epoch = state.epoch;
        }

        uart_bridge_poll();

        if (!queue_try_remove(&jobs, &job)) {
            if (queue_is_empty(&fet_replies)) {
                reply.size = fet_poll(&fet, time_us_32(), reply.packet);

                if (reply.size && (state.epoch == usb_epoch)) {
                    reply.epoch = state.epoch;
                    reply.completion = false;
                    reply.uart_reset = false;
                    queue_try_add(&fet_replies, &reply);
                }
            }

            tight_loop_contents();
            continue;
        }

        if ((job.epoch != state.epoch) || (job.epoch != usb_epoch)) {
            continue;
        }

        if (worker_uart_control(&probe, &job)) {
            continue;
        }

        reply = (struct reply){.epoch = state.epoch, .completion = true};
        destination = &replies;

        if ((job.kind == JOB_FET) || (job.kind == JOB_FET_RX_TIMEOUT)) {
            destination = &fet_replies;

            if (job.kind == JOB_FET) {
                reply.size = fet_process(&fet, job.data.packet, job.size, time_us_32(), reply.packet);
            } else {
                reply.size = fet_receive_timeout(&fet, job.data.packet[0], reply.packet);
            }
        } else {
            state.abort_epoch = job.abort_epoch;
            uart_generation = probe.uart_generation;
            reply.size = probe_process(&probe, job.data.packet, job.size, reply.packet);
            reply.uart_reset = probe.uart_generation != uart_generation;
        }

        /* Disconnect cancels results after the bounded local operation,
         * never halfway through a PIO pulse. */
        status_led_publish(state.epoch, (probe.owner == PROBE_OWNER_TI) || ((probe.owner == PROBE_OWNER_NONE) && probe.ti_status) ? probe.ti_status : probe.host_status);

        while ((state.epoch == usb_epoch) && !queue_try_add(destination, &reply)) {
            uart_bridge_poll();
        }
    }
}

void tud_vendor_rx_cb(uint8_t itf, const uint8_t *buffer, uint16_t size) {
    uint8_t packet[PROBE_PACKET_SIZE];
    size_t received;
    size_t count;
    size_t outstanding;

    (void)itf;
    (void)buffer;
    frontend_sync();
    /* A reset IRQ can precede dispatch of an older OUT completion. */

    if (usb_configured) {
        count = size;

        if (count > sizeof(packet)) {
            count = sizeof(packet);
        }

        /* Drain at receipt so an out-of-band abort cannot consume the prefix
         * of a pending command in TinyUSB's byte FIFO. */
        received = tud_vendor_read(packet, count);

        if (received && (received == size)) {
            if (packet[0] == ID_DAP_TransferAbort) {
                dap_abort_epoch++;
            } else {
                outstanding = dap_requests.count;

                if (busy) {
                    outstanding++;
                }

                if (outstanding < PROBE_MAX_OUTSTANDING) {
                    dap_queue_push(&dap_requests, packet, size, dap_abort_epoch);
                }
            }
        }
    }
}

void tud_umount_cb(void) {
    usb_configured = false;
    cancel_session();
    frontend_sync();
}

void tud_mount_cb(void) {
    /* Also invalidate work after a USB bus reset that reconfigures the device. */
    const uint32_t saved = save_and_disable_interrupts();
    tud_umount_cb();
    usb_configured = true;
    restore_interrupts(saved);
}

static bool submit_uart_control(struct job *job) {
    bool ret = false;

    frontend_sync();

    if (usb_configured) {
        job->epoch = frontend_epoch;
        job->data.uart.sequence = uart_sequence + 1u;

        if (queue_try_add(&jobs, job)) {
            uart_sequence++;
            uart_control_waiting = true;
            ret = true;
        }
    }

    return ret;
}

bool usb_cdc_submit_format(const cdc_line_coding_t *coding) {
    struct job job = {.kind = JOB_UART_FORMAT};
    bool ret;
    const uint8_t stop_bits = coding->stop_bits == 0 ? 1 : 2;

    job.data.uart.format = (struct uart_format){coding->bit_rate, coding->data_bits, coding->parity, stop_bits};
    ret = submit_uart_control(&job);

    if (ret) {
        /* A fresh host setting supersedes the reset snapshot for this epoch. */
        uart_format_restore_pending = false;
    }

    if (ret && (fet_reserved_baud(coding->bit_rate) || (coding->bit_rate == UART_AUTOBAUD_REQUEST))) {
        tud_cdc_n_read_flush(PROBE_CDC_UART);
        tud_cdc_n_write_clear(PROBE_CDC_UART);
    }

    return ret;
}

bool usb_cdc_submit_break(uint16_t duration_ms) {
    struct job job = {.kind = JOB_UART_BREAK};
    bool ret;

    job.data.uart.break_ms = duration_ms;
    ret = submit_uart_control(&job);
    return ret;
}

static void fet_usb_poll(union usb_work *work) {
    uint8_t byte;

    if (queue_try_peek(&fet_replies, &work->reply)) {
        if (work->reply.epoch != usb_epoch) {
            queue_try_remove(&fet_replies, &work->reply);
        } else if (!work->reply.size || (tud_cdc_n_write_available(PROBE_CDC_FET) >= work->reply.size)) {
            if (work->reply.size) {
                tud_cdc_n_write(PROBE_CDC_FET, work->reply.packet, work->reply.size);
            }

            queue_try_remove(&fet_replies, &work->reply);

            if (work->reply.completion) {
                fet_busy = false;
            }
        }
    }

    /* Separate reply queues keep a stalled TI COM from blocking DAP. */
    tud_cdc_n_write_flush(PROBE_CDC_FET);

    if (!fet_busy && !queue_is_full(&jobs)) {
        if (fet_rx_expired(&fet_input, time_us_32())) {
            work->job = (struct job){.epoch = frontend_epoch, .kind = JOB_FET_RX_TIMEOUT};

            if (fet_input.used > 2) {
                work->job.data.packet[0] = fet_input.packet[2];
            }

            fet_busy = queue_try_add(&jobs, &work->job);

            if (fet_busy) {
                fet_rx_reset(&fet_input);
                tud_cdc_n_read_flush(PROBE_CDC_FET);
            }
        } else {
            while (tud_cdc_n_available(PROBE_CDC_FET)) {
                if (tud_cdc_n_read(PROBE_CDC_FET, &byte, 1) != 1) {
                    break;
                }

                if (fet_rx_push(&fet_input, byte, time_us_32())) {
                    work->job = (struct job){.epoch = frontend_epoch, .kind = JOB_FET};
                    work->job.size = fet_input.used;
                    memcpy(work->job.data.packet, fet_input.packet, work->job.size);
                    /* Core 0 is the only producer; the checked slot stays free. */
                    fet_busy = queue_try_add(&jobs, &work->job);
                    fet_rx_reset(&fet_input);
                    break;
                }
            }
        }
    }
}

static void uart_usb_poll(void) {
    uint32_t saved;
    uint8_t buffer[CFG_TUD_CDC_EP_BUFSIZE];
    size_t count;
    size_t capacity;
    size_t i;

    /* Exclude reset generation changes for this bounded batch. Core 1 must
     * publish its flush before a reconnected host can exchange UART bytes. */
    saved = save_and_disable_interrupts();

    if ((uart_epoch == frontend_epoch) && (frontend_epoch == usb_epoch)) {
        __dmb();
        /* Core 0 is the only producer. Core 1 can only free space. */
        count = uart_from_host.element_count - queue_get_level(&uart_from_host);

        if (count > sizeof(buffer)) {
            count = sizeof(buffer);
        }

        if (count) {
            count = tud_cdc_n_read(PROBE_CDC_UART, buffer, count);

            for (i = 0; i < count; i++) {
                queue_try_add(&uart_from_host, buffer + i);
            }
        }

        capacity = tud_cdc_n_write_available(PROBE_CDC_UART);

        if (capacity > sizeof(buffer)) {
            capacity = sizeof(buffer);
        }

        count = 0;

        while ((count < capacity) && queue_try_remove(&uart_to_host, buffer + count)) {
            count++;
        }

        /* TinyUSB and this FIFO share core 0; capacity cannot shrink here. */

        if (count) {
            tud_cdc_n_write(PROBE_CDC_UART, buffer, count);
        }

        tud_cdc_n_write_flush(PROBE_CDC_UART);
    }

    restore_interrupts(saved);
}

static void restore_uart_format(void) {
    const uint32_t saved = save_and_disable_interrupts();
    cdc_line_coding_t coding;

    /* With reset IRQs excluded, core 1 cannot begin publishing another epoch.
     * A queued setting from the new host must retain its accepted coding. */

    if (uart_format_restore_pending && (uart_epoch == usb_epoch) && (frontend_epoch == usb_epoch)) {
        __dmb();
        coding = (cdc_line_coding_t){.bit_rate = restored_uart_format.baud, .stop_bits = restored_uart_format.stop_bits == 1 ? 0 : 2, .parity = restored_uart_format.parity, .data_bits = restored_uart_format.data_bits};
        usb_cdc_restore_format(&coding);
        uart_format_restore_pending = false;
    }

    restore_interrupts(saved);
}

static void acknowledge_uart_control(void) {
    const uint32_t saved = save_and_disable_interrupts();
    cdc_line_coding_t coding;

    /* USB acknowledges queue acceptance. Reconcile a rejected request only
     * after the latest queued control finishes, without replacing newer input. */

    if (uart_control_waiting && (frontend_epoch == usb_epoch) && (applied_uart_sequence == uart_sequence)) {
        __dmb();

        if (applied_uart_epoch == frontend_epoch) {
            coding = (cdc_line_coding_t){.bit_rate = applied_uart_format.baud, .stop_bits = applied_uart_format.stop_bits == 1 ? 0 : 2, .parity = applied_uart_format.parity, .data_bits = applied_uart_format.data_bits};
            usb_cdc_restore_format(&coding);
            uart_control_waiting = false;
        }
    }

    restore_interrupts(saved);
}

/* DTR/RTS do not control TEST/RST; native TI commands own target entry. */
static void usb_poll(void) {
    union usb_work work;
    struct dap_packet packet;
    bool poll_serial = true;

    /* Reconcile a stale SET_CONFIGURATION after reset IRQ processing. */

    if (usb_configured && !tud_mounted()) {
        tud_umount_cb();
    }

    frontend_sync();
    restore_uart_format();

    if (usb_configured) {
        if (queue_try_peek(&replies, &work.reply)) {
            if (work.reply.epoch != usb_epoch) {
                queue_try_remove(&replies, &work.reply);
            } else if ((tud_vendor_n_write_available(0) >= work.reply.size) && (tud_vendor_write(work.reply.packet, work.reply.size) == work.reply.size)) {
                /* Direct endpoint mode preserves one response per transfer. */
                queue_try_remove(&replies, &work.reply);
                busy = false;

                if (work.reply.uart_reset) {
                    tud_cdc_n_read_flush(PROBE_CDC_UART);
                    tud_cdc_n_write_clear(PROBE_CDC_UART);
                }

                uart_paused = false;
            }
        }

        if (!busy && dap_requests.ready && !queue_is_full(&jobs)) {
            /* Tag buffered bytes with their owning generation, not a newer IRQ. */
            work.job = (struct job){.epoch = frontend_epoch, .kind = JOB_DAP};
            poll_serial = dap_queue_pop(&dap_requests, &packet);

            if (poll_serial) {
                work.job.size = packet.size;
                memcpy(work.job.data.packet, packet.data, work.job.size);
                work.job.abort_epoch = packet.abort_epoch;
                uart_paused = probe_packet_may_change_uart(work.job.data.packet, work.job.size);

                if (work.job.size && queue_try_add(&jobs, &work.job)) {
                    busy = true;
                }
            }
        }

        if (poll_serial) {
            fet_usb_poll(&work);
            acknowledge_uart_control();

            if (!uart_paused && !uart_control_waiting && tud_cdc_n_connected(PROBE_CDC_UART)) {
                uart_usb_poll();
            }
        }
    }
}

int main(void) {
    uint32_t leds;

    status_led_init();
    queue_init(&jobs, sizeof(struct job), 4);
    queue_init(&replies, sizeof(struct reply), 2);
    queue_init(&fet_replies, sizeof(struct reply), 2);
    uart_bridge_queues_init();
    multicore_launch_core1(worker);
    tusb_init();

    while (true) {
        if (tud_inited()) {
            tud_task();
        }

        if (usb_recovery_poll(uart_epoch == usb_epoch)) {
            tud_umount_cb();
        }

        if (!usb_recovery_active()) {
            usb_poll();
        }

        leds = status_led_read(usb_epoch);

        if (uart_epoch == usb_epoch) {
            leds |= uart_bridge_led_status();
        }

        status_led_poll(usb_configured && tud_ready(), leds);
    }
}
