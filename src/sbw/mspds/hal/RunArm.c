/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#include <stdint.h>

/* The header above credits the project adaptation.
 * Original upstream notices below remain applicable. */

/* Adapted from TI MSPDS 3.15.1.1. */

/*
 * \ingroup MODULMACROS
 *
 * \file RunArm.c
 *
 * \brief <FILEBRIEF>
 *
 *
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
#include "JTAG_defs.h"
#include "error_def.h"
#include "global_variables.h"
#include "error_def.h"

/**
  Run: Runs the Core Debug
*/
#define DISABLE_INTERRUPTS_RUN 0x02
#define DISABLE_INTERRUPTS_UPDATE_PRIMSK 0x80

#if defined(MSP430_UIF) || defined(MSP_FET)
extern ARMConfigSettings armConfigSettings;
extern int16_t writeCpuRegsArm(uint32_t data, uint32_t Rx);
extern int16_t ReadCpurRegArm(uint32_t *data, uint32_t Rx);
#endif

static int16_t confSystemHighPower(void) {
    int16_t ret;

    // Set system and debug power up if cleared
    uint32_t data = 0;
    uint16_t *const syncWithRunVarAddress = getTargetRunningVar();

    //force high system power

    if (powerUpArm() != 0) {
        ret = -1;
        goto ti_return;
    }

    // Clear sleep on ISR exit if it was set by user code

    if (IHIL_Write_Read_Mem_Ap(0, SCB_SCR, &data, READ) == -1) {
        ret = -1;
        goto ti_return;
    }

    if (data & SCB_SCR_SLEEPONEXIT_Msk) {
        data &= ~SCB_SCR_SLEEPONEXIT_Msk;

        if (IHIL_Write_Read_Mem_Ap(0, SCB_SCR, &data, WRITE) == -1) {
            ret = -1;
            goto ti_return;
        }
    }

    if (syncWithRunVarAddress) {
        *syncWithRunVarAddress = 0x0001;
    }

    // Do the actual run
    data = DBGKEY | C_DEBUGEN;

    if (IHIL_Write_Read_Mem_Ap(0, DHCSR, &data, WRITE) == -1) {
        ret = -1;
        goto ti_return;
    }

    ret = 0;

ti_return:
    return ret;
}

static int16_t confSystemLowPower(void) {
    int16_t ret;

    // Set system and debug power up if cleared
    uint32_t val = 0;
    uint32_t data = 0;
    uint16_t *const syncWithRunVarAddress = getTargetRunningVar();

    IHIL_Write_Read_Dp(DP_CTRL_STAT, &val, READ);

    // Request system power state tansitiopn

    // deassert CSYSPWRUPREQ
    val &= ~DP_CTRL_STAT_CSYSPWRUPREQ;
    // keep CDBGPWRUPREQ asserted
    val |= DP_CTRL_STAT_CDBGPWRUPREQ;
    IHIL_Write_Read_Dp(DP_CTRL_STAT, &val, WRITE);

    if (syncWithRunVarAddress) {
        *syncWithRunVarAddress = 0x0001;
    }

    // Do the actual run
    data = DBGKEY | C_DEBUGEN;

    if (IHIL_Write_Read_Mem_Ap(0, DHCSR, &data, WRITE) == -1) {
        ret = -1;
    } else {
        // deassert CDBGPWRUPREQ
        val &= ~DP_CTRL_STAT_CDBGPWRUPREQ;
        IHIL_Write_Read_Dp(DP_CTRL_STAT, &val, WRITE);

        // wait some time for ACK to settle
        IHIL_Delay_1ms(200);

        ret = 0;
    }

    return ret;
}

HAL_FUNCTION(_hal_RunArm) {
    int16_t ret;

#if defined(MSP430_UIF) || defined(MSP_FET)
    uint32_t data = 0;
    uint16_t releaseJtag = 0;
    uint16_t retry = MAX_RETRY;

    STREAM_get_word(&releaseJtag);

    // First Disable all breakpoints
    data = KEY;

    if (IHIL_Write_Read_Mem_Ap(0, FP_CTRL, &data, WRITE) == -1) {
        ret = HALERR_UNDEFINED_ERROR;
        goto ti_return;
    }

    if (armConfigSettings.interruptOptions & DISABLE_INTERRUPTS_UPDATE_PRIMSK) {
        // Making PRIMASK effective requires one single step before running.

        if (!ReadCpurRegArm(&data, spec_REG)) {
            ret = HALERR_UNDEFINED_ERROR;
            goto ti_return;
        }

        if (armConfigSettings.interruptOptions & DISABLE_INTERRUPTS_RUN) {
            data |= 0x01;
        } else {
            data &= ~0x01;
        }

        if (!writeCpuRegsArm(data, spec_REG)) {
            ret = HALERR_UNDEFINED_ERROR;
            goto ti_return;
        }

        armConfigSettings.interruptOptions &= ~DISABLE_INTERRUPTS_UPDATE_PRIMSK;
    }

    // Perform single step with interrupts disabled to step over current hw breakpoint
    data = DBGKEY | C_DEBUGEN | C_MASKINTS | C_HALT;

    if (IHIL_Write_Read_Mem_Ap(0, DHCSR, &data, WRITE) == -1) {
        ret = HALERR_UNDEFINED_ERROR;
        goto ti_return;
    }

    data &= ~(C_HALT);
    data |= C_STEP;

    if (IHIL_Write_Read_Mem_Ap(0, DHCSR, &data, WRITE) == -1) {
        ret = HALERR_UNDEFINED_ERROR;
        goto ti_return;
    }

    // Wait for step to finish

    do {
        if (IHIL_Write_Read_Mem_Ap(0, DHCSR, &data, READ) == -1) {
            ret = HALERR_UNDEFINED_ERROR;
            goto ti_return;
        }
    } while (!(data & S_HALT) && --retry);

    if (!(data & S_HALT)) {
        ret = HALERR_UNDEFINED_ERROR;
        goto ti_return;
    }

    // disbale masking of interrupts
    data = DBGKEY | C_DEBUGEN | C_HALT;

    if (IHIL_Write_Read_Mem_Ap(0, DHCSR, &data, WRITE) == -1) {
        ret = HALERR_UNDEFINED_ERROR;
        goto ti_return;
    }

    // Re-enable all breakpoints
    data = KEY | ENABLE;

    if (IHIL_Write_Read_Mem_Ap(0, FP_CTRL, &data, WRITE) == -1) {
        ret = HALERR_UNDEFINED_ERROR;
        goto ti_return;
    }

    if (armConfigSettings.ulpDebug) {
        if (confSystemLowPower() != 0) {
            ret = HALERR_UNDEFINED_ERROR;
            goto ti_return;
        }
    } else {
        if (confSystemHighPower() != 0) {
            ret = HALERR_UNDEFINED_ERROR;
            goto ti_return;
        }
    }

    if (releaseJtag) {
        IHIL_Close(); // release JTAG on go
    }

#endif
    ret = 0;

ti_return:
    return ret;
}
