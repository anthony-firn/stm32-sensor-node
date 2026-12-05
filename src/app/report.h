/* SPDX-License-Identifier: Apache-2.0 */
#ifndef REPORT_H
#define REPORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "frame.h"
#include "sht4x.h"

/* Builders for every frame the firmware sends. Each one has a compile-time
 * check that its worst case (every field at its widest) fits FRAME_MAX_LEN. */

typedef struct {
    uint32_t rate_ms;
    uint32_t uptime_ms;
    uint32_t tel;
    uint32_t crc_err;
    uint32_t i2c_err;
    uint32_t adc_err;
    uint32_t rx_dropped;
    bool touched;
} status_t;

typedef struct {
    uint32_t ms;
    uint32_t seq;
    sht4x_sample_t sample;
    bool touched;
    uint16_t raw;
    uint16_t base;
} telemetry_t;

void report_status(frame_t *f, const status_t *s);
void report_telemetry(frame_t *f, const telemetry_t *t);
void report_touch(frame_t *f, uint32_t ms, const char *what, uint16_t raw, uint16_t base);
void report_ok(frame_t *f, const char *cmd, const char *key, uint32_t value);
void report_error(frame_t *f, uint32_t ms, const char *src, const char *code);
void report_fault(frame_t *f, uint32_t pc, uint32_t lr, uint32_t cfsr);

/* Closes the frame. If it did not fit, replaces it with
 * $ERR,src=frame,code=overflow so the host never gets silence. */
size_t report_finish(frame_t *f);

#endif
