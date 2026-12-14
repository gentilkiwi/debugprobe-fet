/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "platform.h"
#include "board_config.h"
#include "jtag/jtag_pio.h"
#include "swd/swd_pio.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "pico/stdlib.h"
#include "sbw.pio.h"

static PIO const bus = pio0;
static unsigned sm, cycle_offset, entry_offset, jtag_entry_offset;
static bool active;
static bool initialized;
static bool sbw_selected;
static unsigned arm_port;
static struct sbw_timing timing;

enum sbw_program {
    SBW_SCAN,
    SBW_ENTRY,
    JTAG_ENTRY,
    JTAG_ENTRY_RESET_LOW
};

static void release(void *ctx);

static void delay_ms(uint32_t ms) {
    const uint32_t start = time_us_32();

    while ((uint32_t)(time_us_32() - start) < ms * 1000u) {
        uart_bridge_poll();
        sleep_us(100);
    }
}

static void pins_sio_pair(unsigned clock_pin, unsigned data_pin, bool clock, bool data) {
    pio_sm_set_enabled(bus, sm, false);
    /* Prepare SIO latches before switching the pin functions. */
    gpio_put(clock_pin, clock);
    gpio_put(data_pin, data);
    gpio_set_dir(clock_pin, GPIO_OUT);
    gpio_set_dir(data_pin, GPIO_OUT);
    gpio_set_function(clock_pin, GPIO_FUNC_SIO);
    gpio_set_function(data_pin, GPIO_FUNC_SIO);
    active = false;
}

static void pins_sio(bool clock, bool data) {
    pins_sio_pair(PROBE_PIN_TCK, PROBE_PIN_TDIO, clock, data);
}

static void release_pin(unsigned pin) {
    gpio_set_dir(pin, GPIO_IN);
    gpio_set_function(pin, GPIO_FUNC_SIO);
    gpio_disable_pulls(pin);
}

static void start_program(enum sbw_program program, bool data_high) {
    bool entry, jtag_entry, long_pulse;
    unsigned offset, clock_pin, data_pin, input_pin;
    pio_sm_config config;
    uint32_t mask, pins;

    entry = program != SBW_SCAN;
    jtag_entry = (program == JTAG_ENTRY) || (program == JTAG_ENTRY_RESET_LOW);
    long_pulse = program == JTAG_ENTRY_RESET_LOW;

    if (!entry) {
        offset = cycle_offset;
    } else if (long_pulse) {
        offset = jtag_entry_offset;
    } else {
        offset = entry_offset;
    }

    clock_pin = jtag_entry ? PROBE_PIN_MSP430_TEST : PROBE_PIN_TCK;
    data_pin = jtag_entry ? PROBE_PIN_DEBUG_NRESET : PROBE_PIN_TDIO;
    input_pin = jtag_entry ? data_pin : PROBE_PIN_TDIO_IN;

    if (!entry) {
        config = sbw_cycle_program_get_default_config(offset);
    } else if (long_pulse) {
        config = jtag_entry_pulse_program_get_default_config(offset);
    } else {
        config = sbw_entry_pulse_program_get_default_config(offset);
    }

    sm_config_set_sideset_pins(&config, clock_pin);
    sm_config_set_out_pins(&config, data_pin, 1);
    sm_config_set_set_pins(&config, data_pin, 1);
    sm_config_set_in_pins(&config, input_pin);
    sm_config_set_out_shift(&config, true, false, 32);
    sm_config_set_in_shift(&config, true, false, 32);

    if (entry) {
        sm_config_set_clkdiv(&config, (float)clock_get_hz(clk_sys) / PROBE_ENTRY_PIO_HZ);
    } else {
        sm_config_set_clkdiv_int_frac8(&config, timing.divider_256 >> 8, (uint8_t)timing.divider_256);
    }

    pio_sm_init(bus, sm, offset, &config);
    mask = (1u << clock_pin) | (1u << data_pin);
    pins = (1u << clock_pin) | (data_high ? 1u << data_pin : 0u);

    pio_sm_set_pins_with_mask(bus, sm, pins, mask);
    pio_sm_set_pindirs_with_mask(bus, sm, mask, mask | (1u << input_pin));
    pio_gpio_init(bus, clock_pin);
    pio_gpio_init(bus, data_pin);
    pio_gpio_init(bus, input_pin);
    pio_interrupt_clear(bus, 0);
    pio_sm_set_enabled(bus, sm, true);
    active = true;
}

static bool entry_pulse(enum sbw_program program) {
    bool ret = true;
    const bool sbw = program == SBW_ENTRY;
    absolute_time_t deadline;
    unsigned clock_pin, data_pin;

    start_program(program, sbw);
    deadline = make_timeout_time_ms(2);

    while (!pio_interrupt_get(bus, 0)) {
        if (time_reached(deadline)) {
            release(NULL);
            ret = false;
            break;
        }

        tight_loop_contents();
    }

    /* IRQ WAIT holds SBWTCK high. Disable before acknowledging the IRQ. */

    if (ret) {
        clock_pin = sbw ? PROBE_PIN_TCK : PROBE_PIN_MSP430_TEST;
        data_pin = sbw ? PROBE_PIN_TDIO : PROBE_PIN_DEBUG_NRESET;

        pins_sio_pair(clock_pin, data_pin, true, sbw);
        pio_interrupt_clear(bus, 0);
    }

    return ret;
}

static bool enter_sbw_mode(bool reset_low) {
    bool ret = false;

    release(NULL);
    /* MSPDS hil.c RST-high/RST-low entry: raise RST before the short TEST
     * pulse in both cases. Timing-critical low pulse is executed in PIO. */
    pins_sio(false, !reset_low);
    delay_ms(4);
    gpio_put(PROBE_PIN_TCK, true);
    delay_ms(100);
    gpio_put(PROBE_PIN_TDIO, true);
    sleep_us(40);

    if (entry_pulse(SBW_ENTRY)) {
        sleep_us(40);
        delay_ms(5);
        start_program(SBW_SCAN, true);
        sbw_selected = true;
        ret = true;
    }

    return ret;
}

static bool enter_sbw(void *ctx) {
    bool ret;

    (void)ctx;
    ret = enter_sbw_mode(false);
    return ret;
}

static bool enter_debug(void *ctx, uint16_t protocol, bool reset_low) {
    bool ret = false;
    enum sbw_program program;

    if (protocol == 1) {
        ret = enter_sbw_mode(reset_low);
    } else if (PROBE_HAS_JTAG && (protocol <= 2)) {
        release(ctx);

        if (protocol == 0) {
            /* Legacy dedicated JTAG: TI does not pulse TEST or reset a running
             * target for RSTHIGH. RSTLOW explicitly holds reset asserted. */
            pins_sio_pair(PROBE_PIN_MSP430_TEST, PROBE_PIN_DEBUG_NRESET, true, !reset_low);
            delay_ms(10);
            jtag_pio_start();
            ret = true;
        } else {
            /* TI protocols 0 and 2 both use the four-wire data path. Protocol 2
             * selects TEST entry on devices with multiplexed SBW/JTAG pins. */
            pins_sio_pair(PROBE_PIN_MSP430_TEST, PROBE_PIN_DEBUG_NRESET, false, !reset_low);
            delay_ms(4);
            gpio_put(PROBE_PIN_MSP430_TEST, true);

            delay_ms(reset_low ? 50u : 100u);

            gpio_put(PROBE_PIN_DEBUG_NRESET, false);
            sleep_us(40);

            program = reset_low ? JTAG_ENTRY_RESET_LOW : JTAG_ENTRY;

            if (entry_pulse(program)) {
                sleep_us(40);

                if (!reset_low) {
                    gpio_put(PROBE_PIN_DEBUG_NRESET, true);
                }

                delay_ms(5);
                jtag_pio_start();
                ret = true;
            }
        }
    }

    return ret;
}

static bool debug_pins(void *ctx, uint16_t protocol, uint16_t mask, uint16_t values) {
    bool ret = false, clock, data;
    unsigned clock_pin, data_pin;

    (void)ctx;

    if (((protocol == 1) || (PROBE_HAS_JTAG && (protocol <= 2))) && !(mask & ~0x014bu)) {
        ret = !(mask & 0x000bu) || (PROBE_HAS_JTAG && jtag_pio_pins(mask, values));

        if (ret && (mask & 0x0140u)) {
            clock_pin = protocol == 1 ? PROBE_PIN_TCK : PROBE_PIN_MSP430_TEST;
            data_pin = protocol == 1 ? PROBE_PIN_TDIO : PROBE_PIN_DEBUG_NRESET;

            clock = gpio_get(clock_pin);
            data = gpio_get(protocol == 1 ? PROBE_PIN_TDIO_IN : data_pin);

            if (mask & 0x0100u) {
                clock = (values & 0x0100u) != 0;
            }

            if (mask & 0x0040u) {
                data = (values & 0x0040u) != 0;
            }

            pins_sio_pair(clock_pin, data_pin, clock, data);
            /* ResetXv2 immediately scans after SetReset. At idle-high TEST the
             * PIO can resume its blocking PULL without adding an edge or changing
             * RST. Keep this setup outside the SRAM-only cycle execution path. */

            if ((protocol == 1) && sbw_selected && clock) {
                start_program(SBW_SCAN, data);
            }
        }
    }

    return ret;
}

static bool __no_inline_not_in_flash_func(sbw_fault)(void) {
    const bool ret = false;

    /* A partial scan has unknown TAP/TCLK state. Invalidate the local engine
     * before returning, so no following call can consume a stale capture.
     * Keep pin levels unchanged: recovery must explicitly enter the target. */
    pio_sm_set_enabled(bus, sm, false);
    pio_sm_clear_fifos(bus, sm);
    active = false;
    sbw_selected = false;
    return ret;
}

static bool __no_inline_not_in_flash_func(shift_batch)(void *ctx, const uint8_t *words, unsigned count, uint8_t *tdo) {
    bool ret = false;
    unsigned i, base, n;
    uint32_t packed, wait, start, budget_us;

    (void)ctx;

    if (active && sbw_selected && words && tdo && count && (count <= 64)) {
        ret = true;

        for (i = 0; i < count; i++) {
            if (words[i] & ~7u) {
                ret = false;
                break;
            }
        }
    }

    if (ret) {
        for (base = 0; base < count; base += 8) {
            if (!pio_sm_is_tx_fifo_empty(bus, sm) || !pio_sm_is_rx_fifo_empty(bus, sm)) {
                ret = sbw_fault();
                break;
            }

            n = count - base > 8u ? 8u : count - base;

            packed = 0;
            wait = timing.high_wait;

            for (i = 0; i < n; i++) {
                packed |= (uint32_t)words[base + i] << (3u * i);

                if ((words[base + i] & 3u) == 2u) {
                    wait = timing.tclk_high_wait;
                }
            }

            /* Previous PUSH completed. No clock edge occurs between blocks.
             * The second PULL resets the OSR counter after the 16-bit header. */
            pio_sm_set_enabled(bus, sm, false);
            hw_write_masked(&bus->sm[sm].shiftctrl, (3u * n) << PIO_SM0_SHIFTCTRL_PULL_THRESH_LSB, PIO_SM0_SHIFTCTRL_PULL_THRESH_BITS);
            pio_sm_put(bus, sm, wait);
            pio_sm_put(bus, sm, packed);
            pio_sm_set_enabled(bus, sm, true);
            start = time_us_32();
            budget_us = n * timing.cycle_us + 2000u;

            while (pio_sm_is_rx_fifo_empty(bus, sm)) {
                if (sbw_timeout_expired(start, time_us_32(), budget_us)) {
                    ret = sbw_fault();
                    break;
                }

                uart_bridge_poll();
            }

            if (!ret) {
                break;
            }

            tdo[base / 8u] = (uint8_t)(pio_sm_get(bus, sm) >> (32u - n));
            /* Receiving PUSH is not a synchronization point for changing SM
             * configuration. Let the instruction retire and reach the blocking
             * header PULL before disabling the SM or changing its OUT threshold.
             * This matters when SRAM code runs much faster than the PIO divider. */

            while ((pio_sm_get_pc(bus, sm) != cycle_offset + sbw_cycle_wrap_target) || !pio_sm_is_tx_fifo_empty(bus, sm)) {
                if (sbw_timeout_expired(start, time_us_32(), budget_us)) {
                    ret = sbw_fault();
                    break;
                }

                uart_bridge_poll();
            }

            if (!ret) {
                break;
            }

            if (!pio_sm_is_rx_fifo_empty(bus, sm)) {
                ret = sbw_fault();
                break;
            }
        }
    }

    return ret;
}

static bool __no_inline_not_in_flash_func(shift_cycle)(void *ctx, uint32_t word, bool *tdo) {
    bool ret = false;
    uint8_t encoded, captured;

    if (tdo && !(word & ~7u)) {
        encoded = (uint8_t)word;

        if (shift_batch(ctx, &encoded, 1, &captured)) {
            *tdo = (captured & 1u) != 0;
            ret = true;
        }
    }

    return ret;
}

static bool configure_speed(void *ctx, uint32_t requested_hz, struct probe_speed *speed) {
    bool ret = true;
    struct sbw_timing next;
    uint32_t start;

    (void)ctx;

    if (requested_hz) {
        ret = sbw_timing_plan(clock_get_hz(clk_sys), requested_hz, &next);

        if (ret && active) {
            /* Worker serialization means no new word can arrive here. Wait for
             * the high-clock PULL, then change only the divider: no TAP reset,
             * pin transition, FIFO reset, or program counter reset. */
            start = time_us_32();

            while ((pio_sm_get_pc(bus, sm) != cycle_offset + sbw_cycle_wrap_target) || !pio_sm_is_tx_fifo_empty(bus, sm) || !pio_sm_is_rx_fifo_empty(bus, sm)) {
                if (sbw_timeout_expired(start, time_us_32(), 100u)) {
                    ret = sbw_fault();
                    break;
                }

                uart_bridge_poll();
            }

            if (ret) {
                pio_sm_set_enabled(bus, sm, false);
                pio_sm_set_clkdiv_int_frac8(bus, sm, next.divider_256 >> 8, (uint8_t)next.divider_256);
                pio_sm_clkdiv_restart(bus, sm);
                pio_sm_set_enabled(bus, sm, true);
            }
        }

        if (ret) {
            timing = next;
        }
    }

    if (ret) {
        *speed = timing.speed;
    }

    return ret;
}

static bool enter_bsl(void *ctx) {
    const bool ret = true;

    release(ctx);
    uart_bridge_bsl(true);
    /* SLAU550AB figure 3-2; first TEST high > FR2476 tSBW,En = 100 us.
     * Deliberately long 1 ms phases; no USB edge-by-edge control. */
    pins_sio(false, false);
    delay_ms(10);
    gpio_put(PROBE_PIN_TCK, true);
    delay_ms(1);
    gpio_put(PROBE_PIN_TCK, false);
    delay_ms(1);
    gpio_put(PROBE_PIN_TCK, true);
    delay_ms(1);
    gpio_put(PROBE_PIN_TDIO, true);
    delay_ms(1);
    gpio_put(PROBE_PIN_TCK, false);
    delay_ms(10);
    return ret;
}

static void release(void *ctx) {
    (void)ctx;
    /* Clock/data pads are shared across PIO0 and PIO1. Stop every engine
     * before a release helper remuxes any of its pads to SIO. Inactive engine
     * release must not steal a pad from another engine that is still running. */
    pio_sm_set_enabled(bus, sm, false);
    swd_pio_stop();

    if (PROBE_HAS_JTAG) {
        jtag_pio_stop();
    }

    active = false;
    sbw_selected = false;
    arm_port = ARM_PORT_OFF;
    swd_pio_release();

    if (PROBE_HAS_JTAG) {
        jtag_pio_release();
    }

    /* SWD release covers SBW output and buffered input as well. */

    if (PROBE_HAS_RESET) {
        release_pin(PROBE_PIN_DEBUG_NTRST);
        release_pin(PROBE_PIN_DEBUG_NRESET);
    }

    uart_bridge_bsl(false);
}

static bool enter_arm(void *ctx, unsigned port) {
    const bool ret = (port == ARM_PORT_SWD) || (PROBE_HAS_JTAG && (port == ARM_PORT_JTAG));

    if (ret) {
        release(ctx);

        if (port == ARM_PORT_SWD) {
            swd_pio_start();
        } else if (PROBE_HAS_JTAG) {
            jtag_pio_start_arm();
        }

        arm_port = port;
    }

    return ret;
}

static bool arm_speed(void *ctx, unsigned port, uint32_t hz) {
    bool ret;

    (void)ctx;

    if (port == ARM_PORT_SWD) {
        ret = swd_pio_speed(hz);
    } else {
        ret = PROBE_HAS_JTAG && (port == ARM_PORT_JTAG) && jtag_pio_arm_speed(hz);
    }

    return ret;
}

static bool arm_pins(void *ctx, uint8_t mask, uint8_t value, uint8_t *sample) {
    bool ret = false;
    uint16_t m, v;
    unsigned i;
    uint8_t levels;
    const unsigned pins[] = {PROBE_PIN_DEBUG_NRESET, PROBE_PIN_DEBUG_NTRST};
    const uint8_t flags[] = {ARM_PIN_NRESET, ARM_PIN_NTRST};

    (void)ctx;

    if (arm_port && !(mask & ~0xafu) && (PROBE_HAS_RESET || !(mask & (ARM_PIN_NRESET | ARM_PIN_NTRST)))) {
        ret = true;

        if (arm_port == ARM_PORT_SWD) {
            if (mask & (ARM_PIN_TDI | ARM_PIN_TDO)) {
                ret = false;
            } else if ((mask & 3u) && !swd_pio_pins(mask, value)) {
                ret = false;
            }
        } else if (PROBE_HAS_JTAG && (mask & 7u)) {
            m = ((mask & 1u) << 3) | ((mask & 2u) >> 1) | ((mask & 4u) >> 1);
            v = ((value & 1u) << 3) | ((value & 2u) >> 1) | ((value & 4u) >> 1);
            ret = jtag_pio_pins(m, v);
        }
    }

    if (ret) {
        /* nRESET/nTRST are open drain: high means released, never drive high. */

        for (i = 0; PROBE_HAS_RESET && (i < count_of(pins)); i++) {
            if (mask & flags[i]) {
                gpio_put(pins[i], false);
                gpio_set_dir(pins[i], (value & flags[i]) ? GPIO_IN : GPIO_OUT);
            }
        }

        levels = 0;

        if (gpio_get(PROBE_PIN_JTAG_TCK)) {
            levels |= ARM_PIN_CLOCK;
        }

        if (gpio_get(arm_port == ARM_PORT_SWD ? PROBE_PIN_SWDIO_IN : PROBE_PIN_JTAG_TMS)) {
            levels |= ARM_PIN_DATA;
        }

        if (PROBE_HAS_JTAG && gpio_get(PROBE_PIN_JTAG_TDI)) {
            levels |= ARM_PIN_TDI;
        }

        if (PROBE_HAS_JTAG && gpio_get(PROBE_PIN_JTAG_TDO)) {
            levels |= ARM_PIN_TDO;
        }

        if (PROBE_HAS_RESET && gpio_get(PROBE_PIN_DEBUG_NRESET)) {
            levels |= ARM_PIN_NRESET;
        }

        if (PROBE_HAS_RESET && gpio_get(PROBE_PIN_DEBUG_NTRST)) {
            levels |= ARM_PIN_NTRST;
        }

        *sample = levels;
    }

    return ret;
}

static const struct probe_io platform_io = {.sbw_enter = enter_sbw, .cycle = shift_cycle, .bsl_enter = enter_bsl, .release = release, .sbw_speed = configure_speed, .debug_enter = enter_debug, .jtag_cycle = PROBE_HAS_JTAG ? jtag_pio_cycle : NULL, .sbw_batch = shift_batch, .jtag_batch = PROBE_HAS_JTAG ? jtag_pio_batch : NULL, .jtag_tclk = PROBE_HAS_JTAG ? jtag_pio_tclk : NULL, .debug_pins = debug_pins, .jtag_speed = PROBE_HAS_JTAG ? jtag_pio_speed : NULL, .arm_enter = enter_arm, .swd_sequence = swd_pio_sequence, .swd_flush = swd_pio_flush, .arm_speed = arm_speed, .arm_pins = arm_pins};

const struct probe_io *sbw_platform_init(void) {
    const struct probe_io *ret = NULL;
    int claimed = -1, scan = -1, entry = -1, jtag_entry = -1;
    bool jtag_ready = false;
    uint32_t system_hz;

    if (initialized) {
        ret = &platform_io;
    } else {
        /* Every allocation can fail. Keep ownership local until all engines
         * are ready, then publish the immutable callback table. */

        do {
            system_hz = clock_get_hz(clk_sys);

            if ((system_hz < PROBE_ENTRY_PIO_HZ) || !sbw_timing_plan(system_hz, PROBE_SBW_DEFAULT_HZ, &timing)) {
                break;
            }

            claimed = pio_claim_unused_sm(bus, false);

            if (claimed < 0) {
                break;
            }

            scan = pio_add_program(bus, &sbw_cycle_program);

            if (scan < 0) {
                break;
            }

            entry = pio_add_program(bus, &sbw_entry_pulse_program);

            if (entry < 0) {
                break;
            }

            if (PROBE_HAS_JTAG) {
                jtag_entry = pio_add_program(bus, &jtag_entry_pulse_program);

                if (jtag_entry < 0) {
                    break;
                }
            }

            jtag_ready = !PROBE_HAS_JTAG || jtag_pio_init();

            if (!jtag_ready || !swd_pio_init()) {
                break;
            }

            sm = (unsigned)claimed;
            cycle_offset = (unsigned)scan;
            entry_offset = (unsigned)entry;
            jtag_entry_offset = jtag_entry >= 0 ? (unsigned)jtag_entry : 0u;

            if (PROBE_HAS_RESET) {
                gpio_init(PROBE_PIN_DEBUG_NTRST);
                gpio_init(PROBE_PIN_DEBUG_NRESET);
            }

            release(NULL);
            initialized = true;
            ret = &platform_io;
        } while (false);

        if (!ret) {
            if (PROBE_HAS_JTAG && jtag_ready) {
                jtag_pio_deinit();
            }

            if (jtag_entry >= 0) {
                pio_remove_program(bus, &jtag_entry_pulse_program, (unsigned)jtag_entry);
            }

            if (entry >= 0) {
                pio_remove_program(bus, &sbw_entry_pulse_program, (unsigned)entry);
            }

            if (scan >= 0) {
                pio_remove_program(bus, &sbw_cycle_program, (unsigned)scan);
            }

            if (claimed >= 0) {
                pio_sm_unclaim(bus, (unsigned)claimed);
            }
        }
    }

    return ret;
}
