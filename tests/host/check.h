/* SPDX-License-Identifier: Apache-2.0 */
#ifndef CHECK_H
#define CHECK_H

#include <stdio.h>
#include <stdlib.h>

/* Plain assert that also runs with NDEBUG and names the failing line. */
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            abort();                                                             \
        }                                                                        \
    } while (0)

void test_crc8(void);
void test_ringbuf(void);
void test_serial_rx(void);
void test_console(void);
void test_frame(void);
void test_touch(void);
void test_sht4x(void);
void test_sensor(void);
void test_report(void);
void test_fault_record(void);

#endif
