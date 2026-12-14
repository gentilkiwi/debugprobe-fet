/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Modern MSP-FET/eZ-FET CDC dialect, MSPDS 3.15.1.1. Not legacy UIF.
 * Request: N,type,id,reserved,payload,[word padding]; no checksum/escaping.
 * Response: same framing followed by complemented XOR of LE16 words.
 * N excludes itself, padding and checksum. USB packet boundaries are irrelevant.
 */
#define FET_REQUEST_MAX 256u
#define FET_RESPONSE_MAX 258u
#define FET_PAYLOAD_MAX 252u
#define FET_RX_TIMEOUT_US 500000u
#define FET_FRAGMENT_TIMEOUT_US 1000000u
/* A new command may reclaim an old response after this age. Matching DATA
 * acknowledgements remain valid until the response is replaced; this is not an ACK deadline. */
#define FET_RESPONSE_RECLAIM_US 1000000u
#define FET_ID_MORE 0x80u
#define FET_ID_ASYNC 0x40u
#define FET_ID_MASK 0x3fu
/* Memory reads resume in 240-byte blocks; the largest unstreamed HAL reply
 * is at most 255 four-byte EEM register values. */
#define FET_OUTPUT_MAX 1024u
#define FET_LOOP_COUNT 4u
#define FET_LOOP_INPUT_MAX 64u
#define FET_DATA_CHUNK 240u
#define FET_LOOP_PERIOD_US 10000u
#define FET_STREAM_NEW 1u
#define FET_STREAM_LAST 2u

enum fet_command {
    FET_CMD_UPINIT = 0x51,
    FET_CMD_UPERASE = 0x52,
    FET_CMD_UPWRITE = 0x53,
    FET_CMD_UPREAD = 0x54,
    FET_CMD_UPCORE = 0x55,
    FET_CMD_HIL_SET_VCC = 0x63,
    FET_CMD_HIL_GET_VCC = 0x64,
    FET_CMD_CMP_VERSIONS = 0x66,
    FET_CMD_HIL_SWITCH_FET = 0x65,
    FET_CMD_DCDC_POWER_DOWN = 0x60,
    FET_CMD_DCDC_SET_VCC = 0x61,
    FET_CMD_EXECUTE = 0x81,
    FET_CMD_EXECUTELOOP = 0x82,
    FET_CMD_KILL = 0x86,
    FET_CMD_EXECUTEEVER = 0x8a,
    FET_CMD_COMRESET = 0x8b,
    FET_CMD_PAUSE_LOOP = 0x8c,
    FET_CMD_RESUME_LOOP = 0x8d,
    FET_CMD_KILL_ALL = 0x8e
};
enum fet_response_type {
    FET_RESP_ACK = 0x91,
    FET_RESP_EXCEPTION = 0x92,
    FET_RESP_DATA = 0x93,
    FET_RESP_REQUEST = 0x94,
    FET_RESP_STATUS = 0x95
};
enum fet_error {
    FET_ERR_NOT_IMPLEMENTED = 0x8001,
    FET_ERR_MSGID = 0x8002,
    FET_ERR_RX_TIMEOUT = 0x8004,
    FET_ERR_TX_NO_BUFFER = 0x8007,
    FET_ERR_RX_LENGTH = 0x800b
};
enum fet_zero_command {
    FET_ZERO_VERSION = 0,
    FET_ZERO_MACRO_SIZE = 1,
    FET_ZERO_MACRO_ADDR = 2,
    FET_ZERO_PUC_RESET = 3
};
struct fet_rx {
    uint8_t packet[FET_REQUEST_MAX];
    size_t used, expected;
    uint32_t started;
};
struct fet_result {
    int16_t status;
    size_t size;
    uint8_t type;
};
struct fet_backend {
    void *ctx;
    struct fet_result (*execute)(void *ctx, uint8_t command, uint16_t index, uint16_t flags, const uint8_t *input, size_t size, uint8_t *output, size_t capacity);
    bool (*loop_allowed)(void *ctx, uint16_t index);
    void (*reset)(void *ctx);
    void (*discard_response)(void *ctx); /* Cancel only the pending response, preserving the target. */
    uint32_t (*now_us)(void *ctx);       /* Optional: timestamp completion of long macros. */
    bool (*more)(void *ctx);
    struct fet_result (*resume)(void *ctx, uint8_t *output, size_t capacity);
};
struct fet_loop {
    bool used, paused, once;
    uint8_t id, size;
    uint16_t index;
    uint8_t input[FET_LOOP_INPUT_MAX];
};
struct fet_session {
    bool awaiting_ack;
    bool discarding_fragments;
    uint8_t response_id;
    uint32_t sent_at;
    struct fet_backend backend;
    bool receiving_fragments;
    bool response_more;
    uint16_t fragment_index;
    uint8_t response_sequence;
    size_t output_size, output_pos;
    uint8_t output[FET_OUTPUT_MAX];
    struct fet_loop loops[FET_LOOP_COUNT];
    unsigned next_loop;
    uint32_t last_poll;
};
void fet_rx_reset(struct fet_rx *rx);
bool fet_rx_push(struct fet_rx *rx, uint8_t byte, uint32_t now);
bool fet_rx_expired(const struct fet_rx *rx, uint32_t now);
void fet_session_reset(struct fet_session *session);
void fet_session_init(struct fet_session *session, const struct fet_backend *backend);
/* Abort an active host transaction on a partial-frame timeout. Idle/event-only
 * sessions are retained; failed input streams drain through their final frame. */
size_t fet_receive_timeout(struct fet_session *session, uint8_t id, uint8_t out[FET_RESPONSE_MAX]);
size_t fet_poll(struct fet_session *session, uint32_t now, uint8_t out[FET_RESPONSE_MAX]);
size_t fet_response(uint8_t type, uint8_t id, uint8_t sequence, const uint8_t *data, size_t count, uint8_t out[FET_RESPONSE_MAX]);
size_t fet_exception(uint8_t id, uint16_t error, uint8_t out[FET_RESPONSE_MAX]);
size_t fet_process(struct fet_session *session, const uint8_t *request, size_t size, uint32_t now, uint8_t out[FET_RESPONSE_MAX]);
/* Reserved COM line-coding controls are not ordinary UART baud rates. */
bool fet_reserved_baud(uint32_t baud);
