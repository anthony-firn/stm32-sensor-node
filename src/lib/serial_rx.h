/* SPDX-License-Identifier: Apache-2.0 */
#ifndef SERIAL_RX_H
#define SERIAL_RX_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#include "ringbuf.h"

/*
 * Receive path between the UART RX interrupt and the main loop.
 *
 * When the ring is full, received bytes are dropped. The next time there is
 * room, the ISR inserts one marker byte at the exact place where bytes went
 * missing, so the consumer knows which line was damaged:
 *   RX_MARK_GAP      bytes were lost inside the current line;
 *   RX_MARK_GAP_EOL  the lost bytes included a line end, so the current line
 *                    is finished (and damaged).
 * Received 0x01/0x02 bytes are replaced with 0x1A (ASCII SUB) so markers are
 * never ambiguous.
 */
#define RX_MARK_GAP 0x01u
#define RX_MARK_GAP_EOL 0x02u
#define RX_SUBSTITUTE 0x1Au

typedef struct {
    ringbuf_t ring;
    _Atomic uint32_t dropped; /* written by the ISR, read by the main loop */
    bool in_gap;              /* ISR-private */
    bool gap_had_eol;         /* ISR-private */
} serial_rx_t;

bool serial_rx_init(serial_rx_t *rx, uint8_t *storage, uint32_t capacity);

/* Receive-error flags, as the UART reports them with a byte. */
#define SERIAL_RX_ERR_BYTE 0x1u    /* framing, noise or parity error: this byte is bad */
#define SERIAL_RX_ERR_OVERRUN 0x2u /* bytes AFTER this one were lost (the F4 keeps the
                                      older byte in DR and loses the newer ones) */

/* Producer: call from the RX ISR for every byte read from the data register. */
void serial_rx_isr_receive(serial_rx_t *rx, uint8_t byte, unsigned errors);

/* Consumer: call from the main loop. */
bool serial_rx_read(serial_rx_t *rx, uint8_t *byte);
uint32_t serial_rx_dropped(serial_rx_t *rx);

#endif
