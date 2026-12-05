/* SPDX-License-Identifier: Apache-2.0 */
#include "check.h"
#include "crc8.h"
#include "sht4x.h"

static void make_frame(uint8_t f[6], uint16_t t, uint16_t rh)
{
    f[0] = (uint8_t)(t >> 8);
    f[1] = (uint8_t)t;
    f[2] = crc8_sensirion(&f[0], 2);
    f[3] = (uint8_t)(rh >> 8);
    f[4] = (uint8_t)rh;
    f[5] = crc8_sensirion(&f[3], 2);
}

void test_sht4x(void)
{
    uint8_t f[6];
    sht4x_sample_t s;

    /* Ticks for 23.45 degC / 45.60 %RH, as Renode's SHT45 model encodes them. */
    make_frame(f, 0x6422, 27053);
    CHECK(sht4x_decode(f, &s) == SHT4X_OK);
    CHECK(s.temp_centi_c == 2345 && s.rh_centi_pct == 4560);

    /* Range ends; RH is clamped to 0..100 % as the datasheet requires. */
    make_frame(f, 0x0000, 0x0000);
    CHECK(sht4x_decode(f, &s) == SHT4X_OK && s.temp_centi_c == -4500 && s.rh_centi_pct == 0);
    make_frame(f, 0xFFFF, 0xFFFF);
    CHECK(sht4x_decode(f, &s) == SHT4X_OK && s.temp_centi_c == 13000 && s.rh_centi_pct == 10000);
    make_frame(f, 12231, 34602); /* -12.34 degC, 60.00 %RH */
    CHECK(sht4x_decode(f, &s) == SHT4X_OK && s.temp_centi_c == -1234 && s.rh_centi_pct == 6000);

    /* Any flipped bit in either word or CRC is rejected and leaves `out` alone. */
    for (unsigned byte = 0; byte < 6; byte++) {
        for (unsigned bit = 0; bit < 8; bit++) {
            make_frame(f, 0x6422, 27053);
            f[byte] ^= (uint8_t)(1u << bit);
            s.temp_centi_c = 777;
            CHECK(sht4x_decode(f, &s) == SHT4X_ERR_CRC);
            CHECK(s.temp_centi_c == 777);
        }
    }
}
