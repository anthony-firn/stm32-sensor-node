/* SPDX-License-Identifier: Apache-2.0 */
/* Vector table and reset handler for the STM32F407 (Cortex-M4). */
#include <stddef.h>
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
    /* Sizes from addresses, so no pointers to different objects are compared. */
    const size_t data_words = ((uintptr_t)_edata - (uintptr_t)_sdata) / sizeof(uint32_t);
    const size_t bss_words = ((uintptr_t)_ebss - (uintptr_t)_sbss) / sizeof(uint32_t);

    for (size_t i = 0u; i < data_words; i++) {
        _sdata[i] = _sidata[i];
    }
    for (size_t i = 0u; i < bss_words; i++) {
        _sbss[i] = 0u;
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
