/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include <stdint.h>

/* The header above credits the project adaptation.
 * Original upstream notices below remain applicable. */

/* Adapted from TI MSPDS 3.15.1.1. */

/**
* \ingroup MODULMACROS
*
* \file GetDcoFrequency.c
*
* \brief <FILEBRIEF>
*
*/
/*
 * Copyright (C) 2012 Texas Instruments Incorporated - http://www.ti.com/
 *
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted provided that the following conditions
 *  are met:
 *
 *    Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 *    Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the
 *    distribution.
 *
 *    Neither the name of Texas Instruments Incorporated nor the names of
 *    its contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 *  "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 *  LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 *  A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 *  OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 *  SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 *  LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 *  DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 *  THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 *  (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 *  OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "arch.h"
#include "edt.h"
#include "hal.h"
#include "hal_ref.h"
#include "stream.h"
#include "JTAG_defs.h"
#include "error_def.h"
#include "calibration.h"
#include "hw_compiler_specific.h"

#define FlashUpperBoarder 2140000ul // 2,14 MHz
#define FlashLowerBoarder 1410000ul // 1,41 MHz

static const uint16_t loopDco[] =
    {
        0x40b2, 0x5a80, 0x0120, 0xc232, 0xc0f2, 0x003f, 0x0057, 0xd0f2,
        0x0007, 0x0057, 0x45c2, 0x0056, 0x46c2, 0x0057, 0x43c2, 0x0058,
        0xea0a, 0xe909, 0x5319, 0x23fe, 0x531a, 0x23fc, 0x4303, 0x3fff};
static const uint16_t sizeLoopDco = (uint16_t)(sizeof(loopDco) / sizeof(*loopDco));

static const uint16_t loopFll[] =
    {
        0x40b2, 0x5a80, 0x0120, 0xc232, 0xd072, 0x0040, 0x4032, 0x0040,
        0x40f2, 0x0080, 0x0052, 0x43c2, 0x0050, 0x45c2, 0x0051, 0xd0f2,
        0x0080, 0x0053, 0xc0f2, 0x005f, 0x0054, 0xea0a, 0xe909, 0x5319,
        0x23fe, 0x531a, 0x23fc, 0x4303, 0x3fff};
static const uint16_t sizeLoopFll = (uint16_t)(sizeof(loopFll) / sizeof(*loopFll));

static uint32_t (*ReadCounterRegsFunc)() = 0;
static void (*WriteRegFunc)(int16_t, uint32_t) = 0;
static void (*SetPCFunc)(uint32_t) = 0;
static void (*WriteRamFunc)(uint16_t, const uint16_t *, uint16_t) = 0;
static void (*ReadRamFunc)(uint16_t, uint16_t *, uint16_t) = 0;
static HalFuncInOut SyncFunc = 0;

static void readFromRam(uint16_t address, uint16_t *buffer, uint16_t numWords) {
    while (numWords-- > 0) {
        *buffer = ReadMemWord(address);
        address += 2;
        buffer++;
    }
}

static void writeToRam(uint16_t address, const uint16_t *data, uint16_t numWords) {
    while (numWords-- > 0) {
        WriteMemWord(address, *data);
        address += 2;
        data++;
    }
}

static void readFromRamX(uint16_t address, uint16_t *buffer, uint16_t numWords) {
    while (numWords-- > 0) {
        *buffer = ReadMemWordX(address);
        address += 2;
        buffer++;
    }
}

static void writeToRamX(uint16_t address, const uint16_t *data, uint16_t numWords) {
    while (numWords-- > 0) {
        WriteMemWordX(address, *data);
        address += 2;
        data++;
    }
}

static uint32_t readCounterRegisters() {
    uint32_t ret;

    uint16_t r9 = 0, r10 = 0;
    uint32_t counter = 0;

    r9 = ReadCpuReg_uShort(9);
    r10 = ReadCpuReg_uShort(10);
    counter = r10;
    ret = (counter << 16) | r9;
    return ret;
}

static uint32_t readCounterRegistersX() {
    uint32_t ret;

    uint32_t r9 = 0, r10 = 0;

    r9 = ReadCpuRegX(9);
    r10 = ReadCpuRegX(10);
    ret = (r10 << 16) | r9;
    return ret;
}

static void writeRegister(int16_t r, uint32_t value) {
    WriteCpuReg(r, value);
}

static void writeRegisterX(int16_t r, uint32_t value) {
    WriteCpuRegX(r, value);
}

static void setPC(uint32_t address) {
    SetPc(address);
}

static void setPCX(uint32_t address) {
    SetPcX(address);
}

static void setPCJtag(uint32_t address) {
    SetPcJtagBug(address);
    IHIL_Tclk(1);
}

/*
 * Inserted into GetDcoFrequency.c by import_ti_hal.py. The TI counter funclets,
 * register accessors and search algorithms remain in that translation unit.
 */
struct calibration_settings {
    uint16_t ram_start, dco, bcs1;
};

static bool sample_frequency(void *ctx, uint32_t hold_us, uint32_t *counter, uint32_t *elapsed_us) {
    const struct calibration_settings *settings = ctx;
    uint32_t start;
    StreamSafe saved;
    unsigned char args[8] = {0x20, 0x01, 0x80, 0x5a, 0, 0, 0, 0};
    int16_t status;
    bool ret;

    /* JTAG-bug devices can corrupt RAM during the preceding sample. */
    SetPCFunc(ROM_ADDR);

    if (settings->bcs1) {
        WriteRamFunc(settings->ram_start, loopDco, sizeLoopDco);
    } else {
        WriteRamFunc(settings->ram_start, loopFll, sizeLoopFll);
    }

    WriteRegFunc(5, settings->dco);
    WriteRegFunc(6, settings->bcs1);
    SetPCFunc(settings->ram_start);
    cntrl_sig_release();
    start = ti_hal_micros();
    ti_hal_delay(hold_us);
    *elapsed_us = (uint32_t)(ti_hal_micros() - start);

    STREAM_internal_stream(args, sizeof(args), NULL, 0, &saved);
    status = SyncFunc(MESSAGE_NEW_MSG | MESSAGE_LAST_MSG);
    STREAM_external_stream(&saved);

    if (status < 0) {
        ti_hal_fail(TI_HAL_IO_ERROR);
    }

    *counter = ReadCounterRegsFunc();
    ret = *elapsed_us != 0;
    return ret;
}

static uint32_t measureFrequency(uint16_t ram_start, uint16_t dco, uint16_t bcs1) {
    struct calibration_settings settings = {ram_start, dco, bcs1};
    uint32_t ret;

    ret = ti_calibration_measure(sample_frequency, &settings);
    return ret;
}

int16_t findDcoSettings(uint16_t jtagBug) {
    int16_t ret;

    uint16_t MAXRSEL = 0x7;
    uint16_t DCO = 0x0;
    uint16_t BCS1 = 0x6;
    uint16_t BackupRam[30];
    uint16_t RamStart = 0;
    uint32_t DcoFreq = 0;
    int16_t allowedSteps;

    // get target RAM start

    if (STREAM_get_word(&RamStart) < 0) {
        ret = (HALERR_EXECUTE_FUNCLET_NO_RAM_START);
        goto ti_return;
    }

    if (STREAM_get_word(&MAXRSEL) < 0) {
        ret = (HALERR_EXECUTE_FUNCLET_NO_MAXRSEL);
        goto ti_return;
    }

    if (MAXRSEL == 0xF) {
        BCS1 = 0x9;
    }

    SetPCFunc(ROM_ADDR); //Prevent Ram corruption on F123/F413

    //----------------Backup original Ram content--------------
    ReadRamFunc(RamStart, BackupRam, sizeLoopDco);

    // ----------------Download DCO measure funclet------------
    WriteRamFunc(RamStart, loopDco, sizeLoopDco);

    // do measurement
    allowedSteps = 40;

    do {
        DcoFreq = measureFrequency(RamStart, (DCO << 5), (0x80 | BCS1));
        //Ram content will probably be corrupted after each measurement on devices with jtag bug
        //Reupload on every iteration

        if (jtagBug) {
            WriteRamFunc(RamStart, loopDco, sizeLoopDco);
        }

        if (DcoFreq == 0) {
            allowedSteps = 0;
            goto restore_dco_ram;
        }

        if (DcoFreq > FlashUpperBoarder) { // Check for upper limit - 10%.
            if (DCO-- == 0) {
                DCO = 7;

                if (BCS1-- == 0) {
                    allowedSteps = 0;
                    goto restore_dco_ram; // Couldn't get DCO working with correct frequency.
                }
            }
        } else if (DcoFreq < FlashLowerBoarder) { // Check for lower limit + 10%.
            if (++DCO > 7) {
                DCO = 0;

                if (++BCS1 > MAXRSEL) {
                    allowedSteps = 0;
                    goto restore_dco_ram; // Couldn't get DCO working with correct frequency.
                }
            }
        } else {
            break;
        }
    } while (--allowedSteps > 0);

restore_dco_ram:
    // restore Ram content
    WriteRamFunc(RamStart, BackupRam, sizeLoopDco);

    if (allowedSteps <= 0) {
        ret = (-1);
        goto ti_return; // Couldn't get DCO working with correct frequency.
    }

    // measurement end

    // return measured values
    STREAM_put_word((DCO << 5));
    STREAM_put_word((0x80 | BCS1));
    STREAM_put_word(0);
    ret = 0;

ti_return:
    return ret;
}

int16_t findFllSettings(uint16_t jtagBug) {
    int16_t ret;

    uint16_t first = 0, last = 27, mid, reload = 0;
    uint16_t BackupRam[30];
    uint16_t RamStart = 0;
    uint32_t DcoFreq = 0;

    // get target RAM start

    if (STREAM_get_word(&RamStart) < 0) {
        ret = (HALERR_EXECUTE_FUNCLET_NO_RAM_START);
        goto ti_return;
    }

    SetPCFunc(ROM_ADDR); //Prevent Ram corruption on F123/F413

    //----------------Backup original Ram content--------------
    ReadRamFunc(RamStart, BackupRam, sizeLoopFll);

    // ----------------Download FLL measure funclet------------
    WriteRamFunc(RamStart, loopFll, sizeLoopFll);

    // Binary search through the available frequencies selecting the highest frequency < (476KHz - 10%).

    while (first + 1 < last) {
        mid = (last + first) / 2;
        reload = 0;

        // Select DCO range from 0.23MHz to 11.2MHz. Specify frequency via Ndco. Disable Modulation. Enable DCO+.
        DcoFreq = measureFrequency(RamStart, (mid << 3), 0);

        //Ram content will probably be corrupted after each measurement on devices with jtag bug
        //Reupload on every iteration

        if (jtagBug) {
            WriteRamFunc(RamStart, loopFll, sizeLoopFll);
        }

        if (DcoFreq == 0) {
            break;
        } else {
            if (DcoFreq > FlashUpperBoarder) { // Max. Flash Controller frequency - 10%.
                last = mid;
                reload = 1;
            } else {
                first = mid;
            }
        }
    }

    if (reload && DcoFreq) {
        DcoFreq = measureFrequency(RamStart, (first << 3), 0);
    }

    // restore Ram content
    WriteRamFunc(RamStart, BackupRam, sizeLoopFll);

    if (((DcoFreq < 257000 * 5) || (DcoFreq > 476000 * 5))) {
        ret = -1;
        goto ti_return;
    }

    // measurement end

    // return measured values
    STREAM_put_word(0x00);
    STREAM_put_word((first << 3));
    STREAM_put_word(0x80);
    STREAM_put_word(0x80);
    STREAM_put_word(0);
    ret = 0;

ti_return:
    return ret;
}

HAL_FUNCTION(_hal_GetDcoFrequency) {
    int16_t ret;

    ReadCounterRegsFunc = readCounterRegisters;
    WriteRegFunc = writeRegister;
    SetPCFunc = setPC;
    WriteRamFunc = writeToRam;
    ReadRamFunc = readFromRam;
    SyncFunc = HAL_SyncJtag_Conditional_SaveContext;
    ret = findDcoSettings(0);
    return ret;
}

HAL_FUNCTION(_hal_GetDcoFrequencyJtag) {
    int16_t ret;

    ReadCounterRegsFunc = readCounterRegisters;
    WriteRegFunc = writeRegister;
    SetPCFunc = setPCJtag;
    WriteRamFunc = writeToRam;
    ReadRamFunc = readFromRam;
    SyncFunc = HAL_SyncJtag_Conditional_SaveContext;
    ret = findDcoSettings(1);
    return ret;
}

HAL_FUNCTION(_hal_GetDcoFrequencyX) {
    int16_t ret;

    ReadCounterRegsFunc = readCounterRegistersX;
    WriteRegFunc = writeRegisterX;
    SetPCFunc = setPCX;
    WriteRamFunc = writeToRamX;
    ReadRamFunc = readFromRamX;
    SyncFunc = HAL_SyncJtag_Conditional_SaveContextX;
    ret = findDcoSettings(0);
    return ret;
}

HAL_FUNCTION(_hal_GetFllFrequency) {
    int16_t ret;

    ReadCounterRegsFunc = readCounterRegisters;
    WriteRegFunc = writeRegister;
    SetPCFunc = setPC;
    WriteRamFunc = writeToRam;
    ReadRamFunc = readFromRam;
    SyncFunc = HAL_SyncJtag_Conditional_SaveContext;
    ret = findFllSettings(0);
    return ret;
}

HAL_FUNCTION(_hal_GetFllFrequencyJtag) {
    int16_t ret;

    ReadCounterRegsFunc = readCounterRegisters;
    WriteRegFunc = writeRegister;
    SetPCFunc = setPCJtag;
    WriteRamFunc = writeToRam;
    ReadRamFunc = readFromRam;
    SyncFunc = HAL_SyncJtag_Conditional_SaveContext;
    ret = findFllSettings(1);
    return ret;
}

HAL_FUNCTION(_hal_GetFllFrequencyX) {
    int16_t ret;

    ReadCounterRegsFunc = readCounterRegistersX;
    WriteRegFunc = writeRegisterX;
    SetPCFunc = setPCX;
    WriteRamFunc = writeToRamX;
    ReadRamFunc = readFromRamX;
    SyncFunc = HAL_SyncJtag_Conditional_SaveContextX;
    ret = findFllSettings(0);
    return ret;
}
