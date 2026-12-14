/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SWO_BUFFER_SIZE 4096u

struct swo_capture {
    uint8_t status;
    uint32_t count, index, timestamp;
};

/* Core 1 owns these calls and the UART IRQ. Reading status acknowledges only
 * the reported errors; stopping preserves unread data, starting clears it.
 * read() returns at most capacity bytes and the status before consuming them. */
struct swo_io {
    void (*reset)(void);
    bool (*mode)(bool enable);
    uint32_t (*baudrate)(uint32_t requested);
    bool (*control)(bool start);
    void (*snapshot)(struct swo_capture *capture, bool clear_errors);
    size_t (*read)(uint8_t *data, size_t capacity, struct swo_capture *capture);
};

/* Initializes the core 1 IRQ without configuring target pins. NULL on boards
 * without a dedicated SWO input; the returned callback table is immutable. */
const struct swo_io *swo_uart_init(void);
