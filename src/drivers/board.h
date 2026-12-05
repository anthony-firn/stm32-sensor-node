/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>
#include <stdint.h>

/*
 * STM32F4 Discovery (STM32F407VG), clocked from the 16 MHz HSI (reset default,
 * no PLL), so HCLK = PCLK1 = PCLK2 = 16 MHz. Port macros expand to CMSIS
 * names and are only used by drivers that include the device header.
 */
#define BOARD_HCLK_HZ 16000000u
#define BOARD_PCLK1_HZ 16000000u

/* USART2: console + telemetry, 115200 8N1 */
#define BOARD_UART_PORT GPIOA
#define BOARD_UART_TX_PIN 2u
#define BOARD_UART_RX_PIN 3u
#define BOARD_UART_AF 7u

/* I2C1: SHT4x at 0x44, 100 kHz */
#define BOARD_I2C_PORT GPIOB
#define BOARD_I2C_SCL_PIN 6u
#define BOARD_I2C_SDA_PIN 9u
#define BOARD_I2C_AF 4u

/* ADC1 channel 1 on PA1: touch electrode */
#define BOARD_TOUCH_PORT GPIOA
#define BOARD_TOUCH_PIN 1u
#define BOARD_TOUCH_ADC_CHANNEL 1u

/* Green user LED, on while touched */
#define BOARD_LED_PORT GPIOD
#define BOARD_LED_PIN 12u

/* Clocks, SysTick at 1 kHz, LED. */
void board_init(void);
uint32_t board_millis(void);
void board_led(bool on);
void board_wait_for_interrupt(void);

/* Independent watchdog, about 2 s; feed it from the main loop. */
void board_watchdog_start(void);
void board_watchdog_feed(void);
/* True once after a watchdog reset. */
bool board_reset_was_watchdog(void);

/* HardFault (and NMI/SVC/PendSV) capture: the handler saves the stacked PC
 * and LR plus CFSR in RAM that startup does not clear, then resets. This
 * returns that record once, on the next boot. */
bool board_take_fault(uint32_t *pc, uint32_t *lr, uint32_t *cfsr);

#endif
