/* Benjamin DELPY `gentilkiwi`
   https://blog.gentilkiwi.com
   benjamin@gentilkiwi.com
   Licence : https://creativecommons.org/licenses/by/4.0/
*/
#pragma once

#include "probe.h"

enum msp430_protocol {
    MSP430_JTAG = 0,
    MSP430_SBW = 1,
    MSP430_SBW_JTAG = 2,
    MSP430_SBW_FET = 6
};

enum msp430_psa_mode {
    MSP430_PSA_NORMAL = 0,
    MSP430_PSA_HIGH = 1,
    MSP430_PSA_XV2 = 2
};

struct msp430_link {
    struct probe *probe;
    uint16_t protocol;
    uint8_t previous_ir;
};
bool msp430_link_open(const struct msp430_link *link, bool reset_low);
bool msp430_link_shift(struct msp430_link *link, bool instruction, unsigned bits, uint64_t value, uint64_t *captured);
bool msp430_link_psa_step(const struct msp430_link *link, enum msp430_psa_mode mode);
