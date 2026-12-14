/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct probe;
#define ARM_JTAG_DEVICES 8u
#define ARM_CLOCK_MIN_HZ 1000u
/* DAP_SWJ_Clock is a host ceiling, quantized/clamped by the physical engine. */
#define ARM_CLOCK_MAX_HZ UINT32_MAX
#define ARM_COMMAND_TIMEOUT_US 5000000u
enum arm_port {
    ARM_PORT_OFF,
    ARM_PORT_SWD,
    ARM_PORT_JTAG
};
enum arm_ack {
    ARM_ACK_OK = 1,
    ARM_ACK_WAIT = 2,
    ARM_ACK_FAULT = 4,
    ARM_ACK_ERROR = 8,
    ARM_ACK_MISMATCH = 16
};
enum arm_request {
    ARM_AP = 1,
    ARM_READ = 2,
    ARM_MATCH_VALUE = 16,
    ARM_MATCH_MASK = 32,
    ARM_TIMESTAMP = 128
};
enum arm_dp {
    ARM_DP_ABORT = 0,
    ARM_DP_CTRL = 4,
    ARM_DP_SELECT = 8,
    ARM_DP_RDBUFF = 12
};
enum arm_ir {
    ARM_IR_ABORT = 8,
    ARM_IR_DPACC = 10,
    ARM_IR_APACC = 11,
    ARM_IR_IDCODE = 14
};
enum arm_pin {
    ARM_PIN_CLOCK = 1,
    ARM_PIN_DATA = 2,
    ARM_PIN_TDI = 4,
    ARM_PIN_TDO = 8,
    ARM_PIN_NTRST = 32,
    ARM_PIN_NRESET = 128
};
struct arm_state {
    uint32_t clock_hz, match_mask, started, operations, timestamp;
    uint16_t retry_count, match_retry;
    uint8_t port, turnaround, idle_cycles, device_count, device_index;
    uint8_t ir_length[ARM_JTAG_DEVICES];
    bool data_phase, transaction;
};
void arm_init(struct probe *p);
void arm_begin(struct probe *p);
bool arm_checkpoint(struct probe *p);
bool arm_connect(struct probe *p, unsigned port);
bool arm_clock(struct probe *p, uint32_t hz);
bool arm_swj_sequence(struct probe *p, unsigned count, const uint8_t *data);
bool arm_swd_sequence(struct probe *p, bool input, unsigned count, uint64_t *data);
bool arm_jtag_sequence(struct probe *p, bool tms, unsigned count, uint64_t *data);
bool arm_jtag_scan(struct probe *p, bool ir, unsigned count, uint64_t *data);
bool arm_jtag_ir(struct probe *p, uint8_t instruction);
bool arm_line_reset(struct probe *p);
uint8_t arm_swd_raw(struct probe *p, uint8_t request, uint32_t *data);
/* Posted SWD access with WAIT retries; CMSIS-DAP owns final RDBUFF checks. */
uint8_t arm_swd_transfer(struct probe *p, uint8_t request, uint32_t *data);
/* A completed DP/AP access: AP reads are unposted, writes are checked. */
uint8_t arm_transfer(struct probe *p, uint8_t request, uint32_t *data);
bool arm_abort(struct probe *p, uint32_t value);
bool arm_idcode(struct probe *p, uint32_t *value);
bool arm_ap_access(struct probe *p, uint32_t address, bool read, uint32_t *data);
bool arm_mem_access(struct probe *p, uint8_t ap, uint32_t csw, uint32_t address, unsigned width, bool read, uint32_t *data);
size_t cmsis_dap_process(struct probe *p, const uint8_t *request, size_t size, uint8_t *response);
bool cmsis_dap_measure(const uint8_t *request, size_t size, size_t *consumed, size_t *response);
