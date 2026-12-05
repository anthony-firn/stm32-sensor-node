/* SPDX-License-Identifier: Apache-2.0 */
#include "board.h"

#include "stm32f4xx.h"

uint32_t SystemCoreClock = BOARD_HCLK_HZ; /* declared by the CMSIS device header */

static volatile uint32_t g_millis;

void SysTick_Handler(void);

void SysTick_Handler(void)
{
    g_millis++;
}

void board_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIODEN;
    (void)RCC->AHB1ENR; /* let the clock enable settle before touching GPIOD */

    /* PD12 general-purpose push-pull output, low. */
    GPIOD->BSRR = (1u << (12u + 16u));
    GPIOD->MODER = (GPIOD->MODER & ~(3u << 24)) | (1u << 24);

    (void)SysTick_Config(BOARD_HCLK_HZ / 1000u);
}

uint32_t board_millis(void)
{
    return g_millis; /* aligned 32-bit load: atomic on Cortex-M */
}

void board_led(bool on)
{
    GPIOD->BSRR = on ? (1u << 12) : (1u << (12u + 16u));
}

void board_wait_for_interrupt(void)
{
    __WFI();
}
