/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>
#include <stdint.h>

/*
 * STM32F4 Discovery (STM32F407VG), clocked from the 16 MHz HSI (reset default,
 * no PLL), so HCLK = PCLK1 = PCLK2 = 16 MHz.
 *   USART2  PA2 TX / PA3 RX, AF7, 115200 8N1  (console + telemetry)
 *   I2C1    PB6 SCL / PB9 SDA, AF4, 100 kHz   (SHT4x at 0x44)
 *   ADC1    PA1 = IN1                         (touch channel)
 *   LED     PD12 (green)                      (on while touched)
 */
#define BOARD_HCLK_HZ 16000000u
#define BOARD_PCLK1_HZ 16000000u

/* Clocks, SysTick at 1 kHz, LED. */
void board_init(void);
uint32_t board_millis(void);
void board_led(bool on);
void board_wait_for_interrupt(void);

#endif
