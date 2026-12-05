/* SPDX-License-Identifier: Apache-2.0 */
#include "i2c.h"

#include "board.h"
#include "gpio.h"
#include "stm32f4xx.h"

#define I2C_TIMEOUT_MS 5u
#define I2C_SPEED_HZ 100000u
#define SR1_ERRORS (I2C_SR1_AF | I2C_SR1_BERR | I2C_SR1_ARLO)

static void peripheral_init(void)
{
    I2C1->CR1 = I2C_CR1_SWRST; /* clears a stuck BUSY flag too */
    I2C1->CR1 = 0u;
    I2C1->CR2 = BOARD_PCLK1_HZ / 1000000u;            /* FREQ in MHz */
    I2C1->CCR = BOARD_PCLK1_HZ / (2u * I2C_SPEED_HZ); /* standard mode */
    I2C1->TRISE = (BOARD_PCLK1_HZ / 1000000u) + 1u;   /* 1000 ns max rise */
    I2C1->CR1 = I2C_CR1_PE;
}

static void pins_to_i2c(void)
{
    gpio_alternate(BOARD_I2C_PORT, BOARD_I2C_SCL_PIN, BOARD_I2C_AF, true);
    gpio_alternate(BOARD_I2C_PORT, BOARD_I2C_SDA_PIN, BOARD_I2C_AF, true);
}

void i2c_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;
    (void)RCC->APB1ENR;
    pins_to_i2c();
    peripheral_init();
}

/* At least 5 us (half a 100 kHz clock). About 10-12 us at 16 MHz with -Os;
 * the exact time depends on the compiler, which is fine for recovery. */
static void half_bit_delay(void)
{
    for (volatile uint32_t i = 0u; i < 16u; i++) {
    }
}

/* A target reset mid-byte can hold SDA low forever. Clock SCL by hand until
 * it lets go (9 pulses finish any byte), make a STOP, then reset the I2C block. */
static i2c_status_t recover(i2c_status_t why)
{
    I2C1->CR1 = 0u; /* PE off first, so the peripheral cannot drive the pins (ES0182) */
    gpio_open_drain_output(BOARD_I2C_PORT, BOARD_I2C_SCL_PIN);
    gpio_open_drain_output(BOARD_I2C_PORT, BOARD_I2C_SDA_PIN);
    for (unsigned i = 0u; i < 9u && !gpio_read(BOARD_I2C_PORT, BOARD_I2C_SDA_PIN); i++) {
        gpio_write(BOARD_I2C_PORT, BOARD_I2C_SCL_PIN, false);
        half_bit_delay();
        gpio_write(BOARD_I2C_PORT, BOARD_I2C_SCL_PIN, true);
        half_bit_delay();
    }
    gpio_write(BOARD_I2C_PORT, BOARD_I2C_SCL_PIN, false); /* STOP: SDA rises while SCL is high */
    gpio_write(BOARD_I2C_PORT, BOARD_I2C_SDA_PIN, false);
    half_bit_delay();
    gpio_write(BOARD_I2C_PORT, BOARD_I2C_SCL_PIN, true);
    half_bit_delay();
    gpio_write(BOARD_I2C_PORT, BOARD_I2C_SDA_PIN, true);
    half_bit_delay();
    pins_to_i2c();
    peripheral_init();
    return why;
}

/* Waits for any bit of `mask` in SR1, failing early on AF/BERR/ARLO. SR1 is
 * read once per pass because reading it is part of clearing some flags. */
static i2c_status_t wait_sr1(uint32_t mask)
{
    const uint32_t start = board_millis();

    for (;;) {
        const uint32_t sr1 = I2C1->SR1;
        if ((sr1 & SR1_ERRORS) != 0u) {
            I2C1->SR1 = ~(sr1 & SR1_ERRORS) & 0xFFFFu; /* rc_w0 */
            return ((sr1 & I2C_SR1_AF) != 0u) ? I2C_ERR_NACK : I2C_ERR_BUS;
        }
        if ((sr1 & mask) != 0u) {
            return I2C_OK;
        }
        if (board_millis() - start > I2C_TIMEOUT_MS) {
            return I2C_ERR_TIMEOUT;
        }
    }
}

/* Wait for a free bus, START, address byte, clear ADDR. */
static i2c_status_t begin(uint8_t addr_rw)
{
    const uint32_t start = board_millis();

    while ((I2C1->SR2 & I2C_SR2_BUSY) != 0u) {
        if (board_millis() - start > I2C_TIMEOUT_MS) {
            return I2C_ERR_TIMEOUT;
        }
    }
    I2C1->CR1 |= I2C_CR1_START;
    i2c_status_t st = wait_sr1(I2C_SR1_SB);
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
    if (st != I2C_OK) {
        return recover(st); /* no CR1 STOP: we may never have become master */
    }
    I2C1->CR1 |= I2C_CR1_STOP;
    return I2C_OK;
}

/*
 * RM0090 master receiver, N > 2. Read normally until three bytes remain.
 * Then each step waits for BTF: DR and the shift register are both full and
 * SCL is held low, so clearing ACK and setting STOP cannot race the bus even
 * if an interrupt delays this code.
 */
i2c_status_t i2c_read(uint8_t addr7, uint8_t *data, size_t len)
{
    if (len < 3u) {
        return I2C_ERR_ARG;
    }
    I2C1->CR1 |= I2C_CR1_ACK;
    i2c_status_t st = begin((uint8_t)((addr7 << 1) | 1u));
    size_t i = 0u;

    for (; st == I2C_OK && i < len - 3u; i++) {
        st = wait_sr1(I2C_SR1_RXNE);
        if (st == I2C_OK) {
            data[i] = (uint8_t)I2C1->DR;
        }
    }
    if (st == I2C_OK) {
        st = wait_sr1(I2C_SR1_BTF); /* N-2 in DR, N-1 in shift register */
    }
    if (st == I2C_OK) {
        I2C1->CR1 &= ~I2C_CR1_ACK; /* the last byte will be NACKed */
        data[i++] = (uint8_t)I2C1->DR;
        st = wait_sr1(I2C_SR1_BTF); /* N-1 in DR, N in shift register */
    }
    if (st == I2C_OK) {
        I2C1->CR1 |= I2C_CR1_STOP;
        data[i++] = (uint8_t)I2C1->DR;
        st = wait_sr1(I2C_SR1_RXNE);
    }
    if (st != I2C_OK) {
        return recover(st);
    }
    data[i] = (uint8_t)I2C1->DR;
    return I2C_OK;
}
