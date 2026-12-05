/* SPDX-License-Identifier: Apache-2.0 */
#include "check.h"
#include "crc8.h"

void test_crc8(void)
{
    /* Sensirion datasheet example. */
    const uint8_t beef[] = { 0xBE, 0xEF };
    CHECK(crc8_sensirion(beef, 2) == 0x92);
    /* Empty input returns the init value. */
    CHECK(crc8_sensirion(beef, 0) == 0xFF);
    /* Any single-bit error in a 16-bit word changes the CRC. */
    for (unsigned bit = 0; bit < 16; bit++) {
        uint8_t w[2] = { 0xBE, 0xEF };
        w[bit / 8] ^= (uint8_t)(1u << (bit % 8));
        CHECK(crc8_sensirion(w, 2) != 0x92);
    }
}
