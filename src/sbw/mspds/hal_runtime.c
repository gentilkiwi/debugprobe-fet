/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "probe_endian.h"
#include "hal_runtime.h"
#include "calibration.h"
#include "hal.h"
#include "stream.h"
#include "HalGlobalVars.h"
#include "edt.h"
#include "arch.h"
#include "ConfigureParameters.h"
#include "EEM_defs.h"
#include "error_def.h"
#include "global_variables.h"
#include <setjmp.h>
#include <string.h>

#define TI_MACRO(name) HAL_FUNCTION(_hal_##name);
#include "selected_macros.inc"
#undef TI_MACRO
HAL_FUNCTION(_hal_PollJStateReg);
HAL_FUNCTION(_hal_PollJStateReg20);
HAL_FUNCTION(_hal_PollJStateRegEt8);
HAL_FUNCTION(_hal_MemApTransactionArm);
HAL_FUNCTION(_hal_MemApTransactionArmSwd);
HAL_FUNCTION(_hal_PollDStatePCRegEt);

uint16_t altRomAddressForCpuRead, wdtctlAddress5xx = 0x015c, enhancedPsa;
uint32_t _hal_mclkCntrl0 = 0x0417;
DevicePowerSettings devicePowerSettings;
DeviceSettings deviceSettings;
ARMConfigSettings armConfigSettings;
extern uint16_t LPMx5_DEVICE_STATE, lastTraceWritePos;
extern int16_t intstate;
extern uint64_t prevJState;
extern uint32_t JTAGLock5xx;

static struct msp430_link link;
static struct ti_hal_platform platform;
static jmp_buf escape;
static bool executing;
static int16_t fault;
static uint32_t started, operations;
static struct {
    uint16_t index;
    uint32_t remaining;
    bool active;
} write_transfer;
/* MSPDS 3.15 EemMemoryAccess::preSync encodes queue.size() (bytes), whereas
 * the HAL ABI and EmulationManager encode exchange count. Normalize the former
 * only after validating the entire bounded request, without modifying callers. */
static uint8_t eem_normalized[256];

struct msp430_link *ti_hal_link(void) {
    struct msp430_link *ret;

    ret = &link;
    return ret;
}

uint32_t ti_hal_micros(void) {
    uint32_t ret;

    ret = 0;

    if (platform.now_us) {
        ret = platform.now_us(platform.ctx);
    }

    return ret;
}

void ti_hal_checkpoint(void) {
    if (executing) {
        if (platform.cancelled && platform.cancelled(platform.ctx)) {
            ti_hal_fail(TI_HAL_CANCELLED);
        }

        if ((++operations > 8000000u) || (platform.now_us && ((uint32_t)(platform.now_us(platform.ctx) - started) >= TI_HAL_TIMEOUT_US))) {
            ti_hal_fail(TI_HAL_TIMEOUT);
        }
    }
}

_Noreturn void ti_hal_fail(int16_t error) {
    fault = error;
    longjmp(escape, 1);
}

void ti_hal_delay(uint32_t us) {
    uint32_t part;

    while (us) {
        part = us;

        if (part > 1000) {
            part = 1000;
        }

        ti_hal_checkpoint();

        if (platform.delay_us) {
            platform.delay_us(platform.ctx, part);
        }

        us -= part;
    }
}

static int16_t unsupported(uint16_t flags) {
    int16_t ret;

    (void)flags;
    ret = TI_HAL_UNSUPPORTED;
    return ret;
}

static int16_t initialize(uint16_t flags) {
    int16_t ret;

    (void)flags;
    ret = 0;
    return ret;
}

static int16_t reset_variables(uint16_t flags) {
    int16_t ret;

    (void)flags;
    LPMx5_DEVICE_STATE = 1;
    intstate = 0;
    prevJState = 0;
    lastTraceWritePos = 0;
    STREAM_resetSharedVariables();
    ret = 0;
    return ret;
}

static int16_t get_fuses(uint16_t flags) {
    int16_t ret;

    (void)flags;
    config_fuses();
    STREAM_put_byte(SetReg_8Bits(0));
    ret = 0;
    return ret;
}

static int16_t get_voltage(uint16_t flags) {
    int16_t ret;

    (void)flags;
    /* No supply driven by the probe. This is a configured external voltage,
     * not a measurement. Power negotiation and switching are unavailable. */
    STREAM_put_word(0);
    STREAM_put_word(TI_HAL_EXTERNAL_MV);
    ret = 0;
    return ret;
}

static int16_t set_voltage(uint16_t flags) {
    uint16_t value;

    int16_t ret;

    (void)flags;

    STREAM_get_word(&value);
    ret = TI_HAL_UNSUPPORTED;

    if ((value == 0) || (value == TI_HAL_EXTERNAL_MV)) {
        ret = 0;
    }

    return ret;
}

const HalRec hal_functions_[HAL_FUNCTIONS_SIZE] = {
    [ID_Zero] = {ID_Zero, unsupported},
#define TI_MACRO(name) [ID_##name] = {ID_##name, _hal_##name},
#include "selected_macros.inc"
#undef TI_MACRO
    [ID_Init] = {ID_Init, initialize},
    [ID_ResetStaticGlobalVars] = {ID_ResetStaticGlobalVars, reset_variables},
    [ID_GetFuses] = {ID_GetFuses, get_fuses},
    [ID_SetVcc] = {ID_SetVcc, set_voltage},
    [ID_GetVcc] = {ID_GetVcc, get_voltage},
    [ID_PollJStateReg] = {ID_PollJStateReg, _hal_PollJStateReg},
    [ID_PollJStateReg20] = {ID_PollJStateReg20, _hal_PollJStateReg20},
    [ID_PollJStateRegEt8] = {ID_PollJStateRegEt8, _hal_PollJStateRegEt8},
    [ID_MemApTransactionArm] = {ID_MemApTransactionArm, _hal_MemApTransactionArm},
    [ID_MemApTransactionArmSwd] = {ID_MemApTransactionArmSwd, _hal_MemApTransactionArmSwd},
    [ID_PollDStatePCRegEt] = {ID_PollDStatePCRegEt, _hal_PollDStatePCRegEt},
    [NUM_MACROS] = {UINT16_MAX, unsupported},
    [NUM_MACROS + 1] = {UINT16_MAX, unsupported}};

void ti_hal_reset(void) {
    if (link.probe && (link.probe->owner == PROBE_OWNER_TI)) {
        probe_disconnect(link.probe);
    }

    if (link.probe) {
        link.probe->ti_status = 0;
    }

    link.protocol = MSP430_SBW;
    link.previous_ir = 0;
    ti_hil_init();
    JTAGLock5xx = 0xcacacacau;
    _hal_mclkCntrl0 = 0x0417;
    wdtctlAddress5xx = 0x015c;
    altRomAddressForCpuRead = enhancedPsa = 0;
    memset(&deviceSettings, 0, sizeof(deviceSettings));
    memset(&devicePowerSettings, 0, sizeof(devicePowerSettings));
    memset(&armConfigSettings, 0, sizeof(armConfigSettings));
    ti_arm_reset();
    memset(mclk_modules, 0, sizeof(mclk_modules));
    memset(&write_transfer, 0, sizeof(write_transfer));
    reset_variables(0);
}

void ti_hal_init(struct probe *probe, const struct ti_hal_platform *io) {
    link.probe = probe;
    platform = *io;
    ti_hal_reset();
}

bool ti_hal_supported(uint16_t index) {
    bool ret;

    ret = (index < HAL_FUNCTIONS_SIZE) && (hal_functions_[index].function != unsupported);
    return ret;
}

static void require(bool valid) {
    if (!valid) {
        ti_hal_fail(TI_HAL_BAD_INPUT);
    }
}

static void preflight(uint16_t index, uint16_t flags, const uint8_t *in, size_t n, size_t capacity) {
    size_t header;
    uint32_t address;
    bool classic;
    uint32_t limit;
    uint32_t start;
    uint32_t available;
    uint32_t command;
    size_t pos;
    unsigned width;
    unsigned exchanges;
    unsigned reads;
    bool reading;
    uint32_t count, unit;
    size_t write_count, i;
    unsigned address_offset, count_offset;

    const bool bytes = (index == ID_ReadMemBytes) || (index == ID_ReadMemBytesX) || (index == ID_WriteMemBytes) || (index == ID_WriteMemBytesX);
    const bool read = (index == ID_ReadMemBytes) || (index == ID_ReadMemBytesX) || (index == ID_ReadMemWords) || (index == ID_ReadMemWordsX) || (index == ID_ReadMemWordsXv2) || (index == ID_ReadMemQuick) || (index == ID_ReadMemQuickX) || (index == ID_ReadMemQuickXv2);
    const bool funclet = (index == ID_ExecuteFunclet) || (index == ID_ExecuteFuncletJtag) || (index == ID_ExecuteFuncletX) || (index == ID_ExecuteFuncletXv2);
    const bool write = funclet || (index == ID_WriteMemBytes) || (index == ID_WriteMemBytesX) || (index == ID_WriteMemWords) || (index == ID_WriteMemWordsX) || (index == ID_WriteMemWordsXv2) || (index == ID_WriteFramQuickXv2);
    bool fram_erase = false;
    require(!(flags & ~(MESSAGE_NEW_MSG | MESSAGE_LAST_MSG)));
    /* Dedicated Arm streaming handler validates the complete header/fragment
     * and response capacity before its first target access. */

    if ((index != ID_MemApTransactionArm) && (index != ID_MemApTransactionArmSwd)) {
        if (!write) {
            require(flags == (MESSAGE_NEW_MSG | MESSAGE_LAST_MSG));
        }

        if (read || (write && (flags & MESSAGE_NEW_MSG))) {
            header = 8;
            address_offset = 0;
            count_offset = 4;

            if (funclet) {
                header = 22;
                address_offset = 6;
                count_offset = 10;
            } else if (index == ID_ReadMemQuickXv2) {
                header = 12;
            }

            /* MSPDS defaultRead appends PC32 to every read, even when only
             * QuickXv2 consumes it. Other callers use the original 8-byte ABI. */

            if (read) {
                require((n == header) || ((header == 8) && (n == 12)));
            } else {
                require(n >= header);
            }

            address = read_le32(in + address_offset);
            /* MSPDS FramMemoryAccessBase::erase uses ExecuteFuncletXv2 with
             * eraseType=0, flags=0, a BYTE count and one DEADBEEF trigger word.
             * The RAM funclet fills that range itself; the host does not supply
             * count*2 programming bytes. Flash funclets use A508/A548 flags and
             * retain their ordinary word-count streaming contract below. */
            fram_erase = (index == ID_ExecuteFuncletXv2) && (read_le16(in + 14) == 0) && (read_le16(in + 16) == 0);

            if (fram_erase) {
                require((flags == (MESSAGE_NEW_MSG | MESSAGE_LAST_MSG)) && (n == 26) && (read_le32(in + 22) == UINT32_C(0xdeadbeef)));
            }

            /* MSPDS counts words even for Read/WriteMemBytes; bytes describes
             * the bus access width, not the length field's unit. */
            count = read_le32(in + count_offset);
            unit = 2;

            if (fram_erase) {
                unit = 1;
            }

            classic = (index == ID_ReadMemBytes) || (index == ID_ReadMemWords) || (index == ID_ReadMemQuick) || (index == ID_WriteMemBytes) || (index == ID_WriteMemWords) || (index == ID_ExecuteFunclet) || (index == ID_ExecuteFuncletJtag);
            limit = 0x100000u;

            if (classic) {
                limit = 0x10000u;
            }

            require((address < limit) && (count <= (limit - address) / unit));

            if (!bytes) {
                require(!(address & 1u));
            }

            if (fram_erase) {
                require(count && !(count & 1u));
            }

            if (read) {
                require(count <= capacity / unit);
            } else if (fram_erase) {
                write_transfer.active = false;
            } else {
                write_transfer.index = index;
                write_transfer.remaining = count * unit;
                write_transfer.active = true;
            }
        }

        if (write && !fram_erase) {
            require(write_transfer.active && (write_transfer.index == index));
            header = 0;

            if (flags & MESSAGE_NEW_MSG) {
                header = 8;

                if (funclet) {
                    header = 22;
                }
            }

            write_count = n - header;
            require((bytes || !(write_count & 1u)) && (write_count <= write_transfer.remaining));
            /* Imported macros can prepare or run the target before their first
             * STREAM read. Reject missing data here, before those side effects. */
            require(write_count || !write_transfer.remaining);

            if (flags & MESSAGE_LAST_MSG) {
                require(write_count == write_transfer.remaining);
            }

            write_transfer.remaining -= (uint32_t)write_count;

            if (flags & MESSAGE_LAST_MSG) {
                write_transfer.active = false;
            }
        }

        switch (index) {
        case ID_GetDcoFrequency:
        case ID_GetDcoFrequencyJtag:
        case ID_GetDcoFrequencyX:
            require((n == 4) && ((read_le16(in + 2) == 7) || (read_le16(in + 2) == 15)));
            require(!(read_le16(in) & 1u) && (read_le16(in) <= 0x10000u - TI_CALIBRATION_DCO_BYTES));

            if (!platform.now_us || !platform.delay_us) {
                ti_hal_fail(TI_HAL_UNSUPPORTED);
            }

            break;
        case ID_GetFllFrequency:
        case ID_GetFllFrequencyJtag:
        case ID_GetFllFrequencyX:
            require((n == 2) || (n == 4)); /* MSPDS appends an unused second word. */
            require(!(read_le16(in) & 1u) && (read_le16(in) <= 0x10000u - TI_CALIBRATION_FLL_BYTES));

            if (!platform.now_us || !platform.delay_us) {
                ti_hal_fail(TI_HAL_UNSUPPORTED);
            }

            break;
        case ID_ExecuteFunclet:
        case ID_ExecuteFuncletX:
        case ID_ExecuteFuncletJtag:

            if (flags & MESSAGE_NEW_MSG) {
                start = read_le16(in + 4);
                available = read_le16(in + 2);
                require(!(start & 1u) && !(available & 1u) && (available >= 2));
                /* The TI implementation stores the staging-buffer end in uint16. */
                require(start + ((index == ID_ExecuteFuncletX) ? 0x6cu : 0x60u) + available <= 0xfffeu);
                require(!read_le32(in + 10) || (n > 22));
            }

            break;
        case ID_BlowFuse:
            require(n == 1);
            break;
        case ID_BlowFuseXv2:
            require((n == 22) && (read_le32(in + 10) == 2));
            require(!(read_le32(in + 6) & 1u) && (read_le32(in + 6) <= 0xffffcu));
            require(!(read_le16(in) & 1u) && !(read_le16(in + 4) & 1u));
            break;
        case ID_SwitchMosfet:
            require(n == 2);
            break;
        case ID_StartJtag:
            require((n == 1) && ((in[0] <= 2) || (in[0] == MSP430_SBW_FET)));
            break;
        case ID_StartJtagActivationCode:
            require(n == 6);
            break;
        case ID_MagicPattern:
            require((n == 2) && ((in[0] <= 2) || (in[0] == MSP430_SBW_FET)) && (in[1] == 0));
            break;
        case ID_Configure:
            require(n >= 8);
            header = 8;

            if (read_le32(in) == CONFIG_PARAM_JTAG_SPEED) {
                header = 12;
            }

            require(n == header);

            if (read_le32(in) == CONFIG_PARAM_JTAG_SPEED) {
                require((read_le32(in + 4) <= UINT16_MAX) && (read_le32(in + 8) <= UINT16_MAX));
            }

            break;
        case ID_SetVcc:
            require(n == 2);
            break;
        case ID_UnlockC092:
            /* The original macro reads into Password[4] before target access. */
            require((n >= 2) && (read_le16(in) <= 4) && (n == 2u + 2u * read_le16(in)));
            break;
        case ID_UnlockDeviceXv2:
            /* The original macro has Password[60]; validate before STREAM writes. */
            require((n >= 4) && (read_le16(in + 2) <= 60) && (n == 4u + 2u * read_le16(in + 2)));
            require((read_le16(in) <= 2) || (read_le16(in) == MSP430_SBW_FET));
            break;
        case ID_WriteAllCpuRegsXv2:
        case ID_WriteAllCpuRegsX:
            require(n == 39);
            break;
        case ID_WriteAllCpuRegs:
            require(n == 26);
            break;
        case ID_WriteAllCpuRegsArm:
            require(n == 80);
            break;
        case ID_ReadAllCpuRegsArm:
            require((n == 0) && (capacity >= 80));
            break;
        case ID_ResetArm:
        case ID_RunArm:
            require(n == 2);
            break;
        case ID_WaitForDebugHaltArm:
            require((n == 0) || (n == 2));
            require(capacity >= 4);
            break;
        case ID_PollDStatePCRegEt:
            require(n == 10);
            break;
        case ID_GetInterfaceModeArm:
        case ID_GetJtagIdCodeArm:
            require((n == 0) && (capacity >= 4));
            break;
        case ID_GetCpuIdArm:
            require((n == 0) && (capacity >= 8));
            break;
        case ID_ScanApArm:
            require((n == 0) && (capacity >= 17));
            break;
        case ID_CheckDapLockArm:
            require((n == 0) && (capacity >= 4));
            break;
        case ID_HaltArm:
            require((n == 0) && (capacity >= 4));
            break;
        case ID_UnlockDap:
        case ID_EnableDebugArm:
        case ID_DisableDebugArm:
        case ID_SingleStepArm:
            require(n == 0);
            break;
        case ID_RestoreContext_ReleaseJtag:
        case ID_RestoreContext_ReleaseJtagX:
        case ID_RestoreContext_ReleaseJtagXv2:
            require(n == 18);
            break;
        case ID_SyncJtag_AssertPor_SaveContextXv2:
            require(n == 37);
            break;
        case ID_PollJStateReg:
        case ID_PollJStateReg20:
        case ID_PollJStateRegEt8:
            require(n == 10);
            break;
        case ID_SingleStep:
        case ID_SingleStepX:
        case ID_SingleStepXv2:
        case ID_SingleStepJStateXv2:
            require(n == 24);
            break;
        case ID_WaitForEem:
            require(n == 2);
            break;
        case ID_HilCommand:
            require(n && (n % 16 == 0));

            for (i = 0; i < n; i += 16) {
                command = read_le32(in + i);
                require(command <= 19);
            }

            break;
        case ID_SyncJtag_Conditional_SaveContextXv2:
            require(n >= 4);
            break;
        case ID_BitSequence:
            require((n >= 1) && (n == 1u + 6u * in[0]));

            for (i = 1; i < n; i += 6) {
                require((((uint16_t)in[i + 2] | ((uint16_t)in[i + 3] << 8)) & ~0x014fu) == 0);
            }

            break;
        case ID_EemDataExchange:
        case ID_EemDataExchangeX:
        case ID_EemDataExchangeXv2: {
            require(n >= 1);
            pos = 1;
            width = 2;

            if ((index == ID_EemDataExchangeXv2) || (index == ID_EemDataExchangeX)) {
                width = 4;
            }

            exchanges = 0;
            reads = 0;

            while (pos < n) {
                reading = (in[pos++] & 1u) != 0;
                exchanges++;

                if (reading) {
                    reads++;
                }

                if (!reading) {
                    require(n - pos >= width);
                    pos += width;
                }
            }

            require((exchanges <= 255) && ((in[0] == exchanges) || (in[0] == n - 1)));
            require((size_t)reads * width <= capacity);

            if (in[0] != exchanges) {
                require(n <= sizeof(eem_normalized));
                memcpy(eem_normalized, in, n);
                eem_normalized[0] = (uint8_t)exchanges;
                ti_stream.input = eem_normalized;
            }

            break;
        }

        default:
            break;
        }
    }
}

static bool eem_stopped(uint16_t index) {
    bool ret = false;
    const size_t width = index == ID_EemDataExchange ? 2u : 4u;
    size_t input = 1, output = 0;
    uint8_t address;

    /* Inspect only the exchange already validated and performed. In particular,
     * OpenOCD polls GENCTRL directly instead of installing WaitForEem loops. */

    while (input < ti_stream.input_size) {
        address = ti_stream.input[input++];

        if (address & 1u) {
            if ((output + width <= ti_stream.output_size) && (address == (GENCTRL | 1u)) && (read_le16(ti_stream.output + output) & E_STOPPED)) {
                ret = true;
            }

            output += width;
        } else {
            input += width;
        }
    }

    return ret;
}

static void update_status(uint16_t index, uint8_t previous) {
    struct probe *const p = link.probe;
    const uint16_t *running;

    /* Observe top-level HAL completion, never internal funclet activity. An
     * unlit RUNNING bit also covers unknown execution, not just a proven halt. */

    switch (index) {
    case ID_StopJtag:
    case ID_DisableDebugArm:
    case ID_BlowFuseXv2:
    case ID_BlowFuseFram:
        p->ti_status = 0;
        break;
    case ID_RestoreContext_ReleaseJtag:
    case ID_RestoreContext_ReleaseJtagX:
    case ID_RestoreContext_ReleaseJtagXv2:
    case ID_RunArm:
        /* releaseJtag can close the physical link while the logical TI debug
         * session and the explicitly released user program remain active. */

        if ((previous & PROBE_STATUS_CONNECTED) || (p->owner == PROBE_OWNER_TI)) {
            p->ti_status = PROBE_STATUS_CONNECTED | PROBE_STATUS_RUNNING;
        }

        break;
    case ID_StartJtag:
    case ID_StartJtagActivationCode:
    case ID_MagicPattern:
    case ID_UnlockDeviceXv2:
    case ID_GetInterfaceMode:
    case ID_GetInterfaceModeArm:
    case ID_EnableDebugArm:
    case ID_SyncJtag_AssertPor_SaveContext:
    case ID_SyncJtag_AssertPor_SaveContextX:
    case ID_SyncJtag_AssertPor_SaveContextXv2:
    case ID_SyncJtag_Conditional_SaveContext:
    case ID_SyncJtag_Conditional_SaveContextX:
    case ID_SyncJtag_Conditional_SaveContextXv2:
    case ID_SingleStep:
    case ID_SingleStepX:
    case ID_SingleStepXv2:
    case ID_SingleStepJStateXv2:
    case ID_ResetXv2:
    case ID_Reset5438Xv2:
    case ID_Reset430I:
    case ID_ResetL092:
    case ID_HaltArm:
    case ID_ResetArm:
    case ID_SingleStepArm:
        p->ti_status = p->owner == PROBE_OWNER_TI ? PROBE_STATUS_CONNECTED : 0;
        break;
    case ID_WaitForEem:
    case ID_WaitForDebugHaltArm:
    case ID_PollJStateReg:
    case ID_PollJStateReg20:
    case ID_PollJStateRegFR57xx:
        running = getTargetRunningVar();

        if (running && !*running) {
            p->ti_status &= ~PROBE_STATUS_RUNNING;
        }

        break;
    case ID_EemDataExchange:
    case ID_EemDataExchangeX:
    case ID_EemDataExchangeXv2:

        if (eem_stopped(index)) {
            p->ti_status &= ~PROBE_STATUS_RUNNING;
        }

        break;
    case ID_ExecuteFunclet:
    case ID_ExecuteFuncletJtag:
    case ID_ExecuteFuncletX:
    case ID_ExecuteFuncletXv2:
    case ID_GetDcoFrequency:
    case ID_GetDcoFrequencyJtag:
    case ID_GetDcoFrequencyX:
    case ID_GetFllFrequency:
    case ID_GetFllFrequencyJtag:
    case ID_GetFllFrequencyX:
    case ID_Psa:
    case ID_PsaX:
    case ID_PsaXv2:
    case ID_LeaSyncConditional:
    case ID_UssSyncConditional:
    case ID_UnlockC092:
    case ID_UnlockDap:
    case ID_SendJtagMailboxXv2:
    case ID_BitSequence:
    case ID_HilCommand:
    case ID_MemApTransactionArm:
    case ID_MemApTransactionArmSwd:
    case ID_ResetStaticGlobalVars:
    case ID_PollJStateReg430I:
        p->ti_status &= ~PROBE_STATUS_RUNNING;
        break;
    default:
        break;
    }

    if (p->mode == PROBE_BSL) {
        p->ti_status = 0;
    }
}

struct ti_hal_result ti_hal_execute(uint16_t index, uint16_t flags, const uint8_t *input, size_t size, uint8_t *output, size_t capacity) {
    struct ti_hal_result ret = {TI_HAL_UNSUPPORTED, 0, RESPTYP_EXCEPTION};
    uint32_t now = 0;
    uint8_t previous = 0;
    volatile bool invoked = false;

    if (link.probe && ti_hal_supported(index)) {
        if (link.probe->owner == PROBE_OWNER_DAP) {
            ret.status = TI_HAL_BUSY;
        } else {
            previous = link.probe->ti_status;
            fault = 0;
            operations = 0;

            if (platform.now_us) {
                now = platform.now_us(platform.ctx);
            }

            started = now;
            ti_stream_begin(input, size, output, capacity);
            executing = true;
            arm_begin(link.probe);

            if (setjmp(escape) == 0) {
                ti_hal_checkpoint();
                require((!size || input) && (!capacity || output));
                preflight(index, flags, input, size, capacity);
                invoked = true;
                fault = hal_functions_[index].function(flags);
            }

            executing = false;

            if (fault < 0) {
                if (invoked) {
                    link.probe->ti_status &= ~PROBE_STATUS_RUNNING;
                }

                ti_arm_reset();
                write_transfer.active = false;
                /* A malformed request rejected in preflight has made no target I/O.
                 * Hardware failures, including TI synchronization and funclet errors,
                 * release the link and require a new target entry. */

                if ((fault == TI_HAL_IO_ERROR) || (fault == TI_HAL_CANCELLED) || (fault == TI_HAL_TIMEOUT) || (fault == (int16_t)HALERR_SYNC_JTAG_CONDITIONAL_JTAG_TIMEOUT) || (fault == (int16_t)HALERR_EXECUTE_FUNCLET_EXECUTION_TIMEOUT) || (fault == (int16_t)HALERR_EXECUTE_FUNCLET_FINISH_TIMEOUT) || (fault == (int16_t)HALERR_EXECUTE_FUNCLET_EXECUTION_ERROR) || (fault == (int16_t)HALERR_JTAG_MAILBOX_IN_TIMOUT)) {
                    ti_hal_reset();
                }

                ret = (struct ti_hal_result){fault, 0, RESPTYP_EXCEPTION};
            } else {
                update_status(index, previous);
                ret = (struct ti_hal_result){fault, ti_stream.output_size, ti_stream.type};
            }
        }
    }

    return ret;
}
