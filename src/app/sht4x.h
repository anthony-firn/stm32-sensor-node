/* SPDX-License-Identifier: Apache-2.0 */
#ifndef SHT4X_H
#define SHT4X_H

#include <stdint.h>

/* Sensirion SHT4x (SHT3x-style framing: two 16-bit words, each followed by a CRC-8). */
#define SHT4X_I2C_ADDR 0x44u
#define SHT4X_CMD_MEASURE_HIGH 0xFDu
#define SHT4X_MEASURE_MS 10u /* datasheet max 8.3 ms for high repeatability */
#define SHT4X_FRAME_LEN 6u

typedef enum {
    SHT4X_OK,
    SHT4X_ERR_CRC,
} sht4x_status_t;

typedef struct {
    int32_t temp_centi_c;  /* 2345 = 23.45 degC */
    int32_t rh_centi_pct;  /* 4560 = 45.60 %RH, clamped to 0..100 % */
} sht4x_sample_t;

/* Checks both CRCs, then converts. `out` is untouched on error. */
sht4x_status_t sht4x_decode(const uint8_t frame[SHT4X_FRAME_LEN], sht4x_sample_t *out);

#endif
