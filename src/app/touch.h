/* SPDX-License-Identifier: Apache-2.0 */
#ifndef TOUCH_H
#define TOUCH_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Capacitive-touch style detector for one channel.
 *
 * Like a charge-transfer acquisition count, the raw reading drops when a
 * finger is present. delta = baseline - raw.
 *  - Baseline: slow IIR (1/32 per sample, Q4 fixed point) that follows the
 *    raw value while the key is idle, follows upward drift at once, and is
 *    frozen while the key is touched or a press is being debounced.
 *  - Detection with hysteresis: press when delta >= on, release when
 *    delta < off.
 *  - Debounce: the new state must hold for `debounce` consecutive samples.
 */
typedef struct {
    uint16_t threshold_on;
    uint16_t threshold_off;
    uint8_t debounce;
} touch_cfg_t;

typedef enum {
    TOUCH_EVT_NONE,
    TOUCH_EVT_PRESS,
    TOUCH_EVT_RELEASE,
} touch_evt_t;

typedef struct {
    touch_cfg_t cfg;
    int32_t baseline_q4;
    int32_t delta;
    uint8_t count;
    bool touched;
    bool started;
} touch_t;

void touch_init(touch_t *t, const touch_cfg_t *cfg);
touch_evt_t touch_update(touch_t *t, uint16_t raw);
uint16_t touch_baseline(const touch_t *t);

#endif
