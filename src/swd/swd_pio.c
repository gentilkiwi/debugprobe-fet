/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "swd_pio.h"
#include "platform.h"
#include "board_config.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "pico/stdlib.h"
#include "swd.pio.h"

/* swd.pio consumes five count bits, then mode and output direction. */
enum swd_command {
    SWD_CMD_WRITE = 1u << 5,
    SWD_CMD_OUTPUT = 1u << 6
};

static PIO const bus = pio1;
static unsigned sm, offset;
static uint32_t divider_256;
static bool active;
static bool initialized;
static const unsigned swd_pins[] = {PROBE_PIN_JTAG_TCK, PROBE_PIN_JTAG_TMS, PROBE_PIN_SWDIO_IN};
#define SWD_OUTPUTS ((1u << PROBE_PIN_JTAG_TCK) | (1u << PROBE_PIN_JTAG_TMS))
#define SWD_PINS (SWD_OUTPUTS | (1u << PROBE_PIN_SWDIO_IN))

bool swd_pio_speed(uint32_t hz) {
    bool ret = false;
    struct debug_timing next;
    uint32_t div;

    if (debug_timing_plan(clock_get_hz(clk_sys), hz, PROBE_SWD_BIT_TICKS, 0, &next)) {
        div = next.divider_256;

        if (!active || swd_pio_flush(NULL, false)) {
            if (active) {
                pio_sm_set_enabled(bus, sm, false);
                pio_sm_set_clkdiv_int_frac8(bus, sm, div >> 8, (uint8_t)div);
                pio_sm_clkdiv_restart(bus, sm);
                pio_sm_set_enabled(bus, sm, true);
            }

            divider_256 = div;
            ret = true;
        }
    }

    return ret;
}

void swd_pio_stop(void) {
    if (initialized) {
        pio_sm_set_enabled(bus, sm, false);
    }

    active = false;
}

void swd_pio_release(void) {
    unsigned i, pin;

    /* Also release after a fault cleared active. Call before another engine
     * takes the shared pins: an inactive engine must not steal its pin mux. */
    swd_pio_stop();

    for (i = 0; i < count_of(swd_pins); i++) {
        pin = swd_pins[i];
        gpio_set_dir(pin, GPIO_IN);
        gpio_set_function(pin, GPIO_FUNC_SIO);
        gpio_disable_pulls(pin);
    }
}

bool swd_pio_init(void) {
    bool ret = false;
    int claimed, loaded;
    unsigned i;

    if (!initialized && swd_pio_speed(500000)) {
        claimed = pio_claim_unused_sm(bus, false);

        if (claimed >= 0) {
            loaded = pio_add_program(bus, &swd_bit_program);

            if (loaded >= 0) {
                sm = (unsigned)claimed;
                offset = (unsigned)loaded;
                initialized = true;

                for (i = 0; i < count_of(swd_pins); i++) {
                    gpio_init(swd_pins[i]);
                }

                swd_pio_release();
                ret = true;
            } else {
                pio_sm_unclaim(bus, (unsigned)claimed);
            }
        }
    }

    return ret;
}

void swd_pio_start(void) {
    unsigned i;
    pio_sm_config config;

    config = swd_bit_program_get_default_config(offset);
    sm_config_set_sideset_pins(&config, PROBE_PIN_JTAG_TCK);
    sm_config_set_out_pins(&config, PROBE_PIN_JTAG_TMS, 1);
    sm_config_set_in_pins(&config, PROBE_PIN_SWDIO_IN);
    sm_config_set_set_pins(&config, PROBE_PIN_JTAG_TMS, 1);
    sm_config_set_out_shift(&config, true, false, 32);
    sm_config_set_in_shift(&config, true, false, 32);
    sm_config_set_clkdiv_int_frac8(&config, divider_256 >> 8, (uint8_t)divider_256);
    pio_sm_init(bus, sm, offset, &config);
    pio_sm_set_pins_with_mask(bus, sm, SWD_OUTPUTS, SWD_OUTPUTS);
    pio_sm_set_pindirs_with_mask(bus, sm, SWD_OUTPUTS, SWD_PINS);

    for (i = 0; i < count_of(swd_pins); i++) {
        pio_gpio_init(bus, swd_pins[i]);
    }

    gpio_pull_up(PROBE_PIN_JTAG_TMS);
    active = true;
    pio_sm_set_enabled(bus, sm, true);
}

/* At least 1 kHz: FIFO contents, active block and the following read fit 250 ms.
 * Every wait also services the target UART; no unbounded SDK FIFO wait. */
#define SWD_FIFO_TIMEOUT_US 250000u
static bool __no_inline_not_in_flash_func(swd_fault)(void) {
    const bool ret = false;

    /* An incomplete command must never leak into a later host request.
     * Stop clocks, release data and require a fresh Connect to restart. */
    pio_sm_set_enabled(bus, sm, false);
    pio_sm_exec(bus, sm, pio_encode_set(pio_pindirs, 0));
    pio_sm_clear_fifos(bus, sm);
    active = false;
    return ret;
}

static bool __no_inline_not_in_flash_func(swd_put)(uint32_t word) {
    bool ret = true;
    const uint32_t start = time_us_32();

    while (pio_sm_is_tx_fifo_full(bus, sm)) {
        if (sbw_timeout_expired(start, time_us_32(), SWD_FIFO_TIMEOUT_US)) {
            ret = swd_fault();
            break;
        }

        uart_bridge_poll();
    }

    if (ret) {
        pio_sm_put(bus, sm, word);
    }

    return ret;
}

bool __no_inline_not_in_flash_func(swd_pio_flush)(void *ctx, bool park) {
    bool ret = false;
    uint32_t start;

    (void)ctx;

    if (active) {
        ret = true;
        start = time_us_32();

        while (!pio_sm_is_tx_fifo_empty(bus, sm) || (pio_sm_get_pc(bus, sm) != offset + swd_bit_offset_command)) {
            if (sbw_timeout_expired(start, time_us_32(), SWD_FIFO_TIMEOUT_US)) {
                ret = swd_fault();
                break;
            }

            uart_bridge_poll();
        }

        if (ret && !pio_sm_is_rx_fifo_empty(bus, sm)) {
            ret = swd_fault();
        }

        if (ret && park) {
            /* SET uses the configured SWDIO pin, optional side-set remains off.
             * A high data bit clocked here would look like a new SWD START. */
            pio_sm_exec(bus, sm, pio_encode_set(pio_pins, 1));
            pio_sm_exec(bus, sm, pio_encode_set(pio_pindirs, 1));
        }
    }

    return ret;
}

bool __no_inline_not_in_flash_func(swd_pio_sequence)(void *ctx, bool input, unsigned count, uint64_t *data) {
    bool ret = false;
    uint32_t lo, hi, in_lo, in_hi, start, captured, command, word;
    unsigned base, n;

    (void)ctx;

    if (active && data && count && (count <= 64)) {
        if (!pio_sm_is_rx_fifo_empty(bus, sm)) {
            ret = swd_fault();
        } else {
            lo = (uint32_t)*data;
            hi = (uint32_t)(*data >> 32);
            in_lo = 0;
            in_hi = 0;
            pio_sm_set_enabled(bus, sm, true);
            ret = true;

            for (base = 0; base < count; base += 32) {
                n = count - base > 32u ? 32u : count - base;
                command = (n - 1u) | (input ? 0u : SWD_CMD_WRITE | SWD_CMD_OUTPUT);

                if (!swd_put(command)) {
                    ret = false;
                    break;
                }

                if (!input) {
                    word = base ? hi : lo;

                    if (!swd_put(word)) {
                        ret = false;
                        break;
                    }
                } else {
                    start = time_us_32();

                    while (pio_sm_is_rx_fifo_empty(bus, sm)) {
                        if (sbw_timeout_expired(start, time_us_32(), SWD_FIFO_TIMEOUT_US)) {
                            ret = swd_fault();
                            break;
                        }

                        uart_bridge_poll();
                    }

                    if (!ret) {
                        break;
                    }

                    captured = pio_sm_get(bus, sm);

                    if (n < 32) {
                        captured >>= 32u - n;
                    }

                    if (base) {
                        in_hi = captured;
                    } else {
                        in_lo = captured;
                    }
                }
            }

            if (ret && input) {
                *data = in_lo | ((uint64_t)in_hi << 32);
            }
        }
    }

    return ret;
}

bool swd_pio_pins(uint8_t mask, uint8_t value) {
    bool ret = false;
    uint32_t selected, levels;

    if (active && swd_pio_flush(NULL, false)) {
        selected = (mask & ARM_PIN_CLOCK ? 1u << PROBE_PIN_JTAG_TCK : 0u) | (mask & ARM_PIN_DATA ? 1u << PROBE_PIN_JTAG_TMS : 0u);
        levels = (value & ARM_PIN_CLOCK ? 1u << PROBE_PIN_JTAG_TCK : 0u) | (value & ARM_PIN_DATA ? 1u << PROBE_PIN_JTAG_TMS : 0u);

        pio_sm_set_enabled(bus, sm, false);
        pio_sm_set_pins_with_mask(bus, sm, levels, selected);
        pio_sm_set_pindirs_with_mask(bus, sm, selected, selected);
        ret = true;
    }

    return ret;
}
