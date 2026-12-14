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
* \file WriteMemWords.c
*
* \brief Write words (16bit values) to a memory mapped location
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

#include "hw_compiler_specific.h"
#include "HalGlobalVars.h"
#include "error_def.h"
#include "arch.h"
#include "edt.h"
#include "hal.h"
#include "stream.h"

/**
  WriteMemWords
  Write words (16bit values) to a memory mapped location.
  inData:  <addr(32)> <length(32)> <data(16)>{*}
  outData: -
  addr: the address to start writing to
  length: number of words to write
  data: data to write to the given location
*/
HAL_FUNCTION(_hal_WriteMemWords) {
    int16_t ret;

    static uint32_t lLen;
    static uint32_t lAddr;

    int16_t ret_value = 0;
    uint16_t tmp_uint;

    if (flags & MESSAGE_NEW_MSG) {
        if (STREAM_get_long(&lAddr) != 0) {
            ret = HALERR_WRITE_MEM_WORD_NO_RAM_ADDRESS;
            goto ti_return;
        }

        if (STREAM_get_long(&lLen) == -1) {
            ret = HALERR_WRITE_MEM_WORD_NO_RAM_SIZE;
            goto ti_return;
        }

        halt_cpu();
        IHIL_Tclk(0);
        cntrl_sig_16bit();
        SetReg_16Bits(0x2408);
    }

    for (; lLen && (ret_value == 0); lLen--) {
        ret_value = STREAM_get_word(&tmp_uint);
        addr_16bit();
        SetReg_16Bits((uint16_t)lAddr);
        data_to_addr();
        SetReg_16Bits(tmp_uint);
        IHIL_Tclk(1);
        IHIL_Tclk(0);
        lAddr += 2;
    }

    if (flags & MESSAGE_LAST_MSG) {
        release_cpu();
    } else if (ret_value == 1) {
        STREAM_out_change_type(RESPTYP_ACKNOWLEDGE);
        ret_value = 0;
    } else {
        ret_value = HALERR_WRITE_MEM_WORD_UNKNOWN;
    }

    ret = (ret_value);

ti_return:
    return ret;
}
