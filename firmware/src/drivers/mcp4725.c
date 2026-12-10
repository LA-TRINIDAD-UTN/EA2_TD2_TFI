#include "mcp4725.h"
#include "i2c.h"

int mcp4725_write(uint16_t code) {
    if (code > MCP4725_MAX_CODE) {
        code = MCP4725_MAX_CODE;
    }

    // Fast mode: [C2 C1 PD1 PD0 D11..D8] [D7..D0], con C y PD en 0
    uint8_t upper = (uint8_t)((code >> 8) & 0x0F);
    uint8_t lower = (uint8_t)(code & 0xFF);
    return i2c_write(MCP4725_ADDR, upper, &lower, 1);
}
