/* SPDX-License-Identifier: Apache-2.0 */
/* Vector table and reset handler for the STM32F407 (Cortex-M4). */
#include <stdint.h>

#include "stm32f4xx.h"

typedef void (*vector_t)(void);

/* Linker script symbols. */
extern uint32_t _sidata[], _sdata[], _edata[], _sbss[], _ebss[], _estack[];

int main(void);
void Reset_Handler(void);
void Default_Handler(void);
void HardFault_Handler(void);
void SysTick_Handler(void);
void USART2_IRQHandler(void);

void Default_Handler(void)
{
    for (;;) {
    }
}

void HardFault_Handler(void)
{
    for (;;) {
    }
}

void Reset_Handler(void)
{
    const uint32_t *src = _sidata;

    for (uint32_t *dst = _sdata; dst < _edata; dst++) {
        *dst = *src;
        src++;
    }
    for (uint32_t *dst = _sbss; dst < _ebss; dst++) {
        *dst = 0u;
    }
    (void)main();
    for (;;) {
    }
}

#define IRQ(n) (16 + (n))

/*
 * Only the exceptions and IRQs this firmware enables have handlers. A slot
 * left NULL can only be fetched if its source is enabled, and jumping to
 * address 0 faults, so a wiring mistake ends in HardFault_Handler.
 */
__attribute__((section(".isr_vector"), used))
const vector_t g_vectors[IRQ(82)] = {
    [0] = (vector_t)(uintptr_t)_estack,
    [1] = Reset_Handler,
    [2] = Default_Handler,   /* NMI */
    [3] = HardFault_Handler,
    [4] = HardFault_Handler, /* MemManage (disabled: escalates) */
    [5] = HardFault_Handler, /* BusFault */
    [6] = HardFault_Handler, /* UsageFault */
    [11] = Default_Handler,  /* SVCall */
    [14] = Default_Handler,  /* PendSV */
    [15] = SysTick_Handler,
    [IRQ(USART2_IRQn)] = USART2_IRQHandler,
};
