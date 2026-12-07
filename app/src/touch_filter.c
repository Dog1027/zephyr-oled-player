#include "touch_filter.h"

/*
 * Baseline IIR: new = old + (raw - old) / 2^shift. Rising readings are followed
 * slowly (a slowly approaching finger is not absorbed; ~5 s at 100 readings/s),
 * falling readings quickly (recover after drift or a recalibration).
 */
#define BASELINE_SHIFT_UP   9
#define BASELINE_SHIFT_DOWN 4

void touch_filter_init(struct touch_filter *f, uint32_t baseline)
{
    f->baseline_q8 = baseline << 8;
    f->streak = 0;
    f->pressed = false;
}

uint32_t touch_filter_baseline(const struct touch_filter *f)
{
    return f->baseline_q8 >> 8;
}

static bool above(uint32_t raw, uint32_t baseline, uint8_t pct)
{
    return (uint64_t)raw * 100U > (uint64_t)baseline * (100U + pct);
}

bool touch_filter_update(struct touch_filter *f, const struct touch_filter_cfg *cfg, uint32_t raw)
{
    uint32_t baseline = touch_filter_baseline(f);
    bool over_press = above(raw, baseline, cfg->press_pct);
    bool over_release = above(raw, baseline, cfg->release_pct);
    bool wants_change = f->pressed ? !over_release : over_press;

    if (wants_change) {
        if (++f->streak >= cfg->debounce) {
            f->pressed = !f->pressed;
            f->streak = 0;
        }
    } else {
        f->streak = 0;
    }

    /* Track drift only while released and not heading for a press. */
    if (!f->pressed && !over_press) {
        int64_t diff = ((int64_t)raw << 8) - f->baseline_q8;

        if (diff > 0) {
            f->baseline_q8 += (uint32_t)(diff >> BASELINE_SHIFT_UP);
        } else {
            f->baseline_q8 -= (uint32_t)((-diff) >> BASELINE_SHIFT_DOWN);
        }
    }

    return f->pressed;
}
