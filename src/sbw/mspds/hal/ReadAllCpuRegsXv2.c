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
* \file ReadAllCpuRegsXv2.c
*
* \brief Read CPU register values, except R0 and R2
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

extern uint16_t altRomAddressForCpuRead;

/**
ReadAllCpuRegsXv2
Read CPU register values, except R0 and R2. This function is for 16bit CPUs with note 1377.
inData:  -
outData: <SP(24)> <Rn(24)>{12}
SP: stack pointer register (R1)
Rn: registers R4-R15
*/

HAL_FUNCTION(_hal_ReadAllCpuRegsXv2) {
    int16_t ret;

    uint16_t Registers;
    uint16_t Mova;
    uint32_t Rx;
    const uint16_t id = cntrl_sig_capture();

    // Read the General Purpose registers.

    for (Registers = 1; Registers < 16; Registers++) { // Read registers SP, and R4 through R15.
        if (Registers == 2) {
            Registers += 2;
        }

        Mova = 0x0060;
        Mova += (Registers << 8) & 0x0F00;
        Rx = ReadCpuRegXv2(Mova);
        STREAM_put_bytes((unsigned char *)&Rx, 3);

        if ((id == JTAGVERSION91) || (id == JTAGVERSION99) || (id == JTAGVERSION98)) {
            // Set PC to "safe" address
            SetPcXv2(0x0080, SAFE_PC_ADDRESS);
            cntrl_sig_16bit();
            SetReg_16Bits(0x0501);
            IHIL_Tclk(1);
            addr_capture();
        }
    }

    // all CPU register values have been moved to the JMBOUT register address
    // -> JMB needs to be cleared again!!
    Rx = i_ReadJmbOut();
    ret = 0;
    return ret;
}
