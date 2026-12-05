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
 *  - Baseline: IIR in Q4 fixed point, 1/64 per sample while the key is
 *    idle, so it follows the mean, not noise peaks. If the reading stays
 *    above the baseline for 8 samples in a row (finger present at boot, an
 *    object lifted) it catches up faster, 1/8 per sample. It is frozen while
 *    the key is touched or a press is being debounced.
 *  - Detection with hysteresis: press when delta >= on, release when
 *    delta < off.
 *  - Debounce: the new state must hold for `debounce` consecutive samples.
 *  - Stuck press: after `max_on` samples pressed (water film, object resting
 *    on the pad) the key re-calibrates to the current reading.
 */
typedef struct {
    uint16_t threshold_on;
    uint16_t threshold_off;
    uint8_t debounce;
    uint16_t max_on; /* samples; 0 = no limit */
} touch_cfg_t;

typedef enum {
    TOUCH_EVT_NONE,
    TOUCH_EVT_PRESS,
    TOUCH_EVT_RELEASE,
    TOUCH_EVT_TIMEOUT, /* stuck press: released and re-calibrated */
} touch_evt_t;

typedef struct {
    touch_cfg_t cfg;
    int32_t baseline_q4;
    int32_t delta;
    uint16_t on_samples;
    uint8_t above; /* consecutive idle samples above the baseline */
    uint8_t count;
    bool touched;
    bool started;
} touch_t;

void touch_init(touch_t *t, const touch_cfg_t *cfg);
touch_evt_t touch_update(touch_t *t, uint16_t raw);
uint16_t touch_baseline(const touch_t *t);

#endif
