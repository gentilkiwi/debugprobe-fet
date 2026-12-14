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
* \file WaitForEem.c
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
#include "stream.h"
#include "error_def.h"
#include "global_variables.h"
#include "JtagId.h"

/**
  WaitForEem
  Test the EEM General Debug Control (GENCTRL) register for specific bits and
  return if one of them is set.
  This is best used with the ExecLoop command type.
  inData:  <eemCtrlMask(16)>
  outData: <eemCtrl(16)>
          eemCtrlMask: the bits to look for
          eemCtrl: the read GENCTRL EEM register
*/

HAL_FUNCTION(_hal_WaitForEem) {
    int16_t ret;

    int16_t RetState = HALERR_UNDEFINED_ERROR;
    uint32_t lMask = 0;
    uint16_t sGenCtrl = 0, lOut = 0;
    uint16_t eventMask = 0;
    uint16_t *syncWithRunVarAddress = 0;

    STREAM_get_word((uint16_t *)&lMask);

    syncWithRunVarAddress = getTargetRunningVar();

    if (syncWithRunVarAddress) {
        if (!(*syncWithRunVarAddress)) {
            ret = 2;
            goto ti_return;
        }
    } else {
        ret = -1;
        goto ti_return;
    }

    if (!jtagIdIsValid(cntrl_sig_capture())) {
        ret = 2;
        goto ti_return;
    }

    // poll for bits in EEM GENCTRL register
    eem_read_control();
    lOut = SetReg_16Bits(0x0000);

    if (lOut & lMask) {
        if (syncWithRunVarAddress) {
            *syncWithRunVarAddress = 0x0000;
        }

        sGenCtrl |= lOut;
        eventMask |= BP_HIT_FLAG;
        STREAM_put_word(eventMask);
        STREAM_put_word(sGenCtrl);
        RetState = 1;
    } else {
        RetState = 2;
    }

    ret = RetState;

ti_return:
    return ret;
}
