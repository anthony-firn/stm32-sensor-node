/* SPDX-License-Identifier: Apache-2.0 */
#include "gpio.h"

#define MODE_OUTPUT 1u
#define MODE_AF 2u
#define MODE_ANALOG 3u
#define PULL_UP 1u

static void set_mode(GPIO_TypeDef *port, uint32_t pin, uint32_t mode)
{
    port->MODER = (port->MODER & ~(3u << (pin * 2u))) | (mode << (pin * 2u));
}

static void set_open_drain_pull_up(GPIO_TypeDef *port, uint32_t pin)
{
    port->OTYPER |= (1u << pin);
    port->PUPDR = (port->PUPDR & ~(3u << (pin * 2u))) | (PULL_UP << (pin * 2u));
}

void gpio_alternate(GPIO_TypeDef *port, uint32_t pin, uint32_t af, bool open_drain)
{
    const uint32_t afr = pin / 8u;
    const uint32_t shift = (pin % 8u) * 4u;

    port->AFR[afr] = (port->AFR[afr] & ~(0xFu << shift)) | (af << shift);
    if (open_drain) {
        set_open_drain_pull_up(port, pin);
    }
    set_mode(port, pin, MODE_AF);
}

void gpio_analog(GPIO_TypeDef *port, uint32_t pin)
{
    set_mode(port, pin, MODE_ANALOG);
}

void gpio_open_drain_output(GPIO_TypeDef *port, uint32_t pin)
{
    gpio_write(port, pin, true);
    set_open_drain_pull_up(port, pin);
    set_mode(port, pin, MODE_OUTPUT);
}

void gpio_write(GPIO_TypeDef *port, uint32_t pin, bool high)
{
    port->BSRR = high ? (1u << pin) : (1u << (pin + 16u));
}

bool gpio_read(const GPIO_TypeDef *port, uint32_t pin)
{
    return (port->IDR & (1u << pin)) != 0u;
}
