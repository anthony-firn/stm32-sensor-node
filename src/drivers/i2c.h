/* SPDX-License-Identifier: Apache-2.0 */
#ifndef I2C_H
#define I2C_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    I2C_OK,
    I2C_ERR_NACK,
    I2C_ERR_TIMEOUT,
} i2c_status_t;

/* I2C1 master, 100 kHz, polled, every wait bounded by a timeout. */
void i2c_init(void);
i2c_status_t i2c_write(uint8_t addr7, const uint8_t *data, size_t len);
i2c_status_t i2c_read(uint8_t addr7, uint8_t *data, size_t len);

#endif
