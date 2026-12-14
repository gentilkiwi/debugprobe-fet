/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "msp430_link.h"
#include "pico.h"

bool msp430_link_open(const struct msp430_link *link, bool reset_low) {
    bool ret = false;
    struct probe *const p = link->probe;
    uint16_t physical;

    if (p->owner != PROBE_OWNER_DAP) {
        /* Reset430I and explicit TI opens return from BSL to the debug link. */

        if (p->mode == PROBE_BSL) {
            probe_disconnect(p);
        }

        p->owner = PROBE_OWNER_TI;
        physical = link->protocol;

        if (physical == MSP430_SBW_FET) {
            physical = MSP430_SBW;
        }

        ret = probe_debug_enter(p, physical, reset_low);

        if (!ret) {
            probe_disconnect(p);
        }
    }

    return ret;
}

static bool __no_inline_not_in_flash_func(shift_bits)(struct probe *p, unsigned bits, uint64_t value, uint64_t *captured) {
    bool ret = false;
    uint8_t cycles[64], input[8];
    unsigned i, j, count, byte, bytes;
    uint64_t result = 0;

    if (bits && (bits <= 64)) {
        for (i = 0; i < bits;) {
            count = bits - i;

            if (count > 8u) {
                count = 8u;
            }

            byte = (uint8_t)(value >> (bits - i - count));
            byte <<= 8u - count;
#if defined(__GNUC__)
#pragma GCC unroll 1
#endif

            for (j = 0; j < count; j++) {
                cycles[i++] = (uint8_t)((byte >> 6) & 2u);
                byte <<= 1;
            }
        }

        cycles[bits - 1u] |= 1u; /* Exit Shift-IR/DR on the final data bit. */
        ret = probe_debug_batch(p, cycles, bits, input);

        if (ret) {
            bytes = (bits + 7u) / 8u;
            /* Avoid eight expanded copies of the reversal code in critical SRAM. */
#if defined(__GNUC__)
#pragma GCC unroll 1
#endif

            for (i = 0; i < bytes; i++) {
                /* Packed TDO is LSB first within each byte; TI's result is MSB first. */
                byte = input[i];
                byte = ((byte & 0x55u) << 1) | ((byte >> 1) & 0x55u);
                byte = ((byte & 0x33u) << 2) | ((byte >> 2) & 0x33u);
                result = (result << 8) | (uint8_t)((byte << 4) | (byte >> 4));
            }

            *captured = result >> (8u * bytes - bits);
        }
    }

    return ret;
}

bool msp430_link_shift(struct msp430_link *link, bool instruction, unsigned bits, uint64_t value, uint64_t *captured) {
    bool ret = false;
    struct probe *const p = link->probe;
    uint8_t tdi = 0, ignored;
    uint8_t enter[] = {1, 2, 2, 2};
    uint8_t leave[] = {1, 0};
    unsigned enter_count = sizeof(enter) - 1u;

    /* TI's IR constants are already mirrored. Both IR and DR shift MSB first,
     * exactly as hil_2w.c/hil_4w.c. Entry and exit keep the saved TCLK level;
     * each complete TAP path is one batch, including on scalar backends. */

    if ((p->owner == PROBE_OWNER_TI) && (p->tap == TAP_IDLE) && captured && bits && (bits <= 64) && (!instruction || (bits == 8) || (bits == 4))) {
        if (p->tclk) {
            tdi = 2u;
        }

        enter[0] |= tdi;
        leave[0] |= tdi;
        leave[1] = tdi;

        if (instruction) {
            enter[1] = 3u;
            enter_count = sizeof(enter);
        }

        ret = probe_debug_batch(p, enter, enter_count, &ignored) && shift_bits(p, bits, value, captured) && probe_debug_batch(p, leave, sizeof(leave), &ignored);

        if (ret) {
            if (!instruction && (bits == 20)) {
                *captured = ((*captured >> 4) | (*captured << 16)) & 0xfffffu;
            }

            if (instruction) {
                link->previous_ir = (uint8_t)value;
            }
        }
    }

    return ret;
}

bool msp430_link_psa_step(const struct msp430_link *link, enum msp430_psa_mode mode) {
    bool ret = false;
    /* MSPDS hil_2wDma.c distinguishes normal, high and Xv2 waveforms.
     * Xv2 clocks TCLK low before the TAP cycle and high afterwards. In JTAG
     * mode TI selects the normal waveform for configuration value 2. */
    struct probe *p;
    bool high, xv2;
    uint8_t cycles[] = {1, 0, 0, 1, 1, 0}, ignored;
    unsigned i;

    if (mode <= MSP430_PSA_XV2) {
        p = link->probe;
        high = mode == MSP430_PSA_HIGH;
        xv2 = (mode == MSP430_PSA_XV2) && (p->mode == PROBE_SBW);
        ret = (xv2 || probe_debug_tclk(p, true)) && (high || probe_debug_tclk(p, false));

        if (ret) {
            if (high) {
                for (i = 0; i < sizeof(cycles); i++) {
                    cycles[i] |= 2u;
                }
            }

            ret = probe_debug_batch(p, cycles, sizeof(cycles), &ignored);

            if (ret) {
                if (high) {
                    ret = probe_debug_tclk(p, false);
                } else {
                    ret = !xv2 || probe_debug_tclk(p, true);
                }
            }
        }
    }

    return ret;
}
