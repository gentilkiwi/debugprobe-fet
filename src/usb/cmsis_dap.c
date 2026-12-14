/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "probe_endian.h"
#include "probe.h"
#include <string.h>

static unsigned sequence_bits(uint8_t info) {
    unsigned ret;

    ret = info & SWD_SEQUENCE_CLK;

    if (!ret) {
        ret = 64u;
    }

    return ret;
}

/* One bounded walk validates both standalone and atomic commands before I/O.
 * Return the exact request length and worst-case response; USB padding is not
 * part of the command. TransferAbort is handled out of band by the frontend. */
bool cmsis_dap_measure(const uint8_t *r, size_t n, size_t *consumed, size_t *response) {
    bool ret = false, jtag;
    size_t pos, out;
    uint8_t op, info;
    unsigned i, bytes, bits;

    if (r && n) {
        pos = 1;
        out = 2;
        ret = true;

        switch (r[0]) {
        case ID_DAP_Connect:
            pos = 2;

            if ((n < pos) || (r[1] > ARM_PORT_JTAG)) {
                ret = false;
            }

            break;
        case ID_DAP_TransferConfigure:
        case ID_DAP_WriteABORT:
            pos = 6;
            break;
        case ID_DAP_Transfer: {
            if (n < 3) {
                ret = false;
                break;
            }

            pos = out = 3;

            for (i = 0; i < r[2]; i++) {
                if (pos >= n) {
                    ret = false;
                    break;
                }

                op = r[pos++];

                if (op & 0x40u || ((op & ARM_TIMESTAMP) && (op & (ARM_MATCH_VALUE | ARM_MATCH_MASK))) || ((op & ARM_MATCH_VALUE) && !(op & ARM_READ)) || ((op & ARM_MATCH_MASK) && (op & (ARM_READ | ARM_MATCH_VALUE)))) {
                    ret = false;
                    break;
                }

                if (!(op & ARM_READ) || (op & ARM_MATCH_VALUE)) {
                    pos += 4;
                } else {
                    out += 4;
                }

                if (op & ARM_TIMESTAMP) {
                    out += 4;
                }

                if ((pos > n) || (out > PROBE_PACKET_SIZE)) {
                    ret = false;
                    break;
                }
            }

            break;
        }

        case ID_DAP_TransferBlock:

            if ((n < 5) || r[4] & 0xf0u) {
                ret = false;
                break;
            }

            pos = 5;
            out = 4;

            if (r[4] & ARM_READ) {
                out += 4u * read_le16(r + 2);
            } else {
                pos += 4u * read_le16(r + 2);
            }

            break;
        case ID_DAP_ResetTarget:
            out = 3;
            break;
        case ID_DAP_Delay:
            pos = 3;
            break;
        case ID_DAP_SWJ_Pins:
            pos = 7;

            if ((n < pos) || r[2] & ~0xafu) {
                ret = false;
            }

            break;
        case ID_DAP_SWJ_Clock:
            pos = 5;
            break;
        case ID_DAP_SWO_Transport:
        case ID_DAP_SWO_Mode:
        case ID_DAP_SWO_Control:
            pos = 2;

            if ((n < pos) || ((r[0] == ID_DAP_SWO_Control) && (r[1] > 1u))) {
                ret = false;
            }

            break;
        case ID_DAP_SWO_Baudrate:
            pos = out = 5;
            break;
        case ID_DAP_SWO_Status:
            out = 6;
            break;
        case ID_DAP_SWO_Data:
            pos = 3;
            out = 4;

            if (n >= pos) {
                bytes = read_le16(r + 1);
                out += bytes < PROBE_PACKET_SIZE - 4u ? bytes : PROBE_PACKET_SIZE - 4u;
            }

            break;
        case ID_DAP_SWO_ExtendedStatus:
            pos = 2;
            out = 1;

            if ((n < pos) || (r[1] & ~(DAP_SWO_STATUS | DAP_SWO_COUNT | DAP_SWO_TIMESTAMP))) {
                ret = false;
            } else {
                out += (r[1] & DAP_SWO_STATUS) ? 1u : 0u;
                out += (r[1] & DAP_SWO_COUNT) ? 4u : 0u;
                out += (r[1] & DAP_SWO_TIMESTAMP) ? 8u : 0u;
            }

            break;
        case ID_DAP_SWJ_Sequence:

            if (n < 2) {
                ret = false;
            } else {
                bits = r[1];

                if (!bits) {
                    bits = 256u;
                }

                pos = 2u + (bits + 7u) / 8u;
            }

            break;
        case ID_DAP_SWD_Configure:
            pos = 2;

            if ((n < pos) || r[1] & ~7u) {
                ret = false;
            }

            break;
        case ID_DAP_JTAG_Configure:

            if ((n < 2) || !r[1] || (r[1] > ARM_JTAG_DEVICES) || (n < 2u + r[1])) {
                ret = false;
            } else {
                for (i = 0; i < r[1]; i++) {
                    if (!r[2 + i] || (r[2 + i] > 32)) {
                        ret = false;
                        break;
                    }
                }

                if (ret) {
                    pos = 2u + r[1];
                }
            }

            break;
        case ID_DAP_JTAG_IDCODE:
            pos = 2;
            out = 6;
            break;
        case ID_DAP_JTAG_Sequence:
        case ID_DAP_SWD_Sequence:

            if (n < 2) {
                ret = false;
                break;
            }

            pos = 2;
            jtag = r[0] == ID_DAP_JTAG_Sequence;

            for (i = 0; i < r[1]; i++) {
                if (pos >= n) {
                    ret = false;
                    break;
                }

                info = r[pos++];

                if (!jtag && (info & JTAG_SEQUENCE_TMS)) {
                    ret = false;
                    break;
                }

                bytes = (sequence_bits(info) + 7u) / 8u;

                if (jtag || !(info & SWD_SEQUENCE_DIN)) {
                    pos += bytes;
                }

                if (info & SWD_SEQUENCE_DIN) {
                    out += bytes;
                }

                if ((pos > n) || (out > PROBE_PACKET_SIZE)) {
                    ret = false;
                    break;
                }
            }

            break;
        default:
            ret = false;
            break;
        }

        if ((pos > n) || (out > PROBE_PACKET_SIZE)) {
            ret = false;
        }

        if (ret) {
            *consumed = pos;
            *response = out;
        }
    }

    return ret;
}

static bool select_device(struct probe *p, uint8_t index) {
    bool ret = false;

    if (p->arm.port && ((p->arm.port != ARM_PORT_JTAG) || (PROBE_HAS_JTAG && (index < p->arm.device_count)))) {
        p->arm.device_index = p->arm.port == ARM_PORT_SWD ? 0 : index;

        ret = true;
    }

    return ret;
}

static size_t transfers(struct probe *p, const uint8_t *r, uint8_t *out) {
    const bool block = r[0] == ID_DAP_TransferBlock;
    const bool swd = p->arm.port == ARM_PORT_SWD;
    bool posted = false, check_write = false, ap_read;
    unsigned count, completed = 0, i, attempts;
    size_t pos, ret;
    uint8_t ack = 0, op;
    uint32_t value, previous, observed;

    if (block) {
        count = read_le16(r + 2);
        pos = 5;
        ret = 4;
    } else {
        count = r[2];
        pos = 3;
        ret = 3;
    }

    if (select_device(p, r[1])) {
        for (i = 0; i < count; i++) {
            if (block) {
                op = r[4];
            } else {
                op = r[pos++];
            }

            value = 0;

            if (!(op & ARM_READ) || (op & ARM_MATCH_VALUE)) {
                value = read_le32(r + pos);
                pos += 4;
            }

            ap_read = swd && ((op & (ARM_AP | ARM_READ | ARM_MATCH_VALUE | ARM_MATCH_MASK)) == (ARM_AP | ARM_READ));

            if (posted && !ap_read) {
                previous = 0;
                ack = arm_swd_transfer(p, ARM_READ | ARM_DP_RDBUFF, &previous);

                if (ack != ARM_ACK_OK) {
                    break;
                }

                write_le32(out + ret, previous);
                ret += 4;
                posted = false;
            }

            if (op & ARM_MATCH_MASK) {
                p->arm.match_mask = value;
                ack = ARM_ACK_OK;
            } else if (op & ARM_MATCH_VALUE) {
                attempts = 0;

                do {
                    observed = 0;
                    ack = arm_transfer(p, op, &observed);

                    if ((ack != ARM_ACK_OK) || ((observed & p->arm.match_mask) == value)) {
                        break;
                    }

                    ack = ARM_ACK_OK | ARM_ACK_MISMATCH;
                } while ((attempts++ < p->arm.match_retry) && arm_checkpoint(p));

                check_write = false;
            } else {
                if ((op & ARM_TIMESTAMP) && !p->io.now_us) {
                    ack = ARM_ACK_ERROR;
                    break;
                }

                if (swd) {
                    ack = arm_swd_transfer(p, op, &value);
                } else {
                    ack = arm_transfer(p, op, &value);
                }

                if (ack != ARM_ACK_OK) {
                    break;
                }

                check_write = swd && !(op & ARM_READ);

                if (ap_read) {
                    if (posted) {
                        write_le32(out + ret, value);
                        ret += 4;
                    }

                    /* Timestamp the accepted access even if its later data drain
                     * fails, matching CMSIS-DAP's posted-read response contract. */

                    if (op & ARM_TIMESTAMP) {
                        write_le32(out + ret, p->arm.timestamp);
                        ret += 4;
                    }

                    posted = true;
                    completed++;
                    continue;
                }

                if (op & ARM_TIMESTAMP) {
                    write_le32(out + ret, p->arm.timestamp);
                    ret += 4;
                }

                if (op & ARM_READ) {
                    write_le32(out + ret, value);
                    ret += 4;
                }
            }

            if (ack != ARM_ACK_OK) {
                break;
            }

            completed++;
        }

        if ((ack == ARM_ACK_OK) && (posted || check_write)) {
            value = 0;
            ack = arm_swd_transfer(p, ARM_READ | ARM_DP_RDBUFF, &value);

            if ((ack == ARM_ACK_OK) && posted) {
                write_le32(out + ret, value);
                ret += 4;
            }
        }
    }

    out[1] = (uint8_t)completed;

    if (block) {
        out[2] = (uint8_t)(completed >> 8);
        out[3] = ack;
    } else {
        out[2] = ack;
    }

    return ret;
}

static size_t sequences(struct probe *p, const uint8_t *r, uint8_t *out) {
    const bool jtag = r[0] == ID_DAP_JTAG_Sequence;
    size_t pos = 2, ret = 2;
    unsigned i, j, bits, bytes;
    uint8_t info;
    bool input, ok = true;
    uint64_t value;

    for (i = 0; i < r[1]; i++) {
        info = r[pos++];
        bits = sequence_bits(info);
        bytes = (bits + 7) / 8;
        input = (info & SWD_SEQUENCE_DIN) != 0;
        value = 0;

        if (jtag || !input) {
            for (j = 0; j < bytes; j++) {
                value |= (uint64_t)r[pos++] << (8 * j);
            }
        }

        if (jtag) {
            ok = arm_jtag_sequence(p, (info & JTAG_SEQUENCE_TMS) != 0, bits, &value);
        } else {
            ok = arm_swd_sequence(p, input, bits, &value);
        }

        if (!ok) {
            out[1] = DAP_ERROR;
            ret = 2;
            break;
        }

        if (input) {
            for (j = 0; j < bytes; j++) {
                out[ret++] = (uint8_t)(value >> (8 * j));
            }
        }
    }

    if (ok) {
        out[1] = DAP_OK;
    }

    return ret;
}

static bool delay(struct probe *p, uint32_t us) {
    bool ret = false;
    unsigned part;

    if (!us || p->io.delay_us) {
        ret = true;

        while (us) {
            if (!arm_checkpoint(p)) {
                ret = false;
                break;
            }

            part = us;

            if (part > 100) {
                part = 100;
            }

            p->io.delay_us(p->io.ctx, part);
            us -= part;
        }
    }

    return ret;
}

static size_t swo_command(struct probe *p, const uint8_t *r, uint8_t *out) {
    size_t ret = 2, count = 0, capacity;
    struct swo_capture capture = {DAP_SWO_STREAM_ERROR, 0, 0, 0};
    const struct swo_io *const io = p->io.swo;
    const bool available = io && (p->owner != PROBE_OWNER_TI) && ((p->mode == PROBE_IDLE) || (p->mode == PROBE_ARM_SWD) || (p->mode == PROBE_ARM_JTAG));
    uint32_t baudrate = 0;

    switch (r[0]) {
    case ID_DAP_SWO_Transport:

        if (available && (r[1] <= DAP_SWO_TRANSPORT_COMMAND)) {
            io->snapshot(&capture, false);

            if (!(capture.status & DAP_SWO_CAPTURE_ACTIVE)) {
                p->swo_transport = r[1];
                out[1] = DAP_OK;
            }
        }

        break;
    case ID_DAP_SWO_Mode:

        if (available && (r[1] <= DAP_SWO_MANCHESTER)) {
            if (io->mode(r[1] == DAP_SWO_UART) && (r[1] != DAP_SWO_MANCHESTER)) {
                out[1] = DAP_OK;
            }
        }

        break;
    case ID_DAP_SWO_Baudrate:

        if (available) {
            baudrate = io->baudrate(read_le32(r + 1));
        }

        write_le32(out + 1, baudrate);
        ret = 5;
        break;
    case ID_DAP_SWO_Control:

        if (available && io->control(r[1] != 0)) {
            out[1] = DAP_OK;

            if (r[1]) {
                p->owner = PROBE_OWNER_DAP;
            }
        }

        break;
    case ID_DAP_SWO_Status:

        if (available) {
            io->snapshot(&capture, true);
        }

        out[1] = capture.status;
        write_le32(out + 2, capture.count);
        ret = 6;
        break;
    case ID_DAP_SWO_Data:
        capacity = read_le16(r + 1);

        if (capacity > PROBE_PACKET_SIZE - 4u) {
            capacity = PROBE_PACKET_SIZE - 4u;
        }

        if (available) {
            if (p->swo_transport == DAP_SWO_TRANSPORT_COMMAND) {
                count = io->read(out + 4, capacity, &capture);
            } else {
                io->snapshot(&capture, true);
            }
        }

        out[1] = capture.status;
        write_le16(out + 2, (uint16_t)count);
        ret = 4u + count;
        break;
    case ID_DAP_SWO_ExtendedStatus:

        if (available && r[1]) {
            io->snapshot(&capture, (r[1] & DAP_SWO_STATUS) != 0);
        }

        ret = 1;

        if (r[1] & DAP_SWO_STATUS) {
            out[ret++] = capture.status;
        }

        if (r[1] & DAP_SWO_COUNT) {
            write_le32(out + ret, capture.count);
            ret += 4;
        }

        if (r[1] & DAP_SWO_TIMESTAMP) {
            write_le32(out + ret, capture.index);
            write_le32(out + ret + 4, capture.timestamp);
            ret += 8;
        }

        break;
    default:
        out[0] = ID_DAP_Invalid;
        ret = 1;
        break;
    }

    return ret;
}

size_t cmsis_dap_process(struct probe *p, const uint8_t *r, size_t n, uint8_t *out) {
    size_t ret = 2, consumed, response;
    unsigned port, part, bits;
    uint8_t pins, sample, mask;
    uint32_t wait, value;
    bool waited, released;

    out[1] = DAP_ERROR;

    if (((r[0] >= ID_DAP_SWO_Transport) && (r[0] <= ID_DAP_SWO_Data)) || (r[0] == ID_DAP_SWO_ExtendedStatus)) {
        if (!p->io.swo) {
            out[0] = ID_DAP_Invalid;
            ret = 1;
        } else if (cmsis_dap_measure(r, n, &consumed, &response)) {
            ret = swo_command(p, r, out);
        }
    } else if (((r[0] != ID_DAP_TransferAbort) && !cmsis_dap_measure(r, n, &consumed, &response)) || (p->owner == PROBE_OWNER_TI) || ((p->mode != PROBE_IDLE) && (p->mode != PROBE_ARM_SWD) && (p->mode != PROBE_ARM_JTAG))) {
        if (r[0] == ID_DAP_Connect) {
            out[1] = ARM_PORT_OFF;
        }

        if ((r[0] == ID_DAP_Transfer) || (r[0] == ID_DAP_TransferBlock)) {
            out[1] = out[2] = 0;

            if (r[0] == ID_DAP_Transfer) {
                out[2] = ARM_ACK_ERROR;
                ret = 3;
            } else {
                out[3] = ARM_ACK_ERROR;
                ret = 4;
            }
        } else if (r[0] == ID_DAP_ResetTarget) {
            ret = 3;
        }
    } else {
        arm_begin(p);

        switch (r[0]) {
        case ID_DAP_Connect: {
            port = r[1];

            if (!port) {
                port = ARM_PORT_SWD;
            }

            if ((PROBE_HAS_JTAG || (port != ARM_PORT_JTAG)) && arm_connect(p, port)) {
                out[1] = (uint8_t)port;
            } else {
                out[1] = ARM_PORT_OFF;
            }

            if (out[1]) {
                p->owner = PROBE_OWNER_DAP;
            }

            break;
        }

        case ID_DAP_TransferConfigure:
            p->arm.idle_cycles = r[1];
            p->arm.retry_count = read_le16(r + 2);
            p->arm.match_retry = read_le16(r + 4);
            out[1] = DAP_OK;
            break;
        case ID_DAP_Transfer:
        case ID_DAP_TransferBlock:
            ret = transfers(p, r, out);
            break;
        case ID_DAP_TransferAbort:
            ret = 0;
            break; /* Out of band, no response; core 0 handles abort. */
        case ID_DAP_WriteABORT:

            if (select_device(p, r[1]) && arm_abort(p, read_le32(r + 2))) {
                out[1] = DAP_OK;
            } else {
                out[1] = DAP_ERROR;
            }

            break;
        case ID_DAP_Delay:

            if (delay(p, read_le16(r + 1))) {
                out[1] = DAP_OK;
            } else {
                out[1] = DAP_ERROR;
            }

            break;
        case ID_DAP_ResetTarget: {
            if (PROBE_HAS_RESET && p->arm.port && p->io.arm_pins && p->io.arm_pins(p->io.ctx, ARM_PIN_NRESET, 0, &pins)) {
                waited = delay(p, 1000);
                /* Always release reset, including on cancellation. */
                released = p->io.arm_pins(p->io.ctx, ARM_PIN_NRESET, ARM_PIN_NRESET, &pins);

                if (waited && released) {
                    out[1] = DAP_OK;
                } else {
                    out[1] = DAP_ERROR;
                }
            }

            out[2] = 0;
            ret = 3;
            break;
        }

        case ID_DAP_SWJ_Clock:

            if (arm_clock(p, read_le32(r + 1))) {
                out[1] = DAP_OK;
            } else {
                out[1] = DAP_ERROR;
            }

            break;
        case ID_DAP_SWJ_Pins: {
            sample = 0;
            pins = ARM_PIN_CLOCK | ARM_PIN_DATA | (PROBE_HAS_JTAG ? ARM_PIN_TDI | ARM_PIN_TDO | ARM_PIN_NTRST : 0u) | (PROBE_HAS_RESET ? ARM_PIN_NRESET : 0u);
            mask = r[2] & pins;
            out[1] = 0;
            wait = read_le32(r + 3);

            if (wait > 3000000u) {
                wait = 3000000u;
            }

            if (!p->arm.port || !p->io.arm_pins || !p->io.arm_pins(p->io.ctx, mask, r[1] & pins, &sample)) {
                break;
            }

            while (((sample ^ r[1]) & mask) && wait) {
                part = wait;

                if (part > 10) {
                    part = 10;
                }

                if (!delay(p, part) || !p->io.arm_pins(p->io.ctx, 0, 0, &sample)) {
                    break;
                }

                wait -= part;
            }

            out[1] = sample & pins;
            break;
        }

        case ID_DAP_SWJ_Sequence:
            bits = r[1];

            if (!bits) {
                bits = 256u;
            }

            if (arm_swj_sequence(p, bits, r + 2)) {
                out[1] = DAP_OK;
            } else {
                out[1] = DAP_ERROR;
            }

            break;
        case ID_DAP_SWD_Configure:
            p->arm.turnaround = (r[1] & 3) + 1;
            p->arm.data_phase = (r[1] & 4) != 0;
            out[1] = DAP_OK;
            break;
        case ID_DAP_JTAG_Configure:

            if (PROBE_HAS_JTAG) {
                p->arm.device_count = r[1];
                p->arm.device_index = 0;
                memcpy(p->arm.ir_length, r + 2, r[1]);
                out[1] = DAP_OK;
            }

            break;
        case ID_DAP_JTAG_Sequence:

            if (PROBE_HAS_JTAG) {
                ret = sequences(p, r, out);
            }

            break;
        case ID_DAP_SWD_Sequence:
            ret = sequences(p, r, out);
            break;
        case ID_DAP_JTAG_IDCODE: {
            value = 0;

            if (PROBE_HAS_JTAG && (p->arm.port == ARM_PORT_JTAG) && select_device(p, r[1]) && arm_idcode(p, &value)) {
                out[1] = DAP_OK;
                write_le32(out + 2, value);
                ret = 6;
            }

            break;
        }

        default:
            out[0] = ID_DAP_Invalid;
            ret = 1;
            break;
        }
    }

    return ret;
}
