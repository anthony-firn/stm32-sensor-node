/* SPDX-License-Identifier: Apache-2.0 */
/* sensor.c against fake clock and fake I2C (link-time substitution). */
#include <string.h>

#include "board.h"
#include "check.h"
#include "crc8.h"
#include "i2c.h"
#include "sensor.h"

static uint32_t fake_now;
static uint32_t write_cost_ms; /* how far the clock moves during i2c_write */
static uint32_t write_end_ms, read_ms;
static int writes, reads;
static i2c_status_t write_result, read_result;
static uint8_t frame[6];

uint32_t board_millis(void)
{
    return fake_now;
}

i2c_status_t i2c_write(uint8_t addr7, const uint8_t *data, size_t len)
{
    CHECK(addr7 == SHT4X_I2C_ADDR && len == 1 && data[0] == SHT4X_CMD_MEASURE_HIGH);
    fake_now += write_cost_ms;
    write_end_ms = fake_now;
    writes++;
    return write_result;
}

i2c_status_t i2c_read(uint8_t addr7, uint8_t *data, size_t len)
{
    CHECK(addr7 == SHT4X_I2C_ADDR && len == sizeof frame);
    read_ms = fake_now;
    reads++;
    memcpy(data, frame, len);
    return read_result;
}

static void reset_fakes(void)
{
    fake_now = 1000;
    write_cost_ms = 0;
    writes = reads = 0;
    write_result = read_result = I2C_OK;
    frame[0] = 0x64; /* 23.45 degC, 45.60 %RH */
    frame[1] = 0x22;
    frame[2] = crc8_sensirion(&frame[0], 2);
    frame[3] = 0x69;
    frame[4] = 0xAD;
    frame[5] = crc8_sensirion(&frame[3], 2);
}

/* Runs the task once per fake millisecond until it reports something. */
static sensor_result_t run(sensor_t *s, sht4x_sample_t *out, uint32_t max_ms)
{
    for (uint32_t i = 0; i < max_ms; i++) {
        const sensor_result_t r = sensor_poll(s, out);
        if (r != SENSOR_BUSY) {
            return r;
        }
        fake_now++;
    }
    return SENSOR_BUSY;
}

void test_sensor(void)
{
    sensor_t s;
    sht4x_sample_t out;

    /* The conversion wait counts from the end of the command, even if the
     * clock moved while it was being sent (blocking TX, other tasks). */
    reset_fakes();
    write_cost_ms = 6;
    sensor_init(&s, 100);
    CHECK(run(&s, &out, 300) == SENSOR_SAMPLE);
    CHECK(writes == 1 && reads == 1);
    CHECK(read_ms - write_end_ms >= SHT4X_MEASURE_MS);
    CHECK(out.temp_centi_c == 2345 && out.rh_centi_pct == 4560);
    CHECK(s.period_start_ms == 1100); /* sample time = start of the period */

    /* Errors are reported, and the next period starts cleanly. */
    reset_fakes();
    sensor_init(&s, 100);
    write_result = I2C_ERR_NACK;
    CHECK(run(&s, &out, 300) == SENSOR_ERR_I2C && s.last_i2c == I2C_ERR_NACK && reads == 0);
    write_result = I2C_OK;
    frame[5] ^= 0x01;
    CHECK(run(&s, &out, 300) == SENSOR_ERR_CRC);
    frame[5] ^= 0x01;
    read_result = I2C_ERR_TIMEOUT;
    CHECK(run(&s, &out, 300) == SENSOR_ERR_I2C && s.last_i2c == I2C_ERR_TIMEOUT);
    read_result = I2C_OK;
    CHECK(run(&s, &out, 300) == SENSOR_SAMPLE);

    /* A rate change restarts the period from the moment of the command. */
    reset_fakes();
    sensor_init(&s, 1000);
    fake_now += 300;
    sensor_set_rate(&s, 250);
    const uint32_t changed = fake_now;
    CHECK(run(&s, &out, 600) == SENSOR_SAMPLE && s.period_start_ms == changed + 250);
}
