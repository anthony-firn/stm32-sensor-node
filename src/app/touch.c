/* SPDX-License-Identifier: Apache-2.0 */
#include "touch.h"

#define BASELINE_DIV 32 /* IIR step = error / 32 per sample */

void touch_init(touch_t *t, const touch_cfg_t *cfg)
{
    t->cfg = *cfg;
    t->baseline_q4 = 0;
    t->delta = 0;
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

    if (raw_q4 > t->baseline_q4) {
        t->baseline_q4 = raw_q4; /* upward drift: no touch can raise the count */
    } else if (!t->touched && t->delta < (int32_t)t->cfg.threshold_on) {
        t->baseline_q4 += (raw_q4 - t->baseline_q4) / BASELINE_DIV;
    } else {
        /* touched, or a press is being debounced: hold the baseline */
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
    return want ? TOUCH_EVT_PRESS : TOUCH_EVT_RELEASE;
}
