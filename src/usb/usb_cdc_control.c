/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "usb_cdc_control.h"
#include "usb_layout.h"
#include "usb_recovery.h"
#include "uart_autobaud.h"
#include "pico/usb_reset.h"
#include "device/usbd_pvt.h"
#include <string.h>

static cdc_line_coding_t accepted, pending;
static bool receiving;

void usb_cdc_restore_format(const cdc_line_coding_t *coding) {
    accepted = *coding;
}

static void init(void) {
    if (!accepted.bit_rate) {
        accepted = (cdc_line_coding_t){.bit_rate = 115200, .data_bits = 8};
    }

    receiving = false;
}

static void reset(uint8_t rhport) {
    (void)rhport;
    receiving = false;
    /* Like builtin CDC, retain the accepted coding across a bus reset. */
}

static bool control(uint8_t rhport, uint8_t stage, const tusb_control_request_t *request) {
    bool ret = false;

    if (stage == CONTROL_STAGE_SETUP) {
        receiving = false;
    }

    if (request->wIndex != PROBE_USB_UART_INTERFACE) {
        ret = cdcd_control_xfer_cb(rhport, stage, request);
    } else {
        switch (request->bRequest) {
        case CDC_REQUEST_SET_LINE_CODING:

            if ((request->bmRequestType == 0x21) && !request->wValue && (request->wLength == sizeof(pending))) {
                if (stage == CONTROL_STAGE_SETUP) {
                    /* A short OUT packet leaves an invalid data_bits field. */
                    memset(&pending, 0xff, sizeof(pending));
                    receiving = true;
                    ret = tud_control_xfer(rhport, request, &pending, sizeof(pending));
                } else if (stage == CONTROL_STAGE_DATA) {
                    if (receiving) {
                        receiving = false;

                        if ((pending.bit_rate >= 1200) && (pending.bit_rate <= 1000000) && (pending.data_bits >= 5) && (pending.data_bits <= 8) && (pending.parity <= 2) && ((pending.stop_bits == 0) || (pending.stop_bits == 2)) && ((pending.bit_rate != UART_AUTOBAUD_REQUEST) || ((pending.data_bits == 8) && !pending.parity && !pending.stop_bits)) && usb_cdc_submit_format(&pending)) {
                            accepted = pending;
                            ret = true;
                        }
                    }
                } else {
                    ret = true;
                }
            }

            break;
        case CDC_REQUEST_GET_LINE_CODING:

            if ((request->bmRequestType == 0xa1) && !request->wValue && (request->wLength == sizeof(accepted))) {
                ret = (stage != CONTROL_STAGE_SETUP) || tud_control_xfer(rhport, request, &accepted, sizeof(accepted));
            }

            break;
        case CDC_REQUEST_SEND_BREAK:

            if ((request->bmRequestType == 0x21) && !request->wLength) {
                ret = (stage != CONTROL_STAGE_SETUP) || (usb_cdc_submit_break(request->wValue) && tud_control_status(rhport, request));
            }

            break;
        case CDC_REQUEST_SET_CONTROL_LINE_STATE:

            if ((request->bmRequestType == 0x21) && !request->wLength && !(request->wValue & ~3u)) {
                if ((stage != CONTROL_STAGE_SETUP) || (request->wValue & 1u) || usb_cdc_submit_break(0)) {
                    ret = cdcd_control_xfer_cb(rhport, stage, request);
                }
            }

            break;
        default:
            ret = cdcd_control_xfer_cb(rhport, stage, request);
            break;
        }
    }

    return ret;
}

/* App drivers take precedence over builtin drivers. Builtin CDC still owns
 * its initialization, reset, deinitialization and endpoint state exactly once.
 * Only target-UART controls are intercepted; all CDC data paths are delegated.
 * Acceptance is at DATA (coding) or SETUP (BREAK/close), before status ACK: a
 * later host abort of that status does not undo an already accepted command. */
const usbd_class_driver_t *usbd_app_driver_get_cb(uint8_t *count) {
    static const usbd_class_driver_t drivers[] = {
        {.name = "UART controls", .init = init, .reset = reset, .open = cdcd_open, .control_xfer_cb = control, .xfer_cb = cdcd_xfer_cb},
        {.name = "Reset", .init = usb_recovery_init, .reset = usb_recovery_reset, .open = usb_recovery_open, .control_xfer_cb = usb_recovery_control, .xfer_cb = usb_reset_interface_xfer_cb}};
    const usbd_class_driver_t *const ret = drivers;

    *count = sizeof(drivers) / sizeof(drivers[0]);
    return ret;
}
