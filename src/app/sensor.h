/* SPDX-License-Identifier: Apache-2.0 */
#ifndef SENSOR_H
#define SENSOR_H

#include <stdbool.h>
#include <stdint.h>

#include "i2c.h"
#include "sht4x.h"

/*
 * Periodic SHT4x measurement in two non-blocking steps: send the measure
 * command, then read the frame SHT4X_MEASURE_MS after the command was sent.
 * Reads the clock itself (board_millis) and talks to i2c_write/i2c_read;
 * host tests link fakes for all three.
 */
typedef enum {
    SENSOR_BUSY,    /* nothing finished in this call */
    SENSOR_SAMPLE,  /* *out holds a CRC-checked sample */
    SENSOR_ERR_I2C, /* see last_i2c */
    SENSOR_ERR_CRC,
} sensor_result_t;

typedef struct {
    uint32_t rate_ms;
    uint32_t period_start_ms; /* reported as the sample time */
    uint32_t cmd_sent_ms;     /* end of the measure command */
    bool measuring;
    i2c_status_t last_i2c;
} sensor_t;

void sensor_init(sensor_t *s, uint32_t rate_ms);
void sensor_set_rate(sensor_t *s, uint32_t rate_ms);
sensor_result_t sensor_poll(sensor_t *s, sht4x_sample_t *out);

#endif
