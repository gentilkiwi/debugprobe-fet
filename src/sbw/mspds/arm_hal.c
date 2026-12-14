/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "hal_runtime.h"
#include "hal.h"
#include "stream.h"
#include "JTAG_defs.h"
#include <string.h>

/* TI memory command wire ABI, implemented over the shared Arm transport.
 * No unaligned loads, unchecked lengths, 4 KiB TAR wrap assumption, or silent
 * SWD errors from the original probe-specific implementation are retained. */

uint32_t cswValues[4]; /* TI ScanApArm compatibility cache. */
static struct {
    bool active;
    uint8_t ap, width, port;
    uint32_t address, remaining, csw;
} memory;

void ti_arm_reset(void) {
    memset(cswValues, 0, sizeof(cswValues));
    memset(&memory, 0, sizeof(memory));
}

bool ti_arm_finish(struct probe *p, bool transferred) {
    uint32_t status = 0;
    uint32_t flags;
    bool ret = false;

    /* SWD's final RDBUFF already reports sticky faults. JTAG's combined
     * OK/FAULT ACK requires a separate status check at the TI operation end.
     * AP helpers select DP bank zero before this call. Raw CMSIS/DP accesses
     * retain their transport contract and can diagnose/clear status directly. */

    if (p->arm.port == ARM_PORT_SWD) {
        /* SELECT itself can fail before selecting bank zero. ABORT is not
         * banked; do not mistake DLCR for CTRL/STAT during fault recovery. */

        if (!transferred) {
            (void)arm_abort(p, ORUNERRCLR | STKCMPCLR | STKERRCLR | WDERRCLR);
        }

        ret = transferred; /* Never issue DAPABORT or hide the first error. */
    } else if ((p->arm.port == ARM_PORT_JTAG) && transferred && (arm_transfer(p, ARM_DP_CTRL | ARM_READ, &status) == ARM_ACK_OK)) {
        flags = status & (DP_CTRL_STAT_STICKYORUN | DP_CTRL_STAT_STICKYCMP | DP_CTRL_STAT_STICKYERR | DP_CTRL_STAT_WDATAERR);
        ret = flags == 0;

        if (flags) {
            /* MSPDS JtagHandleError uses CTRL/STAT W1C on its classic JTAG-DP
             * profile. Preserve control fields; do not infer ABORT clear support
             * for other JTAG DP versions. A failed clear still returns failure. */
            (void)arm_transfer(p, ARM_DP_CTRL, &status);
            /* Clearing enables a later explicit request; never replay this operation
             * or turn its possibly partial commit into a successful TI reply. */
        }
    }

    return ret;
}

static int16_t transaction(uint16_t flags, unsigned port) {
    struct probe *const p = ti_hal_link()->probe;
    uint16_t ap = 0, read = 0, width = 0;
    uint32_t address = 0, count = 0;
    const bool first = (flags & MESSAGE_NEW_MSG) != 0;
    size_t available;
    uint32_t csw, bytes, unit, i, value;
    unsigned j;
    uint8_t byte;
    int16_t ret = 0;

    if (first) {
        memory.active = false;

        if (ti_stream.input_size < 14) {
            ret = TI_HAL_BAD_INPUT;
        } else {
            STREAM_get_word(&ap);
            STREAM_get_word(&read);
            STREAM_get_word(&width);
            STREAM_get_long(&address);
            STREAM_get_long(&count);

            if ((ap > 255) || (read > 1) || (width > 2) || (address & ((1u << width) - 1)) || (count & ((1u << width) - 1)) || ((uint64_t)address + count > UINT64_C(0x100000000))) {
                ret = TI_HAL_BAD_INPUT;
            } else if (read && ((flags != (MESSAGE_NEW_MSG | MESSAGE_LAST_MSG)) || (ti_stream.input_size != 14) || (count > ti_stream.output_capacity))) {
                ret = TI_HAL_BAD_INPUT;
            }
        }
    } else {
        if (!memory.active || (memory.port != port)) {
            ret = TI_HAL_BAD_INPUT;
        } else {
            ap = memory.ap;
            width = memory.width;
            address = memory.address;
            count = memory.remaining;
        }
    }

    if (ret == 0) {
        available = ti_stream.input_size - ti_stream.input_pos;

        if (!read && ((available & ((1u << width) - 1)) || (available > count) || ((flags & MESSAGE_LAST_MSG) && (available != count)))) {
            ret = TI_HAL_BAD_INPUT;
        } else if ((p->owner != PROBE_OWNER_TI) || (p->arm.port != port)) {
            ret = TI_HAL_IO_ERROR;
        }
    }

    if (ret == 0) {
        csw = memory.csw;

        if (count && first && !arm_ap_access(p, (uint32_t)ap << 24, true, &csw)) {
            (void)ti_arm_finish(p, false);
            ret = TI_HAL_IO_ERROR;
        }
    }

    if (ret == 0) {
        bytes = (uint32_t)available;

        if (read) {
            bytes = count;
        }

        unit = 1u << width;

        for (i = 0; (i < bytes) && (ret == 0); i += unit) {
            ti_hal_checkpoint();
            value = 0;

            if (!read) {
                for (j = 0; j < unit; j++) {
                    STREAM_get_byte(&byte);
                    value |= (uint32_t)byte << (8 * j);
                }
            }

            if (!arm_mem_access(p, (uint8_t)ap, csw, address, width, read != 0, &value)) {
                (void)ti_arm_finish(p, false);
                ret = TI_HAL_IO_ERROR;
            } else {
                if (read) {
                    for (j = 0; j < unit; j++) {
                        STREAM_put_byte((uint8_t)(value >> (8 * j)));
                    }
                }

                address += unit;
            }
        }
    }

    /* One status check per fragment, not per memory word. Failed reads remain
     * buffered until ti_hal_execute discards them with the exception reply. */

    if ((ret == 0) && (bytes || (first && count)) && !ti_arm_finish(p, true)) {
        ret = TI_HAL_IO_ERROR;
    }

    if (ret == 0) {
        memory.ap = (uint8_t)ap;
        memory.width = (uint8_t)width;
        memory.port = (uint8_t)port;
        memory.address = address;
        memory.remaining = count - bytes;
        memory.csw = csw;
        /* A complete payload may precede an empty LAST fragment. Keep its state
         * until LAST, while retaining TI's zero-count NEW response (empty DATA). */
        memory.active = !read && !(flags & MESSAGE_LAST_MSG);

        if (!read && (!first || count)) {
            STREAM_out_change_type(RESPTYP_ACKNOWLEDGE);
        }

        if (memory.remaining) {
            ret = 1;
        }
    }

    return ret;
}

HAL_FUNCTION(_hal_MemApTransactionArm) {
    int16_t ret = transaction(flags, ARM_PORT_JTAG);
    return ret;
}

HAL_FUNCTION(_hal_MemApTransactionArmSwd) {
    int16_t ret = transaction(flags, ARM_PORT_SWD);
    return ret;
}

HAL_FUNCTION(_hal_PollDStatePCRegEt) {
    int16_t ret = -1;
    /* This is TI's analog EnergyTrace command. Like its UIF implementation,
     * report unavailable hardware; DHCSR breakpoint polling uses the separate
     * WaitForDebugHaltArm command. Never invent current/energy records. */
    (void)flags;
    return ret;
}
