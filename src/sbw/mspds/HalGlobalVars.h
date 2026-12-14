/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include "hal.h"
extern uint16_t altRomAddressForCpuRead, wdtctlAddress5xx, enhancedPsa;
extern unsigned char mclk_modules[32];
extern uint32_t _hal_mclkCntrl0;
extern DevicePowerSettings devicePowerSettings;
extern DeviceSettings deviceSettings;
extern ARMConfigSettings armConfigSettings;
