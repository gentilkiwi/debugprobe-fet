/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stddef.h>
#include <stdint.h>
#define MESSAGE_NEW_MSG 1u
#define MESSAGE_LAST_MSG 2u
#define MESSAGE_OUT_TO_DLL ((unsigned char *)(uintptr_t)1)
#define MESSAGE_NO_OUT ((unsigned char *)0)
#define RESPTYP_ACKNOWLEDGE 0x91u
#define RESPTYP_EXCEPTION 0x92u
#define RESPTYP_DATA 0x93u
#define ID_SHARED_MEMORY_TYPE_SYNC_RUN 0xaa01u
#define ID_SHARED_MEMORY_TYPE_TIMER_TICK 0xaa02u
#define ID_SHARED_MEMORY_TYPE_I_TICK 0xaa03u
#define ID_SHARED_MEMORY_TYPE_TIME_TICK 0xaa04u
struct ti_stream {
    const uint8_t *input;
    size_t input_size, input_pos;
    uint8_t *output;
    size_t output_capacity, output_size;
    uint8_t type;
};
typedef struct ti_stream StreamSafe;
extern struct ti_stream ti_stream;
void ti_stream_begin(const uint8_t *input, size_t n, uint8_t *out, size_t capacity);
int16_t STREAM_get_byte(unsigned char *value);
int16_t STREAM_get_word(uint16_t *value);
int16_t STREAM_get_long(uint32_t *value);
int16_t STREAM_put_byte(unsigned char value);
int16_t STREAM_put_word(uint16_t value);
int16_t STREAM_put_long(uint32_t value);
int16_t STREAM_put_bytes(const void *data, uint16_t n);
int16_t STREAM_get_buffer(void **data, uint16_t *n);
int16_t STREAM_discard_bytes(uint16_t n);
int16_t STREAM_internal_stream(unsigned char *input, uint16_t n, unsigned char *out, uint16_t capacity, StreamSafe *saved);
int16_t STREAM_external_stream(StreamSafe *saved);
int16_t STREAM_getSharedVariable(uint16_t id, uint16_t **value);
void STREAM_resetSharedVariables(void);
unsigned char STREAM_out_change_type(unsigned char type);
int16_t STREAM_flush(void);
