/* SPDX-License-Identifier: Apache-2.0 */
#ifndef RINGBUF_H
#define RINGBUF_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

/*
 * Lock-free single-producer / single-consumer byte FIFO.
 *
 * The producer (an ISR) only writes `head`; the consumer (the main loop) only
 * writes `tail`. Both indices run freely and wrap at 2^32, so `head - tail` is
 * always the fill level and every slot is usable. Capacity must be a power of
 * two. The release store of an index publishes the slot it covers; the
 * acquire load on the other side makes that slot visible before it is used.
 */
/* The ISR must never take a lock: both index types have to be lock-free. */
_Static_assert(ATOMIC_INT_LOCK_FREE == 2 && ATOMIC_LONG_LOCK_FREE == 2,
               "uint32_t atomics must be lock-free for ISR use");

typedef struct {
    uint8_t *buf;
    uint32_t mask;
    _Atomic uint32_t head;
    _Atomic uint32_t tail;
} ringbuf_t;

/* Returns false if capacity is zero or not a power of two. */
bool ringbuf_init(ringbuf_t *rb, uint8_t *storage, uint32_t capacity);

/* Producer side. */
bool ringbuf_push(ringbuf_t *rb, uint8_t byte);
uint32_t ringbuf_free(ringbuf_t *rb);

/* Consumer side. */
bool ringbuf_pop(ringbuf_t *rb, uint8_t *byte);

#endif
