/* SPDX-License-Identifier: Apache-2.0 */
#include "touch.h"

#define TRACK_DIV 64 /* baseline step = error / 64 per sample */
#define RISE_DIV 8    /* ... error / 8 once the reading has stayed above it */
#define RISE_AFTER 8u /* ... for this many samples in a row */

void touch_init(touch_t *t, const touch_cfg_t *cfg)
{
    t->cfg = *cfg;
    t->baseline_q4 = 0;
    t->delta = 0;
    t->on_samples = 0u;
    t->above = 0u;
    t->count = 0u;
    t->touched = false;
    t->started = false;
}

uint16_t touch_baseline(const touch_t *t)
{
    return (uint16_t)((t->baseline_q4 + 8) / 16);
}

touch_evt_t touch_update(touch_t *t, uint16_t raw)
{
    const int32_t raw_q4 = (int32_t)raw * 16;

    if (!t->started) {
        t->baseline_q4 = raw_q4;
        t->started = true;
    }
    t->delta = (t->baseline_q4 - raw_q4) / 16;

    const bool want = t->touched ? (t->delta >= (int32_t)t->cfg.threshold_off)
                                 : (t->delta >= (int32_t)t->cfg.threshold_on);

    if (!t->touched && t->delta < (int32_t)t->cfg.threshold_on) {
        const int32_t err = raw_q4 - t->baseline_q4;
        if (err <= 0) {
            t->above = 0u;
        } else if (t->above < RISE_AFTER) {
            t->above++;
        } else {
            /* sustained rise: catch up faster */
        }
        t->baseline_q4 += err / ((t->above >= RISE_AFTER) ? RISE_DIV : TRACK_DIV);
    }

    if (t->touched && t->cfg.max_on != 0u) {
        t->on_samples++;
        if (t->on_samples >= t->cfg.max_on) {
            t->touched = false;
            t->baseline_q4 = raw_q4;
            t->count = 0u;
            return TOUCH_EVT_TIMEOUT;
        }
    }
    if (want == t->touched) {
        t->count = 0u;
        return TOUCH_EVT_NONE;
    }
    t->count++;
    if (t->count < t->cfg.debounce) {
        return TOUCH_EVT_NONE;
    }
    t->count = 0u;
    t->touched = want;
    t->on_samples = 0u;
    return want ? TOUCH_EVT_PRESS : TOUCH_EVT_RELEASE;
}
