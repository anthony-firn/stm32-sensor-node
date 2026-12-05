/* SPDX-License-Identifier: Apache-2.0 */
#include <string.h>

#include "check.h"
#include "fault_record.h"

void test_fault_record(void)
{
    fault_record_t r;
    uint32_t pc = 0, lr = 0, cfsr = 0;

    /* Power-on contents: all zeros, all ones, or a lone marker are rejected. */
    memset(&r, 0, sizeof r);
    CHECK(!fault_record_take(&r, &pc, &lr, &cfsr));
    memset(&r, 0xFF, sizeof r);
    CHECK(!fault_record_take(&r, &pc, &lr, &cfsr));
    memset(&r, 0, sizeof r);
    r.magic = FAULT_RECORD_MAGIC;
    CHECK(!fault_record_take(&r, &pc, &lr, &cfsr));

    /* A saved record is reported once, with its values. */
    fault_record_save(&r, 0x08000ABCu, 0x08000123u, 0x00010000u);
    CHECK(fault_record_take(&r, &pc, &lr, &cfsr));
    CHECK(pc == 0x08000ABCu && lr == 0x08000123u && cfsr == 0x00010000u);
    CHECK(!fault_record_take(&r, &pc, &lr, &cfsr));

    /* Any single flipped bit (a half-written or decayed record) is rejected. */
    for (unsigned word = 0; word < 5; word++) {
        for (unsigned bit = 0; bit < 32; bit++) {
            fault_record_save(&r, 0x08000ABCu, 0x08000123u, 0x00010000u);
            uint32_t *w = (uint32_t *)&r;
            w[word] ^= 1u << bit;
            CHECK(!fault_record_take(&r, &pc, &lr, &cfsr));
        }
    }
}
