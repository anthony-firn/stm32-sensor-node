/* SPDX-License-Identifier: Apache-2.0 */
#ifndef UART_H
#define UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UART_RX_CAPACITY 64u /* power of two */

void uart_init(uint32_t baud);
void uart_write(const char *data, size_t len);
void uart_puts(const char *s);
/* Main-loop side of the RX ring (bytes and RX_MARK_* markers). */
bool uart_read(uint8_t *byte);
uint32_t uart_rx_dropped(void);

#endif
