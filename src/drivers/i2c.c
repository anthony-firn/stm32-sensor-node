/* SPDX-License-Identifier: Apache-2.0 */
#include "i2c.h"

#include "board.h"
#include "gpio.h"
#include "stm32f4xx.h"

#define I2C_TIMEOUT_MS 5u
#define I2C_SPEED_HZ 100000u

void i2c_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;
    (void)RCC->APB1ENR;

    gpio_alternate(GPIOB, 6u, 4u, true);
    gpio_alternate(GPIOB, 9u, 4u, true);

    I2C1->CR1 = I2C_CR1_SWRST;
    I2C1->CR1 = 0u;
    I2C1->CR2 = BOARD_PCLK1_HZ / 1000000u;                /* FREQ in MHz */
    I2C1->CCR = BOARD_PCLK1_HZ / (2u * I2C_SPEED_HZ);     /* standard mode */
    I2C1->TRISE = (BOARD_PCLK1_HZ / 1000000u) + 1u;      /* 1000 ns max rise */
    I2C1->CR1 = I2C_CR1_PE;
}

/* Waits for any bit of `mask` in SR1. SR1 is read once per pass because
 * reading it is part of clearing some flags. */
static i2c_status_t wait_sr1(uint32_t mask)
{
    const uint32_t start = board_millis();

    for (;;) {
        const uint32_t sr1 = I2C1->SR1;
        if ((sr1 & mask) != 0u) {
            return I2C_OK;
        }
        if ((sr1 & I2C_SR1_AF) != 0u) {
            I2C1->SR1 = ~I2C_SR1_AF & 0xFFFFu; /* rc_w0 */
            return I2C_ERR_NACK;
        }
        if (board_millis() - start > I2C_TIMEOUT_MS) {
            return I2C_ERR_TIMEOUT;
        }
    }
}

static i2c_status_t wait_not_busy(void)
{
    const uint32_t start = board_millis();

    while ((I2C1->SR2 & I2C_SR2_BUSY) != 0u) {
        if (board_millis() - start > I2C_TIMEOUT_MS) {
            return I2C_ERR_TIMEOUT;
        }
    }
    return I2C_OK;
}

/* START, address byte, clear ADDR. */
static i2c_status_t begin(uint8_t addr_rw)
{
    i2c_status_t st = wait_not_busy();

    if (st == I2C_OK) {
        I2C1->CR1 |= I2C_CR1_START;
        st = wait_sr1(I2C_SR1_SB);
    }
    if (st == I2C_OK) {
        I2C1->DR = addr_rw;
        st = wait_sr1(I2C_SR1_ADDR);
    }
    if (st == I2C_OK) {
        (void)I2C1->SR1; /* ADDR is cleared by reading SR1 then SR2 */
        (void)I2C1->SR2;
    }
    return st;
}

i2c_status_t i2c_write(uint8_t addr7, const uint8_t *data, size_t len)
{
    i2c_status_t st = begin((uint8_t)(addr7 << 1));

    for (size_t i = 0u; st == I2C_OK && i < len; i++) {
        st = wait_sr1(I2C_SR1_TXE);
        if (st == I2C_OK) {
            I2C1->DR = data[i];
        }
    }
    if (st == I2C_OK) {
        st = wait_sr1(I2C_SR1_BTF);
    }
    I2C1->CR1 |= I2C_CR1_STOP;
    return st;
}

i2c_status_t i2c_read(uint8_t addr7, uint8_t *data, size_t len)
{
    if (len == 0u) {
        return I2C_OK;
    }
    /* ACK every byte but the last; for a 1-byte read ACK must be off before ADDR is cleared. */
    if (len > 1u) {
        I2C1->CR1 |= I2C_CR1_ACK;
    } else {
        I2C1->CR1 &= ~I2C_CR1_ACK;
    }
    i2c_status_t st = begin((uint8_t)((addr7 << 1) | 1u));

    for (size_t i = 0u; st == I2C_OK && i < len; i++) {
        if (i == len - 1u) {
            I2C1->CR1 &= ~I2C_CR1_ACK; /* NACK the last byte, then STOP */
            I2C1->CR1 |= I2C_CR1_STOP;
        }
        st = wait_sr1(I2C_SR1_RXNE);
        if (st == I2C_OK) {
            data[i] = (uint8_t)I2C1->DR;
        }
    }
    if (st != I2C_OK) {
        I2C1->CR1 |= I2C_CR1_STOP;
    }
    return st;
}
