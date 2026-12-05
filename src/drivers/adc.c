/* SPDX-License-Identifier: Apache-2.0 */
#include "adc.h"

#include "board.h"
#include "gpio.h"
#include "stm32f4xx.h"

#define ADC_CHANNEL BOARD_TOUCH_ADC_CHANNEL
#define ADC_TIMEOUT_MS 2u
#define SMP_84_CYCLES 4u

void adc_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    (void)RCC->APB2ENR;

    gpio_analog(BOARD_TOUCH_PORT, BOARD_TOUCH_PIN);

    ADC1->CR1 = 0u;                                   /* 12-bit, no scan */
    ADC1->CR2 = 0u;
    ADC1->SMPR2 = SMP_84_CYCLES << (3u * ADC_CHANNEL);
    ADC1->SQR1 = 0u;                                  /* one conversion */
    ADC1->SQR3 = ADC_CHANNEL;                         /* ... of the touch channel */
    ADC1->CR2 = ADC_CR2_ADON;
}

bool adc_read(uint16_t *value)
{
    const uint32_t start = board_millis();

    ADC1->CR2 |= ADC_CR2_SWSTART;
    while ((ADC1->SR & ADC_SR_EOC) == 0u) {
        if (board_millis() - start > ADC_TIMEOUT_MS) {
            return false;
        }
    }
    *value = (uint16_t)(ADC1->DR & 0x0FFFu);          /* reading DR clears EOC */
    return true;
}
