/* SPDX-License-Identifier: Apache-2.0 */
#include "sensor.h"

#include "board.h"

void sensor_init(sensor_t *s, uint32_t rate_ms)
{
    s->rate_ms = rate_ms;
    s->period_start_ms = board_millis();
    s->cmd_sent_ms = s->period_start_ms;
    s->measuring = false;
    s->last_i2c = I2C_OK;
}

void sensor_set_rate(sensor_t *s, uint32_t rate_ms)
{
    s->rate_ms = rate_ms;
    s->period_start_ms = board_millis(); /* next frame one full period from now */
}

sensor_result_t sensor_poll(sensor_t *s, sht4x_sample_t *out)
{
    const uint32_t now = board_millis();

    if (!s->measuring) {
        if (now - s->period_start_ms < s->rate_ms) {
            return SENSOR_BUSY;
        }
        s->period_start_ms = now;
        const uint8_t cmd = SHT4X_CMD_MEASURE_HIGH;
        s->last_i2c = i2c_write(SHT4X_I2C_ADDR, &cmd, 1u);
        if (s->last_i2c != I2C_OK) {
            return SENSOR_ERR_I2C;
        }
        s->cmd_sent_ms = board_millis(); /* not `now`: sending may have taken time */
        s->measuring = true;
        return SENSOR_BUSY;
    }
    if (now - s->cmd_sent_ms < SHT4X_MEASURE_MS) {
        return SENSOR_BUSY;
    }
    s->measuring = false;

    uint8_t frame[SHT4X_FRAME_LEN];
    s->last_i2c = i2c_read(SHT4X_I2C_ADDR, frame, sizeof frame);
    if (s->last_i2c != I2C_OK) {
        return SENSOR_ERR_I2C;
    }
    return (sht4x_decode(frame, out) == SHT4X_OK) ? SENSOR_SAMPLE : SENSOR_ERR_CRC;
}
