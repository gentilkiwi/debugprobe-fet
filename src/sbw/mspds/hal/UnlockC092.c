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
* \file UnlockC092.c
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

#include "hw_compiler_specific.h"
#include "HalGlobalVars.h"
#include "arch.h"
#include "edt.h"
#include "hal.h"
#include "hal_ref.h"
#include "stream.h"
#include "stddef.h"
#include "error_def.h"

HAL_FUNCTION(_hal_UnlockC092) {
    int16_t ret;

    uint16_t passwordLenght = 0x0;
    uint16_t i = 0x0;
    uint16_t id = 0;
    //StreamSafe stream_tmp;
    uint16_t Password[4] = {0};

    // steam get password length

    if (STREAM_get_word(&passwordLenght) != 0) {
        ret = (HALERR_UNLOCK_NO_PASSWORD_LENGTH);
        goto ti_return;
    }

    // steam get password itself

    for (i = 0; i < passwordLenght; i++) {
        if (STREAM_get_word(&Password[i]) < 0) {
            ret = (HALERR_UNLOCK_INVALID_PASSWORD_LENGTH);
            goto ti_return;
        }
    }

    //--------------------------------------------------------------------------
    //phase 0 if device was in LPMx5
    //--------------------------------------------------------------------------

    IHIL_SetProtocol(0); // C092 can just operrate in SBW4 Mode

    //--------------------------------------------------------------------------
    //phase 1 of device entry using a user password
    //--------------------------------------------------------------------------
    // Apply  4wire/SBW entry Sequence & holt Reset low
    IHIL_SetReset(0);
    IHIL_Open(RSTHIGH);
    IHIL_TapReset();
    IHIL_SetReset(0);
    IHIL_CheckJtagFuse();

    // check for Timeout issue during mailbox request

    if (i_WriteJmbIn32(Password[0], Password[1]) == 1) {
        ret = (HALERR_JTAG_PASSWORD_WRONG);
        goto ti_return;
    }

    if (passwordLenght > 2) {
        // now feed in last 2 words of password
        IHIL_SetReset(1);
        IHIL_Delay_1ms(200);

        if (i_WriteJmbIn32(Password[2], Password[3]) == 1) {
            ret = (HALERR_JTAG_PASSWORD_WRONG);
            goto ti_return;
        }
    }

    id = cntrl_sig_capture();

    if (id != 0x95) {
        ret = (HALERR_JTAG_PASSWORD_WRONG);
        goto ti_return;
    }

    IHIL_SetReset(1);
    ret = (0);

ti_return:
    return ret;
}
