/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include "probe_identity.h"
#include "usb_layout.h"
#include "pico/unique_id.h"
#include "pico/usb_reset.h"
#include "tusb.h"
#include <string.h>

enum usb_string {
    USB_STRING_LANGUAGE,
    USB_STRING_MANUFACTURER,
    USB_STRING_PRODUCT,
    USB_STRING_SERIAL,
    USB_STRING_DAP,
    USB_STRING_FET,
    USB_STRING_UART,
    USB_STRING_RESET
};

static const tusb_desc_device_t device = {
    .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE, .bcdUSB = 0x0210, .bDeviceClass = 0xef, .bDeviceSubClass = 2, .bDeviceProtocol = 1, .bMaxPacketSize0 = 64, .idVendor = PROBE_USB_VID, .idProduct = PROBE_USB_PID, .bcdDevice = 0x0202, .iManufacturer = USB_STRING_MANUFACTURER, .iProduct = USB_STRING_PRODUCT, .iSerialNumber = USB_STRING_SERIAL, .bNumConfigurations = 1};
#define CONFIG_SIZE (TUD_CONFIG_DESC_LEN + TUD_VENDOR_DESC_LEN + 2 * TUD_CDC_DESC_LEN + TUD_RPI_RESET_DESC_LEN)
/* Explicit ACM capabilities: line coding on both functions; BREAK only on
 * the physical UART. TinyUSB's convenience macro always advertises both. */
#define CDC_LINE_CONTROL 0x02u
#define CDC_SEND_BREAK 0x04u
#define PROBE_CDC_DESCRIPTOR(itf, string, notify, out, in, capabilities)                    \
    8, TUSB_DESC_INTERFACE_ASSOCIATION, itf, 2, TUSB_CLASS_CDC, 2, 0, 0,                    \
        9, TUSB_DESC_INTERFACE, itf, 0, 1, TUSB_CLASS_CDC, 2, 0, string,                    \
        5, TUSB_DESC_CS_INTERFACE, CDC_FUNC_DESC_HEADER, 0x20, 0x01,                        \
        5, TUSB_DESC_CS_INTERFACE, CDC_FUNC_DESC_CALL_MANAGEMENT, 0, (itf) + 1,             \
        4, TUSB_DESC_CS_INTERFACE, CDC_FUNC_DESC_ABSTRACT_CONTROL_MANAGEMENT, capabilities, \
        5, TUSB_DESC_CS_INTERFACE, CDC_FUNC_DESC_UNION, itf, (itf) + 1,                     \
        7, TUSB_DESC_ENDPOINT, notify, TUSB_XFER_INTERRUPT, 64, 0, 16,                      \
        9, TUSB_DESC_INTERFACE, (itf) + 1, 0, 2, TUSB_CLASS_CDC_DATA, 0, 0, 0,              \
        7, TUSB_DESC_ENDPOINT, out, TUSB_XFER_BULK, 64, 0, 0,                               \
        7, TUSB_DESC_ENDPOINT, in, TUSB_XFER_BULK, 64, 0, 0
static const uint8_t configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, PROBE_USB_INTERFACE_COUNT, 0, CONFIG_SIZE, 0, 100),
    PROBE_CDC_DESCRIPTOR(PROBE_USB_FET_INTERFACE, USB_STRING_FET, PROBE_USB_FET_NOTIFY, PROBE_USB_FET_OUT, PROBE_USB_FET_IN, CDC_LINE_CONTROL),
    PROBE_CDC_DESCRIPTOR(PROBE_USB_UART_INTERFACE, USB_STRING_UART, PROBE_USB_UART_NOTIFY, PROBE_USB_UART_OUT, PROBE_USB_UART_IN, CDC_LINE_CONTROL | CDC_SEND_BREAK),
    TUD_VENDOR_DESCRIPTOR(PROBE_USB_DAP_INTERFACE, USB_STRING_DAP, PROBE_USB_DAP_OUT, PROBE_USB_DAP_IN, 64),
    TUD_RPI_RESET_DESCRIPTOR(PROBE_USB_RESET_INTERFACE, USB_STRING_RESET)};
const uint8_t *tud_descriptor_device_cb(void) {
    const uint8_t *const ret = (const uint8_t *)&device;

    return ret;
}

const uint8_t *tud_descriptor_configuration_cb(uint8_t index) {
    const uint8_t *ret = NULL;

    if (index == 0) {
        ret = configuration;
    }

    return ret;
}

/* Microsoft OS 2.0 follows the Raspberry Pi debugprobe layout: BOS advertises
 * separate CMSIS-DAP and reset function subsets; CDC keeps its serial driver.
 * The configuration subset uses the zero-based configuration index. */
#define MS_VENDOR_CODE 0x20
#define MS_OS_20_FUNCTION_SIZE (8 + 20 + 132)
#define MS_OS_20_SIZE (10 + 8 + MS_OS_20_FUNCTION_SIZE + RPI_RESET_MS_OS_20_DESC_LEN)
#define BOS_SIZE (TUD_BOS_DESC_LEN + TUD_BOS_MICROSOFT_OS_DESC_LEN)
/* The same REG_MULTI_SZ payload is advertised through OS 1.0 and OS 2.0. */
#define INTERFACE_GUID_NAME \
    'D', 0, 'e', 0, 'v', 0, 'i', 0, 'c', 0, 'e', 0, 'I', 0, 'n', 0, 't', 0, 'e', 0, 'r', 0, 'f', 0, 'a', 0, 'c', 0, 'e', 0, 'G', 0, 'U', 0, 'I', 0, 'D', 0, 's', 0, 0, 0
#define INTERFACE_GUID_VALUE \
    '{', 0, 'C', 0, '9', 0, 'D', 0, 'C', 0, '7', 0, 'F', 0, '6', 0, '2', 0, '-', 0, '1', 0, '8', 0, '6', 0, '6', 0, '-', 0, '4', 0, 'C', 0, '0', 0, '1', 0, '-', 0, 'A', 0, '8', 0, '3', 0, 'B', 0, '-', 0, 'B', 0, '3', 0, '6', 0, 'E', 0, '8', 0, '9', 0, '1', 0, 'B', 0, '8', 0, 'D', 0, '6', 0, '1', 0, '}', 0, 0, 0, 0, 0
#define RESET_INTERFACE_GUID_VALUE \
    '{', 0, 'b', 0, 'c', 0, '7', 0, '3', 0, '9', 0, '8', 0, 'c', 0, '1', 0, '-', 0, '7', 0, '3', 0, 'c', 0, 'd', 0, '-', 0, '4', 0, 'c', 0, 'b', 0, '7', 0, '-', 0, '9', 0, '8', 0, 'b', 0, '8', 0, '-', 0, '9', 0, '1', 0, '3', 0, 'a', 0, '8', 0, 'f', 0, 'c', 0, 'a', 0, '7', 0, 'b', 0, 'f', 0, '6', 0, '}', 0, 0, 0, 0, 0
static const uint8_t bos[] = {
    TUD_BOS_DESCRIPTOR(BOS_SIZE, 1),
    TUD_BOS_MS_OS_20_DESCRIPTOR(MS_OS_20_SIZE, MS_VENDOR_CODE)};
static const uint8_t microsoft_os_20[] = {
    U16_TO_U8S_LE(10), U16_TO_U8S_LE(MS_OS_20_SET_HEADER_DESCRIPTOR),
    U32_TO_U8S_LE(0x06030000), U16_TO_U8S_LE(MS_OS_20_SIZE),
    U16_TO_U8S_LE(8), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_CONFIGURATION),
    0, 0, U16_TO_U8S_LE(MS_OS_20_SIZE - 10),
    U16_TO_U8S_LE(8), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_FUNCTION),
    PROBE_USB_DAP_INTERFACE, 0, U16_TO_U8S_LE(MS_OS_20_FUNCTION_SIZE),
    U16_TO_U8S_LE(20), U16_TO_U8S_LE(MS_OS_20_FEATURE_COMPATBLE_ID),
    'W', 'I', 'N', 'U', 'S', 'B', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    U16_TO_U8S_LE(132), U16_TO_U8S_LE(MS_OS_20_FEATURE_REG_PROPERTY),
    U16_TO_U8S_LE(7), U16_TO_U8S_LE(42),
    INTERFACE_GUID_NAME,
    U16_TO_U8S_LE(80),
    INTERFACE_GUID_VALUE,
    RPI_RESET_MS_OS_20_DESCRIPTOR(PROBE_USB_RESET_INTERFACE)};
static const uint8_t microsoft_os_10_properties[] = {
    U32_TO_U8S_LE(146), U16_TO_U8S_LE(0x0100), U16_TO_U8S_LE(5), U16_TO_U8S_LE(1),
    U32_TO_U8S_LE(136), U32_TO_U8S_LE(7), U16_TO_U8S_LE(42),
    INTERFACE_GUID_NAME, U32_TO_U8S_LE(80), INTERFACE_GUID_VALUE};
static const uint8_t microsoft_os_10_reset_properties[] = {
    U32_TO_U8S_LE(146), U16_TO_U8S_LE(0x0100), U16_TO_U8S_LE(5), U16_TO_U8S_LE(1),
    U32_TO_U8S_LE(136), U32_TO_U8S_LE(7), U16_TO_U8S_LE(42),
    INTERFACE_GUID_NAME, U32_TO_U8S_LE(80), RESET_INTERFACE_GUID_VALUE};
const uint8_t *tud_descriptor_bos_cb(void) {
    const uint8_t *const ret = bos;

    return ret;
}

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    const uint16_t *ret = NULL;
    static uint16_t descriptor[64];
    static const uint16_t microsoft[] = {0x0312, 'M', 'S', 'F', 'T', '1', '0', '0', MS_VENDOR_CODE};
    static const char *const strings[] = {NULL, PROBE_USB_MANUFACTURER, PROBE_USB_PRODUCT, NULL, "CMSIS-DAP v2 Interface", "MSP Debug Interface", "MSP Application UART1", "Reset"};
    char serial[17];
    const char *str;
    size_t n;
    size_t i;

    (void)langid;

    if (index == 0xee) {
        ret = microsoft;
    } else if (index == USB_STRING_LANGUAGE) {
        descriptor[0] = 0x0304;
        descriptor[1] = 0x0409;
        ret = descriptor;
    } else if (index < sizeof(strings) / sizeof(strings[0])) {
        str = strings[index];

        if (index == USB_STRING_SERIAL) {
            pico_get_unique_board_id_string(serial, sizeof(serial));
            str = serial;
        }

        n = strlen(str);

        if (n >= sizeof(descriptor) / sizeof(descriptor[0])) {
            n = sizeof(descriptor) / sizeof(descriptor[0]) - 1;
        }

        for (i = 0; i < n; i++) {
            descriptor[i + 1] = (uint8_t)str[i];
        }

        descriptor[0] = (uint16_t)(0x0300u | (2u * n + 2u));
        ret = descriptor;
    }

    return ret;
}

/* Bind CMSIS-DAP and SDK reset to WinUSB. The two CDC functions retain usbser. */
bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, const tusb_control_request_t *request) {
    bool ret = false;
    static const uint8_t compatible_id[64] = {
        64, 0, 0, 0, 0, 1, 4, 0, 2, 0, 0, 0, 0, 0, 0, 0,
        PROBE_USB_DAP_INTERFACE, 1, 'W', 'I', 'N', 'U', 'S', 'B', 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        PROBE_USB_RESET_INTERFACE, 1, 'W', 'I', 'N', 'U', 'S', 'B', 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

    if ((request->bRequest == MS_VENDOR_CODE) && ((request->bmRequestType == 0xc0) || (request->bmRequestType == 0xc1))) {
        if ((request->wIndex == 7) && (request->wValue == 0) && (request->bmRequestType == 0xc0)) {
            ret = (stage != CONTROL_STAGE_SETUP) || tud_control_xfer(rhport, request, (void *)microsoft_os_20, sizeof(microsoft_os_20));
        } else if ((request->wIndex == 4) && (request->wValue == 0) && (request->bmRequestType == 0xc0)) {
            ret = (stage != CONTROL_STAGE_SETUP) || tud_control_xfer(rhport, request, (void *)compatible_id, sizeof(compatible_id));
        } else if ((request->wIndex == 5) && (request->wValue == PROBE_USB_DAP_INTERFACE) && (request->bmRequestType == 0xc1)) {
            ret = (stage != CONTROL_STAGE_SETUP) || tud_control_xfer(rhport, request, (void *)microsoft_os_10_properties, sizeof(microsoft_os_10_properties));
        } else if ((request->wIndex == 5) && (request->wValue == PROBE_USB_RESET_INTERFACE) && (request->bmRequestType == 0xc1)) {
            ret = (stage != CONTROL_STAGE_SETUP) || tud_control_xfer(rhport, request, (void *)microsoft_os_10_reset_properties, sizeof(microsoft_os_10_reset_properties));
        }
    }

    return ret;
}
