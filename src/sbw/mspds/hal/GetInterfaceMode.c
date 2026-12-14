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
* \file GetInterfaceMode.c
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
#include "JtagId.h"

#if defined(MSP430_UIF) || defined(MSP_FET)
HAL_FUNCTION(_hal_GetInterfaceMode) {
    int16_t ret;

    const uint16_t loopCount = 7;
    uint16_t id = 0, i = 0, protocol = 0;
    // create known state
#ifndef MSP_FET
    IHIL_Close();
#endif

    for (i = 0; i < loopCount; i++) {
        // set JTAG mode 1xx- 4xx

        if ((i == 0) || (i == 3)) { // set JTAG
            protocol = JTAG;
        } else {
            // set SBW2 mode all devices

            if ((i == 2) || (i == 5)) {
                protocol = SPYBIWIRE;
            } else if ((i == 1) || (i == 4) || (i == 6)) {
                // set SBW4 mode all devices
                protocol = SPYBIWIREJTAG;
            }
        }

        /* Auto-detection must skip unavailable transports before SetProtocol
         * rejects an explicit JTAG request on the miniature Debug Probe. */

        if (PROBE_HAS_JTAG || (protocol == SPYBIWIRE)) {
            IHIL_SetProtocol(protocol);
            // Run 4-wire/SBW entry sequence with reset high.
            IHIL_Open(RSTHIGH);
            // Reset TAP state machine -> Run-Test/Idle.
            IHIL_TapReset();
            // Run fuse check and shift out JTAG ID.
            IHIL_CheckJtagFuse();
            id = cntrl_sig_capture();
#ifndef MSP_FET
            // Release JTAG to leave the interface in a known state.
            IHIL_Close();
#endif

            if (jtagIdIsValid(id)) {
                STREAM_put_word(id);
                STREAM_put_word(protocol);
                ret = 0;
                goto ti_return;
            }
        }
    }

    // Error no mode found
    STREAM_put_word(0xFFFF);
    STREAM_put_word(0xAAAA);
    ret = HALERR_UNDEFINED_ERROR;

ti_return:
    return ret;
}
#endif

#if defined(eZ_FET)
HAL_FUNCTION(_hal_GetInterfaceMode) {
    int16_t ret;

    STREAM_put_word(0x99);
    STREAM_put_word(SPYBIWIRE);
    ret = 0;
    return ret;
}
#endif
