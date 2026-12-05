/* SPDX-License-Identifier: Apache-2.0 */
#include <pthread.h>
#include <stdint.h>

#include "check.h"
#include "ringbuf.h"

#define STRESS_BYTES 300000u

static void test_basic(void)
{
    ringbuf_t rb;
    uint8_t storage[8];
    uint8_t b = 0;

    CHECK(!ringbuf_init(&rb, storage, 0));
    CHECK(!ringbuf_init(&rb, storage, 6)); /* not a power of two */
    CHECK(ringbuf_init(&rb, storage, 8));
    CHECK(!ringbuf_pop(&rb, &b));
    CHECK(ringbuf_free(&rb) == 8);

    for (uint8_t i = 0; i < 8; i++) {
        CHECK(ringbuf_push(&rb, i));
    }
    CHECK(!ringbuf_push(&rb, 99)); /* full: all 8 slots usable */
    CHECK(ringbuf_free(&rb) == 0);
    for (uint8_t i = 0; i < 8; i++) {
        CHECK(ringbuf_pop(&rb, &b) && b == i);
    }
    CHECK(!ringbuf_pop(&rb, &b));
}

static void test_index_wrap(void)
{
    ringbuf_t rb;
    uint8_t storage[4];
    uint8_t b = 0;

    CHECK(ringbuf_init(&rb, storage, 4));
    /* Start just below the 32-bit wrap of the free-running indices. */
    atomic_store(&rb.head, UINT32_MAX - 2u);
    atomic_store(&rb.tail, UINT32_MAX - 2u);
    for (uint32_t i = 0; i < 1000; i++) {
        CHECK(ringbuf_push(&rb, (uint8_t)i));
        CHECK(ringbuf_push(&rb, (uint8_t)(i + 1)));
        CHECK(ringbuf_pop(&rb, &b) && b == (uint8_t)i);
        CHECK(ringbuf_pop(&rb, &b) && b == (uint8_t)(i + 1));
        CHECK(ringbuf_free(&rb) == 4);
    }
}

/* Real concurrency: one producer thread, one consumer thread, every byte
 * must arrive once and in order. Run under TSan by `make test-tsan`. */
static void *producer(void *arg)
{
    ringbuf_t *rb = arg;

    for (uint32_t i = 0; i < STRESS_BYTES;) {
        if (ringbuf_push(rb, (uint8_t)(i * 7u))) {
            i++;
        }
    }
    return NULL;
}

static void test_spsc_threads(void)
{
    ringbuf_t rb;
    uint8_t storage[16];
    pthread_t thread;

    CHECK(ringbuf_init(&rb, storage, 16));
    CHECK(pthread_create(&thread, NULL, producer, &rb) == 0);
    for (uint32_t i = 0; i < STRESS_BYTES;) {
        uint8_t b;
        if (ringbuf_pop(&rb, &b)) {
            CHECK(b == (uint8_t)(i * 7u));
            i++;
        }
    }
    CHECK(pthread_join(thread, NULL) == 0);
}

void test_ringbuf(void)
{
    test_basic();
    test_index_wrap();
    test_spsc_threads();
}
