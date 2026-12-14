# Benjamin DELPY `gentilkiwi`
# https://blog.gentilkiwi.com
# benjamin@gentilkiwi.com
# Licence : https://creativecommons.org/licenses/by/4.0/

# Pico SDK debug probe firmware

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Explicit command-line SDK/toolchain selections override the editor defaults.
if(NOT PICO_SDK_PATH AND NOT PICO_TOOLCHAIN_PATH)
# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
# Preserve the helper's installed tool packages when CMake configures again.
set(pioasm_DIR "${pioasm_DIR}" CACHE PATH "pioasm package")
set(picotool_DIR "${picotool_DIR}" CACHE PATH "picotool package")
endif()

set(PICO_BOARD pico2 CACHE STRING "Board type")

# Pull in Raspberry Pi Pico SDK before project().
include(pico_sdk_import.cmake)
project(pico_sbw C CXX ASM)

pico_sdk_init()

add_executable(pico_sbw
    src/main.c
    src/probe.c
    src/status_led.c
    src/usb/cmsis_dap.c
    src/usb/dap_queue.c
    src/usb/fet_protocol.c
    src/usb/fet_session.c
    src/usb/uart_bridge.c
    src/usb/uart_autobaud.c
    src/usb/usb_cdc_control.c
    src/usb/usb_descriptors.c
    src/usb/usb_recovery.c
    src/swd/arm_adi.c
    src/swd/swo.c
    src/swd/swd_pio.c
    src/sbw/msp430_link.c
    src/sbw/sbw_pio.c
    src/sbw/sbw_timing.c
)

pico_set_program_name(pico_sbw "debug-probe-fet")
pico_set_program_version(pico_sbw "0.9.33-rp2-experimental")

pico_enable_stdio_uart(pico_sbw 0)
pico_enable_stdio_usb(pico_sbw 0)

target_link_libraries(pico_sbw PRIVATE
    pico_stdlib
    pico_multicore
    pico_unique_id
    pico_usb_reset
    hardware_pio
    hardware_uart
    tinyusb_device
    tinyusb_board
)

# src/usb exposes tusb_config.h to TinyUSB; other includes are project-qualified.
target_include_directories(pico_sbw PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src
    ${CMAKE_CURRENT_LIST_DIR}/src/usb
)

pico_generate_pio_header(pico_sbw ${CMAKE_CURRENT_SOURCE_DIR}/src/sbw/sbw.pio)
pico_generate_pio_header(pico_sbw ${CMAKE_CURRENT_SOURCE_DIR}/src/swd/swd.pio)
pico_generate_pio_header(pico_sbw ${CMAKE_CURRENT_SOURCE_DIR}/src/usb/uart_autobaud.pio)

# The miniature Debug Probe has no four-wire JTAG connector.
if(NOT PICO_BOARD STREQUAL "debug_probe")
    target_sources(pico_sbw PRIVATE src/jtag/jtag_pio.c)
    pico_generate_pio_header(pico_sbw ${CMAKE_CURRENT_SOURCE_DIR}/src/jtag/jtag.pio)
endif()

# TI algorithms use private compatibility headers and compiler conventions.
set(MSPDS_HAL_SOURCES
    src/sbw/mspds/hal/mailbox.c
    src/sbw/mspds/hal/FetCompatibility.c
    src/sbw/mspds/hal/StartJtag.c
    src/sbw/mspds/hal/StartJtagActivationCode.c
    src/sbw/mspds/hal/StopJtag.c
    src/sbw/mspds/hal/Configure.c
    src/sbw/mspds/hal/BlowFuse.c
    src/sbw/mspds/hal/WaitForEem.c
    src/sbw/mspds/hal/BitSequence.c
    src/sbw/mspds/hal/GetJtagId.c
    src/sbw/mspds/hal/SetDeviceChainInfo.c
    src/sbw/mspds/hal/SetChainConfiguration.c
    src/sbw/mspds/hal/GetNumOfDevices.c
    src/sbw/mspds/hal/GetInterfaceMode.c
    src/sbw/mspds/hal/GetDeviceIdPtr.c
    src/sbw/mspds/hal/SyncJtag_AssertPor_SaveContext.c
    src/sbw/mspds/hal/SyncJtag_Conditional_SaveContext.c
    src/sbw/mspds/hal/RestoreContext_ReleaseJtag.c
    src/sbw/mspds/hal/ReadMemBytes.c
    src/sbw/mspds/hal/ReadMemWords.c
    src/sbw/mspds/hal/ReadMemQuick.c
    src/sbw/mspds/hal/WriteMemBytes.c
    src/sbw/mspds/hal/WriteMemWords.c
    src/sbw/mspds/hal/EemDataExchange.c
    src/sbw/mspds/hal/EemDataExchangeAFE2xx.c
    src/sbw/mspds/hal/SingleStep.c
    src/sbw/mspds/hal/ReadAllCpuRegs.c
    src/sbw/mspds/hal/WriteAllCpuRegs.c
    src/sbw/mspds/hal/Psa.c
    src/sbw/mspds/hal/ExecuteFunclet.c
    src/sbw/mspds/hal/ExecuteFuncletJtag.c
    src/sbw/mspds/hal/GetDcoFrequency.c
    src/sbw/mspds/hal/WaitForStorage.c
    src/sbw/mspds/hal/SyncJtag_AssertPor_SaveContextX.c
    src/sbw/mspds/hal/SyncJtag_Conditional_SaveContextX.c
    src/sbw/mspds/hal/RestoreContext_ReleaseJtagX.c
    src/sbw/mspds/hal/ReadMemBytesX.c
    src/sbw/mspds/hal/ReadMemWordsX.c
    src/sbw/mspds/hal/ReadMemQuickX.c
    src/sbw/mspds/hal/WriteMemBytesX.c
    src/sbw/mspds/hal/WriteMemWordsX.c
    src/sbw/mspds/hal/EemDataExchangeX.c
    src/sbw/mspds/hal/SingleStepX.c
    src/sbw/mspds/hal/ReadAllCpuRegsX.c
    src/sbw/mspds/hal/WriteAllCpuRegsX.c
    src/sbw/mspds/hal/PsaX.c
    src/sbw/mspds/hal/ExecuteFuncletX.c
    src/sbw/mspds/hal/WaitForStorageX.c
    src/sbw/mspds/hal/BlowFuseXv2.c
    src/sbw/mspds/hal/BlowFuseFram.c
    src/sbw/mspds/hal/SyncJtag_AssertPor_SaveContextXv2.c
    src/sbw/mspds/hal/SyncJtag_Conditional_SaveContextXv2.c
    src/sbw/mspds/hal/RestoreContext_ReleaseJtagXv2.c
    src/sbw/mspds/hal/ReadMemWordsXv2.c
    src/sbw/mspds/hal/ReadMemQuickXv2.c
    src/sbw/mspds/hal/WriteMemWordsXv2.c
    src/sbw/mspds/hal/EemDataExchangeXv2.c
    src/sbw/mspds/hal/SingleStepXv2.c
    src/sbw/mspds/hal/ReadAllCpuRegsXv2.c
    src/sbw/mspds/hal/WriteAllCpuRegsXv2.c
    src/sbw/mspds/hal/PsaXv2.c
    src/sbw/mspds/hal/ExecuteFuncletXv2.c
    src/sbw/mspds/hal/UnlockDeviceXv2.c
    src/sbw/mspds/hal/MagicPattern.c
    src/sbw/mspds/hal/UnlockC092.c
    src/sbw/mspds/hal/HilCommand.c
    src/sbw/mspds/hal/PollJStateRegFR57xx.c
    src/sbw/mspds/hal/IsJtagFuseBlown.c
    src/sbw/mspds/hal/ResetXv2.c
    src/sbw/mspds/hal/WriteFramQuickXv2.c
    src/sbw/mspds/hal/SendJtagMailboxXv2.c
    src/sbw/mspds/hal/Reset430I.c
    src/sbw/mspds/hal/PollJStateReg430I.c
    src/sbw/mspds/hal/LeaSyncConditional.c
    src/sbw/mspds/hal/GetJtagIdCodeArm.c
    src/sbw/mspds/hal/ScanApArm.c
    src/sbw/mspds/hal/ReadAllCpuRegsArm.c
    src/sbw/mspds/hal/WriteAllCpuRegsArm.c
    src/sbw/mspds/hal/EnableDebugArm.c
    src/sbw/mspds/hal/DisableDebugArm.c
    src/sbw/mspds/hal/RunArm.c
    src/sbw/mspds/hal/HaltArm.c
    src/sbw/mspds/hal/ResetArm.c
    src/sbw/mspds/hal/SingleStepArm.c
    src/sbw/mspds/hal/WaitForDebugHaltArm.c
    src/sbw/mspds/hal/GetInterfaceModeArm.c
    src/sbw/mspds/hal/GetCpuIdArm.c
    src/sbw/mspds/hal/UssSyncConditional.c
    src/sbw/mspds/hal/SingleStepJState.c
)

set(MSPDS_SOURCES
    src/sbw/mspds/arm_hal.c
    src/sbw/mspds/calibration.c
    src/sbw/mspds/events.c
    src/sbw/mspds/fet_backend.c
    src/sbw/mspds/hal_runtime.c
    src/sbw/mspds/hil_backend.c
    src/sbw/mspds/stream.c
    ${MSPDS_HAL_SOURCES}
)

target_sources(pico_sbw PRIVATE ${MSPDS_SOURCES})

# Keep MSPDS headers private to those sources; glue overrides precede TI headers.
set_source_files_properties(${MSPDS_SOURCES} PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/src/sbw/mspds;${CMAKE_CURRENT_SOURCE_DIR}/src/sbw/mspds/hal"
    COMPILE_DEFINITIONS MSP_FET=1
    COMPILE_OPTIONS "-fwrapv;-fno-strict-aliasing"
)

# Imported TI code retains its warning exceptions; authored glue stays strict.
set_property(SOURCE ${MSPDS_HAL_SOURCES} APPEND PROPERTY COMPILE_OPTIONS
    -Wno-error
    -Wno-unused-parameter
    -Wno-unused-variable
    -Wno-unused-but-set-variable
    -Wno-sign-compare
    -Wno-unknown-pragmas
    -Werror=implicit-function-declaration
    -Werror=incompatible-pointer-types
)

target_compile_options(pico_sbw PRIVATE
    -Wall
    -Wextra
    -Werror
    -fstack-usage
)

target_compile_definitions(pico_sbw PRIVATE
    PICO_ENABLE_USB_RESET_VIA_VENDOR_INTERFACE=1
    # RP2040 ROM memory operations need SRAM-resident SDK wrappers.
    PICO_MEM_IN_RAM=1
    PICO_CORE1_STACK_SIZE=4096
)

# SDK workaround for RP2040 B0/B1 USB enumeration; B2 is detected at runtime.
if(PICO_RP2040)
    target_compile_definitions(pico_sbw PRIVATE PICO_RP2040_USB_DEVICE_ENUMERATION_FIX=1)
endif()

# Only critical scan/UART paths and selected SDK/USB IRQ handlers run from SRAM.
pico_set_binary_type(pico_sbw default)
pico_add_linker_script_override_path(pico_sbw ${CMAKE_CURRENT_LIST_DIR}/src FILES default_text_excludes.incl)
set_source_files_properties(${PICO_SDK_PATH}/src/common/pico_util/queue.c PROPERTIES
    COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/src/queue_placement.h"
)

pico_add_extra_outputs(pico_sbw)
