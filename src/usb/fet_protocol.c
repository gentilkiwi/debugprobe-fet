/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "fet_protocol.h"
#include "probe_endian.h"
#include <string.h>

static size_t padded_size(uint8_t n) {
    size_t ret;

    ret = ((size_t)n + 2u) & ~(size_t)1u;
    return ret;
}

void fet_rx_reset(struct fet_rx *rx) {
    rx->used = rx->expected = 0;
}

bool fet_rx_push(struct fet_rx *rx, uint8_t byte, uint32_t now) {
    bool ret = true;

    if (!rx->used || (rx->used != rx->expected)) {
        if (!rx->used) {
            rx->started = now;
            rx->expected = padded_size(byte);
        }

        rx->packet[rx->used++] = byte;
        ret = rx->used == rx->expected;
    }

    return ret;
}

bool fet_rx_expired(const struct fet_rx *rx, uint32_t now) {
    bool ret;

    ret = rx->used && (rx->used != rx->expected) && ((uint32_t)(now - rx->started) >= FET_RX_TIMEOUT_US);
    return ret;
}

void fet_session_reset(struct fet_session *session) {
    const struct fet_backend backend = session->backend;
    memset(session, 0, sizeof(*session));
    session->backend = backend;

    if (backend.reset) {
        backend.reset(backend.ctx);
    }
}

void fet_session_init(struct fet_session *session, const struct fet_backend *backend) {
    memset(session, 0, sizeof(*session));

    if (backend) {
        session->backend = *backend;
    }
}

size_t fet_response(uint8_t type, uint8_t id, uint8_t sequence, const uint8_t *data, size_t count, uint8_t out[FET_RESPONSE_MAX]) {
    size_t ret = 0;
    size_t padded;
    uint16_t checksum;
    size_t i;

    if (count <= FET_PAYLOAD_MAX) {
        out[0] = (uint8_t)(3u + count);
        out[1] = type;
        out[2] = id;
        out[3] = sequence;

        if (count) {
            memcpy(out + 4, data, count);
        }

        padded = padded_size(out[0]);

        if (!(out[0] & 1u)) {
            out[padded - 1] = 0;
        }

        checksum = 0xffffu;

        for (i = 0; i < padded; i += 2) {
            checksum ^= read_le16(out + i);
        }

        write_le16(out + padded, checksum);
        ret = padded + 2;
    }

    return ret;
}

size_t fet_exception(uint8_t id, uint16_t error, uint8_t out[FET_RESPONSE_MAX]) {
    size_t ret;
    uint8_t data[sizeof(error)];

    write_le16(data, error);
    ret = fet_response(FET_RESP_EXCEPTION, id & ~FET_ID_MORE, 0, data, sizeof(data), out);
    return ret;
}

bool fet_reserved_baud(uint32_t baud) {
    bool ret = false;

    switch (baud) {
    case 8001:
    case 9601:
    case 9602:
    case 9620:
    case 9621:
    case 9622:
    case 9623:
    case 9624:
    case 9625:
    case 100000:
    case 100001:
    case 100002:
    case 400000:
    case 400001:
    case 400002:
        ret = true;
        break;
    default:
        break;
    }

    return ret;
}
