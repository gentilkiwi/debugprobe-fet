/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdint.h>

/* Adapted from TI MSPDS 3.15.1.1. */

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

/**
 @brief Structure of pointers to all exported EDT functions.
*/
struct edt_common_methods {
    int16_t (*Init)(void);
    int16_t (*SetVcc)(uint16_t);
    void (*SwitchVccFET)(uint16_t);
    int16_t (*GetVcc)(double *, double *);
    int16_t (*SetProtocol)(uint16_t);
    void (*SetPsaTCLK)(uint16_t);
    int16_t (*Open)(unsigned char state);
    int16_t (*Close)(void);
    void (*Delay_1us)(uint16_t);
    void (*Delay_1ms)(uint16_t);
    int16_t (*Loop)(uint16_t);
    void (*EntrySequences)(unsigned char);
    void (*SetReset)(unsigned char); // Set the Reset pin to the specified value
    void (*SetTest)(unsigned char);  // Set the Test pin to the specified value
    void (*SetJtagSpeed)(uint16_t, uint16_t);
    void (*ConfigureSetPc)(uint16_t);
    void (*initDelayTimer)(void);
    void (*BSL_EntrySequence)(uint16_t switchBypassOff);
    void (*SetTMS)(unsigned char); // Set the TMS pin to the specified value
    void (*SetTCK)(unsigned char); // Set the TCK pin to the specified value
    void (*SetTDI)(unsigned char); // Set the TDI pin to the specified value
    int16_t (*regulateVcc)(void);
    void (*setFpgaTimeOut)(uint16_t state);
    uint16_t (*getFpgaVersion)(void);
    void (*ReadADC12)(void);
    void (*ConfigFpgaIoMode)(uint16_t mode);
    void (*BSL_EntrySequence1xx_4xx)(void);
    void (*SetToolID)(uint16_t id);
};
typedef struct edt_common_methods edt_common_methods_t;

struct edt_distinct_methods {
    int16_t (*TapReset)(void);
    int16_t (*CheckJtagFuse)(void);
    unsigned char (*Instr)(unsigned char);
    unsigned char (*Instr04)(unsigned char);
    unsigned char (*SetReg_XBits08)(unsigned char);
    uint16_t (*SetReg_XBits16)(uint16_t);
    uint32_t (*SetReg_XBits20)(uint32_t);
    uint32_t (*SetReg_XBits32)(uint32_t);
    uint64_t (*SetReg_XBits35)(uint64_t *Data);
    uint64_t (*SetReg_XBits64)(uint64_t);
    uint64_t (*SetReg_XBits8_64)(uint64_t, uint16_t, uint16_t);
    uint64_t (*SetReg_XBits)(uint64_t *Data, uint16_t count);
    void (*Tclk)(unsigned char);
    void (*StepPsa)(uint32_t);
    int16_t (*BlowFuse)(unsigned char); // Blow the JTAG acces fuse
    unsigned char (*GetPrevInstruction)(void);
    int16_t (*write_read_Dp)(unsigned char address, uint32_t *data, uint16_t rnw);
    int16_t (*write_read_Ap)(uint32_t address, uint32_t *data, uint16_t rnw);
    int16_t (*write_read_mem_Ap)(uint16_t ap_sel, uint32_t address, uint32_t *data, uint16_t rnw);
    uint32_t (*GetJtagIdCode)();
    unsigned char (*SwdTransferData)(unsigned char regiser, uint32_t *data, unsigned char rnw);
};
typedef struct edt_distinct_methods edt_distinct_methods_t;
