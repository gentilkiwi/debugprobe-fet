/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdbool.h>
#include <stdint.h>
/* One allocation until deinit; failure leaves existing resources untouched. */
bool jtag_pio_init(void);
void jtag_pio_deinit(void);
void jtag_pio_start(void);
void jtag_pio_start_arm(void);
/* Stop the SM without changing shared GPIOs or the target UART hold. */
void jtag_pio_stop(void);
void jtag_pio_release(void);
bool jtag_pio_cycle(void *ctx, uint32_t word, bool *tdo);
bool jtag_pio_batch(void *ctx, const uint8_t *words, unsigned count, uint8_t *tdo);
bool jtag_pio_tclk(void *ctx, bool high);
bool jtag_pio_speed(void *ctx, uint32_t hz);
bool jtag_pio_arm_speed(uint32_t hz);
bool jtag_pio_pins(uint16_t mask, uint16_t values);
