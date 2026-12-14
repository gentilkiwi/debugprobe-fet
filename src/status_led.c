/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "status_led.h"
#include "pico/stdlib.h"
#include "hardware/sync.h"

/* One core-1 writer, one core-0 reader. Aligned 32-bit accesses and barriers
 * publish a coherent pair without locks, retries or access to worker objects. */
static struct {
    volatile uint32_t sequence, epoch, status;
} target;

#ifdef PICO_DEFAULT_LED_PIN
static const struct {
    uint32_t status;
    unsigned pin;
} leds[] = {
    {PROBE_LED_USB, PICO_DEFAULT_LED_PIN},
#ifdef RASPBERRYPI_DEBUG_PROBE
    {PROBE_STATUS_CONNECTED, DEBUG_PROBE_DAP_CONNECTED_LED_PIN},
    {PROBE_STATUS_RUNNING, DEBUG_PROBE_DAP_RUNNING_LED_PIN},
    {PROBE_LED_UART_RX, DEBUG_PROBE_UART_RX_LED_PIN},
    {PROBE_LED_UART_TX, DEBUG_PROBE_UART_TX_LED_PIN},
#endif
};
static uint32_t previous;
#endif

void status_led_publish(uint32_t epoch, uint32_t status) {
    if ((target.epoch != epoch) || (target.status != status)) {
        target.sequence++;
        __dmb();
        target.epoch = epoch;
        target.status = status;
        __dmb();
        target.sequence++;
    }
}

uint32_t status_led_read(uint32_t epoch) {
    uint32_t ret = 0;
    const uint32_t sequence = target.sequence;
    uint32_t observed_epoch, status;

    if (!(sequence & 1u)) {
        __dmb();
        observed_epoch = target.epoch;
        status = target.status;
        __dmb();

        if ((sequence == target.sequence) && (observed_epoch == epoch)) {
            ret = status;
        }
    }

    return ret;
}

void status_led_init(void) {
#ifdef PICO_DEFAULT_LED_PIN
    unsigned i;

    previous = 0;

    for (i = 0; i < count_of(leds); i++) {
        gpio_init(leds[i].pin);
        gpio_put(leds[i].pin, false);
        gpio_set_dir(leds[i].pin, GPIO_OUT);
    }
#endif
}

void status_led_poll(bool usb_ready, uint32_t status) {
#ifdef PICO_DEFAULT_LED_PIN
    uint32_t changed;
    unsigned i;

    status &= ~PROBE_LED_USB;

    /* Official Debug Probe toggles its USB LED on each ready USB iteration. */

    if (usb_ready && !(previous & PROBE_LED_USB)) {
        status |= PROBE_LED_USB;
    }

    if (!usb_ready) {
        status = 0;
    }

    changed = previous ^ status;

    for (i = 0; i < count_of(leds); i++) {
        if (changed & leds[i].status) {
            gpio_put(leds[i].pin, (status & leds[i].status) != 0);
        }
    }

    previous = status;
#else
    /* Wireless boards have no direct GPIO LED; the four delivered profiles do. */
    (void)usb_ready;
    (void)status;
#endif
}
