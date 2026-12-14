/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "probe_endian.h"
#include "fet_backend.h"
#include "hal_runtime.h"
#include "hal.h"
#include "error_def.h"
#include "stream.h"
#include "compatibility_profile.h"
#include <string.h>

/* Re-enter complete read macros at bounded address ranges. No macro stack or
 * raw target operation is suspended while waiting for USB. In particular,
 * QuickXv2 reapplies/restores its PC convention at each range boundary. */
static struct {
    bool active;
    uint16_t index;
    uint32_t address, remaining;
    uint8_t input[14];
    size_t input_size;
} reader;

static int16_t response_status(int16_t status) {
    int16_t ret = status;

    /* Preserve internal fault causes until HAL cleanup has completed. TI has
     * no generic target-I/O timeout, cancellation or multi-client busy code.
     * Transport RX/TX timeouts would describe a different failure. */
    switch (status) {
    case TI_HAL_IO_ERROR:
    case TI_HAL_CANCELLED:
    case TI_HAL_BUSY:
    case TI_HAL_TIMEOUT:
        ret = (int16_t)HALERR_UNDEFINED_ERROR;
        break;
    case TI_HAL_OUTPUT_FULL:
        ret = (int16_t)FET_ERR_TX_NO_BUFFER;
        break;
    default:
        break;
    }

    return ret;
}

static bool read_macro(uint16_t index) {
    bool ret = false;

    switch (index) {
    case ID_ReadMemBytes:
    case ID_ReadMemBytesX:
    case ID_ReadMemWords:
    case ID_ReadMemWordsX:
    case ID_ReadMemWordsXv2:
    case ID_ReadMemQuick:
    case ID_ReadMemQuickX:
    case ID_ReadMemQuickXv2:
        ret = true;
        break;
    default:
        break;
    }

    return ret;
}

static struct fet_result resume(void *ctx, uint8_t *output, size_t capacity) {
    bool arm;
    unsigned unit;
    uint32_t count;
    struct ti_hal_result result;
    unsigned address_offset = 0, count_offset = 4;
    struct fet_result ret = {TI_HAL_BAD_INPUT, 0, FET_RESP_EXCEPTION};

    (void)ctx;

    if (reader.active) {
        arm = (reader.index == ID_MemApTransactionArm) || (reader.index == ID_MemApTransactionArmSwd);
        unit = 2;

        if (arm) {
            unit = 1;
            address_offset = 6;
            count_offset = 10;
        }

        count = reader.remaining;

        if (count > FET_DATA_CHUNK / unit) {
            count = FET_DATA_CHUNK / unit;
        }

        if (count > capacity / unit) {
            count = (uint32_t)(capacity / unit);
        }

        if (arm) {
            count &= ~((1u << reader.input[4]) - 1u);
        }

        if (!count) {
            reader.active = false;
        } else {
            write_le32(reader.input + address_offset, reader.address);
            write_le32(reader.input + count_offset, count);
            result = ti_hal_execute(reader.index, FET_STREAM_NEW | FET_STREAM_LAST, reader.input, reader.input_size, output, capacity);

            if ((result.status < 0) || (result.size != count * unit)) {
                reader.active = false;
                ret.status = TI_HAL_IO_ERROR;

                if (result.status < 0) {
                    ret.status = result.status;
                }
            } else {
                reader.address += count * unit;
                reader.remaining -= count;
                reader.active = reader.remaining != 0;
                ret = (struct fet_result){0, result.size, FET_RESP_DATA};
            }
        }
    }

    ret.status = response_status(ret.status);
    return ret;
}

static struct fet_result begin_read(uint16_t index, uint16_t flags, const uint8_t *input, size_t size, uint8_t *output, size_t capacity) {
    uint32_t address;
    uint32_t count;
    bool bytes;
    bool classic;
    uint32_t limit;
    const bool arm = (index == ID_MemApTransactionArm) || (index == ID_MemApTransactionArmSwd);
    size_t required = 8;
    bool valid;
    unsigned address_offset = 0, count_offset = 4;
    struct fet_result ret = {TI_HAL_BAD_INPUT, 0, FET_RESP_EXCEPTION};

    if (arm) {
        required = 14;
        address_offset = 6;
        count_offset = 10;
    } else if (index == ID_ReadMemQuickXv2) {
        required = 12;
    }

    /* MemoryAreaBase::defaultRead adds an unused PC32 for non-QuickXv2
     * MSP430 reads. Accept that exact host ABI as well as the 8-byte form. */
    valid = ((size == required) || (!arm && (required == 8) && (size == 12))) && (flags == (FET_STREAM_NEW | FET_STREAM_LAST));

    if (valid) {
        address = read_le32(input + address_offset);
        count = read_le32(input + count_offset);
        bytes = (index == ID_ReadMemBytes) || (index == ID_ReadMemBytesX);
        classic = (index == ID_ReadMemBytes) || (index == ID_ReadMemWords) || (index == ID_ReadMemQuick);
        limit = 0x100000u;

        if (classic) {
            limit = 0x10000u;
        }

        if (arm) {
            valid = (size == 14) && !input[1] && (input[2] == 1) && !input[3] && (input[4] <= 2) && !input[5] && !((address | count) & ((1u << input[4]) - 1u)) && ((uint64_t)address + count <= UINT64_C(0x100000000));
        } else {
            valid = (address < limit) && (count <= (limit - address) / 2) && (bytes || !(address & 1));
        }

        if (valid) {
            if (!count) {
                ret = (struct fet_result){0, 0, FET_RESP_DATA};
            } else {
                reader.index = index;
                reader.address = address;
                reader.remaining = count;
                reader.input_size = required;
                memcpy(reader.input, input, required);
                reader.active = true;
                ret = resume(NULL, output, capacity);
            }
        }
    }

    return ret;
}

static struct fet_result words(const uint16_t *data, size_t count, uint8_t *out, size_t capacity) {
    size_t i;
    struct fet_result ret = {TI_HAL_OUTPUT_FULL, 0, FET_RESP_EXCEPTION};

    if (count <= capacity / 2) {
        for (i = 0; i < count; i++) {
            write_le16(out + 2 * i, data[i]);
        }

        ret = (struct fet_result){0, 2 * count, FET_RESP_DATA};
    }

    return ret;
}

static struct fet_result execute(void *ctx, uint8_t command, uint16_t index, uint16_t flags, const uint8_t *input, size_t size, uint8_t *output, size_t capacity) {
    const struct fet_result unsupported = {TI_HAL_UNSUPPORTED, 0, FET_RESP_EXCEPTION};
    const struct fet_result bad_input = {TI_HAL_BAD_INPUT, 0, FET_RESP_EXCEPTION};
    struct fet_result ret = unsupported;
    uint16_t requested, count, pair[2];
    unsigned i;
    struct ti_hal_result result;
    bool invoke = false;

    (void)ctx;
    reader.active = false;

    switch (command) {
    case FET_CMD_HIL_SWITCH_FET:

        if ((size != 4) || input[0] || input[1] || input[3] || (input[2] > 1)) {
            ret = bad_input;
        } else {
            /* Logical supply state only; the external 3.3 V rail stays connected. */
            ret = (struct fet_result){1, 0, FET_RESP_ACK};
        }

        break;
    case FET_CMD_DCDC_SET_VCC:

        if ((size != 4) || input[0] || input[1]) {
            ret = bad_input;
        } else {
            requested = read_le16(input + 2);
            /* No regulation: MSPFlasher must select -z [VCC=3300]. */

            if (requested == TI_HAL_EXTERNAL_MV) {
                ret = (struct fet_result){1, 0, FET_RESP_ACK};
            }
        }

        break;
    case FET_CMD_DCDC_POWER_DOWN:

        if ((size != 2) || input[0] || input[1]) {
            ret = bad_input;
        } else {
            ret = (struct fet_result){1, 0, FET_RESP_ACK};
        }

        break;
    case FET_CMD_CMP_VERSIONS:

        if ((size != 0) && (size != 2)) {
            ret = bad_input;
        } else {
            ret = words(ti_abi_minimum, sizeof(ti_abi_minimum) / sizeof(ti_abi_minimum[0]), output, capacity);
        }

        break;
    case FET_CMD_HIL_GET_VCC:

        if ((size != 2) || input[0] || input[1]) {
            ret = bad_input;
        } else {
            index = ID_GetVcc;
            size = 0;
            invoke = true;
        }

        break;
    case FET_CMD_HIL_SET_VCC:

        if ((size != 4) || input[0] || input[1]) {
            ret = bad_input;
        } else {
            index = ID_SetVcc;
            input += 2;
            size -= 2;
            invoke = true;
        }

        break;
    case FET_CMD_EXECUTE:
        invoke = true;
        break;
    default:
        break;
    }

    if (invoke) {
        if (index == ID_Zero) {
            if ((size != 1) || (flags != (FET_STREAM_NEW | FET_STREAM_LAST))) {
                ret = bad_input;
            } else {
                switch (input[0]) {
                case FET_ZERO_VERSION:
                    STREAM_resetSharedVariables();
                    ret = words(ti_abi_version, sizeof(ti_abi_version) / sizeof(ti_abi_version[0]), output, capacity);
                    break;
                case FET_ZERO_MACRO_SIZE:
                    count = HAL_FUNCTIONS_SIZE;
                    ret = words(&count, 1, output, capacity);
                    break;
                case FET_ZERO_MACRO_ADDR:

                    if (capacity < 4 * HAL_FUNCTIONS_SIZE) {
                        ret = bad_input;
                    } else {
                        for (i = 0; i < HAL_FUNCTIONS_SIZE; i++) {
                            pair[0] = (uint16_t)i;
                            pair[1] = 0xffffu;

                            if (i < NUM_MACROS) {
                                pair[1] = (uint16_t)i;
                            }

                            words(pair, 2, output + 4 * i, 4);
                        }

                        ret = (struct fet_result){0, 4 * HAL_FUNCTIONS_SIZE, FET_RESP_DATA};
                    }

                    break;
                case FET_ZERO_PUC_RESET:
                    ti_hal_reset();
                    ret = (struct fet_result){1, 0, FET_RESP_ACK};
                    break;
                default:
                    break;
                }
            }
        } else if (read_macro(index) || (((index == ID_MemApTransactionArm) || (index == ID_MemApTransactionArmSwd)) && (flags & FET_STREAM_NEW) && (size >= 4) && (input[2] == 1) && (input[3] == 0))) {
            ret = begin_read(index, flags, input, size, output, capacity);
        } else {
            result = ti_hal_execute(index, flags, input, size, output, capacity);
            ret = (struct fet_result){result.status, result.size, result.type};
        }
    }

    ret.status = response_status(ret.status);
    return ret;
}

static bool loop_allowed(void *ctx, uint16_t index) {
    bool ret = false;

    (void)ctx;

    switch (index) {
    case ID_WaitForEem:
    case ID_WaitForStorage:
    case ID_WaitForStorageX:
    case ID_PollJStateReg:
    case ID_PollJStateReg20:
    case ID_PollJStateRegFR57xx:
    case ID_PollJStateReg430I:
    case ID_PollJStateRegEt8:
    case ID_WaitForDebugHaltArm:
    case ID_PollDStatePCRegEt:
        ret = true;
        break;
    default:
        break;
    }

    return ret;
}

static void discard_response(void *ctx) {
    (void)ctx;
    reader.active = false;
}

static void reset(void *ctx) {
    discard_response(ctx);
    ti_hal_reset();
}

static uint32_t now_us(void *ctx) {
    uint32_t ret;

    (void)ctx;
    ret = ti_hal_micros();
    return ret;
}

static bool more(void *ctx) {
    bool ret;

    (void)ctx;
    ret = reader.active;
    return ret;
}

struct fet_backend ti_fet_backend(void) {
    struct fet_backend ret;

    ret = (struct fet_backend){.execute = execute, .loop_allowed = loop_allowed, .reset = reset, .discard_response = discard_response, .now_us = now_us, .more = more, .resume = resume};
    return ret;
}
