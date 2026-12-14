/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "dap_queue.h"
#include <string.h>

bool dap_queue_push(struct dap_queue *q, const uint8_t *data, size_t size, uint32_t abort_epoch) {
    bool ret = false;
    struct dap_packet *packet;

    if (size && (size <= PROBE_PACKET_SIZE) && (q->count != PROBE_MAX_OUTSTANDING)) {
        packet = &q->packets[(q->head + q->count) % PROBE_MAX_OUTSTANDING];
        packet->size = (uint8_t)size;
        packet->abort_epoch = abort_epoch;
        memcpy(packet->data, data, size);
        q->count++;
        /* The host reserves a buffer for the non-QueueCommands terminator.
         * Buffer pressure must never execute a deferred operation early. */

        if (data[0] != ID_DAP_QueueCommands) {
            q->ready = q->count;
        }

        ret = true;
    }

    return ret;
}

bool dap_queue_pop(struct dap_queue *q, struct dap_packet *packet) {
    bool ret = false;

    if (q->ready) {
        *packet = q->packets[q->head];
        q->head = (q->head + 1u) % PROBE_MAX_OUTSTANDING;
        q->count--;
        q->ready--;

        if (packet->data[0] == ID_DAP_QueueCommands) {
            packet->data[0] = ID_DAP_ExecuteCommands;
        }

        ret = true;
    }

    return ret;
}
