#include <zephyr/ztest.h>

#include "touch_filter.h"

#define BASE 1000

static const struct touch_filter_cfg cfg = {
    .press_pct = 15,   /* press above 1150 */
    .release_pct = 8,  /* release below 1080 */
    .debounce = 3,
};

static struct touch_filter f;

static void before(void *fixture)
{
    ARG_UNUSED(fixture);
    touch_filter_init(&f, BASE);
}

ZTEST_SUITE(touch_filter, NULL, NULL, before, NULL, NULL);

static bool feed(uint32_t raw, int times)
{
    bool pressed = false;

    for (int i = 0; i < times; i++) {
        pressed = touch_filter_update(&f, &cfg, raw);
    }
    return pressed;
}

ZTEST(touch_filter, test_starts_released)
{
    zassert_false(f.pressed);
    zassert_equal(touch_filter_baseline(&f), BASE);
}

ZTEST(touch_filter, test_press_needs_debounce)
{
    zassert_false(feed(1300, 2), "2 readings must not be enough");
    zassert_true(feed(1300, 1), "3rd consecutive reading presses");
}

ZTEST(touch_filter, test_noise_resets_streak)
{
    feed(1300, 2);
    feed(1000, 1);
    zassert_false(feed(1300, 2), "streak must restart after a low reading");
    zassert_true(feed(1300, 1));
}

ZTEST(touch_filter, test_threshold_is_exclusive)
{
    /* Only a few readings: sub-threshold readings slowly raise the baseline. */
    zassert_false(feed(1150, 3), "exactly +15% is not a press");
    zassert_equal(touch_filter_baseline(&f), BASE);
    zassert_true(feed(1151, 3));
}

ZTEST(touch_filter, test_hysteresis)
{
    feed(1300, 3);
    zassert_true(feed(1100, 10), "between release and press thresholds stays pressed");
    zassert_true(feed(1070, 2), "release also needs debounce");
    zassert_false(feed(1070, 1));
}

ZTEST(touch_filter, test_baseline_frozen_while_pressed)
{
    feed(1300, 3);
    feed(1300, 1000);
    zassert_equal(touch_filter_baseline(&f), BASE, "a held finger must not be absorbed");
}

ZTEST(touch_filter, test_baseline_follows_drift)
{
    /* Slow upward drift below the press threshold is tracked. */
    feed(1100, 5000);
    zassert_within(touch_filter_baseline(&f), 1100, 2);
    zassert_false(f.pressed);

    /* A touch is then judged against the new baseline: 1100 * 1.15 = 1265. */
    zassert_false(feed(1250, 3));
    zassert_true(feed(1300, 3));
}

ZTEST(touch_filter, test_baseline_drops_fast)
{
    feed(900, 100);
    zassert_within(touch_filter_baseline(&f), 900, 2);
}

ZTEST(touch_filter, test_debounce_one)
{
    static const struct touch_filter_cfg fast = { .press_pct = 15, .release_pct = 8, .debounce = 1 };

    zassert_true(touch_filter_update(&f, &fast, 1300));
    zassert_false(touch_filter_update(&f, &fast, 1000));
}
