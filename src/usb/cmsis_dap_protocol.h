/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

/* Wire identifiers for the standard CMSIS-DAP control/transfer commands.
 * Names and numeric assignments follow Arm's CMSIS-DAP DAP.h:
 * https://github.com/ARM-software/CMSIS-DAP/blob/12636590eec66fae2d1bba4518749426ad5a4595/Firmware/Include/DAP.h
 * The portable implementation is in cmsis_dap.c and swd/arm_adi.c.
 * MSP430 operations use the native TI transport on the debug CDC interface. */

#define ID_DAP_Info 0x00u
#define ID_DAP_HostStatus 0x01u
#define ID_DAP_Connect 0x02u
#define ID_DAP_Disconnect 0x03u
#define ID_DAP_TransferConfigure 0x04u
#define ID_DAP_Transfer 0x05u
#define ID_DAP_TransferBlock 0x06u
#define ID_DAP_TransferAbort 0x07u
#define ID_DAP_WriteABORT 0x08u
#define ID_DAP_Delay 0x09u
#define ID_DAP_ResetTarget 0x0au
#define ID_DAP_SWJ_Pins 0x10u
#define ID_DAP_SWJ_Clock 0x11u
#define ID_DAP_SWJ_Sequence 0x12u
#define ID_DAP_SWD_Configure 0x13u
#define ID_DAP_JTAG_Sequence 0x14u
#define ID_DAP_JTAG_Configure 0x15u
#define ID_DAP_JTAG_IDCODE 0x16u
#define ID_DAP_SWO_Transport 0x17u
#define ID_DAP_SWO_Mode 0x18u
#define ID_DAP_SWO_Baudrate 0x19u
#define ID_DAP_SWO_Control 0x1au
#define ID_DAP_SWO_Status 0x1bu
#define ID_DAP_SWO_Data 0x1cu
#define ID_DAP_SWD_Sequence 0x1du
#define ID_DAP_SWO_ExtendedStatus 0x1eu
#define ID_DAP_QueueCommands 0x7eu
#define ID_DAP_ExecuteCommands 0x7fu
#define ID_DAP_Invalid 0xffu

#define DAP_OK 0x00u
#define DAP_ERROR 0xffu

#define DAP_ID_VENDOR 0x01u
#define DAP_ID_PRODUCT 0x02u
#define DAP_ID_SER_NUM 0x03u
#define DAP_ID_DAP_FW_VER 0x04u
#define DAP_ID_PRODUCT_FW_VER 0x09u
#define DAP_ID_CAPABILITIES 0xf0u
#define DAP_ID_TIMESTAMP_CLOCK 0xf1u
#define DAP_ID_SWO_BUFFER_SIZE 0xfdu
#define DAP_ID_PACKET_COUNT 0xfeu
#define DAP_ID_PACKET_SIZE 0xffu

#define DAP_DEBUGGER_CONNECTED 0x00u
#define DAP_TARGET_RUNNING 0x01u
#define DAP_PORT_DISABLED 0x00u

#define DAP_SWO_OFF 0u
#define DAP_SWO_UART 1u
#define DAP_SWO_MANCHESTER 2u
#define DAP_SWO_TRANSPORT_NONE 0u
#define DAP_SWO_TRANSPORT_COMMAND 1u
#define DAP_SWO_CAPTURE_ACTIVE 0x01u
#define DAP_SWO_STREAM_ERROR 0x40u
#define DAP_SWO_BUFFER_OVERRUN 0x80u
#define DAP_SWO_STATUS 0x01u
#define DAP_SWO_COUNT 0x02u
#define DAP_SWO_TIMESTAMP 0x04u

#define JTAG_SEQUENCE_TCK 0x3fu
#define JTAG_SEQUENCE_TMS 0x40u
#define JTAG_SEQUENCE_TDO 0x80u
#define SWD_SEQUENCE_CLK 0x3fu
#define SWD_SEQUENCE_DIN 0x80u
