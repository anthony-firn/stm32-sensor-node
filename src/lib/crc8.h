/* SPDX-License-Identifier: Apache-2.0 */
#ifndef CRC8_H
#define CRC8_H

#include <stddef.h>
#include <stdint.h>

/* CRC-8 as used by Sensirion SHT3x/SHT4x: polynomial 0x31 (x^8 + x^5 + x^4 + 1),
 * init 0xFF, no reflection, no final XOR. Datasheet check value: {0xBE, 0xEF} -> 0x92. */
uint8_t crc8_sensirion(const uint8_t *data, size_t len);

#endif
