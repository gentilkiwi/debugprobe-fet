/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "jtag_pio.h"
#include "platform.h"
#include "board_config.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "pico/stdlib.h"
#include "jtag.pio.h"

static PIO const bus = pio1;
static unsigned sm, offset;
static uint32_t divider_256;
static uint32_t msp430_requested_hz = PROBE_JTAG_DEFAULT_HZ;
static uint32_t arm_requested_hz = PROBE_JTAG_DEFAULT_HZ;
static bool active;
static bool initialized;
static const unsigned jtag_pins[] = {PROBE_PIN_JTAG_TCK, PROBE_PIN_JTAG_TMS, PROBE_PIN_JTAG_TDI, PROBE_PIN_JTAG_TDO};
#define JTAG_OUTPUTS ((1u << PROBE_PIN_JTAG_TCK) | (1u << PROBE_PIN_JTAG_TMS) | (1u << PROBE_PIN_JTAG_TDI))

static bool configure_speed(uint32_t hz, uint32_t target_max_hz) {
    bool ret = false;
    struct debug_timing next;
    uint32_t div;

    if (debug_timing_plan(clock_get_hz(clk_sys), hz, PROBE_JTAG_BIT_TICKS, target_max_hz, &next)) {
        div = next.divider_256;

        if (active) {
            pio_sm_set_enabled(bus, sm, false);
            pio_sm_set_clkdiv_int_frac8(bus, sm, div >> 8, (uint8_t)div);
            pio_sm_clkdiv_restart(bus, sm);
            pio_sm_set_enabled(bus, sm, true);
        }

        divider_256 = div;
        ret = true;
    }

    return ret;
}

bool jtag_pio_speed(void *ctx, uint32_t hz) {
    bool ret = false;

    (void)ctx;

    if (configure_speed(hz, PROBE_MSP430_JTAG_MAX_HZ)) {
        msp430_requested_hz = hz;
        ret = true;
    }

    return ret;
}

bool jtag_pio_arm_speed(uint32_t hz) {
    bool ret = false;

    if (configure_speed(hz, 0)) {
        arm_requested_hz = hz;
        ret = true;
    }

    return ret;
}

void jtag_pio_stop(void) {
    if (initialized) {
        pio_sm_set_enabled(bus, sm, false);
    }

    active = false;
}

void jtag_pio_release(void) {
    unsigned i, pin;

    /* Also release after a fault cleared active. Call before another engine
     * takes the shared pins: an inactive engine must not steal its pin mux. */
    jtag_pio_stop();

    for (i = 0; i < count_of(jtag_pins); i++) {
        pin = jtag_pins[i];
        gpio_set_dir(pin, GPIO_IN);
        gpio_set_function(pin, GPIO_FUNC_SIO);
        gpio_disable_pulls(pin);
    }

    if (PROBE_JTAG_UART_SHARED_TARGET_PINS) {
        uart_bridge_debug_hold(false);
    }
}

bool jtag_pio_init(void) {
    bool ret = false;
    int claimed, loaded;
    unsigned i;

    if (!initialized && jtag_pio_speed(NULL, PROBE_JTAG_DEFAULT_HZ)) {
        claimed = pio_claim_unused_sm(bus, false);

        if (claimed >= 0) {
            loaded = pio_add_program(bus, &jtag_cycle_program);

            if (loaded >= 0) {
                sm = (unsigned)claimed;
                offset = (unsigned)loaded;
                initialized = true;

                for (i = 0; i < count_of(jtag_pins); i++) {
                    gpio_init(jtag_pins[i]);
                }

                jtag_pio_release();
                ret = true;
            } else {
                pio_sm_unclaim(bus, (unsigned)claimed);
            }
        }
    }

    return ret;
}

void jtag_pio_deinit(void) {
    if (initialized) {
        jtag_pio_release();
        pio_remove_program(bus, &jtag_cycle_program, offset);
        pio_sm_unclaim(bus, sm);
        initialized = false;
    }
}

static void start(bool shared_uart) {
    const uint32_t hz = shared_uart ? msp430_requested_hz : arm_requested_hz;
    const uint32_t limit = shared_uart ? PROBE_MSP430_JTAG_MAX_HZ : 0u;
    unsigned i;
    pio_sm_config config;

    /* An Arm session may have selected a faster clock. Reapply the MSP430
     * profile on entry even when the TI host did not send SetJtagSpeed. */

    if (!configure_speed(hz, limit)) {
        panic("Unsupported JTAG clock");
    }

    if (PROBE_JTAG_UART_SHARED_TARGET_PINS) {
        uart_bridge_debug_hold(shared_uart);
    }

    config = jtag_cycle_program_get_default_config(offset);
    sm_config_set_sideset_pins(&config, PROBE_PIN_JTAG_TCK);
    sm_config_set_out_pins(&config, PROBE_PIN_JTAG_TMS, 1);
    sm_config_set_set_pins(&config, PROBE_PIN_JTAG_TDI, 1);
    sm_config_set_in_pins(&config, PROBE_PIN_JTAG_TDO);
    sm_config_set_out_shift(&config, true, false, 32);
    sm_config_set_in_shift(&config, true, false, 32);
    sm_config_set_clkdiv_int_frac8(&config, divider_256 >> 8, (uint8_t)divider_256);
    pio_sm_init(bus, sm, offset, &config);
    pio_sm_set_pins_with_mask(bus, sm, JTAG_OUTPUTS, JTAG_OUTPUTS);
    pio_sm_set_pindirs_with_mask(bus, sm, JTAG_OUTPUTS, JTAG_OUTPUTS | (1u << PROBE_PIN_JTAG_TDO));

    for (i = 0; i < count_of(jtag_pins); i++) {
        pio_gpio_init(bus, jtag_pins[i]);
    }

    active = true;
    pio_sm_set_enabled(bus, sm, true);
}

void jtag_pio_start(void) {
    start(true);
}

void jtag_pio_start_arm(void) {
    start(false);
}

static bool __no_inline_not_in_flash_func(jtag_fault)(void) {
    const bool ret = false;

    /* Keep the last pin levels, discard incomplete work, and require entry
     * again. A late PUSH must never become the next request's TDO result. */
    pio_sm_set_enabled(bus, sm, false);
    pio_sm_clear_fifos(bus, sm);
    active = false;
    return ret;
}

bool __no_inline_not_in_flash_func(jtag_pio_batch)(void *ctx, const uint8_t *words, unsigned count, uint8_t *tdo) {
    bool ret = false;
    unsigned i, base, n;
    uint32_t packed, start, budget_us, captured;

    (void)ctx;

    if (active && words && tdo && count && (count <= 64)) {
        ret = true;

        for (i = 0; i < count; i++) {
            if (words[i] & ~7u) {
                ret = false;
                break;
            }
        }
    }

    if (ret) {
        pio_sm_set_enabled(bus, sm, true);

        for (base = 0; base < count; base += 16) {
            if (!pio_sm_is_tx_fifo_empty(bus, sm) || !pio_sm_is_rx_fifo_empty(bus, sm)) {
                ret = jtag_fault();
                break;
            }

            n = count - base > 16u ? 16u : count - base;

            packed = 0;

            for (i = 0; i < n; i++) {
                /* Prefetch TDI before each TMS output; keep the shared backend
                 * word format unchanged (TMS bit 0, TDI bit 2). */
                packed |= (((words[base + i] >> 2) & 1u) | ((words[base + i] & 1u) << 1)) << (2u * i);
            }

            pio_sm_put(bus, sm, n - 1u);
            pio_sm_put(bus, sm, packed);
            start = time_us_32();
            budget_us = n * 1000u + 2000u;

            while (pio_sm_is_rx_fifo_empty(bus, sm)) {
                if (sbw_timeout_expired(start, time_us_32(), budget_us)) {
                    ret = jtag_fault();
                    break;
                }

                uart_bridge_poll();
            }

            if (!ret) {
                break;
            }

            captured = pio_sm_get(bus, sm) >> (32u - n);
            tdo[base / 8u] = (uint8_t)captured;

            if (n > 8) {
                tdo[base / 8u + 1u] = (uint8_t)(captured >> 8);
            }

            /* RX visibility can precede PUSH retirement at a slow divider.
             * Finish at the header PULL before any control or next transaction. */

            while ((pio_sm_get_pc(bus, sm) != offset + jtag_cycle_offset_command) || !pio_sm_is_tx_fifo_empty(bus, sm)) {
                if (sbw_timeout_expired(start, time_us_32(), budget_us)) {
                    ret = jtag_fault();
                    break;
                }

                uart_bridge_poll();
            }

            if (!ret) {
                break;
            }

            if (!pio_sm_is_rx_fifo_empty(bus, sm)) {
                ret = jtag_fault();
                break;
            }
        }
    }

    return ret;
}

bool __no_inline_not_in_flash_func(jtag_pio_cycle)(void *ctx, uint32_t word, bool *tdo) {
    bool ret = false;
    uint8_t encoded, captured;

    if (tdo && !(word & ~7u)) {
        encoded = (uint8_t)word;

        if (jtag_pio_batch(ctx, &encoded, 1, &captured)) {
            *tdo = (captured & 1u) != 0;
            ret = true;
        }
    }

    return ret;
}

bool jtag_pio_tclk(void *ctx, bool high) {
    bool ret = false;

    (void)ctx;

    if (active) {
        /* Inject SET while the SM waits on PULL. Keep side-set TCK high, so TCLK
         * changes only TDI, without changing TMS or adding a TAP clock. */
        pio_sm_exec(bus, sm, pio_encode_set(pio_pins, high) | pio_encode_sideset_opt(1, 1));
        /* FR2476 FRAM: each TCLK level >= 100 ns, independent of scan speed.
         * One microsecond also keeps TCLK below the 4 MHz FRAM ceiling. */
        busy_wait_us_32(1);
        ret = true;
    }

    return ret;
}

bool jtag_pio_pins(uint16_t mask, uint16_t values) {
    bool ret = false;
    uint32_t pins, selected;
    unsigned i;
    const uint16_t logical[] = {1, 2, 8};
    const unsigned physical[] = {PROBE_PIN_JTAG_TMS, PROBE_PIN_JTAG_TDI, PROBE_PIN_JTAG_TCK};

    if (active) {
        pins = 0;
        selected = 0;

        for (i = 0; i < count_of(logical); i++) {
            if (mask & logical[i]) {
                selected |= 1u << physical[i];

                if (values & logical[i]) {
                    pins |= 1u << physical[i];
                }
            }
        }

        pio_sm_set_enabled(bus, sm, false);
        pio_sm_set_pins_with_mask(bus, sm, pins, selected);

        /* Stay disabled for raw pin sequences. The next complete scan resumes. */
        ret = true;
    }

    return ret;
}
