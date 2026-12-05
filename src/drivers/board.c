/* SPDX-License-Identifier: Apache-2.0 */
#include "board.h"

#include "fault_record.h"
#include "stm32f4xx.h"

#define FRAME_WORDS 8u /* r0 r1 r2 r3 r12 lr pc xpsr */
#define IWDG_KEY_START 0xCCCCu
#define IWDG_KEY_UNLOCK 0x5555u
#define IWDG_KEY_FEED 0xAAAAu
#define IWDG_PRESCALER_64 4u /* LSI 32 kHz / 64 = 500 Hz */
#define IWDG_RELOAD_2S 1000u

uint32_t SystemCoreClock = BOARD_HCLK_HZ; /* declared by the CMSIS device header */

static volatile uint32_t g_millis;

/* Survives a reset: .noinit sits at the bottom of RAM, which Reset_Handler
 * leaves alone and a stack overflow reaches last. */
static volatile fault_record_t g_fault __attribute__((section(".noinit")));

extern uint32_t _sram[], _estack[]; /* linker script */

void SysTick_Handler(void);
void HardFault_Handler(void);
void fault_capture(const uint32_t *frame);

void SysTick_Handler(void)
{
    g_millis++;
}

/* Find the exception frame (MSP or PSP, from EXC_RETURN bit 2) and pass it on. */
__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile("tst lr, #4      \n"
                   "ite eq          \n"
                   "mrseq r0, msp   \n"
                   "mrsne r0, psp   \n"
                   "b fault_capture \n");
}

/* Only reads the stacked frame if it lies inside RAM: reading a bad SP
 * would fault again and lock the core up until the watchdog fires. */
__attribute__((used, noreturn)) void fault_capture(const uint32_t *frame)
{
    const uintptr_t sp = (uintptr_t)frame;
    const bool readable = (sp % 4u == 0u) && sp >= (uintptr_t)_sram &&
                          sp + FRAME_WORDS * 4u <= (uintptr_t)_estack;

    fault_record_save(&g_fault, readable ? frame[6] : FAULT_RECORD_UNKNOWN,
                      readable ? frame[5] : FAULT_RECORD_UNKNOWN, SCB->CFSR);
    NVIC_SystemReset();
}

bool board_take_fault(uint32_t *pc, uint32_t *lr, uint32_t *cfsr)
{
    return fault_record_take(&g_fault, pc, lr, cfsr);
}

void board_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIODEN;
    (void)RCC->AHB1ENR; /* let the clock enable settle before touching GPIOD */

    board_led(false);
    BOARD_LED_PORT->MODER = (BOARD_LED_PORT->MODER & ~(3u << (BOARD_LED_PIN * 2u))) |
                            (1u << (BOARD_LED_PIN * 2u));

    (void)SysTick_Config(BOARD_HCLK_HZ / 1000u);
}

uint32_t board_millis(void)
{
    return g_millis; /* aligned 32-bit load: atomic on Cortex-M */
}

void board_led(bool on)
{
    BOARD_LED_PORT->BSRR = on ? (1u << BOARD_LED_PIN) : (1u << (BOARD_LED_PIN + 16u));
}

void board_wait_for_interrupt(void)
{
    __WFI();
}

void board_watchdog_start(void)
{
    /* Stop the watchdog while a debugger halts the core. */
    DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_IWDG_STOP;
    IWDG->KR = IWDG_KEY_START;
    IWDG->KR = IWDG_KEY_UNLOCK;
    IWDG->PR = IWDG_PRESCALER_64;
    IWDG->RLR = IWDG_RELOAD_2S;
    IWDG->KR = IWDG_KEY_FEED;
}

void board_watchdog_feed(void)
{
    IWDG->KR = IWDG_KEY_FEED;
}

bool board_reset_was_watchdog(void)
{
    const bool wdg = (RCC->CSR & RCC_CSR_IWDGRSTF) != 0u;

    RCC->CSR |= RCC_CSR_RMVF; /* clear the reset flags */
    return wdg;
}
