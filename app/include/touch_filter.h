/*
 * Touch reading filter (hardware independent): tracks a per-key baseline and
 * turns raw charge-time readings into a debounced pressed / released state.
 *
 * Pressed:  raw > baseline * (100 + press_pct) / 100   for `debounce` readings in a row
 * Released: raw < baseline * (100 + release_pct) / 100 for `debounce` readings in a row
 * The baseline follows slow drift only while the key is released.
 */
#ifndef TOUCH_FILTER_H_
#define TOUCH_FILTER_H_

#include <stdbool.h>
#include <stdint.h>

struct touch_filter_cfg {
    uint8_t press_pct;   /* press threshold, % above baseline */
    uint8_t release_pct; /* release threshold, % above baseline (< press_pct) */
    uint8_t debounce;    /* consecutive readings needed to change state (>= 1) */
};

struct touch_filter {
    uint32_t baseline_q8; /* baseline << 8, for sub-count IIR precision */
    uint8_t streak;
    bool pressed;
};

/* Start released, with the given baseline. */
void touch_filter_init(struct touch_filter *f, uint32_t baseline);

/* Feed one raw reading; returns the debounced pressed state. */
bool touch_filter_update(struct touch_filter *f, const struct touch_filter_cfg *cfg, uint32_t raw);

uint32_t touch_filter_baseline(const struct touch_filter *f);

#endif /* TOUCH_FILTER_H_ */
