/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdint.h>

/* Adapted from TI MSPDS 3.15.1.1. */

/**
* \ingroup MODULHAL
*
* \file edt.h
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

#include "JTAG_defs.h"
#include "hil_Structs.h"
#include "hal.h"

typedef void (*HilInitFunc)();
typedef void (*HilInitGetEdtCommenFunc)(edt_common_methods_t *edt_commen);
typedef void (*HilInitGetEdtDistinctFunc)(edt_distinct_methods_t *edt_distinct);

extern const edt_common_methods_t _edt_Common_Methods;
extern const edt_distinct_methods_t _edt_Distinct_Methods;

extern uint16_t altRomAddressForCpuRead;
extern uint16_t wdtctlAddress5xx;
extern DevicePowerSettings devicePowerSettings;

// Hil common methods

static inline int16_t IHIL_Init(void) {
    int16_t ret;

    ret = _edt_Common_Methods.Init();
    return ret;
}

static inline int16_t IHIL_SetVcc(uint16_t vcc) {
    int16_t ret;

    ret = _edt_Common_Methods.SetVcc(vcc);
    return ret;
}

static inline void IHIL_SwitchVccFET(uint16_t switchVccFET) {
    _edt_Common_Methods.SwitchVccFET(switchVccFET);
}

static inline int16_t IHIL_GetVcc(double *Vcc, double *ExtVcc) {
    int16_t ret;

    ret = _edt_Common_Methods.GetVcc(Vcc, ExtVcc);
    return ret;
}

static inline int16_t IHIL_SetProtocol(uint16_t protocol_id) {
    int16_t ret;

    ret = _edt_Common_Methods.SetProtocol(protocol_id);
    return ret;
}

static inline void IHIL_SetPsaTCLK(uint16_t tclkValue) {
    _edt_Common_Methods.SetPsaTCLK(tclkValue);
}

static inline int16_t IHIL_Open(unsigned char state) {
    int16_t ret;

    ret = _edt_Common_Methods.Open(state);
    return ret;
}

static inline int16_t IHIL_Close(void) {
    int16_t ret;

    ret = _edt_Common_Methods.Close();
    return ret;
}

static inline void IHIL_Delay_1us(uint16_t usecs) {
    _edt_Common_Methods.Delay_1us(usecs);
}

static inline void IHIL_Delay_1ms(uint16_t msecs) {
    _edt_Common_Methods.Delay_1ms(msecs);
}

static inline int16_t IHIL_IccMonitor_Process(uint16_t flags) {
    int16_t ret;

    ret = _edt_Common_Methods.Loop(flags);
    return ret;
}

static inline void IHIL_EntrySequences(unsigned char states) {
    _edt_Common_Methods.EntrySequences(states);
}

static inline void IHIL_BSL_EntrySequence(uint16_t switchBypassOff) {
    _edt_Common_Methods.BSL_EntrySequence(switchBypassOff);
}

static inline void IHIL_BSL_EntrySequence1xx_4xx() {
    _edt_Common_Methods.BSL_EntrySequence1xx_4xx();
}

static inline void IHIL_SetReset(unsigned char value) {
    _edt_Common_Methods.SetReset(value);
}

static inline void IHIL_SetTest(unsigned char value) {
    _edt_Common_Methods.SetTest(value);
}

static inline void IHIL_SetTMS(unsigned char value) {
    _edt_Common_Methods.SetTMS(value);
}

static inline void IHIL_SetTCK(unsigned char value) {
    _edt_Common_Methods.SetTCK(value);
}

static inline void IHIL_SetTDI(unsigned char value) {
    _edt_Common_Methods.SetTDI(value);
}

static inline void IHIL_InitDelayTimer(void) {
    _edt_Common_Methods.initDelayTimer();
}

static inline void IHIL_SetJtagSpeed(uint16_t jtagSpeed, uint16_t sbwSpeed) {
    _edt_Common_Methods.SetJtagSpeed(jtagSpeed, sbwSpeed);
}

static inline void IHIL_ConfigureSetPc(uint16_t PCclockBeforeCapture) {
    _edt_Common_Methods.ConfigureSetPc(PCclockBeforeCapture);
}

// Hil distinct methods

static inline int16_t IHIL_TapReset(void) {
    int16_t ret;

    ret = _edt_Distinct_Methods.TapReset();
    return ret;
}

static inline int16_t IHIL_CheckJtagFuse(void) {
    int16_t ret;

    ret = _edt_Distinct_Methods.CheckJtagFuse();
    return ret;
}

static inline void IHIL_Tclk(unsigned char tclk) {
    _edt_Distinct_Methods.Tclk(tclk);
}

static inline char IHIL_Instr4(unsigned char ir) {
    char ret;

    ret = _edt_Distinct_Methods.Instr04(ir);
    return ret;
}

static inline void IHIL_StepPsa(uint32_t length) {
    _edt_Distinct_Methods.StepPsa(length);
}

static inline int16_t IHIL_BlowFuse(unsigned char targetHasTestVpp) {
    int16_t ret;

    ret = _edt_Distinct_Methods.BlowFuse(targetHasTestVpp);
    return ret;
}

static inline unsigned char IHIL_GetPrevInstruction() {
    unsigned char ret;

    ret = _edt_Distinct_Methods.GetPrevInstruction();
    return ret;
}

static inline void IHIL_TCLK(void) {
    IHIL_Tclk(0);
    IHIL_Tclk(1);
}

static inline uint64_t SetReg_XBits(uint64_t *Data, uint16_t count) {
    uint64_t ret;

    ret = _edt_Distinct_Methods.SetReg_XBits(Data, count);
    return ret;
}

static inline uint64_t SetReg_35Bits(uint64_t *Data) {
    uint64_t ret;

    ret = _edt_Distinct_Methods.SetReg_XBits35(Data);
    return ret;
}

static inline unsigned char SetReg_8Bits(unsigned char data) {
    unsigned char ret;

    ret = _edt_Distinct_Methods.SetReg_XBits08(data);
    return ret;
}

static inline uint16_t SetReg_16Bits(uint16_t data) {
    uint16_t ret;

    ret = _edt_Distinct_Methods.SetReg_XBits16(data);
    return ret;
}

static inline uint32_t SetReg_20Bits(uint32_t data) {
    uint32_t ret;

    ret = _edt_Distinct_Methods.SetReg_XBits20(data);
    return ret;
}

static inline uint32_t SetReg_32Bits(uint32_t data) {
    uint32_t ret;

    ret = _edt_Distinct_Methods.SetReg_XBits32(data);
    return ret;
}

static inline uint64_t SetReg_64Bits(uint64_t data) {
    uint64_t ret;

    ret = _edt_Distinct_Methods.SetReg_XBits64(data);
    return ret;
}

//ARM interface functions

static inline int16_t IHIL_Write_Read_Dp(unsigned char address, uint32_t *data, uint16_t rnw) {
    int16_t ret;

    ret = _edt_Distinct_Methods.write_read_Dp(address, data, rnw);
    return ret;
}

static inline int16_t IHIL_Write_Read_Ap(uint32_t address, uint32_t *data, uint16_t rnw) {
    int16_t ret;

    ret = _edt_Distinct_Methods.write_read_Ap(address, data, rnw);
    return ret;
}

static inline int16_t IHIL_Write_Read_Mem_Ap(uint16_t ap_sel, uint32_t address, uint32_t *data, uint16_t rnw) {
    int16_t ret;

    ret = _edt_Distinct_Methods.write_read_mem_Ap(ap_sel, address, data, rnw);
    return ret;
}

static inline unsigned char IHIL_SwdTransferData(unsigned char regiser, uint32_t *data, unsigned char rnw) {
    unsigned char ret;

    ret = _edt_Distinct_Methods.SwdTransferData(regiser, data, rnw);
    return ret;
}

static inline uint64_t SetReg8_64Bits(uint64_t data, uint16_t loopCount, uint16_t PG) {
    uint64_t ret;

    ret = _edt_Distinct_Methods.SetReg_XBits8_64(data, loopCount, PG);
    return ret;
}

// JTAG instruction register access

static inline int16_t cntrl_sig_low_byte() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_CNTRL_SIG_LOW_BYTE);
    return ret;
}

static inline int16_t cntrl_sig_capture() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_CNTRL_SIG_CAPTURE);
    return ret;
}

static inline int16_t cntrl_sig_high_byte() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_CNTRL_SIG_HIGH_BYTE);
    return ret;
}

static inline int16_t cntrl_sig_16bit() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_CNTRL_SIG_16BIT);
    return ret;
}

static inline int16_t cntrl_sig_release() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_CNTRL_SIG_RELEASE);
    return ret;
}

static inline int16_t addr_16bit() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_ADDR_16BIT);
    return ret;
}

static inline int16_t addr_capture() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_ADDR_CAPTURE);
    return ret;
}

static inline int16_t data_16bit() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_DATA_16BIT);
    return ret;
}

static inline int16_t data_capture() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_DATA_CAPTURE);
    return ret;
}

static inline int16_t data_to_addr() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_DATA_TO_ADDR);
    return ret;
}

static inline int16_t data_quick() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_DATA_QUICK);
    return ret;
}

static inline int16_t config_fuses() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_CONFIG_FUSES);
    return ret;
}

static inline int16_t eem_data_exchange() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_EMEX_DATA_EXCHANGE);
    return ret;
}

static inline int16_t eem_data_exchange32() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_EMEX_DATA_EXCHANGE32);
    return ret;
}

static inline int16_t eem_read_control() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_EMEX_READ_CONTROL);
    return ret;
}

static inline int16_t eem_write_control() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_EMEX_WRITE_CONTROL);
    return ret;
}

static inline int16_t eem_read_trigger() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_EMEX_READ_TRIGGER);
    return ret;
}

static inline int16_t data_psa() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_DATA_PSA);
    return ret;
}

static inline int16_t shift_out_psa() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_SHIFT_OUT_PSA);
    return ret;
}

static inline int16_t flash_16bit_update() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_FLASH_16BIT_UPDATE);
    return ret;
}

static inline int16_t jmb_exchange() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_JMB_EXCHANGE);
    return ret;
}

static inline int16_t device_ip_pointer() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_DEVICE_ID);
    return ret;
}

static inline int16_t core_ip_pointer() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_COREIP_ID);
    return ret;
}

static inline int16_t jstate_read() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_JSTATE_ID);
    return ret;
}

static inline int16_t test_reg() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_TEST_REG);
    return ret;
}

static inline int16_t test_reg_3V() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_TEST_3V_REG);
    return ret;
}

static inline int16_t prepare_blow() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_PREPARE_BLOW);
    return ret;
}

static inline int16_t ex_blow() {
    int16_t ret;

    ret = _edt_Distinct_Methods.Instr(IR_EX_BLOW);
    return ret;
}

#define OUT1RDY 0x0008
#define OUT0RDY 0x0004
#define IN1RDY 0x0002
#define IN0RDY 0x0001

#define JMB32B 0x0010
#define OUTREQ 0x0004
#define INREQ 0x0001

// JTAG logic functions

static inline int16_t isInstrLoad() {
    int16_t ret;

    cntrl_sig_capture();

    if ((SetReg_16Bits(0) & (CNTRL_SIG_INSTRLOAD | CNTRL_SIG_READ)) != (CNTRL_SIG_INSTRLOAD | CNTRL_SIG_READ)) {
        ret = -1;
    } else {
        ret = 0;
    }

    return ret;
}

static inline int16_t instrLoad() {
    int16_t ret;

    uint16_t i = 0;

    cntrl_sig_low_byte();
    SetReg_8Bits(CNTRL_SIG_READ);
    IHIL_Tclk(1);

    for (i = 0; i < 10; i++) {
        if (isInstrLoad() == 0) {
            ret = 0;
            goto ti_return;
        }

        IHIL_TCLK();
    }

    ret = -1;

ti_return:
    return ret;
}

static inline void halt_cpu() {
    data_16bit();
    SetReg_16Bits(0x3FFF);
    IHIL_Tclk(0);
    cntrl_sig_16bit();
    SetReg_16Bits(0x2409);
    IHIL_Tclk(1);
}

static inline void release_cpu() {
    IHIL_Tclk(0);
    cntrl_sig_16bit();
    SetReg_16Bits(0x2401);
    addr_capture();
    IHIL_Tclk(1);
}

static inline uint16_t ReadMemWord(uint16_t address) {
    uint16_t ret = 0;
    halt_cpu();
    IHIL_Tclk(0);
    addr_16bit();
    SetReg_16Bits(address);
    data_to_addr();
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    ret = SetReg_16Bits(0);
    release_cpu();
    return ret;
}

static inline uint16_t ReadMemWordX(uint32_t address) {
    uint16_t ret = 0;
    halt_cpu();
    IHIL_Tclk(0);
    addr_16bit();
    SetReg_20Bits(address & 0xFFFFF);
    data_to_addr();
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    ret = SetReg_16Bits(0);
    release_cpu();
    return ret;
}

static inline uint16_t ReadMemWordXv2(uint32_t address) {
    uint16_t ret = 0;
    IHIL_Tclk(0);
    addr_16bit();
    SetReg_20Bits(address & 0xFFFFF);
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    data_capture();
    ret = SetReg_16Bits(0);
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    IHIL_Tclk(1);
    return ret;
}

static inline void WriteMemWord(uint16_t address, uint16_t data) {
    halt_cpu();
    IHIL_Tclk(0);
    cntrl_sig_low_byte();
    SetReg_8Bits(0x08);
    addr_16bit();
    SetReg_16Bits(address);
    data_to_addr();
    SetReg_16Bits(data);
    IHIL_Tclk(1);
    release_cpu();
}

static inline void WriteMemWordX(uint32_t address, uint16_t data) {
    halt_cpu();
    IHIL_Tclk(0);
    cntrl_sig_low_byte();
    SetReg_8Bits(0x08);
    addr_16bit();
    SetReg_20Bits(address & 0xFFFFF);
    data_to_addr();
    SetReg_16Bits(data);
    IHIL_Tclk(1);
    release_cpu();
}

static inline void WriteMemWordXv2(uint32_t address, uint16_t data) {
    IHIL_Tclk(0);
    cntrl_sig_16bit();
    SetReg_16Bits(0x0500);
    addr_16bit();
    SetReg_20Bits(address);
    IHIL_Tclk(1);
    data_to_addr();
    SetReg_16Bits(data);
    IHIL_Tclk(0);
    cntrl_sig_16bit();
    SetReg_16Bits(0x0501);
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    IHIL_Tclk(1);
}

static inline void WriteMemByte(uint32_t address, uint16_t data) {
    halt_cpu();
    IHIL_Tclk(0);
    addr_16bit();
    SetReg_16Bits(address);
    data_to_addr();
    SetReg_8Bits(data);
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    release_cpu();
}

static inline uint16_t ReadCpuReg_uShort(uint16_t reg) {
    int16_t op = 0;
    uint16_t ret = 0;

    cntrl_sig_16bit();
    SetReg_16Bits(0x3401);
    data_16bit();
    op = ((reg << 8) & 0x0F00) | 0x4082;
    SetReg_16Bits(op);
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    data_16bit();
    SetReg_16Bits(0x00fe);
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    IHIL_Tclk(1);
    SetReg_16Bits(0);
    ret = SetReg_16Bits(0);
    IHIL_Tclk(0);
    cntrl_sig_16bit();
    SetReg_16Bits(0x2401);
    IHIL_Tclk(1);
    return ret;
}

static inline uint16_t ReadCpuReg(uint16_t reg) {
    int16_t op = 0;
    uint16_t ret = 0;

    cntrl_sig_16bit();
    SetReg_16Bits(0x3401);
    data_16bit();
    op = ((reg << 8) & 0x0F00) | 0x4082;
    SetReg_16Bits(op);
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    data_16bit();
    SetReg_16Bits(0x00fe);
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    IHIL_Tclk(1);
    ret = SetReg_16Bits(0);
    IHIL_Tclk(0);
    cntrl_sig_16bit();
    SetReg_16Bits(0x2401);
    IHIL_Tclk(1);
    return ret;
}

static inline uint32_t ReadCpuRegX(uint16_t reg) {
    uint32_t ret;

    int16_t op = 0;
    uint16_t Rx_l = 0;
    uint16_t Rx_h = 0;

    cntrl_sig_high_byte();
    SetReg_16Bits(0x34);
    op = ((reg << 8) & 0x0F00) | 0x60;
    data_16bit();
    IHIL_Tclk(1);
    SetReg_16Bits(op);
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    data_16bit();
    IHIL_Tclk(1);
    SetReg_16Bits(0x00fc);
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    Rx_l = SetReg_16Bits(0);
    IHIL_Tclk(0);
    IHIL_Tclk(1);
    Rx_h = SetReg_16Bits(0);
    IHIL_Tclk(0);
    cntrl_sig_high_byte();
    SetReg_8Bits(0x24);
    IHIL_Tclk(1);
    ret = ((uint32_t)Rx_h << 16) + Rx_l;
    return ret;
}

static inline uint32_t ReadCpuRegXv2(uint16_t reg) {
    uint32_t ret;

    uint16_t Rx_l = 0;
    uint16_t Rx_h = 0;
    const uint16_t jtagId = cntrl_sig_capture();
    uint16_t jmbAddr;

    if (jtagId == 0x98) {
        jmbAddr = (0x14c);
    } else {
        jmbAddr = (0x18c);
    }

    IHIL_Tclk(0);
    data_16bit();
    IHIL_Tclk(1);
    SetReg_16Bits(reg);
    cntrl_sig_16bit();
    SetReg_16Bits(0x1401);
    data_16bit();
    IHIL_TCLK();

    if (altRomAddressForCpuRead) {
        SetReg_16Bits(0x0ff6);
    } else {
        SetReg_16Bits(jmbAddr);
    }

    IHIL_TCLK();
    SetReg_16Bits(0x3ffd);
    IHIL_Tclk(0);

    if (altRomAddressForCpuRead) {
        cntrl_sig_16bit();
        SetReg_16Bits(0x0501);
    }

    data_capture();
    IHIL_Tclk(1);
    Rx_l = SetReg_16Bits(0);
    IHIL_TCLK();
    Rx_h = SetReg_16Bits(0);
    IHIL_TCLK();
    IHIL_TCLK();
    IHIL_TCLK();

    if (!altRomAddressForCpuRead) {
        cntrl_sig_16bit();
        SetReg_16Bits(0x0501);
    }

    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    ret = ((uint32_t)Rx_h << 16) + Rx_l;
    return ret;
}

static inline void WriteCpuReg(uint16_t reg, uint16_t data) {
    uint16_t op = 0;
    cntrl_sig_16bit();
    SetReg_16Bits(0x3401);
    data_16bit();
    op = (0x4030 | reg);
    SetReg_16Bits(op);
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    data_16bit();
    SetReg_16Bits(data);
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    data_16bit();
    SetReg_16Bits(0x3ffd);
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    cntrl_sig_16bit();
    SetReg_16Bits(0x2401);
    IHIL_Tclk(1);
}

static inline void WriteCpuRegX(uint16_t mova, uint32_t data) {
    const uint16_t op = 0x0080 | mova | ((data >> 8) & 0x0F00);
    cntrl_sig_high_byte();
    SetReg_8Bits(0x34);
    data_16bit();
    IHIL_Tclk(1);
    SetReg_16Bits(op);
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    data_16bit();
    IHIL_Tclk(1);
    SetReg_16Bits(data & 0xFFFF);
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    data_16bit();
    IHIL_Tclk(1);
    SetReg_16Bits(0x3ffd);
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    cntrl_sig_high_byte();
    SetReg_8Bits(0x24);
    IHIL_Tclk(1);
}

// BUGFIX BTT1722 added

static inline void WriteCpuRegXv2(uint16_t mova, uint16_t data) {
    IHIL_Tclk(0);
    data_16bit();
    IHIL_Tclk(1);
    SetReg_16Bits(mova);
    cntrl_sig_16bit();
    SetReg_16Bits(0x1401);
    data_16bit();
    IHIL_TCLK();
    SetReg_16Bits(data);
    IHIL_TCLK();
    SetReg_16Bits(0x3ffd);
    IHIL_TCLK();
    IHIL_Tclk(0);
    addr_capture();
    SetReg_20Bits(0x00000);
    IHIL_Tclk(1);
    cntrl_sig_16bit();
    SetReg_16Bits(0x0501);
    IHIL_TCLK();
    IHIL_Tclk(0);
    data_capture();
    IHIL_Tclk(1);
}

static inline void SetPc(uint16_t pc) {
    cntrl_sig_16bit();
    SetReg_16Bits(0x3401);
    data_16bit();
    SetReg_16Bits(0x4030);
    IHIL_TCLK();
    SetReg_16Bits(pc);
    IHIL_TCLK();
    addr_capture();
    IHIL_Tclk(0);
    cntrl_sig_16bit();
    SetReg_16Bits(0x2401);
    IHIL_Tclk(1);
}

static inline void SetPcJtagBug(uint16_t pc) {
    data_16bit();
    SetReg_16Bits(0x4030);
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    SetReg_16Bits(pc);
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    IHIL_Tclk(1);
    IHIL_Tclk(0);
}

static inline void SetPcX(uint32_t pc) {
    const uint16_t pc_high = (uint16_t)(0x80 | (((pc) >> 8) & 0x0F00));
    const uint16_t pc_low = (uint16_t)((pc) & 0xFFFF);
    cntrl_sig_high_byte();
    SetReg_8Bits(0x34);
    data_16bit();
    SetReg_16Bits(pc_high);
    IHIL_TCLK();
    SetReg_16Bits(pc_low);
    IHIL_TCLK();
    addr_capture();
    IHIL_Tclk(0);
    cntrl_sig_high_byte();
    SetReg_8Bits(0x24);
    IHIL_Tclk(1);
}

static inline void SetPcXv2(uint16_t Mova, uint16_t pc) {
    cntrl_sig_capture();
    SetReg_16Bits(0x0000);
    IHIL_Tclk(0);
    data_16bit();
    IHIL_Tclk(1);
    SetReg_16Bits(Mova);
    IHIL_Tclk(0);
    cntrl_sig_16bit();
    SetReg_16Bits(0x1400);
    data_16bit();
    IHIL_Tclk(0);
    IHIL_Tclk(1);
    SetReg_16Bits(pc);
    IHIL_Tclk(0);
    IHIL_Tclk(1);
    SetReg_16Bits(0x4303);
    IHIL_Tclk(0);
    addr_capture();
    SetReg_20Bits(0x00000);
}

static inline uint16_t SyncJtag() {
    uint16_t ret;

    uint16_t lOut = 0, i = 50;
    cntrl_sig_16bit();
    SetReg_16Bits(0x2401);
    cntrl_sig_capture();

    do {
        lOut = SetReg_16Bits(0x0000);
        i--;
    } while (((lOut == 0xFFFF) || !(lOut & 0x0200)) && i);

    if ((lOut == 0xFFFF) || !(lOut & 0x0200)) {
        ret = 0;
    } else {
        ret = lOut;
    }

    return ret;
}

static inline void SyncJtagX() {
    uint16_t lOut = 0, i = 50;
    cntrl_sig_16bit();
    SetReg_16Bits(0x2401);
    cntrl_sig_capture();
    SetReg_16Bits(0x0000);
    IHIL_Tclk(1);

    if (!(lOut & 0x0200)) {
        cntrl_sig_high_byte();
        SetReg_8Bits(0x34);
        eem_data_exchange32();
        SetReg_32Bits(0x89);
        SetReg_32Bits(0);
        eem_data_exchange32();
        SetReg_32Bits(0x88);
        SetReg_32Bits(lOut | 0x40);
        eem_data_exchange32();
        SetReg_32Bits(0x88);
        SetReg_32Bits(lOut);
    }

    cntrl_sig_capture();

    do {
        lOut = SetReg_16Bits(0x0000);
        i--;
    } while (((lOut == 0xFFFF) || !(lOut & 0x0200)) && i);
}

static inline uint16_t SyncJtagXv2(void) {
    uint16_t ret;
    uint16_t i = 50, lOut = 0;
    cntrl_sig_16bit();
    SetReg_16Bits(0x1501);
    cntrl_sig_capture();

    do {
        lOut = SetReg_16Bits(0x0000);
        i--;
    } while (((lOut == 0xFFFF) || !(lOut & 0x0200)) && i);

    ret = (lOut != 0xFFFF) && (lOut & 0x0200);
    return ret;
}

static inline uint16_t wait_for_synch() {
    uint16_t ret;

    uint16_t i = 0;
    cntrl_sig_capture();

    while (!(SetReg_16Bits(0) & 0x0200) && (i++ < 50)) {
    }

    if (i >= 50) {
        ret = 0;
    } else {
        ret = 1;
    }

    return ret;
}

static inline void RestoreTestRegs() {
    if (devicePowerSettings.powerTestReg3VMask) {
        test_reg_3V();
        SetReg_16Bits(devicePowerSettings.powerTestReg3VDefault);
        IHIL_Delay_1ms(20);
    }

    if (devicePowerSettings.powerTestRegMask) {
        test_reg();
        SetReg_32Bits(devicePowerSettings.powerTestRegDefault);
        IHIL_Delay_1ms(20);
    }
}

static inline void EnableLpmx5() {
    uint16_t reg_3V;
    uint32_t reg_test;

    if (devicePowerSettings.powerTestReg3VMask) {
        reg_3V = 0;
        test_reg_3V();
        reg_3V = SetReg_16Bits(devicePowerSettings.powerTestReg3VDefault);

        SetReg_16Bits((reg_3V & ~devicePowerSettings.powerTestReg3VMask) | devicePowerSettings.enableLpmx5TestReg3V);

        IHIL_Delay_1ms(20);
    }

    if (devicePowerSettings.powerTestRegMask) {
        reg_test = 0;
        test_reg();
        reg_test = SetReg_32Bits(devicePowerSettings.powerTestRegDefault);

        SetReg_32Bits((reg_test & ~devicePowerSettings.powerTestRegMask) | devicePowerSettings.enableLpmx5TestReg);

        IHIL_Delay_1ms(20);
    }
}

static inline void DisableLpmx5() {
    uint16_t reg_3V;
    uint32_t reg_test;

    if (devicePowerSettings.powerTestReg3VMask) {
        reg_3V = 0;
        test_reg_3V();
        reg_3V = SetReg_16Bits(devicePowerSettings.powerTestReg3VDefault);

        SetReg_16Bits((reg_3V & ~devicePowerSettings.powerTestReg3VMask) | devicePowerSettings.disableLpmx5TestReg3V);
        IHIL_Delay_1ms(20);
    }

    if (devicePowerSettings.powerTestRegMask) {
        reg_test = 0;
        test_reg();
        reg_test = SetReg_32Bits(devicePowerSettings.powerTestRegDefault);

        SetReg_32Bits((reg_test & ~devicePowerSettings.powerTestRegMask) | devicePowerSettings.disableLpmx5TestReg);

        IHIL_Delay_1ms(20);
    }
}

uint32_t i_ReadJmbOut();
uint16_t i_ReadJmbOut16();

int16_t i_WriteJmbIn(uint16_t data);
int16_t i_WriteJmbIn32(uint16_t dataA, uint16_t dataB);

int16_t checkWakeup();
int16_t powerUpArm();

// -----------------------------------------------------------------------------
static inline void JTAG_PsaSetup(uint32_t StartAddr) {
    data_16bit();
    IHIL_Tclk(1);
    SetReg_16Bits(MOV_IMM_PC);
    IHIL_Tclk(0);
    IHIL_Tclk(1);
    SetReg_16Bits(StartAddr - 2);
    IHIL_Tclk(0);
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    IHIL_Tclk(1);
    IHIL_Tclk(0);
    addr_capture();
    SetReg_16Bits(0x0000);
}

// -----------------------------------------------------------------------------
static inline void JTAG_EnhancedPsaSetup(uint32_t StartAddr) {
    halt_cpu();
    IHIL_Tclk(0);
    data_16bit();
    SetReg_16Bits(StartAddr - 2);
}

// -----------------------------------------------------------------------------
static inline void JTAG_PsaEnd(void) {
    // Intentionally does nothing
}

// -----------------------------------------------------------------------------
static inline void JTAG_EnhancedPsaEnd(void) {
    release_cpu();
    isInstrLoad();
}
