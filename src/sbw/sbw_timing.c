/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "sbw_timing.h"

static uint64_t ceil_div(uint64_t numerator, uint64_t denominator) {
    const uint64_t ret = (numerator + denominator - 1u) / denominator;

    return ret;
}

bool sbw_timing_plan(uint32_t system_hz, uint32_t requested_hz, struct sbw_timing *out) {
    bool ret = false;
    uint32_t period, divider, min_divider, max_low_ns, tclk_ticks, tclk_wait;
    uint64_t source, min_low_ticks, low_system_ticks, tclk_sys_ticks;
    struct sbw_timing next;

    /* Choose the slot length first, then fit the fractional divider to it.
     * Holding the engine at 1 MHz and rounding only the high wait would give
     * coarse steps near 71 kHz. This keeps the engine near/above 1 MHz while
     * retaining fractional-divider resolution throughout the range. */

    if (out && (system_hz >= PROBE_SBW_MIN_PIO_HZ) && (requested_hz >= PROBE_SBW_MIN_HZ) && (requested_hz <= PROBE_SBW_MAX_HZ)) {
        period = (uint32_t)ceil_div(PROBE_SBW_MIN_PIO_HZ, requested_hz);

        if (period < PROBE_SBW_SLOT_TICKS) {
            period = PROBE_SBW_SLOT_TICKS;
        }

        if (period - PROBE_SBW_SLOT_TICKS <= UINT16_MAX) {
            source = (uint64_t)system_hz * 256u;
            /* The shortest fractional period bound also satisfies the average rate. */
            divider = (uint32_t)ceil_div(ceil_div(system_hz, requested_hz) * 256u, period);

            if (divider < 256u) {
                divider = 256u;
            }

            /* TMS/TDI have the shortest low phases. Bound their shortest duration. */
            min_low_ticks = ceil_div((uint64_t)system_hz * PROBE_SBW_LOW_MIN_NS, 1000000000u);
            min_divider = (uint32_t)ceil_div(min_low_ticks * 256u, PROBE_SBW_DRIVE_LOW_TICKS);

            if (divider < min_divider) {
                divider = min_divider;
            }

            if (divider <= 0xffffffu) {
                /* TDO has the longest low phase; fractional carry can add a system tick. */
                low_system_ticks = ceil_div((uint64_t)PROBE_SBW_TDO_LOW_TICKS * divider, 256u);
                max_low_ns = (uint32_t)ceil_div(low_system_ticks * 1000000000u, system_hz);

                if (max_low_ns < 7000u) {
                    /* TMSLDH raises TCLK at tick 4; TDI can lower it at tick 10 + wait. */
                    tclk_sys_ticks = ceil_div((uint64_t)system_hz * PROBE_MSP430_TCLK_MIN_NS, 1000000000u);
                    tclk_ticks = (uint32_t)ceil_div(tclk_sys_ticks * 256u, divider);
                    tclk_wait = tclk_ticks > 6u ? tclk_ticks - 6u : 0;

                    if (tclk_wait < period - PROBE_SBW_SLOT_TICKS) {
                        tclk_wait = period - PROBE_SBW_SLOT_TICKS;
                    }

                    next = (struct sbw_timing){
                        .speed = {requested_hz, (uint32_t)(source / ((uint64_t)divider * period)), max_low_ns},
                        .divider_256 = divider,
                        .high_wait = period - PROBE_SBW_SLOT_TICKS,
                        .tclk_high_wait = tclk_wait,
                        .cycle_us = (uint32_t)ceil_div(((uint64_t)3u * (PROBE_SBW_SLOT_TICKS + tclk_wait) + 4u) * divider * 1000000u, source)};
                    *out = next;
                    ret = true;
                }
            }
        }
    }

    return ret;
}

bool debug_timing_plan(uint32_t system_hz, uint32_t requested_hz, unsigned bit_ticks, uint32_t target_max_hz, struct debug_timing *out) {
    bool ret = false;
    uint32_t ceiling;
    uint64_t source, divider;

    if (out && (system_hz >= PROBE_SBW_MIN_PIO_HZ) && (requested_hz >= 1000u) && ((bit_ticks == PROBE_JTAG_BIT_TICKS) || (bit_ticks == PROBE_SWD_BIT_TICKS))) {
        ceiling = requested_hz;

        if (target_max_hz && (ceiling > target_max_hz)) {
            ceiling = target_max_hz;
        }

        if (ceiling >= 1000u) {
            source = (uint64_t)system_hz * 256u;
            /* Bound the shortest period; this also satisfies the average rate. */
            divider = ceil_div(ceil_div(system_hz, ceiling) * 256u, bit_ticks);

            if (divider < 256u) {
                divider = 256u;
            }

            if (divider <= 0xffffffu) {
                *out = (struct debug_timing){requested_hz, (uint32_t)(source / (bit_ticks * divider)), (uint32_t)divider, system_hz / bit_ticks};
                ret = true;
            }
        }
    }

    return ret;
}
