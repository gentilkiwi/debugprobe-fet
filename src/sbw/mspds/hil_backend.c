/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "hal_runtime.h"
#include "edt.h"
#include "arch.h"
#include "HalGlobalVars.h"
#include "error_def.h"
#include <string.h>

static enum msp430_psa_mode psa_mode;

enum ti_pin {
    TI_PIN_TMS = 0x0001,
    TI_PIN_TDI = 0x0002,
    TI_PIN_TCK = 0x0008,
    TI_PIN_RESET = 0x0040,
    TI_PIN_TEST = 0x0100,
    TI_PIN_OUTPUTS = TI_PIN_TMS | TI_PIN_TDI | TI_PIN_TCK | TI_PIN_RESET | TI_PIN_TEST
};

static void checked(bool result) {
    if (!result) {
        ti_hal_fail(TI_HAL_IO_ERROR);
    }
}

static struct probe *owned(void) {
    struct probe *ret;

    ti_hal_checkpoint();
    ret = ti_hal_link()->probe;

    if (ret->owner != PROBE_OWNER_TI) {
        ti_hal_fail(TI_HAL_BUSY);
    }

    return ret;
}

static int16_t initialize(void) {
    int16_t ret;

    ret = 0;
    return ret;
}

static int16_t external_supply(void) {
    int16_t ret;

    ret = 0;
    return ret;
} /* Fixed external rail: no regulation operation. */
static int16_t unsupported_flags(uint16_t value) {
    (void)value;
    ti_hal_fail(TI_HAL_UNSUPPORTED);
}

static uint16_t unsupported_word(void) {
    ti_hal_fail(TI_HAL_UNSUPPORTED);
}

static int16_t set_vcc(uint16_t value) {
    int16_t ret;

    if (value && (value != TI_HAL_EXTERNAL_MV)) {
        ti_hal_fail(TI_HAL_UNSUPPORTED);
    }

    ret = 0;
    return ret;
}

static int16_t get_vcc(double *internal, double *external) {
    int16_t ret;

    *internal = 0;
    *external = TI_HAL_EXTERNAL_MV;
    ret = 0;
    return ret;
}

static void unsupported_u16(uint16_t value) {
    (void)value;
    ti_hal_fail(TI_HAL_UNSUPPORTED);
}

static void switch_supply(uint16_t enabled) {
    /* External-supply-only board. Disconnect is already satisfied. */

    if (enabled) {
        ti_hal_fail((int16_t)API_CALL_NOT_SUPPORTED);
    }
}

static void unsupported_void(void) {
    ti_hal_fail(TI_HAL_UNSUPPORTED);
}

static int16_t set_protocol(uint16_t protocol) {
    struct msp430_link *link;

    int16_t ret;

    if ((protocol > MSP430_SBW_JTAG) && (protocol != MSP430_SBW_FET) && (protocol != JTAG_432) && (protocol != SWD_432)) {
        ti_hal_fail(TI_HAL_BAD_INPUT);
    }

    link = ti_hal_link();

    if (link->probe->owner == PROBE_OWNER_DAP) {
        ti_hal_fail(TI_HAL_BUSY);
    }

    if (!PROBE_HAS_JTAG && ((protocol == MSP430_JTAG) || (protocol == MSP430_SBW_JTAG) || (protocol == JTAG_432))) {
        /* Reject before changing ownership or the active link, as on eZ-FET.
         * Some TI macros ignore SetProtocol's return value. */
        ti_hal_fail((int16_t)HALERR_START_JTAG_PROTOCOL_UNKNOWN);
    }

    if ((protocol != link->protocol) && (link->probe->owner == PROBE_OWNER_TI)) {
        probe_disconnect(link->probe);
    }

    link->protocol = protocol;
    ret = 0;
    return ret;
}

static int16_t open_link(unsigned char reset) {
    struct msp430_link *link;
    struct probe *p;
    uint8_t sample;
    unsigned port = ARM_PORT_JTAG;
    int16_t ret = 0;

    ti_hal_checkpoint();
    link = ti_hal_link();

    if ((link->protocol == JTAG_432) || (link->protocol == SWD_432)) {
        p = link->probe;

        if (p->owner == PROBE_OWNER_DAP) {
            ti_hal_fail(TI_HAL_BUSY);
        }

        p->owner = PROBE_OWNER_TI;
        p->arm.device_count = 1;
        p->arm.device_index = 0;
        p->arm.ir_length[0] = 4;
        p->arm.turnaround = 1;
        p->arm.data_phase = false;

        if (link->protocol == SWD_432) {
            port = ARM_PORT_SWD;
        }

        checked(arm_connect(p, port));

        if (reset == RSTLOW) {
            checked(p->io.arm_pins && p->io.arm_pins(p->io.ctx, ARM_PIN_NRESET, 0, &sample));
        }
    } else {
        checked(msp430_link_open(ti_hal_link(), reset == RSTLOW));
    }

    return ret;
}

static int16_t close_link(void) {
    int16_t ret;

    struct probe *const p = ti_hal_link()->probe;

    if (p->owner == PROBE_OWNER_DAP) {
        ti_hal_fail(TI_HAL_BUSY);
    }

    if (p->owner == PROBE_OWNER_TI) {
        probe_disconnect(p);
    }

    ret = 0;
    return ret;
}

static void entry(unsigned char reset) {
    open_link(reset);
}

static void delay_us(uint16_t us) {
    ti_hal_delay(us);
}

static void delay_ms(uint16_t ms) {
    ti_hal_delay((uint32_t)ms * 1000u);
}

static void set_psa(uint16_t mode) {
    if (mode > MSP430_PSA_XV2) {
        ti_hal_fail(TI_HAL_BAD_INPUT);
    }

    psa_mode = (enum msp430_psa_mode)mode;
}

static void set_pc_clock(uint16_t value) {
    /* Preserve the TI method slot; this backend has no PC-capture clock option. */
    (void)value;
}

static uint8_t arm_pin_mask(uint16_t pins) {
    uint8_t ret = 0;

    if (pins & TI_PIN_TMS) {
        ret |= ARM_PIN_DATA;
    }

    if (pins & TI_PIN_TDI) {
        ret |= ARM_PIN_TDI;
    }

    if (pins & TI_PIN_TCK) {
        ret |= ARM_PIN_CLOCK;
    }

    if (pins & TI_PIN_RESET) {
        ret |= ARM_PIN_NRESET;
    }

    if (pins & TI_PIN_TEST) {
        ret |= ARM_PIN_NTRST;
    }

    return ret;
}

static void pins(uint16_t mask, uint16_t values) {
    uint8_t sample;
    uint16_t protocol;

    struct probe *const p = ti_hal_link()->probe;

    if (p->owner == PROBE_OWNER_DAP) {
        ti_hal_fail(TI_HAL_BUSY);
    }

    p->owner = PROBE_OWNER_TI;

    if (p->arm.port) {
        if (mask & ~TI_PIN_OUTPUTS) {
            ti_hal_fail(TI_HAL_BAD_INPUT);
        }

        checked(p->io.arm_pins && p->io.arm_pins(p->io.ctx, arm_pin_mask(mask), arm_pin_mask(values), &sample));
    } else {
        if (!p->io.debug_pins) {
            ti_hal_fail(TI_HAL_UNSUPPORTED);
        }

        protocol = ti_hal_link()->protocol;

        if (protocol == MSP430_SBW_FET) {
            protocol = MSP430_SBW;
        }

        checked(p->io.debug_pins(p->io.ctx, protocol, mask, values));
    }
}

static void set_reset(unsigned char high) {
    uint8_t sample;
    uint16_t value = 0;

    struct probe *const p = ti_hal_link()->probe;

    if (p->arm.port) {
        owned();

        if (high) {
            value = ARM_PIN_NRESET;
        }

        checked(p->io.arm_pins && p->io.arm_pins(p->io.ctx, ARM_PIN_NRESET, value, &sample));
    } else {
        if (high) {
            value = TI_PIN_RESET;
        }

        pins(TI_PIN_RESET, value);
    }
}

static void set_test(unsigned char high) {
    uint16_t value = 0;

    if (high) {
        value = TI_PIN_TEST;
    }

    pins(TI_PIN_TEST, value);
}

static void set_tms(unsigned char high) {
    uint16_t value = 0;

    if (high) {
        value = TI_PIN_TMS;
    }

    pins(TI_PIN_TMS, value);
}

static void set_tdi(unsigned char high) {
    uint16_t value = 0;

    if (high) {
        value = TI_PIN_TDI;
    }

    pins(TI_PIN_TDI, value);
}

static void set_tck(unsigned char high) {
    uint16_t value = 0;

    if (high) {
        value = TI_PIN_TCK;
    }

    pins(TI_PIN_TCK, value);
}

static void no_delay_timer(void) {
    /* RP2040 monotonic timer is always running. */
}

static int16_t tap_reset(void) {
    int16_t ret;

    struct probe *const p = owned();

    if (p->arm.port) {
        checked(arm_line_reset(p));
    } else {
        checked(probe_debug_reset(p));
    }

    ret = 0;
    return ret;
}

static int16_t fuse_check(void) {
    unsigned i;
    bool ignored;
    int16_t ret = 0;

    struct probe *const p = owned();

    if ((ti_hal_link()->protocol != MSP430_SBW) && (ti_hal_link()->protocol != MSP430_SBW_FET)) {
        /* Four-wire fuse check toggles TMS without a TCK edge. */
        set_tms(1);
        set_tms(0);
        ti_hal_delay(15);
        set_tms(1);
        set_tms(0);
        ti_hal_delay(15);
        set_tms(1);
        ret = tap_reset();
    } else {
        for (i = 0; i < 3; i++) {
            checked(probe_debug_clock(p, false, true, &ignored));
            checked(probe_debug_clock(p, true, true, &ignored));
            ti_hal_delay(1000);
        }

        checked(probe_debug_clock(p, true, true, &ignored));
        checked(probe_debug_clock(p, false, true, &ignored));
    }

    return ret;
}

static uint64_t shift(bool ir, unsigned bits, uint64_t value) {
    struct probe *const p = owned();
    uint64_t ret = 0;

    if (p->arm.port) {
        checked(arm_jtag_scan(p, ir, bits, &value));
        ret = value;
    } else {
        checked(msp430_link_shift(ti_hal_link(), ir, bits, value, &ret));
    }

    return ret;
}

static unsigned char ir8(unsigned char value) {
    unsigned char ret;

    ret = (unsigned char)shift(true, 8, value);
    return ret;
}

static unsigned char ir4(unsigned char value) {
    unsigned char ret;

    ret = (unsigned char)shift(true, 4, value);
    return ret;
}

static unsigned char dr8(unsigned char value) {
    unsigned char ret;

    ret = (unsigned char)shift(false, 8, value);
    return ret;
}

static uint16_t dr16(uint16_t value) {
    uint16_t ret;

    ret = (uint16_t)shift(false, 16, value);
    return ret;
}

static uint32_t dr20(uint32_t value) {
    uint32_t ret;

    ret = (uint32_t)shift(false, 20, value);
    return ret;
}

static uint32_t dr32(uint32_t value) {
    uint32_t ret;

    ret = (uint32_t)shift(false, 32, value);
    return ret;
}

static uint64_t dr64(uint64_t value) {
    uint64_t ret;

    ret = shift(false, 64, value);
    return ret;
}

static uint64_t dr35(uint64_t *value) {
    uint64_t ret;

    ret = shift(false, 35, *value);
    return ret;
}

static uint64_t dr_bits(uint64_t *value, uint16_t count) {
    uint64_t ret;

    if (!count || (count > 64)) {
        ti_hal_fail(TI_HAL_BAD_INPUT);
    }

    ret = shift(false, count, *value);
    return ret;
}

static uint64_t dr_state(uint64_t value, uint16_t count, uint16_t generation) {
    uint16_t i;
    uint64_t ret = 0;

    (void)generation;

    for (i = 0; i < count; i++) {
        ret = dr64(value);

        if (((ret >> 56) & 0xc7u) == 3u) {
            break;
        }
    }

    return ret;
}

static void tclk(unsigned char high) {
    checked(probe_debug_tclk(owned(), high != 0));
}

static void psa(uint32_t count) {
    uint32_t i;

    for (i = 0; i < count; i++) {
        owned();
        checked(msp430_link_psa_step(ti_hal_link(), psa_mode));
    }
}

static int16_t blow_fuse(unsigned char value) {
    (void)value;
    /* Same explicit unsupported-FET status as TI probes without VPP hardware. */
    ti_hal_fail((int16_t)API_CALL_NOT_SUPPORTED);
}

static unsigned char previous_ir(void) {
    unsigned char ret;

    ret = ti_hal_link()->previous_ir;
    return ret;
}

static int16_t arm_dp(unsigned char address, uint32_t *data, uint16_t rnw) {
    int16_t ret;
    unsigned request = address & 12u;

    struct probe *const p = owned();

    if (rnw) {
        request |= ARM_READ;
    }

    checked(arm_transfer(p, request, data) == ARM_ACK_OK);
    ret = ACK;

    if (p->arm.port == ARM_PORT_SWD) {
        ret = SWD_ACK;
    }

    return ret;
}

static int16_t arm_ap(uint32_t address, uint32_t *data, uint16_t rnw) {
    int16_t ret;

    struct probe *const p = owned();
    checked(ti_arm_finish(p, arm_ap_access(p, address, rnw != 0, data)));
    ret = ACK;

    if (p->arm.port == ARM_PORT_SWD) {
        ret = SWD_ACK;
    }

    return ret;
}

static int16_t arm_memory(uint16_t ap, uint32_t address, uint32_t *data, uint16_t rnw) {
    bool ok;

    int16_t ret;

    struct probe *const p = owned();
    uint32_t csw = 0;

    if (ap > 255) {
        ti_hal_fail(TI_HAL_BAD_INPUT);
    }

    ok = arm_ap_access(p, (uint32_t)ap << 24, true, &csw) && arm_mem_access(p, (uint8_t)ap, csw, address, 2, rnw != 0, data);
    checked(ti_arm_finish(p, ok));
    ret = ACK;

    if (p->arm.port == ARM_PORT_SWD) {
        ret = SWD_ACK;
    }

    return ret;
}

static unsigned char arm_swd(unsigned char reg, uint32_t *data, unsigned char rnw) {
    unsigned char ret;
    unsigned request = reg & 13u;

    if (rnw) {
        request |= ARM_READ;
    }

    ret = arm_swd_raw(owned(), request, data);
    return ret;
}

static uint32_t arm_get_id(void) {
    uint32_t ret;

    struct probe *const p = owned();
    uint32_t id = 0;
    ret = 0xfffffffeu;

    if (arm_idcode(p, &id) && id && (id != UINT32_MAX)) {
        ret = id;
    }

    return ret;
}

static void set_speed(uint16_t jtag, uint16_t sbw) {
    struct probe_speed actual;

    struct probe *const p = ti_hal_link()->probe;
    uint32_t sbw_hz, jtag_hz;

    switch (sbw) {
    case SBW100KHz:
        sbw_hz = 100000;
        break;
    case SBW200KHz:
        sbw_hz = 200000;
        break;
    case SBW400KHz:
        sbw_hz = 400000;
        break;
    case SBW600KHz:
        sbw_hz = 600000;
        break;
    case SBW1200KHz:
        sbw_hz = 1200000;
        break;
    default:
        ti_hal_fail(TI_HAL_BAD_INPUT);
    }

    switch (jtag) {
    case JTAG250KHz:
        jtag_hz = 250000;
        break;
    case JTAG500KHz:
        jtag_hz = 500000;
        break;
    case JTAG750KHz:
        jtag_hz = 750000;
        break;
    case JTAG1MHz:
        jtag_hz = 1000000;
        break;
    case JTAG2MHz:
        jtag_hz = 2000000;
        break;
    case JTAG4MHz:
        jtag_hz = 4000000;
        break;
    case JTAG8MHz:
        jtag_hz = 8000000;
        break;
    case JTAG15MHz:
        jtag_hz = 15000000;
        break;
    default:
        ti_hal_fail(TI_HAL_BAD_INPUT);
    }

    /* TI always supplies both selectors, including on probes without JTAG. */

    if (!p->io.sbw_speed || (PROBE_HAS_JTAG && !p->io.jtag_speed)) {
        ti_hal_fail(TI_HAL_UNSUPPORTED);
    }

    checked(p->io.sbw_speed(p->io.ctx, sbw_hz, &actual));

    if (PROBE_HAS_JTAG) {
        checked(p->io.jtag_speed(p->io.ctx, jtag_hz));
    }

    if (p->io.arm_speed) {
        checked(arm_clock(p, jtag_hz));
    }
}

static void bsl_enter(uint16_t bypass) {
    struct probe *p;

    (void)bypass;
    p = ti_hal_link()->probe;

    if (p->owner == PROBE_OWNER_DAP) {
        ti_hal_fail(TI_HAL_BUSY);
    }

    if (!p->io.bsl_enter) {
        ti_hal_fail(TI_HAL_UNSUPPORTED);
    }

    if (p->owner == PROBE_OWNER_TI) {
        probe_disconnect(p);
    }

    checked(p->io.bsl_enter(p->io.ctx));
    p->mode = PROBE_BSL;
    p->owner = PROBE_OWNER_TI;
}

const edt_common_methods_t _edt_Common_Methods = {
    .Init = initialize, .SetVcc = set_vcc, .SwitchVccFET = switch_supply, .GetVcc = get_vcc, .SetProtocol = set_protocol, .SetPsaTCLK = set_psa, .Open = open_link, .Close = close_link, .Delay_1us = delay_us, .Delay_1ms = delay_ms, .EntrySequences = entry, .SetReset = set_reset, .SetTest = set_test, .SetJtagSpeed = set_speed, .ConfigureSetPc = set_pc_clock, .initDelayTimer = no_delay_timer, .BSL_EntrySequence = bsl_enter, .SetTMS = set_tms, .SetTCK = set_tck, .SetTDI = set_tdi, .setFpgaTimeOut = unsupported_u16, .ReadADC12 = unsupported_void, .ConfigFpgaIoMode = unsupported_u16, .BSL_EntrySequence1xx_4xx = unsupported_void, .SetToolID = unsupported_u16, .Loop = unsupported_flags, .regulateVcc = external_supply, .getFpgaVersion = unsupported_word};
const edt_distinct_methods_t _edt_Distinct_Methods = {
    .TapReset = tap_reset, .CheckJtagFuse = fuse_check, .Instr = ir8, .Instr04 = ir4, .SetReg_XBits08 = dr8, .SetReg_XBits16 = dr16, .SetReg_XBits20 = dr20, .SetReg_XBits32 = dr32, .SetReg_XBits35 = dr35, .SetReg_XBits64 = dr64, .SetReg_XBits8_64 = dr_state, .SetReg_XBits = dr_bits, .Tclk = tclk, .StepPsa = psa, .BlowFuse = blow_fuse, .GetPrevInstruction = previous_ir, .write_read_Dp = arm_dp, .write_read_Ap = arm_ap, .write_read_mem_Ap = arm_memory, .SwdTransferData = arm_swd, .GetJtagIdCode = arm_get_id};

void ti_hil_init(void) {
    psa_mode = MSP430_PSA_NORMAL;
}
