/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "usb_recovery.h"
#include "usb_layout.h"
#include "pico/stdlib.h"
#include "pico/usb_reset.h"
#include <string.h>

#if PICO_RP2040
#include "hardware/structs/usb.h"
#define USB_SOF_SAMPLE_US 500000u
#define USB_SOF_STALE_SAMPLES 3u
#endif

#define USB_RECONNECT_US 10000u

enum recovery_state {
    RECOVERY_IDLE,
    RECOVERY_REQUESTED,
    RECOVERY_WAIT_TARGET,
    RECOVERY_DETACHED,
    RECOVERY_REBOOTING
};

static enum recovery_state state;
static tusb_control_request_t reboot_request, staged_request;
static bool opened, receiving, reboot;
static uint8_t reboot_port;
static uint32_t detached_at;

#if PICO_RP2040
static uint32_t sampled_at;
static uint16_t previous_sof;
static unsigned equal_samples;
#endif

void usb_recovery_init(void) {
    usb_reset_interface_init();
    usb_recovery_reset(0);
}

void usb_recovery_reset(uint8_t rhport) {
    receiving = false;

    /* A status-ACKed reboot survives a subsequent bus reset while core 1
     * releases its pins. Keep the SDK interface number until it executes. */

    if (!reboot) {
        opened = false;
        usb_reset_interface_reset(rhport);
    }

#if PICO_RP2040
    equal_samples = 0;
#endif
}

uint16_t usb_recovery_open(uint8_t rhport, const tusb_desc_interface_t *descriptor, uint16_t max_length) {
    uint16_t ret = 0;

    if ((descriptor->bInterfaceNumber == PROBE_USB_RESET_INTERFACE) && !descriptor->bAlternateSetting && !descriptor->bNumEndpoints) {
        ret = usb_reset_interface_open(rhport, descriptor, max_length);

        if (ret) {
            opened = true;
        }
    }

    return ret;
}

bool usb_recovery_control(uint8_t rhport, uint8_t stage, const tusb_control_request_t *request) {
    bool ret = false;
    bool valid_value = false;

    if (stage == CONTROL_STAGE_SETUP) {
        receiving = false;
    }

    if (request->bRequest == RESET_REQUEST_BOOTSEL) {
        /* SDK fields: interface mask, LED polarity, LED-present and LED GPIO. */
        valid_value = !(request->wValue & 0x7cu) && (!(request->wValue & 0x100u) || ((request->wValue >> 9) < NUM_BANK0_GPIOS));
    } else if (request->bRequest == RESET_REQUEST_FLASH) {
        valid_value = request->wValue == 0;
    }

    if (opened && (state == RECOVERY_IDLE) && (request->bmRequestType == 0x21) && (request->wIndex == PROBE_USB_RESET_INTERFACE) && !request->wLength && valid_value) {
        if (stage == CONTROL_STAGE_SETUP) {
            staged_request = *request;
            reboot_port = rhport;
            receiving = tud_control_status(rhport, request);
            ret = receiving;
        } else if ((stage == CONTROL_STAGE_ACK) && receiving && (rhport == reboot_port) && !memcmp(request, &staged_request, sizeof(staged_request))) {
            receiving = false;
            reboot_request = staged_request;
            reboot = true;
            state = RECOVERY_REQUESTED;
            ret = true;
        }
    }

    return ret;
}

#if PICO_RP2040
static bool sof_stalled(uint32_t now) {
    bool ret = false;
    uint16_t sof;
    uint32_t elapsed;

    if (!tud_connected() || tud_suspended()) {
        equal_samples = 0;
    } else {
        elapsed = now - sampled_at;

        if (!equal_samples || (elapsed >= USB_SOF_SAMPLE_US)) {
            sof = usb_hw->sof_rd & USB_SOF_RD_BITS;

            /* A long CPU pause cannot establish that the bus stopped: the
             * 11-bit SOF number may have wrapped while we were not sampling. */

            if (!equal_samples || (elapsed >= 2u * USB_SOF_SAMPLE_US) || (sof != previous_sof)) {
                equal_samples = 1;
            } else {
                equal_samples++;
            }

            previous_sof = sof;
            sampled_at = now;
            ret = equal_samples >= USB_SOF_STALE_SAMPLES;
        }
    }

    return ret;
}
#endif

bool usb_recovery_poll(bool target_idle) {
    bool ret = false;
    const uint32_t now = time_us_32();

#if PICO_RP2040
    if ((state == RECOVERY_IDLE) && sof_stalled(now)) {
        state = RECOVERY_REQUESTED;
    }
#endif

    if (state == RECOVERY_REQUESTED) {
        state = RECOVERY_WAIT_TARGET;
        ret = true;
    } else if ((state == RECOVERY_WAIT_TARGET) && target_idle) {
        if (reboot) {
            state = RECOVERY_REBOOTING;
            usb_reset_interface_control_xfer_cb(reboot_port, CONTROL_STAGE_SETUP, &reboot_request);
        } else {
            tud_deinit(0);
            detached_at = now;
            state = RECOVERY_DETACHED;
        }
    } else if ((state == RECOVERY_DETACHED) && ((uint32_t)(now - detached_at) >= USB_RECONNECT_US)) {
        if (tud_init(0)) {
            state = RECOVERY_IDLE;
        }
    }

    return ret;
}

bool usb_recovery_active(void) {
    const bool ret = state != RECOVERY_IDLE;

    return ret;
}
