/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "uart_autobaud.h"
#include "board_config.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "uart_autobaud.pio.h"

#define AUTOBAUD_MIN_HZ 1200u
#define AUTOBAUD_MAX_HZ 1000000u
#define AUTOBAUD_WINDOW_US 500000u
#define AUTOBAUD_POLL_SAMPLES 8u
#define AUTOBAUD_GROUP_SAMPLES 8u

static PIO const bus = pio0;
static int machine = -1, program = -1;
static uint32_t system_hz, started, previous, current;
static uint32_t samples[64];
static unsigned sample_count;

static uint32_t estimate(void) {
    uint32_t ret = 0;
    uint32_t high, sum, period, multiple, expected, difference, baud;
    unsigned first = 0, end, i, valid;

    /* Select the shortest populated cluster, rather than a single noise spike.
     * The remaining pulses must fit UART low runs of one to nine bit periods. */

    while ((first < sample_count) && !ret) {
        high = samples[first] + samples[first] / 20u + 2u;
        end = first;
        sum = 0;

        while ((end < sample_count) && (samples[end] <= high)) {
            sum += samples[end];
            end++;
        }

        if ((end - first) >= AUTOBAUD_GROUP_SAMPLES) {
            period = (sum + (end - first) / 2u) / (end - first);
            baud = (system_hz + period / 2u) / period;

            /* Quantization at the range endpoints must not reject a valid
             * 1200 or 1000000 baud signal by one or two capture clocks. */

            if ((baud > AUTOBAUD_MAX_HZ) && ((period + 2u) >= (system_hz / AUTOBAUD_MAX_HZ))) {
                baud = AUTOBAUD_MAX_HZ;
            } else if ((baud < AUTOBAUD_MIN_HZ) && (period <= ((system_hz + AUTOBAUD_MIN_HZ - 1u) / AUTOBAUD_MIN_HZ + 2u))) {
                baud = AUTOBAUD_MIN_HZ;
            }

            valid = 0;

            for (i = 0; i < sample_count; i++) {
                multiple = (samples[i] + period / 2u) / period;
                expected = multiple * period;
                difference = samples[i] > expected ? samples[i] - expected : expected - samples[i];

                if ((multiple >= 1u) && (multiple <= 9u) && (difference <= (period / 10u + 2u))) {
                    valid++;
                }
            }

            if ((baud >= AUTOBAUD_MIN_HZ) && (baud <= AUTOBAUD_MAX_HZ) && (valid >= (sample_count - AUTOBAUD_GROUP_SAMPLES))) {
                ret = baud;
            }

            /* A populated shorter cluster contradicts a slower interpretation. */
            break;
        }

        first = end;
    }

    return ret;
}

static void sample(uint32_t raw) {
    const uint64_t cycles = (uint64_t)(UINT32_MAX - raw) * 2u + 2u;
    unsigned pos = sample_count;

    /* Two initial cycles precede the two-cycle counter loop. The asynchronous
     * edge contributes at most two clocks of quantization. Long lows, including
     * BREAK, are excluded before the counter can overflow this representation. */

    if ((cycles >= (system_hz / AUTOBAUD_MAX_HZ - 2u)) && (cycles <= ((uint64_t)system_hz * 9u / AUTOBAUD_MIN_HZ))) {
        while (pos && (samples[pos - 1u] > cycles)) {
            samples[pos] = samples[pos - 1u];
            pos--;
        }

        samples[pos] = (uint32_t)cycles;
        sample_count++;
    }
}

bool uart_autobaud_start(uint32_t now) {
    bool ret = machine >= 0;
    int claimed;
    pio_sm_config config;

    if (!ret && pio_can_add_program(bus, &uart_autobaud_program)) {
        claimed = pio_claim_unused_sm(bus, false);

        if (claimed >= 0) {
            program = pio_add_program(bus, &uart_autobaud_program);

            if (program >= 0) {
                machine = claimed;
                system_hz = clock_get_hz(clk_sys);
                config = uart_autobaud_program_get_default_config((unsigned)program);
                sm_config_set_in_pins(&config, PROBE_PIN_UART_RX);
                sm_config_set_jmp_pin(&config, PROBE_PIN_UART_RX);
                sm_config_set_fifo_join(&config, PIO_FIFO_JOIN_RX);
                pio_sm_init(bus, (unsigned)machine, (unsigned)program, &config);
                pio_sm_set_enabled(bus, (unsigned)machine, true);
                started = now;
                sample_count = 0;
                previous = 0;
                current = 0;
                ret = true;
            } else {
                pio_sm_unclaim(bus, (unsigned)claimed);
            }
        }
    }

    return ret;
}

void uart_autobaud_stop(void) {
    if (machine >= 0) {
        pio_sm_set_enabled(bus, (unsigned)machine, false);
        pio_sm_clear_fifos(bus, (unsigned)machine);
        pio_sm_unclaim(bus, (unsigned)machine);
        pio_remove_program(bus, &uart_autobaud_program, (unsigned)program);
        machine = -1;
        program = -1;
    }

    sample_count = 0;
    previous = 0;
    current = 0;
}

uint32_t uart_autobaud_poll(uint32_t now) {
    uint32_t ret = 0;
    uint32_t baud, difference;
    unsigned i;

    if (machine >= 0) {
        if ((uint32_t)(now - started) >= AUTOBAUD_WINDOW_US) {
            sample_count = 0;
            previous = 0;
            started = now;
            pio_sm_clear_fifos(bus, (unsigned)machine);
        }

        for (i = 0; (i < AUTOBAUD_POLL_SAMPLES) && !pio_sm_is_rx_fifo_empty(bus, (unsigned)machine); i++) {
            sample(pio_sm_get(bus, (unsigned)machine));

            if (sample_count == count_of(samples)) {
                baud = estimate();
                difference = baud > previous ? baud - previous : previous - baud;

                if (previous && baud && (difference <= previous / 50u)) {
                    difference = baud > current ? baud - current : current - baud;

                    if (!current || (difference > current / 50u)) {
                        current = baud;
                        ret = baud;
                    }
                }

                previous = baud;
                sample_count = 0;
                started = now;
            }
        }
    }

    return ret;
}
