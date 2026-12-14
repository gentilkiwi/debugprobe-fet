/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "hal_runtime.h"
#include "hal.h"
#include "hal_ref.h"
#include "edt.h"
#include "arch.h"
#include "stream.h"
#include "global_variables.h"
#include "HalGlobalVars.h"

/*
 * MSPDS JSTATE event semantics, without the probe-specific EnergyTrace path.
 * Reference: TI MSPDS 3.15.1.1, Bios/src/hal/macros/PollJStateReg.c.
 */

uint64_t prevJState;

static void event(uint16_t kind, uint64_t state) {
    STREAM_put_word(kind);
    STREAM_put_long((uint32_t)state);
    STREAM_put_long((uint32_t)(state >> 32));
}

static int16_t poll_state(void) {
    uint16_t *running;
    uint64_t state;
    bool woke;
    bool changed;
    StreamSafe saved;
    int16_t ret = 2;
    unsigned char args[8] = {0, 0, WDTHOLD_DEF, WDTPW_DEF, 0, 0, 0, 0};
    uint16_t force, breakpoints, low_power, energy, gate;
    STREAM_get_word(&force);
    STREAM_get_word(&breakpoints);
    STREAM_get_word(&low_power);
    STREAM_get_word(&energy);
    STREAM_get_word(&gate);
    (void)gate;

    if (energy) {
        ret = TI_HAL_UNSUPPORTED;
    } else {
        running = getTargetRunningVar();

        if (!running) {
            ret = TI_HAL_BAD_INPUT;
        } else if (!*running) {
            if (force) {
                event(JSTATE_CAPTURE_FLAG, 0);
                ret = 0;
            }
        } else {
            if (IHIL_GetPrevInstruction() != IR_JSTATE_ID) {
                jstate_read();
            }

            state = SetReg_64Bits(UINT64_MAX);

            if (breakpoints && !(state & LPMX5_MASK_J) && (state & BP_HIT_MASK_J)) {
                event(BP_HIT_FLAG, state);
                *running = 0;
                ret = 1;
            } else if (low_power && (((state >> 56) & 0xc0u) != 0x40u)) {
                woke = false;

                if (!(state & LPMX5_MASK_J) && (((state & LPM4_1MASK_J) == LPM4_1MASK_J) || ((state & LPM4_2MASK_J) == LPM4_2MASK_J))) {
                    if ((jmb_exchange() == JTAGVERSION99) && (SetReg_16Bits(4) == 0x1207)) {
                        woke = SetReg_16Bits(0) == 0xa55a;
                    }
                }

                changed = (((prevJState ^ state) & LPMX5_MASK_J) != 0) || woke;

                if (force || changed) {
                    event(JSTATE_CAPTURE_FLAG, state);

                    if (!force && (!(state & LPMX5_MASK_J) || woke)) {
                        args[0] = (uint8_t)wdtctlAddress5xx;
                        args[1] = (uint8_t)(wdtctlAddress5xx >> 8);
                        STREAM_internal_stream(args, sizeof(args), NULL, 0, &saved);
                        ret = HAL_SyncJtag_Conditional_SaveContextXv2(MESSAGE_NEW_MSG | MESSAGE_LAST_MSG);
                        STREAM_external_stream(&saved);

                        if (ret >= 0) {
                            *running = 0;
                        }
                    }
                }

                if (ret >= 0) {
                    if (force) {
                        ret = 0;
                    } else {
                        prevJState = state;
                        ret = 2;

                        if (changed) {
                            ret = 1;
                        }
                    }
                }
            }
        }
    }

    return ret;
}

HAL_FUNCTION(_hal_PollJStateReg) {
    int16_t ret;

    (void)flags;
    ret = poll_state();
    return ret;
}

HAL_FUNCTION(_hal_PollJStateReg20) {
    int16_t ret;

    (void)flags;
    ret = poll_state();
    return ret;
}

HAL_FUNCTION(_hal_PollJStateRegEt8) {
    int16_t ret;

    /* TI's UIF variant returns -1 for analog EnergyTrace. The Pico likewise
     * has no calibrated current-integration frontend; never fabricate samples. */
    (void)flags;
    ret = -1;
    return ret;
}
