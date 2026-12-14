/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TI_CALIBRATION_SHORT_US 20000u
#define TI_CALIBRATION_LONG_US 60000u
#define TI_CALIBRATION_DCO_BYTES 48u
#define TI_CALIBRATION_FLL_BYTES 58u
/* Each sample restarts TI's counter funclet at the same clock setting. */
typedef bool (*ti_calibration_sample_fn)(void *ctx, uint32_t hold_us, uint32_t *counter, uint32_t *elapsed_us);
uint32_t ti_calibration_measure(ti_calibration_sample_fn sample, void *ctx);
