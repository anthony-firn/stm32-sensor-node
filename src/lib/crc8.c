/* SPDX-License-Identifier: Apache-2.0 */
#include "crc8.h"

uint8_t crc8_sensirion(const uint8_t *data, size_t len)
{
    unsigned crc = 0xFFu;

    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8u; bit++) {
            const unsigned poly = ((crc & 0x80u) != 0u) ? 0x31u : 0u;
            crc = ((crc << 1) ^ poly) & 0xFFu;
        }
    }
    return (uint8_t)crc;
}
