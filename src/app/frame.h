/* SPDX-License-Identifier: Apache-2.0 */
#ifndef FRAME_H
#define FRAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * NMEA-style telemetry frame:  $TYPE,key=value,...*CS\r\n
 * CS is the XOR of every character between '$' and '*', as two upper-case
 * hex digits. A frame that would not fit is truncated and marked invalid.
 */
#define FRAME_MAX_LEN 160u /* worst case is checked in report.c */

typedef struct {
    char buf[FRAME_MAX_LEN];
    size_t len;
    uint8_t sum;
    bool ok;
} frame_t;

void frame_begin(frame_t *f, const char *type);
void frame_add_u32(frame_t *f, const char *key, uint32_t value);
/* Fixed point with two decimals: 2345 -> "23.45", -50 -> "-0.50". */
void frame_add_centi(frame_t *f, const char *key, int32_t centi);
void frame_add_str(frame_t *f, const char *key, const char *value);
/* "0x" and 8 upper-case hex digits. */
void frame_add_hex(frame_t *f, const char *key, uint32_t value);
/* Appends "*CS\r\n". Returns the frame length, or 0 if it overflowed. */
size_t frame_end(frame_t *f);

/* Writes the decimal form of value into out (at least 11 bytes); returns length. */
size_t fmt_u32(char *out, uint32_t value);

#endif
