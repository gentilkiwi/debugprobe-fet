/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "calibration.h"

uint32_t ti_calibration_measure(ti_calibration_sample_fn sample, void *ctx) {
    uint32_t first_count, first_time, last_count, last_time;
    uint64_t cycles, hz;
    uint32_t ret = 0;

    if (sample(ctx, TI_CALIBRATION_SHORT_US, &first_count, &first_time) && sample(ctx, TI_CALIBRATION_LONG_US, &last_count, &last_time) && (last_time > first_time) && (last_count > first_count)) {
        /* TI's counter loop takes three target cycles. Taking a difference removes
         * fixed funclet setup and probe resynchronization overhead; at slow SBW
         * rates the latter cannot be ignored as it was on the original FET.
         * Both counts must fit one non-wrapping target-counter interval. */
        cycles = (uint64_t)(last_count - first_count) * 3u;
        hz = cycles * 1000000u / (last_time - first_time);

        if (hz <= UINT32_MAX) {
            ret = (uint32_t)hz;
        }
    }

    return ret;
}
