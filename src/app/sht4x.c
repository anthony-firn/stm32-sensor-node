/* SPDX-License-Identifier: Apache-2.0 */
#include "sht4x.h"

#include "crc8.h"

/* round(scale * ticks / 65535) without floating point; scale * 65535 < 2^31. */
static int32_t scale_ticks(uint32_t ticks, uint32_t scale)
{
    return (int32_t)((scale * ticks + 32767u) / 65535u);
}

sht4x_status_t sht4x_decode(const uint8_t frame[SHT4X_FRAME_LEN], sht4x_sample_t *out)
{
    if (crc8_sensirion(&frame[0], 2u) != frame[2] || crc8_sensirion(&frame[3], 2u) != frame[5]) {
        return SHT4X_ERR_CRC;
    }
    const uint32_t t_ticks = ((uint32_t)frame[0] << 8) | frame[1];
    const uint32_t rh_ticks = ((uint32_t)frame[3] << 8) | frame[4];

    /* Datasheet: T = -45 + 175 * t / 65535 ; RH = -6 + 125 * rh / 65535 */
    int32_t rh = -600 + scale_ticks(rh_ticks, 12500u);
    if (rh < 0) {
        rh = 0;
    } else if (rh > 10000) {
        rh = 10000;
    } else {
        /* in range */
    }
    out->temp_centi_c = -4500 + scale_ticks(t_ticks, 17500u);
    out->rh_centi_pct = rh;
    return SHT4X_OK;
}
