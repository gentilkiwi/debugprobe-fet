/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include "probe.h"
struct dap_packet {
    uint32_t abort_epoch;
    uint8_t size, data[PROBE_PACKET_SIZE];
};
/* Core-0 only. Includes short USB packet boundaries and abort generation. */
struct dap_queue {
    struct dap_packet packets[PROBE_MAX_OUTSTANDING];
    unsigned head, count, ready;
};
bool dap_queue_push(struct dap_queue *q, const uint8_t *data, size_t size, uint32_t abort_epoch);
bool dap_queue_pop(struct dap_queue *q, struct dap_packet *packet);
