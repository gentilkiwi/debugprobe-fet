/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "stream.h"
#include "hal_runtime.h"
#include "probe_endian.h"
#include <string.h>
struct ti_stream ti_stream;
static uint16_t shared[4];
static uint16_t aligned_input[128];

void ti_stream_begin(const uint8_t *input, size_t n, uint8_t *out, size_t capacity) {
    ti_stream = (struct ti_stream){input, n, 0, out, capacity, 0, RESPTYP_DATA};
}

static int16_t get(void *value, size_t n) {
    int16_t ret = 0;

    ti_hal_checkpoint();

    if (n > ti_stream.input_size - ti_stream.input_pos) {
        ti_hal_fail(TI_HAL_BAD_INPUT);
    }

    if (n) {
        memcpy(value, ti_stream.input + ti_stream.input_pos, n);
    }

    ti_stream.input_pos += n;

    if (ti_stream.input_pos == ti_stream.input_size) {
        ret = 1;
    }

    return ret;
}

int16_t STREAM_get_byte(unsigned char *value) {
    int16_t ret = get(value, 1);
    return ret;
}

int16_t STREAM_get_word(uint16_t *value) {
    uint8_t b[2];
    const int16_t ret = get(b, sizeof(b));
    *value = read_le16(b);
    return ret;
}

int16_t STREAM_get_long(uint32_t *value) {
    uint8_t b[4];
    const int16_t ret = get(b, sizeof(b));
    *value = read_le32(b);
    return ret;
}

int16_t STREAM_put_bytes(const void *data, uint16_t n) {
    int16_t ret = 0;

    ti_hal_checkpoint();

    if (ti_stream.output) {
        if (n > ti_stream.output_capacity - ti_stream.output_size) {
            ti_hal_fail(TI_HAL_OUTPUT_FULL);
        }

        memcpy(ti_stream.output + ti_stream.output_size, data, n);
        ti_stream.output_size += n;
    }

    return ret;
}

int16_t STREAM_put_byte(unsigned char value) {
    int16_t ret = STREAM_put_bytes(&value, 1);
    return ret;
}

int16_t STREAM_put_word(uint16_t value) {
    uint8_t b[2];
    int16_t ret;

    write_le16(b, value);
    ret = STREAM_put_bytes(b, sizeof(b));
    return ret;
}

int16_t STREAM_put_long(uint32_t value) {
    uint8_t b[4];
    int16_t ret;

    write_le32(b, value);
    ret = STREAM_put_bytes(b, sizeof(b));
    return ret;
}

int16_t STREAM_get_buffer(void **data, uint16_t *n) {
    const size_t remaining = ti_stream.input_size - ti_stream.input_pos;
    int16_t ret = 1;

    if (remaining > sizeof(aligned_input)) {
        ti_hal_fail(TI_HAL_BAD_INPUT);
    }

    get(aligned_input, remaining);
    *data = aligned_input;
    *n = (uint16_t)remaining;
    return ret;
}

int16_t STREAM_discard_bytes(uint16_t n) {
    int16_t ret = 0;

    if (n > ti_stream.input_size - ti_stream.input_pos) {
        ti_hal_fail(TI_HAL_BAD_INPUT);
    }

    ti_stream.input_pos += n;

    if (ti_stream.input_pos == ti_stream.input_size) {
        ret = 1;
    }

    return ret;
}

int16_t STREAM_internal_stream(unsigned char *input, uint16_t n, unsigned char *out, uint16_t capacity, StreamSafe *saved) {
    int16_t ret = 0;

    *saved = ti_stream;
    ti_stream.input = input;
    ti_stream.input_size = n;
    ti_stream.input_pos = 0;

    if (out != MESSAGE_OUT_TO_DLL) {
        ti_stream.output = out;
        ti_stream.output_capacity = capacity;
        ti_stream.output_size = 0;
    }

    return ret;
}

int16_t STREAM_external_stream(StreamSafe *saved) {
    int16_t ret = 0;

    /* Forwarded output belongs to the original stream and must advance it. */

    if ((ti_stream.output == saved->output) && (ti_stream.output_capacity == saved->output_capacity)) {
        saved->output_size = ti_stream.output_size;
    }

    ti_stream = *saved;
    return ret;
}

int16_t STREAM_getSharedVariable(uint16_t id, uint16_t **value) {
    int16_t ret = 0;

    if ((id < 0xaa01) || (id > 0xaa04)) {
        *value = NULL;
    } else {
        *value = &shared[id - 0xaa01];
        ret = 1;
    }

    return ret;
}

void STREAM_resetSharedVariables(void) {
    memset(shared, 0, sizeof(shared));
}

unsigned char STREAM_out_change_type(unsigned char type) {
    uint8_t ret = ti_stream.type;
    ti_stream.type = type;
    return ret;
}

int16_t STREAM_flush(void) {
    int16_t ret = 0;

    /* Delay transport publication until the bounded local macro finishes.
     * Never acknowledge a write before its hardware operation completes. */
    ti_hal_checkpoint();
    return ret;
}
