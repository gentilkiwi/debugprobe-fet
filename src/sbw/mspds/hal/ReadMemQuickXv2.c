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
* \ingroup MODULMACROSXV2
*
* \file ReadMemQuickXv2.c
*
* \brief Read words (16bit values) from a memory mapped location in data quick mode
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

/**
  ReadMemQuickXv2
  Read words (16bit values) from a memory mapped location in data quick mode.
  inData:  <addr(32)> <length(32)>
  outData: <data(16)>{*}
  addr: the address to start reading from
  length: number of words to read
  data: requested data
*/

HAL_FUNCTION(_hal_ReadMemQuickXv2) {
    int16_t ret;

    uint32_t i;
    uint32_t lAddr;
    uint32_t lLen;
    uint32_t lPc;
    uint16_t Mova;
    uint16_t Pc_l;
    const uint16_t id = cntrl_sig_capture();

    STREAM_get_long(&lAddr);
    STREAM_get_long(&lLen);
    STREAM_get_long(&lPc);

    if ((id == JTAGVERSION91) || (id == JTAGVERSION99) || (id == JTAGVERSION98)) { // Set PC to "safe" address
        lPc = SAFE_PC_ADDRESS;
    }

    Mova = 0x0080;
    Mova += (uint16_t)((lAddr >> 8) & 0x00000F00);
    Pc_l = (uint16_t)((lAddr & 0xFFFF));

    // SET PROGRAM COUNTER for QUICK ACCESS
    SetPcXv2(Mova, Pc_l);
    cntrl_sig_16bit();
    SetReg_16Bits(0x0501);
    IHIL_Tclk(1);
    addr_capture();
    // END OF SETTING THE PROGRAM COUNTER
    data_quick();

    // DATA QUICK LOOP

    for (i = 0; i < lLen; i++) {
        IHIL_Tclk(1);
        IHIL_Tclk(0);
        STREAM_put_word(SetReg_16Bits(0));
    }

    // Check save State
    cntrl_sig_capture();
    SetReg_16Bits(0x0000);

    // Restore PC
    Mova = 0x0080;
    Mova += (uint16_t)((lPc >> 8) & 0x00000F00);
    Pc_l = (uint16_t)((lPc & 0xFFFF));

    // SET PROGRAM COUNTER for Backup
    SetPcXv2(Mova, Pc_l);
    cntrl_sig_16bit();
    SetReg_16Bits(0x0501);
    IHIL_Tclk(1);
    addr_capture();

    ret = 0;
    return ret;
}
