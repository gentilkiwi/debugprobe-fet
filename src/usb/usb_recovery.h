/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include "tusb.h"

/* TinyUSB app-driver wrappers retain the SDK reset protocol. Core 0 owns all
 * state; control requests are committed only after their status ACK. */
void usb_recovery_init(void);
void usb_recovery_reset(uint8_t rhport);
uint16_t usb_recovery_open(uint8_t rhport, const tusb_desc_interface_t *descriptor, uint16_t max_length);
bool usb_recovery_control(uint8_t rhport, uint8_t stage, const tusb_control_request_t *request);

/* Poll returns true once to request session cancellation. The caller must
 * advance its generation before calling again; target_idle acknowledges that
 * core 1 has released the target and flushed the previous generation. */
bool usb_recovery_poll(bool target_idle);
bool usb_recovery_active(void);
