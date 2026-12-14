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
* \ingroup MODULHAL
*
* \file edt.c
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

#include "edt.h"

#define JMB_INPUT_POLL_LIMIT 3000u

uint32_t i_ReadJmbOut() {
    uint32_t ret;

    uint16_t sJMBOUT0 = 0, sJMBOUT1 = 0, sJMBINCTL = 0;
    jmb_exchange();

    if (SetReg_16Bits(sJMBINCTL) & OUT1RDY) {
        sJMBINCTL |= JMB32B + OUTREQ;
        SetReg_16Bits(sJMBINCTL);
        sJMBOUT0 = SetReg_16Bits(0);
        sJMBOUT1 = SetReg_16Bits(0);
        ret = ((uint32_t)sJMBOUT1 << 16) + sJMBOUT0;
    } else {
        ret = 0;
    }

    return ret;
}

uint16_t i_ReadJmbOut16() {
    uint16_t ret;

    uint16_t sJMBINCTL = 0;
    jmb_exchange();

    if (SetReg_16Bits(sJMBINCTL) & OUT0RDY) {
        sJMBINCTL |= OUTREQ;
        SetReg_16Bits(sJMBINCTL);
        ret = SetReg_16Bits(0);
    } else {
        ret = 0;
    }

    return ret;
}

int16_t i_WriteJmbIn(uint16_t data) {
    int16_t ret = 1;
    uint16_t lOut;
    uint32_t Timeout = 0;

    jmb_exchange();

    do {
        lOut = SetReg_16Bits(0x0000);
        Timeout++;
    } while (!(lOut & IN0RDY) && (Timeout < JMB_INPUT_POLL_LIMIT));

    /* Accept readiness on the final poll; never acknowledge an unsent word. */

    if (lOut & IN0RDY) {
        SetReg_16Bits(INREQ);
        SetReg_16Bits(data);
        ret = 0;
    }

    return ret;
}

int16_t i_WriteJmbIn32(uint16_t dataA, uint16_t dataB) {
    int16_t ret = 1;
    uint16_t lOut;
    uint32_t Timeout = 0;

    jmb_exchange();

    do {
        lOut = SetReg_16Bits(0x0000);
        Timeout++;
    } while (!(lOut & IN1RDY) && (Timeout < JMB_INPUT_POLL_LIMIT));

    if (lOut & IN1RDY) {
        SetReg_16Bits(JMB32B | INREQ);
        SetReg_16Bits(dataA);
        SetReg_16Bits(dataB);
        ret = 0;
    }

    return ret;
}

int16_t checkWakeup() {
    int16_t ret;

    const uint32_t UNLOCK_ADDRESS = 0xE0044000;
    const uint32_t SYS_SYSTEM_STAT = 0xE0044020;
    uint32_t PWD = 0x695A;
    const uint16_t DBG_SEC_ACT_MASK = 0x8;

    uint32_t val = 0;
    uint16_t timeout = 100;

    //unlock Sys master
    IHIL_Write_Read_Mem_Ap(0, UNLOCK_ADDRESS, &PWD, WRITE);

    do {
        IHIL_Write_Read_Mem_Ap(0, SYS_SYSTEM_STAT, &val, READ);
        timeout--;
    } while ((val & DBG_SEC_ACT_MASK) && timeout);

    if (val & DBG_SEC_ACT_MASK) {
        ret = -1;
    } else {
        ret = 0;
    }

    return ret;
}

int16_t powerUpArm() {
    int16_t ret;

    uint32_t val = 0;
    uint16_t timeout = 200;

    IHIL_Write_Read_Dp(DP_CTRL_STAT, &val, READ);
    // Request system and debug power up
    val |= DP_CTRL_STAT_CSYSPWRUPREQ | DP_CTRL_STAT_CDBGPWRUPREQ;
    IHIL_Write_Read_Dp(DP_CTRL_STAT, &val, WRITE);
    // Wait for acknowledge

    do {
        IHIL_Write_Read_Dp(DP_CTRL_STAT, &val, READ);
        timeout--;
    } while (((val & (DP_CTRL_STAT_CSYSPWRUPACK | DP_CTRL_STAT_CDBGPWRUPACK)) != (DP_CTRL_STAT_CSYSPWRUPACK | DP_CTRL_STAT_CDBGPWRUPACK)) && timeout);

    if ((val & (DP_CTRL_STAT_CSYSPWRUPACK | DP_CTRL_STAT_CDBGPWRUPACK)) != (DP_CTRL_STAT_CSYSPWRUPACK | DP_CTRL_STAT_CDBGPWRUPACK)) {
        ret = -1;
    } else {
        ret = 0;
    }

    return ret;
}
