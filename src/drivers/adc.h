/* SPDX-License-Identifier: Apache-2.0 */
#ifndef ADC_H
#define ADC_H

#include <stdbool.h>
#include <stdint.h>

/* ADC1, touch channel (board.h), 12-bit, single software-triggered conversions. */
void adc_init(void);
/* Returns false on timeout. */
bool adc_read(uint16_t *value);

#endif
