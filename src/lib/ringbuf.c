/* SPDX-License-Identifier: Apache-2.0 */
#include "ringbuf.h"

#include <stddef.h>

bool ringbuf_init(ringbuf_t *rb, uint8_t *storage, uint32_t capacity)
{
    if (storage == NULL || capacity == 0u || (capacity & (capacity - 1u)) != 0u) {
        return false;
    }
    rb->buf = storage;
    rb->mask = capacity - 1u;
    atomic_init(&rb->head, 0u);
    atomic_init(&rb->tail, 0u);
    return true;
}

uint32_t ringbuf_free(ringbuf_t *rb)
{
    const uint32_t head = atomic_load_explicit(&rb->head, memory_order_relaxed);
    const uint32_t tail = atomic_load_explicit(&rb->tail, memory_order_acquire);

    return (rb->mask + 1u) - (head - tail);
}

bool ringbuf_push(ringbuf_t *rb, uint8_t byte)
{
    const uint32_t head = atomic_load_explicit(&rb->head, memory_order_relaxed);
    const uint32_t tail = atomic_load_explicit(&rb->tail, memory_order_acquire);

    if (head - tail > rb->mask) {
        return false; /* full */
    }
    rb->buf[head & rb->mask] = byte;
    atomic_store_explicit(&rb->head, head + 1u, memory_order_release);
    return true;
}

bool ringbuf_pop(ringbuf_t *rb, uint8_t *byte)
{
    const uint32_t tail = atomic_load_explicit(&rb->tail, memory_order_relaxed);
    const uint32_t head = atomic_load_explicit(&rb->head, memory_order_acquire);

    if (head == tail) {
        return false; /* empty */
    }
    *byte = rb->buf[tail & rb->mask];
    atomic_store_explicit(&rb->tail, tail + 1u, memory_order_release);
    return true;
}
