/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "probe.h"
#include <string.h>

void arm_init(struct probe *p) {
    memset(&p->arm, 0, sizeof(p->arm));
    p->arm.clock_hz = 500000;
    p->arm.turnaround = 1;
    p->arm.retry_count = 100;
    p->arm.match_retry = 100;
    p->arm.device_count = 1;
    p->arm.ir_length[0] = 4;
}

void arm_begin(struct probe *p) {
    uint32_t started = 0;

    if (p->io.now_us) {
        started = p->io.now_us(p->io.ctx);
    }

    p->arm.started = started;
    p->arm.operations = 0;
}

bool arm_checkpoint(struct probe *p) {
    bool ret = true;
    uint32_t elapsed, timeout;

    /* A bounded physical JTAG scan finishes before servicing cancellation. */

    if (!p->arm.transaction) {
        ret = (++p->arm.operations <= 1000000u) && (!p->io.cancelled || !p->io.cancelled(p->io.ctx)) && ((p->owner != PROBE_OWNER_DAP) || !p->io.dap_aborted || !p->io.dap_aborted(p->io.ctx));

        if (ret && p->io.now_us) {
            elapsed = (uint32_t)(p->io.now_us(p->io.ctx) - p->arm.started);
            timeout = ARM_COMMAND_TIMEOUT_US;

            if (p->owner == PROBE_OWNER_TI) {
                timeout = 120000000u;
            }

            ret = elapsed < timeout;
        }
    }

    return ret;
}

bool arm_clock(struct probe *p, uint32_t hz) {
    bool ret;

    ret = (hz >= ARM_CLOCK_MIN_HZ) && p->io.arm_speed && (!p->arm.port || p->io.arm_speed(p->io.ctx, p->arm.port, hz));

    if (ret) {
        p->arm.clock_hz = hz;
    }

    return ret;
}

bool arm_connect(struct probe *p, unsigned port) {
    bool ret = false;
    enum probe_mode mode;

    if (((port == ARM_PORT_SWD) || (port == ARM_PORT_JTAG)) && p->io.arm_enter && p->io.arm_speed && p->io.release && ((port != ARM_PORT_SWD) || p->io.swd_sequence) && ((port != ARM_PORT_JTAG) || p->io.jtag_cycle)) {
        /* Preserve owner/configuration across a port switch, release all drivers. */
        p->io.release(p->io.ctx);
        p->ti_status = 0;
        p->arm.port = ARM_PORT_OFF;
        p->mode = PROBE_IDLE;
        ret = p->io.arm_speed(p->io.ctx, port, p->arm.clock_hz) && p->io.arm_enter(p->io.ctx, port);

        if (!ret) {
            p->io.release(p->io.ctx);
        } else {
            p->arm.port = (uint8_t)port;
            mode = PROBE_ARM_JTAG;

            if (port == ARM_PORT_SWD) {
                mode = PROBE_ARM_SWD;
            }

            p->mode = mode;
            p->tap = TAP_RESET;
        }
    }

    return ret;
}

bool arm_swd_sequence(struct probe *p, bool input, unsigned count, uint64_t *data) {
    bool ret;

    ret = (p->arm.port == ARM_PORT_SWD) && count && (count <= 64) && arm_checkpoint(p) && p->io.swd_sequence && p->io.swd_sequence(p->io.ctx, input, count, data) && (!p->io.swd_flush || p->io.swd_flush(p->io.ctx, false));
    return ret;
}

static bool jtag_bits(struct probe *p, bool tms, bool exit_last, unsigned count, uint64_t *data) {
    bool ret = false;
    uint64_t in;
    uint8_t words[64], captured[8];
    unsigned i;

    if ((p->arm.port == ARM_PORT_JTAG) && count && (count <= 64) && arm_checkpoint(p)) {
        for (i = 0; i < count; i++) {
            words[i] = (uint8_t)((tms || (exit_last && (i + 1 == count))) | (((*data >> i) & 1u) << 1));
        }

        ret = probe_debug_batch(p, words, count, captured);

        if (ret) {
            in = 0;

            for (i = 0; i < (count + 7u) / 8u; i++) {
                in |= (uint64_t)captured[i] << (8u * i);
            }

            *data = in & (UINT64_MAX >> (64u - count));
        }
    }

    return ret;
}

bool arm_jtag_sequence(struct probe *p, bool tms, unsigned count, uint64_t *data) {
    bool ret;

    ret = jtag_bits(p, tms, false, count, data);
    return ret;
}

static bool clocks(struct probe *p, bool tms, unsigned count) {
    bool ret = true;
    unsigned n;
    uint64_t ignored;

    while (count && ret) {
        n = count;

        if (n > 64) {
            n = 64;
        }

        ignored = UINT64_MAX;
        ret = jtag_bits(p, tms, false, n, &ignored);

        if (ret) {
            count -= n;
        }
    }

    return ret;
}

bool arm_swj_sequence(struct probe *p, unsigned count, const uint8_t *data) {
    bool ret;
    unsigned i, j, bits;
    uint64_t value;
    uint8_t words[64], captured[8];

    ret = count && (count <= 256);

    for (i = 0; (i < count) && ret;) {
        bits = count - i;

        if (bits > 64) {
            bits = 64;
        }

        if (p->arm.port == ARM_PORT_SWD) {
            value = 0;

            for (j = 0; j < (bits + 7u) / 8u; j++) {
                value |= (uint64_t)data[i / 8u + j] << (8 * j);
            }

            ret = arm_swd_sequence(p, false, bits, &value);
        } else if (p->arm.port == ARM_PORT_JTAG) {
            for (j = 0; j < bits; j++) {
                words[j] = 2u | ((data[(i + j) / 8u] >> (j % 8u)) & 1u);
            }

            ret = arm_checkpoint(p) && probe_debug_batch(p, words, bits, captured);
        } else {
            ret = false;
        }

        if (ret) {
            i += bits;
        }
    }

    return ret;
}

bool arm_line_reset(struct probe *p) {
    bool ret;
    static const uint8_t select_jtag[] = {0x3c, 0xe7};
    /* JTAG-to-SWD selection, line reset, then two idle clocks. */
    static const uint8_t select[] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                                     0x9e, 0xe7, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0};

    if (p->arm.port == ARM_PORT_JTAG) {
        ret = clocks(p, true, 56) && arm_swj_sequence(p, sizeof(select_jtag) * 8u, select_jtag) && clocks(p, true, 6) && clocks(p, false, 1);
    } else {
        ret = arm_swj_sequence(p, sizeof(select) * 8u, select);
    }

    return ret;
}

static bool scan_start(struct probe *p, bool ir) {
    bool ret;
    unsigned count = 1;

    ret = (p->tap == TAP_IDLE) || (clocks(p, true, 6) && clocks(p, false, 1));

    if (ret) {
        if (ir) {
            count = 2;
        }

        ret = clocks(p, true, count) && clocks(p, false, 2);
    }

    return ret;
}

static bool scan_end(struct probe *p) {
    bool ret;

    ret = clocks(p, true, 1) && clocks(p, false, 1);
    return ret;
}

static bool jtag_scan(struct probe *p, bool ir, unsigned count, uint64_t *data) {
    bool ret;
    unsigned before, after, i;
    uint64_t in;

    ret = (p->arm.port == ARM_PORT_JTAG) && count && (count <= 64) && (p->arm.device_index < p->arm.device_count) && scan_start(p, ir);

    if (ret) {
        before = p->arm.device_index;
        after = p->arm.device_count - before - 1;

        if (ir) {
            before = after = 0;

            for (i = 0; i < p->arm.device_index; i++) {
                before += p->arm.ir_length[i];
            }

            for (i = p->arm.device_index + 1; i < p->arm.device_count; i++) {
                after += p->arm.ir_length[i];
            }
        }

        ret = clocks(p, false, before);

        if (ret) {
            in = *data;
            ret = jtag_bits(p, false, !after, count, &in) && (!after || (clocks(p, false, after - 1u) && clocks(p, true, 1)));

            if (ret) {
                *data = in;
                ret = scan_end(p);
            }
        }
    }

    return ret;
}

bool arm_jtag_scan(struct probe *p, bool ir, unsigned count, uint64_t *data) {
    bool ret;

    ret = arm_checkpoint(p);

    if (ret) {
        p->arm.transaction = true;
        ret = jtag_scan(p, ir, count, data);
        p->arm.transaction = false;
    }

    return ret;
}

bool arm_jtag_ir(struct probe *p, uint8_t instruction) {
    bool ret = false;
    uint64_t value;

    if ((p->arm.device_index < p->arm.device_count) && (p->arm.device_index < ARM_JTAG_DEVICES)) {
        value = instruction;
        ret = arm_jtag_scan(p, true, p->arm.ir_length[p->arm.device_index], &value);
    }

    return ret;
}

static unsigned parity(uint32_t v) {
    unsigned ret;

    v ^= v >> 16;
    v ^= v >> 8;
    v ^= v >> 4;
    ret = (0x6996u >> (v & 15u)) & 1u;
    return ret;
}

static bool swd_bits(const struct probe *p, bool input, unsigned count, uint64_t value, uint64_t *result) {
    bool ret;

    /* Cancellation is checked before the packet, never between its ACK/data
     * and direction turnaround. Finish the bounded packet and park SWDIO. */
    ret = p->io.swd_sequence(p->io.ctx, input, count, &value);

    if (ret && result) {
        *result = value;
    }

    return ret;
}

static void capture_timestamp(struct probe *p, uint8_t request) {
    if ((request & ARM_TIMESTAMP) && p->io.now_us) {
        p->arm.timestamp = p->io.now_us(p->io.ctx);
    }
}

uint8_t arm_swd_raw(struct probe *p, uint8_t request, uint32_t *data) {
    uint8_t ret = ARM_ACK_ERROR;
    uint64_t ack, value;
    unsigned command, header, left, n;
    bool read, ok, parked;

    if ((p->arm.port == ARM_PORT_SWD) && p->io.swd_sequence && arm_checkpoint(p)) {
        command = request & 15u;
        header = 0x81u | (command << 1) | (parity(command) << 5);
        read = (request & ARM_READ) != 0;
        ok = swd_bits(p, false, 8, header, NULL) && swd_bits(p, true, p->arm.turnaround + 3u, 0, &ack);

        if (ok) {
            ack >>= p->arm.turnaround;

            if (ack == ARM_ACK_OK) {
                if (read) {
                    ok = swd_bits(p, true, 33u + p->arm.turnaround, 0, &value);

                    if (ok) {
                        *data = (uint32_t)value;

                        if (parity(*data) != ((value >> 32) & 1u)) {
                            ack = ARM_ACK_ERROR;
                        }
                    }
                } else {
                    ok = swd_bits(p, true, p->arm.turnaround, 0, NULL) && swd_bits(p, false, 33, *data | ((uint64_t)parity(*data) << 32), NULL);
                    /* Timestamp the physical write, which a PIO backend may still
                     * have queued. Untagged writes retain the ordinary final fence. */

                    if (ok && (request & ARM_TIMESTAMP) && p->io.now_us && p->io.swd_flush) {
                        ok = p->io.swd_flush(p->io.ctx, false);
                    }
                }

                if (ok) {
                    capture_timestamp(p, request);

                    for (left = p->arm.idle_cycles; left && ok;) {
                        n = left;

                        if (n > 64) {
                            n = 64;
                        }

                        ok = swd_bits(p, false, n, 0, NULL);

                        if (ok) {
                            left -= n;
                        }
                    }
                }
            } else if ((ack == ARM_ACK_WAIT) || (ack == ARM_ACK_FAULT)) {
                ok = (!p->arm.data_phase || !read || swd_bits(p, true, 33, 0, NULL)) && swd_bits(p, true, p->arm.turnaround, 0, NULL) && (!p->arm.data_phase || read || swd_bits(p, false, 33, 0, NULL));
            } else {
                /* Invalid ACK: release throughout the possible target data phase. */
                ok = swd_bits(p, true, 33 + p->arm.turnaround, 0, NULL);
                ack = ARM_ACK_ERROR;
            }

            if (ok) {
                /* Restore ownership without a spurious START bit. A synchronous
                 * backend without a fence emits one legal LOW idle bit instead. */

                if (p->io.swd_flush) {
                    parked = p->io.swd_flush(p->io.ctx, true);
                } else {
                    parked = swd_bits(p, false, 1, 0, NULL);
                }

                if (parked) {
                    ret = (uint8_t)ack;
                }
            }
        }
    }

    return ret;
}

static uint8_t jtag_transaction(struct probe *p, uint8_t request, uint32_t *data) {
    uint8_t ret = ARM_ACK_ERROR;
    uint64_t header, captured;
    uint8_t wire_ack, ack;
    unsigned after;
    bool ok;

    if (scan_start(p, false) && clocks(p, false, p->arm.device_index)) {
        header = request >> 1;

        if (jtag_bits(p, false, false, 3, &header)) {
            wire_ack = (uint8_t)header;
            /* JTAG OK/FAULT=010, WAIT=001; normalize to CMSIS-DAP ACK values. */
            ack = ARM_ACK_ERROR;

            if (wire_ack == 2) {
                ack = ARM_ACK_OK;
            } else if (wire_ack == 1) {
                ack = ARM_ACK_WAIT;
            }

            captured = *data;

            if (ack == ARM_ACK_OK) {
                after = p->arm.device_count - p->arm.device_index - 1;
                ok = jtag_bits(p, false, !after, 32, &captured) && (!after || (clocks(p, false, after - 1u) && clocks(p, true, 1)));
            } else {
                ok = clocks(p, true, 1);
            }

            /* WAIT also completes a DR transaction: retain recovery clocks. */

            if (ok && scan_end(p)) {
                capture_timestamp(p, request);

                if (clocks(p, false, p->arm.idle_cycles)) {
                    if ((ack == ARM_ACK_OK) && (request & ARM_READ)) {
                        *data = captured;
                    }

                    ret = ack;
                }
            }
        }
    }

    return ret;
}

static uint8_t jtag_raw(struct probe *p, uint8_t request, uint32_t *data) {
    uint8_t ret = ARM_ACK_ERROR;

    if (arm_checkpoint(p)) {
        p->arm.transaction = true;
        ret = jtag_transaction(p, request, data);
        p->arm.transaction = false;
    }

    return ret;
}

static uint8_t retry(struct probe *p, uint8_t request, uint32_t *data) {
    uint8_t ret = ARM_ACK_ERROR;
    unsigned i;

    for (i = 0;; i++) {
        if (!arm_checkpoint(p)) {
            ret = ARM_ACK_ERROR;
            break;
        }

        if (p->arm.port == ARM_PORT_SWD) {
            ret = arm_swd_raw(p, request, data);
        } else {
            ret = jtag_raw(p, request, data);
        }

        if ((ret != ARM_ACK_WAIT) || (i == p->arm.retry_count)) {
            break;
        }
    }

    return ret;
}

uint8_t arm_swd_transfer(struct probe *p, uint8_t request, uint32_t *data) {
    uint8_t ret = ARM_ACK_ERROR;

    if (p->arm.port == ARM_PORT_SWD) {
        ret = retry(p, request, data);
    }

    return ret;
}

uint8_t arm_transfer(struct probe *p, uint8_t request, uint32_t *data) {
    uint8_t ret = ARM_ACK_ERROR;
    bool read, ready;
    uint32_t result;
    uint8_t instruction;

    if (p->arm.port && (p->arm.device_index < p->arm.device_count)) {
        instruction = ARM_IR_DPACC;

        if (request & ARM_AP) {
            instruction = ARM_IR_APACC;
        }

        ready = (p->arm.port != ARM_PORT_JTAG) || arm_jtag_ir(p, instruction);

        if (ready) {
            ret = retry(p, request, data);

            if (ret == ARM_ACK_OK) {
                read = (request & ARM_READ) != 0;

                if ((p->arm.port == ARM_PORT_JTAG) || (request & ARM_AP) || !read) {
                    result = 0;

                    if ((p->arm.port == ARM_PORT_JTAG) && !arm_jtag_ir(p, ARM_IR_DPACC)) {
                        ret = ARM_ACK_ERROR;
                    } else {
                        ret = retry(p, ARM_DP_RDBUFF | ARM_READ, &result);

                        if ((ret == ARM_ACK_OK) && read) {
                            *data = result;
                        }
                    }
                }
            }
        }
    }

    return ret;
}

bool arm_abort(struct probe *p, uint32_t value) {
    bool ret;
    uint64_t bits;

    if (p->arm.port == ARM_PORT_SWD) {
        ret = retry(p, ARM_DP_ABORT, &value) == ARM_ACK_OK;
    } else {
        bits = (uint64_t)value << 3;
        ret = arm_jtag_ir(p, ARM_IR_ABORT) && arm_jtag_scan(p, false, 35, &bits);
    }

    return ret;
}

bool arm_idcode(struct probe *p, uint32_t *value) {
    bool ret;
    uint64_t bits;

    if (p->arm.port == ARM_PORT_SWD) {
        ret = arm_transfer(p, ARM_READ, value) == ARM_ACK_OK;
    } else {
        bits = 0;
        ret = arm_jtag_ir(p, ARM_IR_IDCODE) && arm_jtag_scan(p, false, 32, &bits);

        if (ret) {
            *value = (uint32_t)bits;
        }
    }

    return ret;
}

bool arm_ap_access(struct probe *p, uint32_t address, bool read, uint32_t *data) {
    bool ret;
    uint32_t select = address & 0xff0000f0u;
    unsigned request = ARM_AP | (address & 12u);

    if (read) {
        request |= ARM_READ;
    }

    ret = (arm_transfer(p, ARM_DP_SELECT, &select) == ARM_ACK_OK) && (arm_transfer(p, request, data) == ARM_ACK_OK);
    return ret;
}

bool arm_mem_access(struct probe *p, uint8_t ap, uint32_t csw, uint32_t address, unsigned width, bool read, uint32_t *data) {
    bool ret = false;
    uint32_t select, value, mask;

    if ((width <= 2) && !(address & ((1u << width) - 1))) {
        select = (uint32_t)ap << 24;
        value = 0;
        csw = (csw & ~0x37u) | width;
        ret = arm_ap_access(p, select, false, &csw) && arm_ap_access(p, select | 4, false, &address);

        if (ret) {
            if (!read) {
                value = *data << (8 * (address & 3));
            }

            ret = arm_ap_access(p, select | 12, read, &value);

            if (ret && read) {
                mask = 0xffu;

                if (width == 2) {
                    mask = UINT32_MAX;
                } else if (width == 1) {
                    mask = 0xffffu;
                }

                *data = (value >> (8 * (address & 3))) & mask;
            }
        }
    }

    return ret;
}
