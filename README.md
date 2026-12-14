# Debug Probe: CMSIS-DAP / JTAG / SBW

Firmware for the Raspberry Pi Debug Probe, Pico and Pico 2, combining CMSIS-DAP v2, the TI MSP-FET debug protocol, and a target UART/BSL bridge.

See [USAGE.md](USAGE.md) for OpenOCD, MSPFlasher, UART/BSL and picotool commands, plus links to the OpenOCD proposals.

Core 0 services USB; core 1 handles the target. PIO generates SWD, JTAG and SBW waveforms. Timing-critical routines run from SRAM, while the rest uses external flash. This is a Pico SDK application, without an RTOS.

## Supported boards

| Profile       | Board                 | Processor     | SWD | SBW | JTAG | UART / BSL | SWO |
| ------------- | --------------------- | ------------- | --- | --- | ---- | ---------- | --- |
| `debug-probe` | Miniature Debug Probe | RP2040 Arm    | Yes | Yes | No   | Yes        | No  |
| `pico`        | Pico                  | RP2040 Arm    | Yes | Yes | Yes  | Yes        | Yes |
| `pico2-arm`   | Pico 2                | RP2350 Arm    | Yes | Yes | Yes  | Yes        | Yes |
| `pico2-riscv` | Pico 2                | RP2350 RISC-V | Yes | Yes | Yes  | Yes        | Yes |

The architecture selects the probe's CPU, not the debug target. Both Pico 2 profiles provide the same interfaces and pinout.

The firmware is experimental. All four profiles are built in CI. Earlier Pico 2 Arm hardware sessions exercised MSP430FR2476 and MSP430F5529 programming/debugging; the latest fixes have offline regression coverage and still need hardware qualification. A successful build does not qualify every board, target or clock rate.

## USB and host tools

All profiles expose one composite USB device:

| Property             | Value                                   |
| -------------------- | --------------------------------------- |
| Manufacturer         | `Raspberry Pi / gentilkiwi`             |
| Product              | `Debug Probe (CMSIS-DAP / JTAG / SBW)`  |
| VID:PID              | `2047:0013`                             |
| Debug COM            | `MSP Debug Interface`                   |
| Application COM      | `MSP Application UART1`                 |
| CMSIS-DAP            | CMSIS-DAP v2 bulk                       |
| Reset                | Standard Pico SDK USB reset interface   |

Use CMSIS-DAP with OpenOCD's normal `cmsis-dap` adapter for Arm SWD/JTAG. MSP430 uses the **debug COM**, through TI MSPDS/MSPFlasher or OpenOCD with the TI FET/MSP430 support patches. That OpenOCD extension is a separate project. Only one debug client may own the target at a time.

The TI USB identity preserves discovery by TI tools. The CMSIS-DAP and reset interfaces provide Microsoft OS descriptors for WinUSB; the two COM interfaces use serial drivers. COM numbers depend on the host. This firmware is not an official Raspberry Pi or TI product.

The **application COM** bridges the target UART, following the host's baud, parity and stop-bit settings. It supports SEND_BREAK and TI UART BSL entry through special line-coding requests. BSL uses this one COM port, plus the TEST/RST connections; it does not require the debug COM. Supported BSL speeds depend on the target bootloader.

Selecting **9728 baud, 8N1** requests autobaud detection, as on the official Debug Probe. This is a selector, not a physical rate. Detection covers 1200 to 1,000,000 baud and needs suitable target traffic, such as repeated `0x55`; initial bytes may be lost. Selecting a normal baud rate returns to manual operation.

On Pico and Pico 2, SWO captures UART NRZ/8N1 on GP13 through CMSIS-DAP commands. Manchester encoding and a dedicated streaming USB endpoint are not implemented.

## Pinout

Numbers below are **GPIO numbers**, not physical pin numbers. UART directions are from the probe's point of view. The definitions are in [src/board_config.h](src/board_config.h).

### Pico and Pico 2

| GPIO | MSP430 SBW              | MSP430 JTAG             | Arm SWD          | Arm JTAG         |
| ---- | ----------------------- | ----------------------- | ---------------- | ---------------- |
| GP1  | Unused                  | RST                     | nRESET, optional | nRESET, optional |
| GP2  | TEST / SBWTCK           | TCK                     | SWCLK            | TCK              |
| GP3  | RST / SBWTDIO           | TMS                     | SWDIO            | TMS              |
| GP4  | UART TX, to target RX   | UART TX, see note below | UART TX          | UART TX          |
| GP5  | UART RX, from target TX | UART RX, see note below | UART RX          | UART RX          |
| GP6  | Unused                  | TDI / TCLK              | Unused           | TDI              |
| GP7  | Unused                  | TDO                     | Unused           | TDO              |
| GP8  | Unused                  | TEST                    | Unused           | nTRST, optional  |
| GP13 | Unused                  | Unused                  | SWO, optional    | SWO, optional    |
| GND  | Common ground           | Common ground           | Common ground    | Common ground    |

SWD, reset and UART follow the official Pico Debug Probe assignments. JTAG and SWO extend that layout. GP9 through GP12 are unused. SBW and JTAG need different target connections; do not join their data pins.

### Miniature Debug Probe

| Connector signal | Internal GPIO | Use                                      |
| ---------------- | ------------- | ---------------------------------------- |
| DEBUG clock      | GP12          | SWCLK or TEST / SBWTCK                   |
| DEBUG data       | GP14 / GP13   | SWDIO or RST / SBWTDIO, output / input   |
| UART TX          | GP4           | To target RX                             |
| UART RX          | GP5           | From target TX                           |
| Ground           | GND           | Common ground                            |

Use the existing DEBUG and UART connectors. GP14 and buffered GP13 reach the same external data contact: only one data wire is needed. This board has no four-wire JTAG, separate target reset or SWO connector; those capabilities are disabled.

### MSP430FR2476 LaunchPad example

Isolate the LaunchPad's onboard eZ-FET TEST/RST connections and any other UART driver before connecting this probe.

| Target signal        | Pico / Pico 2: SBW  | Pico / Pico 2: JTAG |
| -------------------- | ------------------- | ------------------- |
| TEST / SBWTCK        | GP2                 | GP8                 |
| RST / SBWTDIO        | GP3                 | GP1                 |
| P1.4 / UCA0TXD / TCK | GP5, optional UART  | GP2                 |
| P1.5 / UCA0RXD / TMS | GP4, optional UART  | GP3                 |
| P1.6 / TDI / TCLK    | Unused              | GP6                 |
| P1.7 / TDO           | Unused              | GP7                 |
| GND                  | GND                 | GND                 |

FR2476 UART and JTAG share target pins P1.4/P1.5. The firmware releases GP4/GP5 while MSP430 JTAG is active, so UART and JTAG operate alternately. SBW and UART can operate together.

Provide a suitable target supply and common ground. Target I/O is **3.3 V**; there is no programmable supply, voltage measurement, VPP or EnergyTrace hardware.

Start SBW at 100 kHz. Native TI selections are 100, 200, 400, 600 and 1200 kHz for SBW, and 250, 500, 750, 1000, 2000, 4000 and 8000 kHz for JTAG. A requested clock is not a guaranteed programming throughput or a guarantee for every target and wiring arrangement.

## Build

Install CMake 3.24 or later, Ninja, Python 3, Git, and a native C/C++ compiler. Use [Pico SDK 2.3.1](https://github.com/raspberrypi/pico-sdk/releases/tag/2.3.1) with its submodules, plus the matching Arm or RISC-V cross-compiler. CI runs on `ubuntu-latest` and installs both cross-compilers through APT; its RISC-V build uses Picolibc. The package names and additional RISC-V CMake arguments are in [the workflow](.github/workflows/build.yml).

```sh
git clone --branch 2.3.1 --depth 1 --recurse-submodules --shallow-submodules https://github.com/raspberrypi/pico-sdk.git /path/to/pico-sdk
```

The commands below use the Raspberry Pi / VS Code toolchains with Newlib. Run one configuration from this repository, replacing the SDK/toolchain paths with your installation directories. Each toolchain directory contains `bin/`. `--fresh` clears the previous CMake configuration when switching boards or architectures; all variants reuse one `build/` directory.

```sh
# Miniature Debug Probe
cmake --fresh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPICO_BOARD=debug_probe -DPICO_PLATFORM=rp2040 -DPICO_SDK_PATH="/path/to/pico-sdk" -DPICO_TOOLCHAIN_PATH="/path/to/arm-toolchain"

# Pico
cmake --fresh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPICO_BOARD=pico -DPICO_PLATFORM=rp2040 -DPICO_SDK_PATH="/path/to/pico-sdk" -DPICO_TOOLCHAIN_PATH="/path/to/arm-toolchain"

# Pico 2, Arm
cmake --fresh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPICO_BOARD=pico2 -DPICO_PLATFORM=rp2350-arm-s -DPICO_SDK_PATH="/path/to/pico-sdk" -DPICO_TOOLCHAIN_PATH="/path/to/arm-toolchain"

# Pico 2, RISC-V
cmake --fresh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPICO_BOARD=pico2 -DPICO_PLATFORM=rp2350-riscv -DPICO_SDK_PATH="/path/to/pico-sdk" -DPICO_TOOLCHAIN_PATH="/path/to/riscv-toolchain"
```

Then build the selected profile:

```sh
cmake --build build --parallel
```

The SDK builds its native `pioasm` and `picotool` helpers as needed. The outputs are `build/pico_sbw.uf2`, `.elf`, `.bin` and `.hex`. There is one root CMake file, no firmware submodules and no bundled SDK.

GitHub Actions runs the four configurations on pushes, pull requests and manual dispatch. It checks out the SDK into `build/sdk`, builds the firmware and prints its metadata with `picotool`. Each profile produces its own artifact containing only the UF2, ELF, BIN and HEX firmware files at the archive root. Local `build/` and `.vscode/` directories are ignored.

## Install

Put the intended probe in BOOTSEL mode and copy the matching profile's `pico_sbw.uf2` to its USB boot drive. The Pico 2 UF2 selects Arm or RISC-V. If programming through SWD, fully restart the probe afterwards so both cores boot the new image.

`blink_msp430.hex` is a minimal **MSP430FR2476** P1.0 LED example: 44 bytes at `0x8000` and a reset vector at `0xfffe`. Program it into that target through SBW/JTAG. It is not a Pico firmware image and produces no UART output.

## Sources

| Path              | Content                                    |
| ----------------- | ------------------------------------------ |
| `src/`            | Board configuration, core dispatch, LEDs   |
| `src/usb/`        | USB, CMSIS-DAP, TI transport, UART bridge  |
| `src/swd/`        | SWD, Arm ADI, SWO                          |
| `src/jtag/`       | Four-wire JTAG                             |
| `src/sbw/`        | SBW and MSP430 link                        |
| `src/sbw/mspds/`  | TI algorithm adaptations and compatibility |

C, headers and PIO programs stay together. The TI algorithms are adapted from [MSP Debug Stack Open Source Package 3.15.1.1](https://www.ti.com/tool/download/MSPDS-OPEN-SOURCE), archive `MSPDebugStack_OS_Package_3_15_1_1.zip`. The TI license is preserved in [src/sbw/mspds/LICENSE](src/sbw/mspds/LICENSE).

## Licence

CC BY 4.0 licence - https://creativecommons.org/licenses/by/4.0/

## Author

Benjamin DELPY gentilkiwi, you can contact me on Twitter ( @gentilkiwi ) or by mail ( benjamin [at] gentilkiwi.com )

This is a personal development, please respect its philosophy and don't use it for bad things!
