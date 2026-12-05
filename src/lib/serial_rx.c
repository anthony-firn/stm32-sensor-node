/* SPDX-License-Identifier: Apache-2.0 */
#include "serial_rx.h"

static bool is_eol(uint8_t byte)
{
    return byte == (uint8_t)'\r' || byte == (uint8_t)'\n';
}

bool serial_rx_init(serial_rx_t *rx, uint8_t *storage, uint32_t capacity)
{
    atomic_init(&rx->dropped, 0u);
    rx->in_gap = false;
    rx->gap_had_eol = false;
    return ringbuf_init(&rx->ring, storage, capacity);
}

static void drop(serial_rx_t *rx, uint8_t byte)
{
    rx->in_gap = true;
    rx->gap_had_eol = rx->gap_had_eol || is_eol(byte);
    /* Only the ISR writes this counter, so a relaxed read-modify-write is enough. */
    atomic_fetch_add_explicit(&rx->dropped, 1u, memory_order_relaxed);
}

static void store(serial_rx_t *rx, uint8_t byte)
{
    if (byte == RX_MARK_GAP || byte == RX_MARK_GAP_EOL) {
        byte = RX_SUBSTITUTE;
    }
    if (rx->in_gap) {
        /* Need room for the marker and this byte, or the gap keeps growing. */
        if (ringbuf_free(&rx->ring) < 2u) {
            drop(rx, byte);
            return;
        }
        (void)ringbuf_push(&rx->ring, rx->gap_had_eol ? RX_MARK_GAP_EOL : RX_MARK_GAP);
        rx->in_gap = false;
        rx->gap_had_eol = false;
    }
    if (!ringbuf_push(&rx->ring, byte)) {
        drop(rx, byte);
    }
}

void serial_rx_isr_receive(serial_rx_t *rx, uint8_t byte, unsigned errors)
{
    if ((errors & SERIAL_RX_ERR_BYTE) != 0u) {
        drop(rx, 0u); /* unknown value: never accept it as data */
    } else {
        store(rx, byte);
    }
    if ((errors & SERIAL_RX_ERR_OVERRUN) != 0u) {
        drop(rx, 0u); /* the lost bytes came after this one */
    }
}

bool serial_rx_read(serial_rx_t *rx, uint8_t *byte)
{
    return ringbuf_pop(&rx->ring, byte);
}

uint32_t serial_rx_dropped(serial_rx_t *rx)
{
    return atomic_load_explicit(&rx->dropped, memory_order_relaxed);
}
