/* SPDX-License-Identifier: Apache-2.0 */
#ifndef FAULT_RECORD_H
#define FAULT_RECORD_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Fault details kept across a reset in RAM that startup does not clear. The
 * record counts only if the marker and a check word over every field both
 * match, so power-on garbage or a record half-written during a brown-out is
 * ignored. Header-only and inline because the fault handler must not call
 * out on a stack it cannot trust.
 */
#define FAULT_RECORD_MAGIC 0xFA17C0DEu
#define FAULT_RECORD_UNKNOWN 0xFFFFFFFFu /* PC/LR when the stack frame was unreadable */

typedef struct {
    uint32_t magic;
    uint32_t pc;
    uint32_t lr;
    uint32_t cfsr;
    uint32_t check; /* written last */
} fault_record_t;

static inline uint32_t fault_record_check(const volatile fault_record_t *r)
{
    return ~r->magic ^ r->pc ^ r->lr ^ r->cfsr;
}

static inline void fault_record_save(volatile fault_record_t *r, uint32_t pc, uint32_t lr, uint32_t cfsr)
{
    r->pc = pc;
    r->lr = lr;
    r->cfsr = cfsr;
    r->magic = FAULT_RECORD_MAGIC;
    r->check = fault_record_check(r);
}

/* True once for a valid record (copied out), then the record is invalidated. */
static inline bool fault_record_take(volatile fault_record_t *r, uint32_t *pc, uint32_t *lr, uint32_t *cfsr)
{
    const bool valid = (r->magic == FAULT_RECORD_MAGIC) && (r->check == fault_record_check(r));

    if (valid) {
        *pc = r->pc;
        *lr = r->lr;
        *cfsr = r->cfsr;
    }
    r->magic = 0u;
    return valid;
}

#endif
