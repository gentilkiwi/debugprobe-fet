/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include "hal_runtime.h"
#define REQUIRED(x)
#define _NOP() ti_hal_checkpoint()
#define _DINT_FET() ((void)0)
#define _EINT_FET() ((void)0)
#define _DINT() ((void)0)
#define _EINT() ((void)0)
#define __data20
#define PTR_FOR_CMP uintptr_t
