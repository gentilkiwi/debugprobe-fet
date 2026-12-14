/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdint.h>

/* Wire fields may be unaligned. Callers validate their enclosing message. */
static inline uint16_t read_le16(const uint8_t *data) {
    const uint16_t ret = (uint16_t)(data[0] | ((uint16_t)data[1] << 8));

    return ret;
}

static inline uint32_t read_le32(const uint8_t *data) {
    const uint32_t ret = (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);

    return ret;
}

static inline void write_le16(uint8_t *data, uint16_t value) {
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8);
}

static inline void write_le32(uint8_t *data, uint32_t value) {
    unsigned i;

    for (i = 0; i < sizeof(value); i++) {
        data[i] = (uint8_t)(value >> (8u * i));
    }
}
