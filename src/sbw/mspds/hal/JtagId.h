/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdint.h>

/* Adapted from TI MSPDS 3.15.1.1. */

/*
 * JtagId.h
 *
 * Encapsulate common Jtag ID queries.
 *
 * Copyright (C) 2007 - 2011 Texas Instruments Incorporated - http://www.ti.com/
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

#if defined(__cplusplus)
extern "C" {
#endif

inline static int16_t jtagIdIsValid(uint32_t id) {
    int16_t ret;

    ret = (id == 0x89) || (id == 0x8D) || (id == 0x91) || (id == 0x95) || (id == 0x98) || (id == 0x99) || (id == 0x4ba00477);
    return ret;
}

inline static int16_t jtagIdIsMSP432(uint32_t id) {
    int16_t ret;

    ret = id == 0x4ba00477;
    return ret;
}

inline static int16_t jtagIdIsMSP430(uint32_t id) {
    int16_t ret;

    ret = (id == 0x89) || (id == 0x8D) || (id == 0x91) || (id == 0x95) || (id == 0x98) || (id == 0x99);
    return ret;
}

inline static int16_t jtagIdIsXv2(uint32_t id) {
    int16_t ret;

    ret = (id == 0x91) || (id == 0x95) || (id == 0x98) || (id == 0x99);
    return ret;
}

#if defined(__cplusplus)
}

#endif
