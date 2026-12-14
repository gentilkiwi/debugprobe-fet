/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

/* TI COM_Base.c uses SET_LINE_CODING baud values as out-of-band controls. */

enum ti_uart_control {
    TI_UART_DISABLE_BSL = 8001,
    TI_UART_BSL_INVOKE = 9601,
    TI_UART_BSL_ATTACH = 9602,
    TI_UART_CLOSE = 9620,
    TI_UART_NO_HANDSHAKE = 9621,
    TI_UART_HANDSHAKE = 9622,
    TI_UART_POWER_UP = 9623,
    TI_UART_POWER_DOWN = 9624,
    TI_UART_PARITY_EVEN = 9625
};
