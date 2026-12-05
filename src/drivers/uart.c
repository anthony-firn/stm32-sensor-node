/* SPDX-License-Identifier: Apache-2.0 */
#include "uart.h"

#include "board.h"
#include "gpio.h"
#include "serial_rx.h"
#include "stm32f4xx.h"

static uint8_t rx_storage[UART_RX_CAPACITY];
static serial_rx_t rx;

void USART2_IRQHandler(void);

void uart_init(uint32_t baud)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
    (void)RCC->APB1ENR;

    gpio_alternate(BOARD_UART_PORT, BOARD_UART_TX_PIN, BOARD_UART_AF, false);
    gpio_alternate(BOARD_UART_PORT, BOARD_UART_RX_PIN, BOARD_UART_AF, false);

    (void)serial_rx_init(&rx, rx_storage, UART_RX_CAPACITY);

    /* 16x oversampling: BRR = round(fck / baud) packs mantissa and fraction. */
    USART2->BRR = (BOARD_PCLK1_HZ + baud / 2u) / baud;
    USART2->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;

    NVIC_SetPriority(USART2_IRQn, 1u);
    NVIC_EnableIRQ(USART2_IRQn);
}

void USART2_IRQHandler(void)
{
    uint32_t sr = USART2->SR;

    /* Drain everything the peripheral holds. Reading DR after SR clears RXNE
     * and the error flags (ORE, NE, FE, PE). */
    while ((sr & (USART_SR_RXNE | USART_SR_ORE)) != 0u) {
        const uint8_t byte = (uint8_t)USART2->DR;
        unsigned errors = 0u;
        if ((sr & (USART_SR_FE | USART_SR_NE | USART_SR_PE)) != 0u) {
            errors |= SERIAL_RX_ERR_BYTE;
        }
        if ((sr & USART_SR_ORE) != 0u) {
            errors |= SERIAL_RX_ERR_OVERRUN;
        }
        serial_rx_isr_receive(&rx, byte, errors);
        sr = USART2->SR;
    }
}

void uart_write(const char *data, size_t len)
{
    for (size_t i = 0u; i < len; i++) {
        while ((USART2->SR & USART_SR_TXE) == 0u) {
        }
        USART2->DR = (uint8_t)data[i];
    }
}

void uart_puts(const char *s)
{
    size_t len = 0u;

    while (s[len] != '\0') {
        len++;
    }
    uart_write(s, len);
}

bool uart_read(uint8_t *byte)
{
    return serial_rx_read(&rx, byte);
}

uint32_t uart_rx_dropped(void)
{
    return serial_rx_dropped(&rx);
}
