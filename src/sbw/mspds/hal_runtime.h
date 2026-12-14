/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include "sbw/msp430_link.h"
#include "usb/fet_protocol.h"
#include <stddef.h>
#include <stdint.h>
#define TI_HAL_TIMEOUT_US 120000000u
#define TI_HAL_EXTERNAL_MV 3300u /* Configured external supply; no ADC measurement. */
enum ti_hal_error {
    TI_HAL_UNSUPPORTED = (int16_t)FET_ERR_NOT_IMPLEMENTED,
    TI_HAL_BAD_INPUT = (int16_t)FET_ERR_RX_LENGTH,
    /* Local fault causes only. The FET backend converts these to official TI
     * errors after the runtime has applied its fault-specific cleanup. */
    TI_HAL_IO_ERROR = -32000,
    TI_HAL_CANCELLED = -31999,
    TI_HAL_BUSY = -31998,
    TI_HAL_TIMEOUT = -31997,
    TI_HAL_OUTPUT_FULL = -31996
};
struct ti_hal_platform {
    void *ctx;
    uint32_t (*now_us)(void *ctx);
    bool (*cancelled)(void *ctx);
    void (*delay_us)(void *ctx, uint32_t delay);
};
struct ti_hal_result {
    int16_t status;
    size_t size;
    uint8_t type;
};
void ti_hal_init(struct probe *probe, const struct ti_hal_platform *platform);
void ti_hal_reset(void);
/* Nonzero input size or output capacity requires its corresponding buffer. */
struct ti_hal_result ti_hal_execute(uint16_t index, uint16_t flags, const uint8_t *input, size_t size, uint8_t *output, size_t capacity);
bool ti_hal_supported(uint16_t index);
void ti_hal_checkpoint(void);
_Noreturn void ti_hal_fail(int16_t error);
struct msp430_link *ti_hal_link(void);
void ti_hil_init(void);
void ti_arm_reset(void);
bool ti_arm_finish(struct probe *probe, bool transferred);
void ti_hal_delay(uint32_t us);
uint32_t ti_hal_micros(void);
