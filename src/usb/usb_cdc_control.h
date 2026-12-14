/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include "tusb.h"

/* Core 0 submits accepted controls to the single target worker, in USB order.
 * A false result leaves the queue and the accepted line coding unchanged. */
bool usb_cdc_submit_format(const cdc_line_coding_t *coding);
bool usb_cdc_submit_break(uint16_t duration_ms);
/* Core 0 reconciles a cancelled generation after the worker publishes its
 * retained console format. An in-flight new SET_LINE_CODING remains intact. */
void usb_cdc_restore_format(const cdc_line_coding_t *coding);
