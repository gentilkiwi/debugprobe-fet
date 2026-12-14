/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "usb/cmsis_dap_protocol.h"
#include "sbw/sbw_timing.h"
#include "swd/arm_adi.h"
#include "swd/swo.h"
#include "board_config.h"

#define PROBE_PACKET_SIZE 64u
#define PROBE_MAX_OUTSTANDING 8u
#define PROBE_DAP_PROTOCOL_VERSION "2.1.0"
#define PROBE_FIRMWARE_VERSION "0.9.33-rp2-experimental"
#define PROBE_DAP_CAPABILITIES (0x11u | (PROBE_HAS_JTAG << 1)) /* SWD, optional JTAG, atomic commands. */
#define PROBE_DAP_TIMESTAMP_CAPABILITY 0x20u
#define PROBE_DAP_SWO_UART_CAPABILITY 0x04u
#define PROBE_TIMESTAMP_CLOCK 1000000u

enum probe_mode {
    PROBE_IDLE,
    PROBE_SBW,
    PROBE_BSL,
    PROBE_JTAG,
    PROBE_ARM_SWD,
    PROBE_ARM_JTAG
};

enum probe_owner {
    PROBE_OWNER_NONE,
    PROBE_OWNER_DAP,
    PROBE_OWNER_TI
};

enum probe_status {
    PROBE_STATUS_CONNECTED = 1u,
    PROBE_STATUS_RUNNING = 2u
};

enum probe_tap {
    TAP_RESET,
    TAP_IDLE,
    TAP_SELECT_DR,
    TAP_CAPTURE_DR,
    TAP_SHIFT_DR,
    TAP_EXIT1_DR,
    TAP_PAUSE_DR,
    TAP_EXIT2_DR,
    TAP_UPDATE_DR,
    TAP_SELECT_IR,
    TAP_CAPTURE_IR,
    TAP_SHIFT_IR,
    TAP_EXIT1_IR,
    TAP_PAUSE_IR,
    TAP_EXIT2_IR,
    TAP_UPDATE_IR
};

/* Single owner: core 1. Callbacks are synchronous except SWD writes when the
 * optional completion fence below is provided.
 * cycle receives a complete word: bit 0 TMS, bit 1 late-TMS, bit 2 TDI.
 * Every successful cycle includes direction turnaround and a TDO sample.
 * No TI IR byte reversal or 20-bit read rearrangement is hidden here. */
struct probe_io {
    void *ctx;
    const struct swo_io *swo;
    bool (*sbw_enter)(void *ctx);
    bool (*cycle)(void *ctx, uint32_t word, bool *tdo);
    bool (*bsl_enter)(void *ctx);
    void (*release)(void *ctx);
    /* requested_hz == 0 queries; otherwise apply at a complete-cycle boundary. */
    bool (*sbw_speed)(void *ctx, uint32_t requested_hz, struct probe_speed *speed);
    bool (*debug_enter)(void *ctx, uint16_t protocol, bool reset_low);
    bool (*jtag_cycle)(void *ctx, uint32_t word, bool *tdo);
    /* Optional packed transport: 1..64 encoded cycles, RX bits LSB first.
     * Must execute all cycles in order; failure makes target state unknown. */
    bool (*sbw_batch)(void *ctx, const uint8_t *words, unsigned count, uint8_t *tdo);
    bool (*jtag_batch)(void *ctx, const uint8_t *words, unsigned count, uint8_t *tdo);
    bool (*jtag_tclk)(void *ctx, bool high);
    bool (*debug_pins)(void *ctx, uint16_t protocol, uint16_t mask, uint16_t values);
    bool (*jtag_speed)(void *ctx, uint32_t hz);
    /* Arm entry never emits MSP430 TEST entry pulses. Shared physical pins. */
    bool (*arm_enter)(void *ctx, unsigned port);
    /* Input waits for earlier writes. Output may queue only if swd_flush is
     * supplied; without it this callback must complete synchronously. */
    bool (*swd_sequence)(void *ctx, bool input, unsigned count, uint64_t *data);
    /* Optional asynchronous-write fence. park restores SWDIO high/output
     * without a clock. All queued writes finish before this returns. */
    bool (*swd_flush)(void *ctx, bool park);
    bool (*arm_speed)(void *ctx, unsigned port, uint32_t hz);
    bool (*arm_pins)(void *ctx, uint8_t mask, uint8_t value, uint8_t *sample);
    uint32_t (*now_us)(void *ctx);
    void (*delay_us)(void *ctx, uint32_t us);
    bool (*cancelled)(void *ctx);
    bool (*dap_aborted)(void *ctx);
};
struct probe {
    struct probe_io io;
    enum probe_mode mode;
    enum probe_tap tap;
    bool tclk;
    enum probe_owner owner;
    /* Worker-owned indicators: host reports for DAP, observed HAL state for TI. */
    uint8_t host_status, ti_status;
    uint8_t swo_transport;
    /* Worker-owned: advances whenever UART buffers must follow a pin transition. */
    uint32_t uart_generation;
    char serial[17];
    struct arm_state arm;
};
void probe_init(struct probe *probe, const struct probe_io *io);
void probe_disconnect(struct probe *probe);
bool probe_debug_enter(struct probe *probe, uint16_t protocol, bool reset_low);
bool probe_debug_reset(struct probe *probe);
bool probe_debug_clock(struct probe *probe, bool tms, bool tdi, bool *tdo);
/* Input byte per cycle: bit 0 TMS, bit 1 TDI. RX packed LSB first. */
bool probe_debug_batch(struct probe *probe, const uint8_t *data, unsigned count, uint8_t *tdo);
bool probe_debug_tclk(struct probe *probe, bool high);
size_t probe_process(struct probe *probe, const uint8_t *request, size_t size, uint8_t response[PROBE_PACKET_SIZE]);
/* Includes disconnects at command boundaries inside atomic command groups. */
bool probe_packet_may_change_uart(const uint8_t *request, size_t size);
/* Unsigned subtraction deliberately supports the 32-bit timer wrap. */
bool probe_uart_tx_allowed(bool bsl, bool received, uint32_t now, uint32_t last_rx);
