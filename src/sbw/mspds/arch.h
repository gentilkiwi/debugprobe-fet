/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include <stdint.h>
enum {
    JTAG = 0,
    SPYBIWIRE = 1,
    SPYBIWIREJTAG = 2,
    JTAGUNDEF = 4,
    SPYBIWIRE_SUBMCU = 5,
    SPYBIWIRE_MSP_FET = 6,
    JTAG_432 = 7,
    SWD_432 = 8
};
#define RSTHIGH 0
#define RSTLOW 1
#define CPUOFF 0x0010u
#define BP_HIT_MASK_J UINT64_C(0x0400000000000000)
#define LPMX5_MASK_J UINT64_C(0x4000000000000000)
#define LPM4_1MASK_J UINT64_C(0x8000000000000000)
#define LPM4_2MASK_J UINT64_C(0x8300000000000000)
#define EIGHT_JSTATE_BITS UINT64_C(0x0100000000000000)
#define L092_MODE UINT32_C(0xA55AA55A)
#define C092_MODE UINT32_C(0x5AA55AA5)
