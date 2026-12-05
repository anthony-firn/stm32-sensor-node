/* SPDX-License-Identifier: Apache-2.0 */
#ifndef I2C_H
#define I2C_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    I2C_OK,
    I2C_ERR_NACK,    /* address or data not acknowledged (AF) */
    I2C_ERR_BUS,     /* bus error or arbitration lost (BERR, ARLO) */
    I2C_ERR_TIMEOUT, /* includes a bus stuck BUSY */
    I2C_ERR_ARG,
} i2c_status_t;

/*
 * I2C1 master, 100 kHz, polled; every wait has a timeout. After any error
 * the driver recovers the bus (up to 9 SCL pulses and a STOP by GPIO) and
 * resets the peripheral, so one glitch does not leave it stuck.
 */
void i2c_init(void);
i2c_status_t i2c_write(uint8_t addr7, const uint8_t *data, size_t len);
/* Reads of 3 or more bytes (RM0090 "N > 2" sequence); the SHT4x frame is 6. */
i2c_status_t i2c_read(uint8_t addr7, uint8_t *data, size_t len);

#endif
