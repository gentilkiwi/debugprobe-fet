/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "probe_endian.h"
#include "fet_protocol.h"
#include <string.h>

static size_t acknowledge(uint8_t id, uint16_t value, uint8_t *out) {
    size_t ret;
    uint8_t data[sizeof(value)];

    write_le16(data, value);
    ret = fet_response(FET_RESP_ACK, id & FET_ID_MASK, 0, data, sizeof(data), out);
    return ret;
}

static size_t next_data(struct fet_session *s, uint32_t now, uint8_t *out) {
    bool more;
    uint8_t id;
    size_t ret, n = s->output_size - s->output_pos;

    if (n > FET_DATA_CHUNK) {
        n = FET_DATA_CHUNK;
    }

    more = (s->output_pos + n < s->output_size) || s->response_more;
    id = s->response_id;

    if (more) {
        id |= FET_ID_MORE;
    }

    ret = fet_response(FET_RESP_DATA, id, s->response_sequence, s->output + s->output_pos, n, out);
    s->output_pos += n;
    s->awaiting_ack = true;
    s->sent_at = now;
    return ret;
}

static void abort_transaction(struct fet_session *s, bool discard) {
    fet_session_reset(s);
    /* A continuation has no HAL index of its own. Do not reinterpret its data
     * as a new command after a timeout, even if it arrives much later. */
    s->discarding_fragments = discard;
}

size_t fet_receive_timeout(struct fet_session *s, uint8_t id, uint8_t out[FET_RESPONSE_MAX]) {
    size_t ret;

    if (s->awaiting_ack || s->receiving_fragments) {
        abort_transaction(s, s->receiving_fragments || s->discarding_fragments);
    }

    ret = fet_exception(id, FET_ERR_RX_TIMEOUT, out);
    return ret;
}

static void expire_fragments(struct fet_session *s, uint32_t now) {
    if (s->receiving_fragments && ((uint32_t)(now - s->sent_at) >= FET_FRAGMENT_TIMEOUT_US)) {
        abort_transaction(s, true);
    }
}

static void discard_response(struct fet_session *s) {
    s->awaiting_ack = false;
    s->response_more = false;
    s->response_id = 0;
    s->response_sequence = 0;
    s->output_size = 0;
    s->output_pos = 0;

    if (s->backend.discard_response) {
        s->backend.discard_response(s->backend.ctx);
    }
}

static size_t register_loop(struct fet_session *s, uint8_t command, uint8_t id, const uint8_t *data, size_t n, uint8_t *out) {
    uint16_t index, error = 0;
    struct fet_loop *loop;
    unsigned i;
    size_t ret;

    if ((n < 2) || (n - 2 > FET_LOOP_INPUT_MAX) || (id & FET_ID_MORE)) {
        error = FET_ERR_RX_LENGTH;
    } else {
        index = read_le16(data);

        if (!s->backend.loop_allowed || !s->backend.loop_allowed(s->backend.ctx, index)) {
            error = FET_ERR_NOT_IMPLEMENTED;
        } else {
            for (i = 0; i < FET_LOOP_COUNT; i++) {
                if (s->loops[i].used && (s->loops[i].id == (id | FET_ID_ASYNC))) {
                    error = FET_ERR_MSGID;
                    break;
                }
            }

            if (!error) {
                error = FET_ERR_TX_NO_BUFFER;

                for (i = 0; i < FET_LOOP_COUNT; i++) {
                    loop = &s->loops[i];

                    if (!loop->used) {
                        *loop = (struct fet_loop){.used = true, .once = command == FET_CMD_EXECUTELOOP, .id = id | FET_ID_ASYNC, .size = (uint8_t)(n - 2), .index = index};
                        memcpy(loop->input, data + 2, n - 2);
                        error = 0;
                        break;
                    }
                }
            }
        }
    }

    if (error) {
        ret = fet_exception(id, error, out);
    } else {
        ret = acknowledge(id, 1, out);
    }

    return ret;
}

static size_t process_ack(struct fet_session *s, uint8_t id, const uint8_t *data, size_t n, uint32_t now, uint8_t *out) {
    bool sequence_ok, ready = true;
    struct fet_result result;
    uint16_t error;
    size_t ret = 0;

    if (s->response_sequence) {
        sequence_ok = (n == 1) && (data[0] == s->response_sequence);
    } else {
        sequence_ok = (n == 0) || ((n == 1) && !data[0]);
    }

    if (s->awaiting_ack && (id == s->response_id) && sequence_ok) {
        s->awaiting_ack = false;

        if (s->output_pos == s->output_size) {
            ready = s->response_more;

            if (ready) {
                s->response_more = false;

                if (!s->backend.resume) {
                    abort_transaction(s, s->receiving_fragments);
                    ret = fet_exception(id, FET_ERR_NOT_IMPLEMENTED, out);
                    ready = false;
                } else {
                    result = s->backend.resume(s->backend.ctx, s->output, sizeof(s->output));

                    if (s->backend.now_us) {
                        now = s->backend.now_us(s->backend.ctx);
                    }

                    if ((result.status != 0) || (result.type != FET_RESP_DATA) || (result.size > sizeof(s->output))) {
                        abort_transaction(s, s->receiving_fragments);
                        error = FET_ERR_TX_NO_BUFFER;

                        if (result.status < 0) {
                            error = (uint16_t)result.status;
                        }

                        ret = fet_exception(id, error, out);
                        ready = false;
                    } else {
                        s->output_size = result.size;
                        s->output_pos = 0;
                        s->response_more = s->backend.more && s->backend.more(s->backend.ctx);
                    }
                }
            }
        }

        if (ready) {
            if (s->response_sequence == 255) {
                s->response_sequence = 1;
            } else {
                s->response_sequence++;
            }

            ret = next_data(s, now, out);
        }
    }

    return ret;
}

static size_t execute_command(struct fet_session *s, uint8_t command, uint8_t id, const uint8_t *data, size_t n, uint32_t now, uint8_t *out) {
    uint16_t index = 0, flags = FET_STREAM_NEW | FET_STREAM_LAST, error;
    bool ready = true;
    struct fet_result result;
    size_t ret = 0;

    if (command == FET_CMD_EXECUTE) {
        if (s->discarding_fragments) {
            s->discarding_fragments = (id & FET_ID_MORE) != 0;
            s->sent_at = now;
            ret = fet_exception(id, FET_ERR_NOT_IMPLEMENTED, out);
            ready = false;
        } else if (s->receiving_fragments) {
            index = s->fragment_index;
            flags = 0;
        } else if (n < 2) {
            ret = fet_exception(id, FET_ERR_RX_LENGTH, out);
            ready = false;
        } else {
            index = read_le16(data);
            data += 2;
            n -= 2;
            flags = FET_STREAM_NEW;
        }

        if (ready) {
            if (!(id & FET_ID_MORE)) {
                flags |= FET_STREAM_LAST;
            }

            s->fragment_index = index;
            s->receiving_fragments = (id & FET_ID_MORE) != 0;
            s->sent_at = now;
        }
    } else if (id & FET_ID_MORE) {
        ret = fet_exception(id, FET_ERR_NOT_IMPLEMENTED, out);
        ready = false;
    }

    if (ready) {
        result = s->backend.execute(s->backend.ctx, command, index, flags, data, n, s->output, sizeof(s->output));

        if (s->backend.now_us) {
            now = s->backend.now_us(s->backend.ctx);
        }

        s->sent_at = now; /* Transaction age starts after target execution. */

        if ((result.status < 0) || (result.size > sizeof(s->output)) || ((result.type != FET_RESP_DATA) && (result.size > FET_PAYLOAD_MAX))) {
            if ((command == FET_CMD_EXECUTE) && (s->receiving_fragments || !(flags & FET_STREAM_NEW))) {
                abort_transaction(s, s->receiving_fragments);
            }

            error = FET_ERR_TX_NO_BUFFER;

            if (result.status < 0) {
                error = (uint16_t)result.status;
            }

            ret = fet_exception(id, error, out);
        } else if (result.status > 0) {
            if ((command == FET_CMD_EXECUTE) && (index == 0) && (n == 1) && (data[0] == FET_ZERO_PUC_RESET)) {
                fet_session_reset(s);
            }

            ret = acknowledge(id, (uint16_t)result.status, out);
        } else if (result.type != FET_RESP_DATA) {
            ret = fet_response(result.type, id & FET_ID_MASK, 0, s->output, result.size, out);
        } else {
            s->response_id = id & FET_ID_MASK;
            s->output_size = result.size;
            s->output_pos = 0;
            s->response_more = s->backend.more && s->backend.more(s->backend.ctx);
            s->response_sequence = 0;

            if ((result.size > FET_DATA_CHUNK) || s->response_more) {
                s->response_sequence = 1;
            }

            ret = next_data(s, now, out);
        }
    }

    return ret;
}

size_t fet_process(struct fet_session *s, const uint8_t *request, size_t size, uint32_t now, uint8_t out[FET_RESPONSE_MAX]) {
    uint8_t command, id;
    const uint8_t *data;
    size_t n, ret = 0;
    unsigned i;
    bool duplicate;
    struct fet_loop *loop;

    if (!request || (size < 4) || (size > FET_REQUEST_MAX)) {
        if (s->receiving_fragments) {
            abort_transaction(s, true);
        }

        ret = fet_exception(0, FET_ERR_RX_LENGTH, out);
    } else {
        command = request[1];
        id = request[2];

        if ((request[0] < 3) || (size != (((size_t)request[0] + 2u) & ~(size_t)1))) {
            if (s->receiving_fragments) {
                abort_transaction(s, true);
            }

            ret = fet_exception(id, FET_ERR_RX_LENGTH, out);
        } else {
            data = request + 4;
            n = request[0] - 3u;

            if (((command == FET_RESP_EXCEPTION) || (command == FET_CMD_COMRESET)) && !id) {
                if (n) {
                    ret = fet_exception(0, FET_ERR_RX_LENGTH, out);
                } else {
                    fet_session_reset(s);
                }
            } else {
                expire_fragments(s, now);

                if (command == FET_RESP_ACK) {
                    ret = process_ack(s, id, data, n, now, out);
                } else if (command != FET_RESP_EXCEPTION) {
                    if (!(id & FET_ID_MASK) || (id & FET_ID_ASYNC)) {
                        ret = fet_exception(id, FET_ERR_MSGID, out);
                    } else if (s->awaiting_ack && ((uint32_t)(now - s->sent_at) < FET_RESPONSE_RECLAIM_US)) {
                        ret = fet_exception(id, FET_ERR_TX_NO_BUFFER, out);
                    } else {
                        /* Event ACK IDs must not alias a synchronous DATA response. */
                        duplicate = false;

                        for (i = 0; i < FET_LOOP_COUNT; i++) {
                            if (s->loops[i].used && ((s->loops[i].id & FET_ID_MASK) == (id & FET_ID_MASK))) {
                                if (s->receiving_fragments) {
                                    abort_transaction(s, true);
                                }

                                duplicate = true;
                                break;
                            }
                        }

                        if (!duplicate && s->awaiting_ack) {
                            discard_response(s);
                        }

                        if (duplicate) {
                            ret = fet_exception(id, FET_ERR_MSGID, out);
                        } else if ((s->receiving_fragments || s->discarding_fragments) && (command != FET_CMD_EXECUTE)) {
                            /* Only explicit COMRESET may interrupt a fragmented write. */
                            ret = fet_exception(id, FET_ERR_TX_NO_BUFFER, out);
                        } else if (!s->backend.execute) {
                            ret = fet_exception(id, FET_ERR_NOT_IMPLEMENTED, out);
                        } else if (command == FET_CMD_KILL_ALL) {
                            memset(s->loops, 0, sizeof(s->loops));
                            ret = acknowledge(id, 1, out);
                        } else if ((command == FET_CMD_KILL) || (command == FET_CMD_PAUSE_LOOP) || (command == FET_CMD_RESUME_LOOP)) {
                            if (n != 3) {
                                ret = fet_exception(id, FET_ERR_RX_LENGTH, out);
                            } else {
                                for (i = 0; i < FET_LOOP_COUNT; i++) {
                                    loop = &s->loops[i];

                                    if (loop->used && (!data[2] || (loop->id == (data[2] | FET_ID_ASYNC)))) {
                                        if (command == FET_CMD_KILL) {
                                            loop->used = false;
                                        } else if (data[2]) {
                                            loop->paused = command == FET_CMD_PAUSE_LOOP;
                                        }
                                    }
                                }

                                ret = acknowledge(id, 1, out);
                            }
                        } else if ((command == FET_CMD_EXECUTELOOP) || (command == FET_CMD_EXECUTEEVER)) {
                            ret = register_loop(s, command, id, data, n, out);
                        } else {
                            ret = execute_command(s, command, id, data, n, now, out);
                        }
                    }
                }
            }
        }
    }

    return ret;
}

size_t fet_poll(struct fet_session *s, uint32_t now, uint8_t out[FET_RESPONSE_MAX]) {
    unsigned i;
    struct fet_loop *loop;
    struct fet_result result;
    uint16_t error;
    size_t ret = 0;

    if (s->backend.execute) {
        expire_fragments(s, now);

        if (!s->awaiting_ack && !s->receiving_fragments && !s->discarding_fragments && ((uint32_t)(now - s->last_poll) >= FET_LOOP_PERIOD_US)) {
            s->last_poll = now;

            for (i = 0; i < FET_LOOP_COUNT; i++) {
                loop = &s->loops[s->next_loop++ % FET_LOOP_COUNT];

                if (loop->used && !loop->paused) {
                    result = s->backend.execute(s->backend.ctx, FET_CMD_EXECUTE, loop->index, FET_STREAM_NEW | FET_STREAM_LAST, loop->input, loop->size, s->output, FET_DATA_CHUNK);

                    if (s->backend.now_us) {
                        s->last_poll = s->backend.now_us(s->backend.ctx);
                    }

                    if (result.status != 2) { /* TI's no-event sentinel. */
                        if ((result.status < 0) || (result.size > FET_DATA_CHUNK)) {
                            loop->used = false;
                            error = FET_ERR_TX_NO_BUFFER;

                            if (result.status < 0) {
                                error = (uint16_t)result.status;
                            }

                            ret = fet_exception(loop->id, error, out);
                        } else if (result.size) {
                            if (loop->once) {
                                loop->used = false;
                            }

                            /* Event ACKs never own the synchronous response buffer. */
                            ret = fet_response(FET_RESP_DATA, loop->id, 0, s->output, result.size, out);
                        }
                    }

                    break;
                }
            }
        }
    }

    return ret;
}
