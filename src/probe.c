/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "probe.h"
#include "probe_endian.h"
#include "pico.h"
#include <string.h>

static const enum probe_tap __not_in_flash("tap_next") tap_next[16][2] = {
    {TAP_IDLE, TAP_RESET},
    {TAP_IDLE, TAP_SELECT_DR},
    {TAP_CAPTURE_DR, TAP_SELECT_IR},
    {TAP_SHIFT_DR, TAP_EXIT1_DR},
    {TAP_SHIFT_DR, TAP_EXIT1_DR},
    {TAP_PAUSE_DR, TAP_UPDATE_DR},
    {TAP_PAUSE_DR, TAP_EXIT2_DR},
    {TAP_SHIFT_DR, TAP_UPDATE_DR},
    {TAP_IDLE, TAP_SELECT_DR},
    {TAP_CAPTURE_IR, TAP_RESET},
    {TAP_SHIFT_IR, TAP_EXIT1_IR},
    {TAP_SHIFT_IR, TAP_EXIT1_IR},
    {TAP_PAUSE_IR, TAP_UPDATE_IR},
    {TAP_PAUSE_IR, TAP_EXIT2_IR},
    {TAP_SHIFT_IR, TAP_UPDATE_IR},
    {TAP_IDLE, TAP_SELECT_DR}
};

void probe_init(struct probe *p, const struct probe_io *io) {
    memset(p, 0, sizeof(*p));
    p->io = *io;
    p->tap = TAP_RESET;
    arm_init(p);
}

void probe_disconnect(struct probe *p) {
    if (p->io.swo) {
        p->io.swo->reset();
    }

    p->swo_transport = 0;

    if (p->io.release) {
        p->io.release(p->io.ctx);
    }

    p->uart_generation++;
    p->mode = PROBE_IDLE;
    p->tap = TAP_RESET;
    p->tclk = false;
    p->owner = PROBE_OWNER_NONE;
    p->host_status = 0;
    p->ti_status = 0;
    p->arm.port = ARM_PORT_OFF;
}

bool __no_inline_not_in_flash_func(probe_uart_tx_allowed)(bool bsl, bool received, uint32_t now, uint32_t last_rx) {
    const bool ret = !bsl || !received || ((uint32_t)(now - last_rx) >= 1200u);

    return ret;
}

static bool __no_inline_not_in_flash_func(cycle)(struct probe *p, bool tms, bool tdi, bool *tdo) {
    bool ret, late_tms;
    uint32_t word;

    /* In Run-Test/Idle, the TMS low phase must restore the old TCLK level
     * before entering the TDI slot. This implements TMSLDH when needed. */
    late_tms = tms;

    if ((p->tap == TAP_IDLE) && !tms) {
        late_tms = p->tclk;
    }

    word = (uint32_t)tms | ((uint32_t)late_tms << 1) | ((uint32_t)tdi << 2);

    if ((p->mode == PROBE_JTAG) || (p->mode == PROBE_ARM_JTAG)) {
        ret = p->io.jtag_cycle && p->io.jtag_cycle(p->io.ctx, word, tdo);
    } else {
        ret = p->io.cycle(p->io.ctx, word, tdo);
    }

    if (ret) {
        p->tap = tap_next[p->tap][tms];

        if (p->tap == TAP_IDLE) {
            p->tclk = tdi;
        }
    }

    return ret;
}

bool __no_inline_not_in_flash_func(probe_debug_clock)(struct probe *p, bool tms, bool tdi, bool *tdo) {
    const bool ret = ((p->mode == PROBE_SBW) || (p->mode == PROBE_JTAG) || (p->mode == PROBE_ARM_JTAG)) && cycle(p, tms, tdi, tdo);

    return ret;
}

bool probe_debug_reset(struct probe *p) {
    bool ret = true, tdo;
    unsigned i;

    for (i = 0; i < 6; i++) {
        if (!probe_debug_clock(p, true, true, &tdo)) {
            ret = false;
            break;
        }
    }

    if (ret) {
        ret = probe_debug_clock(p, false, true, &tdo);
    }

    return ret;
}

bool probe_debug_enter(struct probe *p, uint16_t protocol, bool reset_low) {
    bool ret = false;

    if ((protocol <= 2) && (p->mode != PROBE_BSL) && ((protocol != 1) || p->io.cycle)) {
        if (p->io.debug_enter) {
            ret = p->io.debug_enter(p->io.ctx, protocol, reset_low);
        } else {
            ret = (protocol == 1) && !reset_low && p->io.sbw_enter && p->io.sbw_enter(p->io.ctx);
        }

        if (ret) {
            if (protocol == 1) {
                p->mode = PROBE_SBW;
            } else {
                p->mode = PROBE_JTAG;
            }

            p->tap = TAP_RESET;
            p->tclk = true;
        }
    }

    return ret;
}

bool probe_debug_tclk(struct probe *p, bool high) {
    bool ret = false, tdo;

    if (p->tap == TAP_IDLE) {
        if (p->mode == PROBE_JTAG) {
            if (p->io.jtag_tclk && p->io.jtag_tclk(p->io.ctx, high)) {
                p->tclk = high;
                ret = true;
            }
        } else {
            ret = (p->mode == PROBE_SBW) && cycle(p, false, high, &tdo);
        }
    }

    return ret;
}

/* Encoding and the physical batch execute in SRAM. The legacy callback remains
 * useful for single-cycle platforms and portable target simulation. */
bool __no_inline_not_in_flash_func(probe_debug_batch)(struct probe *p, const uint8_t *data, unsigned count, uint8_t *out) {
    bool ret = false, tclk, tms, tdi, late, tdo;
    bool (*batch)(void *, const uint8_t *, unsigned, uint8_t *);
    uint8_t encoded[64];
    enum probe_tap tap;
    unsigned i;

    if (data && out && count && (count <= sizeof(encoded)) && ((p->mode == PROBE_SBW) || (p->mode == PROBE_JTAG) || (p->mode == PROBE_ARM_JTAG))) {
        ret = true;

        for (i = 0; i < count; i++) {
            if (data[i] & ~3u) {
                ret = false;
                break;
            }
        }
    }

    if (ret) {
        for (i = 0; i < (count + 7u) / 8u; i++) {
            out[i] = 0;
        }

        if (p->mode == PROBE_SBW) {
            batch = p->io.sbw_batch;
        } else {
            batch = p->io.jtag_batch;
        }

        if (batch) {
            tap = p->tap;
            tclk = p->tclk;

            for (i = 0; i < count; i++) {
                tms = data[i] & 1u;
                tdi = data[i] & 2u;
                late = tms;

                if ((tap == TAP_IDLE) && !tms) {
                    late = tclk;
                }

                encoded[i] = (uint8_t)(tms | ((unsigned)late << 1) | ((unsigned)tdi << 2));
                tap = tap_next[tap][tms];

                if (tap == TAP_IDLE) {
                    tclk = tdi;
                }
            }

            ret = batch(p->io.ctx, encoded, count, out);

            if (ret) {
                p->tap = tap;
                p->tclk = tclk;
            }
        } else {
            for (i = 0; i < count; i++) {
                if (!cycle(p, data[i] & 1u, data[i] & 2u, &tdo)) {
                    ret = false;
                    break;
                }

                out[i / 8] |= (uint8_t)((unsigned)tdo << (i % 8));
            }
        }
    }

    return ret;
}

static size_t dap_info(const struct probe *p, const uint8_t *data, size_t n, uint8_t *out) {
    size_t ret = 2;
    const char *str = NULL;

    if (n >= 1) {
        switch (data[0]) {
        case DAP_ID_VENDOR:
        case DAP_ID_PRODUCT:
            out[1] = 0;
            break;
        case DAP_ID_SER_NUM:
            str = p->serial;
            break;
        case DAP_ID_DAP_FW_VER:
            str = PROBE_DAP_PROTOCOL_VERSION;
            break;
        case DAP_ID_PRODUCT_FW_VER:
            str = PROBE_FIRMWARE_VERSION;
            break;
        case DAP_ID_CAPABILITIES:
            out[1] = 1;
            out[2] = 0;

            if (p->io.arm_enter) {
                out[2] = PROBE_DAP_CAPABILITIES;
            }

            if (p->io.arm_enter && p->io.now_us) {
                out[2] |= PROBE_DAP_TIMESTAMP_CAPABILITY;
            }

            if (p->io.swo) {
                out[2] |= PROBE_DAP_SWO_UART_CAPABILITY;
            }

            ret = 3;
            break;
        case DAP_ID_SWO_BUFFER_SIZE:

            if (p->io.swo) {
                out[1] = 4;
                write_le32(out + 2, SWO_BUFFER_SIZE);
                ret = 6;
            }

            break;
        case DAP_ID_TIMESTAMP_CLOCK:

            if (p->io.now_us) {
                out[1] = 4;
                write_le32(out + 2, PROBE_TIMESTAMP_CLOCK);
                ret = 6;
            }

            break;
        case DAP_ID_PACKET_COUNT:
            out[1] = 1;
            out[2] = PROBE_MAX_OUTSTANDING;
            ret = 3;
            break;
        case DAP_ID_PACKET_SIZE:
            out[1] = 2;
            write_le16(out + 2, PROBE_PACKET_SIZE);
            ret = 4;
            break;
        default:
            break;
        }

        if (str) {
            out[1] = (uint8_t)(strlen(str) + 1);
            memcpy(out + 2, str, out[1]);
            ret = (size_t)out[1] + 2;
        }
    }

    return ret;
}

static size_t dap_host_status(struct probe *p, const uint8_t *data, size_t n, uint8_t *out) {
    const size_t ret = 2;
    uint8_t mask;

    if ((n >= 2) && ((data[0] == DAP_DEBUGGER_CONNECTED) || (data[0] == DAP_TARGET_RUNNING)) && (data[1] <= 1)) {
        /* NULL validates an atomic command group without applying it. */

        if (p) {
            mask = data[0] == DAP_DEBUGGER_CONNECTED ? PROBE_STATUS_CONNECTED : PROBE_STATUS_RUNNING;
            p->host_status = (p->host_status & ~mask) | (data[1] ? mask : 0);
        }

        out[1] = DAP_OK;
    } else {
        out[1] = DAP_ERROR;
    }

    return ret;
}

static size_t dap_disconnect(struct probe *p, uint8_t *out) {
    const size_t ret = 2;

    if (p->owner == PROBE_OWNER_TI) {
        out[1] = DAP_ERROR;
    } else {
        probe_disconnect(p);
        out[1] = DAP_OK;
    }

    return ret;
}

static size_t dap_execute(struct probe *p, const uint8_t *req, size_t size, uint8_t *out) {
    /* No nested containers or vendor commands. Maximal replies must fit
     * before the first command is executed, including Info strings. */
    uint8_t lengths[PROBE_PACKET_SIZE], temporary[PROBE_PACKET_SIZE];
    size_t pos = 2, capacity = 2, ret = 2, used, response;
    unsigned i;
    bool valid;

    out[0] = ID_DAP_ExecuteCommands;
    out[1] = 0;

    if ((size >= 2) && (req[1] <= PROBE_PACKET_SIZE - 2)) {
        valid = true;

        for (i = 0; i < req[1]; i++) {
            if (pos >= size) {
                valid = false;
                break;
            }

            used = 0;
            response = 0;

            switch (req[pos]) {
            case ID_DAP_Info:

                if (size - pos < 2) {
                    valid = false;
                } else {
                    used = 2;
                    response = dap_info(p, req + pos + 1, 1, temporary);
                }

                break;
            case ID_DAP_HostStatus:
                response = dap_host_status(NULL, req + pos + 1, size - pos - 1, temporary);

                if (temporary[1] != DAP_OK) {
                    valid = false;
                } else {
                    used = 3;
                }

                break;
            case ID_DAP_Disconnect:
                used = 1;
                response = 2;
                break;
            default:
                valid = cmsis_dap_measure(req + pos, size - pos, &used, &response);
                break;
            }

            if (!valid) {
                break;
            }

            pos += used;
            capacity += response;

            if (capacity > PROBE_PACKET_SIZE) {
                valid = false;
                break;
            }

            lengths[i] = (uint8_t)used;
        }

        if (valid) {
            pos = 2;

            for (i = 0; i < req[1]; i++) {
                if (p->io.cancelled && p->io.cancelled(p->io.ctx)) {
                    break;
                }

                used = probe_process(p, req + pos, lengths[i], temporary);
                memcpy(out + ret, temporary, used);
                pos += lengths[i];
                ret += used;
                out[1]++;
            }
        }
    }

    return ret;
}

bool probe_packet_may_change_uart(const uint8_t *req, size_t size) {
    bool ret = false, valid;
    size_t pos, used, response;
    unsigned i;

    if (req && size && (size <= PROBE_PACKET_SIZE)) {
        if (req[0] == ID_DAP_Disconnect) {
            ret = true;
        } else if (((req[0] == ID_DAP_ExecuteCommands) || (req[0] == ID_DAP_QueueCommands)) && (size >= 2)) {
            pos = 2;

            for (i = 0; i < req[1]; i++) {
                if (pos >= size) {
                    break;
                }

                valid = true;

                switch (req[pos]) {
                case ID_DAP_Disconnect:
                    ret = true;
                    break;
                case ID_DAP_Info:
                    used = 2;
                    break;
                case ID_DAP_HostStatus:
                    used = 3;
                    break;
                default:
                    valid = cmsis_dap_measure(req + pos, size - pos, &used, &response);
                    break;
                }

                if (ret || !valid) {
                    break;
                }

                if (used > size - pos) {
                    break;
                }

                pos += used;
            }
        }
    }

    return ret;
}

size_t probe_process(struct probe *p, const uint8_t *req, size_t size, uint8_t out[PROBE_PACKET_SIZE]) {
    size_t ret = 1;

    memset(out, 0, PROBE_PACKET_SIZE);

    if (!req || !size || (size > PROBE_PACKET_SIZE)) {
        out[0] = ID_DAP_Invalid;
    } else {
        out[0] = req[0];

        switch (req[0]) {
        case ID_DAP_ExecuteCommands:
            ret = dap_execute(p, req, size, out);
            break;
        case ID_DAP_Info:
            ret = dap_info(p, req + 1, size - 1, out);
            break;
        case ID_DAP_HostStatus:
            ret = dap_host_status(p, req + 1, size - 1, out);
            break;
        case ID_DAP_Connect:
            ret = cmsis_dap_process(p, req, size, out);
            break;
        case ID_DAP_Disconnect:
            ret = dap_disconnect(p, out);
            break;
        case ID_DAP_TransferConfigure:
        case ID_DAP_Transfer:
        case ID_DAP_TransferBlock:
        case ID_DAP_TransferAbort:
        case ID_DAP_WriteABORT:
        case ID_DAP_Delay:
        case ID_DAP_ResetTarget:
        case ID_DAP_SWJ_Pins:
        case ID_DAP_SWJ_Clock:
        case ID_DAP_SWJ_Sequence:
        case ID_DAP_SWD_Configure:
        case ID_DAP_JTAG_Sequence:
        case ID_DAP_JTAG_Configure:
        case ID_DAP_JTAG_IDCODE:
        case ID_DAP_SWD_Sequence:
        case ID_DAP_SWO_Transport:
        case ID_DAP_SWO_Mode:
        case ID_DAP_SWO_Baudrate:
        case ID_DAP_SWO_Control:
        case ID_DAP_SWO_Status:
        case ID_DAP_SWO_Data:
        case ID_DAP_SWO_ExtendedStatus:
            ret = cmsis_dap_process(p, req, size, out);
            break;
        default:
            out[0] = ID_DAP_Invalid;
            break;
        }
    }

    return ret;
}
