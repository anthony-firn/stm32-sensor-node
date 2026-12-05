/* SPDX-License-Identifier: Apache-2.0 */
#include "check.h"
#include "touch.h"

static const touch_cfg_t cfg = { .threshold_on = 100, .threshold_off = 60, .debounce = 3 };

/* Feeds n samples of value; returns the number of press/release events seen. */
static void run(touch_t *t, uint16_t value, int n, int *press, int *release)
{
    for (int i = 0; i < n; i++) {
        const touch_evt_t e = touch_update(t, value);
        *press += (e == TOUCH_EVT_PRESS);
        *release += (e == TOUCH_EVT_RELEASE);
    }
}

static void test_press_release(void)
{
    touch_t t;
    int press = 0, release = 0;

    touch_init(&t, &cfg);
    run(&t, 2000, 50, &press, &release);
    CHECK(touch_baseline(&t) == 2000 && !t.touched && press == 0);

    /* Debounce: two samples are not enough, the third is. */
    run(&t, 1800, 2, &press, &release);
    CHECK(!t.touched && press == 0);
    run(&t, 1800, 1, &press, &release);
    CHECK(t.touched && press == 1 && t.delta == 200);

    /* Baseline is frozen while touched. */
    run(&t, 1800, 500, &press, &release);
    CHECK(touch_baseline(&t) == 2000 && t.touched && press == 1);

    /* Hysteresis: delta 70 (between off=60 and on=100) keeps it pressed. */
    run(&t, 1930, 20, &press, &release);
    CHECK(t.touched && release == 0);
    run(&t, 2000, 3, &press, &release);
    CHECK(!t.touched && release == 1 && press == 1);
}

static void test_glitches_rejected(void)
{
    touch_t t;
    int press = 0, release = 0;

    touch_init(&t, &cfg);
    run(&t, 2000, 10, &press, &release);
    /* Alternating spikes never hold for 3 samples. */
    for (int i = 0; i < 100; i++) {
        run(&t, (i % 3 == 2) ? 2000 : 1700, 1, &press, &release);
    }
    CHECK(press == 0 && !t.touched);
}

static void test_drift_tracking(void)
{
    touch_t t;
    int press = 0, release = 0;

    touch_init(&t, &cfg);
    run(&t, 2000, 10, &press, &release);
    /* Slow downward drift (temperature, humidity) of 300 counts: tracked, no press. */
    for (uint16_t v = 2000; v >= 1700; v--) {
        run(&t, v, 2, &press, &release);
    }
    CHECK(press == 0 && !t.touched);
    CHECK(touch_baseline(&t) <= 1700 + 70);
    /* Upward drift is followed at once. */
    run(&t, 2100, 1, &press, &release);
    CHECK(touch_baseline(&t) == 2100);
    /* A real touch still works after drift. */
    run(&t, 1950, 3, &press, &release);
    CHECK(t.touched && press == 1);
}

void test_touch(void)
{
    test_press_release();
    test_glitches_rejected();
    test_drift_tracking();
}
