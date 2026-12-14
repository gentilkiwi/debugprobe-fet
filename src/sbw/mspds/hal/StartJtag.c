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
* \file StartJtag.c
*
* \brief Open and reset the physical connection to the target device
* JTAG interface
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

#include "error_def.h"
#include "arch.h"
#include "edt.h"
#include "hal.h"
#include "stream.h"

/**
  StartJtag
  Open and reset the physical connection to the target device JTAG interface.
  Implies release of the target from JTAG control.
  inData:  <protocol(8)>
  outData: <jtagId(8)>
  protocol: 0 = 4-wire Jtag
  jtagId: the Jtag identifier value
*/

#if defined(eZ_FET) || defined(MSP_FET)
HAL_FUNCTION(_hal_StartJtag) {
    int16_t ret;

    unsigned char chainLen;
    unsigned char protocol;
    int16_t ret_value = -1;

    if (STREAM_get_byte(&protocol) < 0) {
        ret_value = HALERR_START_JTAG_NO_PROTOCOL;
        ret = (ret_value);
        goto ti_return;
    }

    if (IHIL_SetProtocol(protocol)) {
        ret_value = HALERR_START_JTAG_PROTOCOL_UNKNOWN;
        ret = (ret_value);
        goto ti_return;
    }

    IHIL_Open(RSTHIGH);
    IHIL_TapReset();
    chainLen = 1;
    IHIL_CheckJtagFuse();

    STREAM_put_byte((unsigned char)chainLen);

    if (chainLen > 0) {
        ret_value = 0;
    }

    ret = (ret_value);

ti_return:
    return ret;
}
#endif

#ifdef MSP430_UIF
HAL_FUNCTION(_hal_StartJtag) {
    int16_t ret;

    unsigned char chainLen;
    unsigned char protocol;
    int16_t ret_value = HALERR_UNDEFINED_ERROR;

    if (STREAM_get_byte(&protocol) < 0) {
        ret_value = HALERR_START_JTAG_NO_PROTOCOL;
        ret = (ret_value);
        goto ti_return;
    }

    if (IHIL_SetProtocol(protocol)) {
        ret_value = HALERR_START_JTAG_PROTOCOL_UNKNOWN;
        ret = (ret_value);
        goto ti_return;
    }

    IHIL_Open(RSTHIGH);
    IHIL_TapReset();
    chainLen = 1;
    IHIL_CheckJtagFuse();

    STREAM_put_byte((unsigned char)chainLen);

    if (chainLen > 0) {
        ret_value = 0;
    }

    ret = (ret_value);

ti_return:
    return ret;
}
#endif
