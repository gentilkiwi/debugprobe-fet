/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdbool.h>
#include <stdint.h>
/* Allocate once; failed initialization releases any partial allocation. */
bool swd_pio_init(void);
void swd_pio_start(void);
/* Stop the SM without changing shared GPIOs. */
void swd_pio_stop(void);
void swd_pio_release(void);
bool swd_pio_speed(uint32_t hz);
bool swd_pio_sequence(void *ctx, bool input, unsigned count, uint64_t *data);
bool swd_pio_flush(void *ctx, bool park);
bool swd_pio_pins(uint8_t mask, uint8_t value);
