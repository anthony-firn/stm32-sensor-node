/* SPDX-License-Identifier: Apache-2.0 */
#ifndef GPIO_H
#define GPIO_H

#include <stdbool.h>
#include <stdint.h>

#include "stm32f4xx.h"

/* Alternate function `af` on `pin`; open-drain with pull-up when `open_drain`. */
void gpio_alternate(GPIO_TypeDef *port, uint32_t pin, uint32_t af, bool open_drain);
void gpio_analog(GPIO_TypeDef *port, uint32_t pin);

#endif
