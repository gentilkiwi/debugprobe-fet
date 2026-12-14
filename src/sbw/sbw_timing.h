/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Rates describe physical SBWTCK slots, three per virtual JTAG cycle. */
#define PROBE_SBW_MIN_HZ 1000u
/* MSP430FR2476/FR2475, SLASEO7C 8.12.11.1 (2.2/3.0 V).
 * Explicit target profile, not a limit for every MSP430. */
#define PROBE_MSP430_TIMING_PROFILE "MSP430FR2476/FR2475 (SLASEO7C)"
#define PROBE_SBW_MAX_HZ 8000000u
#define PROBE_MSP430_JTAG_MAX_HZ 10000000u
#define PROBE_SBW_LOW_MIN_NS 40u
#define PROBE_MSP430_TCLK_MIN_NS 100u /* FRAM access, both levels */
#define PROBE_SBW_DEFAULT_HZ 100000u
#define PROBE_SBW_SLOT_TICKS 12u
#define PROBE_SBW_DRIVE_LOW_TICKS 4u /* TMS and TDI: shortest low phases */
#define PROBE_SBW_TDO_LOW_TICKS 5u   /* Receive slot: longest low phase */
#define PROBE_SBW_MIN_PIO_HZ 1000000u

struct probe_speed {
    uint32_t requested_hz;
    uint32_t actual_hz;  /* floored nominal frequency, excluding FIFO/host gaps */
    uint32_t max_low_ns; /* rounded-up bound including divider quantization */
};
struct sbw_timing {
    struct probe_speed speed;
    uint32_t divider_256;    /* RP2040/RP2350 16.8 divider */
    uint32_t high_wait;      /* extra high ticks in each slot */
    uint32_t tclk_high_wait; /* TMSLDH restoration before the TDI slot */
    uint32_t cycle_us;       /* rounded-up time for three complete slots */
};
bool sbw_timing_plan(uint32_t system_hz, uint32_t requested_hz, struct sbw_timing *out);
/* Generic JTAG/SWD: host ceiling and engine limit, no universal target limit. */
#define PROBE_JTAG_BIT_TICKS 8u
#define PROBE_SWD_BIT_TICKS 4u
struct debug_timing {
    uint32_t requested_hz, actual_hz, divider_256, engine_max_hz;
};
bool debug_timing_plan(uint32_t system_hz, uint32_t requested_hz, unsigned bit_ticks, uint32_t target_max_hz, struct debug_timing *out);
/* Microsecond budgets are below 2^31; unsigned subtraction handles timer wrap.
 * The hot path needs one TIMERAWL load, not a coherent 64-bit timestamp. */
static inline bool sbw_timeout_expired(uint32_t start, uint32_t now, uint32_t budget_us) {
    const bool ret = (uint32_t)(now - start) >= budget_us;

    return ret;
}
