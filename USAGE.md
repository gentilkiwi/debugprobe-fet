# Using Debug Probe FET

See the [README](README.md) for supported boards, wiring, firmware builds and electrical limits. The examples below use Windows PowerShell, tools available in `PATH`, and the repository root as the working directory. Replace `COM5` (debug), `COM7` (application UART), USB serials and target images with your own values. On Linux, use the corresponding `/dev/ttyACM*` or `/dev/serial/by-id/` paths.

The supplied `blink_msp430.hex` is for the **MSP430FR2476 only**. It contains a 44-byte program at `0x8000` and a reset vector at `0xfffe`. It has no UART output or debug symbols. `build/pico_sbw.uf2` is the probe firmware; when using a downloaded artifact, adjust that path to the extracted UF2.

## Choose the interface

| Tool / purpose             | Probe interface           | Target connection |
| -------------------------- | ------------------------- | ----------------- |
| OpenOCD, MSP430            | MSP Debug Interface COM   | SBW or JTAG       |
| MSPFlasher / CCS, MSP430   | MSP Debug Interface COM   | SBW or JTAG       |
| OpenOCD, Arm               | CMSIS-DAP USB             | SWD or JTAG       |
| Serial terminal / UART BSL | MSP Application UART1 COM | UART              |
| Picotool, probe update     | USB reset / BOOTSEL       | Probe itself      |

Identify the two COM ports on Windows:

```powershell
Get-PnpDevice -PresentOnly -Class Ports | Format-Table FriendlyName, InstanceId -AutoSize
```

Only one debug client may own the target at a time: close CCS, MSPFlasher or OpenOCD before starting another. UART BSL also needs the TEST/RST connections and uses the application COM only. In normal UART use, SBW and UART can operate together; see the README for the FR2476 UART/JTAG pin sharing.

The probe uses fixed **3.3 V I/O**, with an externally supplied target and common ground. TI voltage commands do not provide physical supply regulation. Do not update this probe with TI FET firmware; use its own UF2 through BOOTSEL/picotool.

## OpenOCD proposals

MSP430 support requires the proposed TI FET adapter and target support. Ordinary Arm CMSIS-DAP operation uses OpenOCD's existing driver. The following changes are under review; their Gerrit pages provide current revisions and download commands.

| Order    | Change                                                            | Purpose                        |
| -------- | ----------------------------------------------------------------- | ------------------------------ |
| 1        | [10340](https://review.openocd.org/c/openocd/+/10340)             | TI device catalogue / loaders  |
| 2        | [10341](https://review.openocd.org/c/openocd/+/10341)             | Native TI FET serial adapter   |
| 3        | [10342](https://review.openocd.org/c/openocd/+/10342)             | MSP430 target, Flash and FRAM  |
| Separate | [10339](https://review.openocd.org/c/openocd/+/10339)             | Native Windows WinUSB backend  |

Apply the MSP430 series in the order shown. WinUSB is independent: it is useful for CMSIS-DAP USB devices redirected through Windows RDP, and is not required by the TI serial adapter. It does not change picotool or other libusb-based applications.

The MSP430 series includes `doc/msp430.md` and `target/msp430.cfg`. Use matching OpenOCD binaries and scripts. If the scripts are not installed with the binary, add `-s /path/to/openocd/tcl` to the commands below. Building the adapter requires `--enable-ti-fet`; building native WinUSB on Windows requires the WinUSB change and `--enable-cmsis-dap-winusb`. See the OpenOCD source README for build dependencies.

## MSP430 through OpenOCD

Save this as `msp430.cfg`, using the **debug COM**:

```tcl
adapter driver ti_fet
ti_fet port COM5
transport select sbw
set MSP430_DEVICE MSP430FR2476
source [find target/msp430.cfg]
adapter speed 100
```

For four-wire JTAG on Pico/Pico 2, change the transport to `jtag` and the speed to `250`, with the complete JTAG wiring from the README. Select the transport before loading the target script, and set the speed afterwards. The miniature Debug Probe and genuine eZ-FET probes support SBW only.

Use `set MSP430_DEVICE auto` for automatic identification, or another supported catalogue name. The target script exposes `Main` memory by default. To expose information memory as well, add `set MSP430_NVM_REGIONS {Main Info}` before `source`; not every target has an `Info` region. Connecting resets and halts the target.

Inspect memory, read the complete main bank, or verify the supplied blink:

```powershell
New-Item -ItemType Directory -Force build | Out-Null
openocd -f msp430.cfg -c "init; reset halt; mdh 0x8000 8; reset run; shutdown"
openocd -f msp430.cfg -c "init; reset halt; flash read_bank msp430.main build/main-readback.bin; reset run; shutdown"
openocd -f msp430.cfg -c "init; reset halt; verify_image blink_msp430.hex; reset run; shutdown"
```

Program, verify and restart the FR2476:

```powershell
openocd -f msp430.cfg -c "program blink_msp430.hex verify reset exit"
```

For your own application, replace the HEX with its ELF or Intel HEX image; both carry their load addresses. The `program` command erases the required Flash segments. FRAM needs no erase. Information memory remains separate from `Main`.

Start at 100 kHz SBW or 250 kHz JTAG. MSP-FET-compatible SBW selections are 100, 200, 400, 600 and 1200 kHz; genuine eZ-FET stops at 600 kHz. JTAG selections are 250, 500, 750, 1000, 2000, 4000 and 8000 kHz. The target and wiring determine which rates work; clock rate is not programming throughput.

### GDB

Start OpenOCD without a one-shot command:

```powershell
openocd -f msp430.cfg
```

In another terminal, use a GDB built with MSP430 support and your application's ELF:

```powershell
msp430-elf-gdb application.elf
```

```gdb
target remote localhost:3333
monitor reset halt
load
hbreak main
continue
```

`load` programs the ELF; omit it when debugging an already matching image. Use `step`, `stepi`, `info registers`, `watch` and `backtrace` as usual. Breakpoints and watchpoints share hardware comparators: three on FR2476, eight on F5529. Use the appropriate large-memory-model ELF (`-mlarge`) for applications using addresses above `0xffff`.

The supplied blink HEX has no symbols. To inspect it, start GDB without an ELF and use `stepi`, `info registers` and `x/8hx 0x8000` instead of source-level commands. OpenOCD's Telnet console is on port 4444. Halt before accessing registers or memory; use aligned word accesses for FR2476 peripheral registers.

## MSPFlasher and CCS

These examples use [MSPFlasher 1.3.20](https://www.ti.com/tool/MSP430-FLASHER), executable `MSP430Flasher.exe`. Select the **debug COM** and specify `VCC=3300` to match this probe's fixed-voltage implementation. `-g` disables the tool's log file.

Read main memory and verify the supplied blink:

```powershell
New-Item -ItemType Directory -Force build | Out-Null
MSP430Flasher.exe -g -i COM5 -n MSP430FR2476 -j slow -r '[build/main-readback.hex,MAIN]' -z '[VCC=3300]'
MSP430Flasher.exe -g -i COM5 -n MSP430FR2476 -j slow -v blink_msp430.hex -z '[VCC=3300]'
```

Erase main memory, program, verify and reset into the application:

```powershell
MSP430Flasher.exe -g -i COM5 -n MSP430FR2476 -j slow -e ERASE_MAIN -w blink_msp430.hex -v -z '[VCC=3300,RESET]'
```

`-j slow`, `medium` and `fast` select clock presets. MSPFlasher 1.3.20 automatically detects SBW/JTAG; its old `-m` interface selector is no longer functional. Use OpenOCD when an explicit transport is needed. Do not use `-s` with this firmware: that option permits a forced TI probe-firmware update.

In CCS, select the MSP-FET connection and the actual MSP430 device, using the debug interface. The application COM remains the UART bridge. Use the externally powered, fixed 3.3 V setup and decline TI probe-firmware updates. Compatibility is based on MSPDS 3.15.1.1; a newer TI software package requesting a different probe firmware must not replace this firmware with a TI image.

## UART and BSL

For ordinary UART, open the **application COM** with your target's baud rate, parity and stop bits. Selecting 9728 baud, 8N1 requests autobaud detection; selecting a normal baud rate returns to manual operation. SEND_BREAK is supported. There are no target RTS/CTS signals.

For FR2476 UART BSL, use [TI BSL Scripter](https://www.ti.com/tool/MSPBSL), with 8 data bits, even parity and one stop bit. The examples below use version 3.4.0.2. It sends the special line-coding request that makes the probe drive TEST/RST; no second COM session is needed.

The BSL password is the current 32-byte interrupt-vector area, `0xffe0` through `0xffff`. An incorrect password can erase the target's main and information memory. Use the password matching the current image; programming new vectors changes it. See the [TI FRAM BSL guide](https://www.ti.com/lit/pdf/slau550).

If debug access is available, first capture those exact bytes through the debug COM:

```powershell
New-Item -ItemType Directory -Force build | Out-Null
MSP430Flasher.exe -g -i COM5 -n MSP430FR2476 -j slow -r '[build/bsl-password.txt,0xFFE0-0xFFFF]' -z '[VCC=3300]'
if ($LASTEXITCODE -ne 0) { throw 'Could not read the BSL password.' }
```

Do not reprogram the target between this export and the BSL session. If the password is already known, supply it as a TI-TXT file containing `@FFE0`, the exact 32 bytes and `q`; the debug-COM export is then unnecessary.

Save this as `build/bsl-read.txt`. The file names inside a BSL Scripter script are relative to that script:

```text
MODE FRxx UART 9600 COM7 PARITY
RX_PASSWORD bsl-password.txt
TX_BSL_VERSION
TX_DATA_BLOCK 0x8000 0x002C bsl-readback.txt
```

Run it from the repository root:

```powershell
BSL-Scripter.exe build/bsl-read.txt
```

This enters BSL, authenticates, reads the BSL version and saves the blink's 44-byte body. To program the supplied FR2476 blink in that authenticated session, append `RX_DATA_BLOCK ../blink_msp430.hex` to the script. BSL Scripter accepts Intel HEX as well as TI-TXT. After BSL Scripter exits, reset the target physically or through the debug interface to run its application:

```powershell
MSP430Flasher.exe -g -i COM5 -n MSP430FR2476 -j slow -z '[VCC=3300,RESET]'
```

FR2476 BSL supports 9600, 19200, 38400, 57600 and 115200 baud. Change speed through the BSL tool so both target and bridge agree. For custom host software, this firmware interprets 9601 baud as BSL entry and 9602 as attachment without a TEST/RST entry sequence. Both selectors initially configure UART at 9600 baud, 8E1. These are control selectors, not physical UART rates. The dedicated legacy MSP430 1xx/4xx entry sequence is not implemented.

[msp430_kibsl](https://github.com/gentilkiwi/msp430_kibsl) normally uses DTR/RTS for BSL entry and DTR for the final reset. This firmware does not map those signals to TEST/RST. Using KIBSL therefore requires compatible entry and reset handling, or separate entry and reset operations.

## Arm SWD/JTAG through CMSIS-DAP

Save this as `cmsis-dap.cfg`:

```tcl
adapter driver cmsis-dap
adapter usb vid_pid 0x2047 0x0013
# adapter serial YOUR_PROBE_SERIAL
```

Uncomment and replace the serial selector when needed. For older OpenOCD builds, the legacy VID/PID spelling is `cmsis_dap_vid_pid 0x2047 0x0013`. An example with a separate RP2040 target connected by SWD:

```powershell
openocd -f cmsis-dap.cfg -c "transport select swd" -f target/rp2040.cfg -c "adapter speed 1000; init; reset run; shutdown"
openocd -f cmsis-dap.cfg -c "transport select swd" -f target/rp2040.cfg -c "adapter speed 1000; program target.elf verify reset exit"
```

For an RP2350 Arm target, use `target/rp2350.cfg`. The target file describes the MCU connected to the probe, not the MCU running this firmware. For a JTAG-capable target, select `jtag` before loading that target's JTAG-compatible configuration. The RP2040/RP2350 examples above are SWD configurations. The miniature probe has no JTAG support.

### Windows RDP / native WinUSB

With [OpenOCD change 10339](https://review.openocd.org/c/openocd/+/10339) built in, add this to `cmsis-dap.cfg`:

```tcl
cmsis-dap backend winusb
```

Automatic interface discovery normally suffices. To select this firmware's CMSIS-DAP interface explicitly, use `cmsis-dap winusb interface 4`. This is the native backend's selector; `cmsis-dap usb interface` belongs to the libusb backend.

Redirect the composite probe into the remote Windows session. If the probe disappears after a reboot, reselect the device in the RDP client. TI FET access still uses its debug COM and is independent of the CMSIS-DAP backend.

## Update the probe with picotool

These commands use [picotool 2.3.1](https://github.com/raspberrypi/picotool/blob/2.3.1/README.md). Inspect the file without accessing hardware:

```powershell
picotool info -a build/pico_sbw.uf2
```

Put the intended probe in BOOTSEL, then program, verify and start it:

```powershell
picotool load -v -x build/pico_sbw.uf2 --ser YOUR_PROBE_SERIAL
```

BOOTSEL uses the Raspberry Pi ROM USB identity: do not pass the runtime TI VID/PID for this command. Alternatively, copy the UF2 to the BOOTSEL drive as described in the README.

To request BOOTSEL from this running firmware, with only the intended matching probe accessible:

```powershell
# Pico 2
picotool reboot -u -f --vid 0x2047 --pid 0x0013

# Pico / miniature Debug Probe: explicit RP2040 selection on Windows
picotool reboot -u -f --vid 0x2047 --pid 0x0013 --rp2040
```

In picotool 2.3.1, the [custom-identity runtime reset path](https://github.com/raspberrypi/picotool/blob/2.3.1/picoboot_connection/picoboot_connection.c#L137) does not check `--ser`. Keep only the intended matching probe accessible, or select its current USB `--bus` and `--address`. Serial selection applies in BOOTSEL. After the reboot, use the BOOTSEL command above with the default Raspberry Pi identity.

On Linux, configure USB permissions for both the Raspberry Pi BOOTSEL identity and runtime `2047:0013`; the [upstream udev rules](https://github.com/raspberrypi/picotool/blob/2.3.1/udev/60-picotool.rules) cover Raspberry Pi identities only. Picotool uses libusb. Some Windows RDP redirection setups prevent discovery; the OpenOCD WinUSB patch does not change this. BOOTSEL may need separate redirection, or a UF2 copy/picotool operation on the machine physically hosting the USB device.

## Connection problems

- Recheck the selected interface, target power, common ground and the README pinout. Start with 100 kHz SBW or 250 kHz JTAG.
- After a TI serial timeout or framing error, wait at least 1.1 seconds and restart OpenOCD. Reconnecting does not restore partially written target memory.
- After flashing the probe through SWD, fully restart it so both cores boot the new firmware, then recheck its USB identity and COM numbers.
- OpenOCD catalogue coverage does not mean every device or operation has been physically tested. The TI adapter excludes legacy eZ430/MSP-FET430UIF, special-activation families, MSP430i Flash programming and raw JTAG chains; macOS serial support is not implemented.
