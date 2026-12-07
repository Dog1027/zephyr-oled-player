/*
 * RC (charge-time) touch keys on plain GPIOs.
 *
 * Pins come from the zephyr,user node: touch-{fwd,rev}-{send,sense}-gpios.
 */
#ifndef TOUCH_RC_H_
#define TOUCH_RC_H_

#include <stdbool.h>

enum touch_key {
    TOUCH_KEY_A, /* forward */
    TOUCH_KEY_B, /* backward */
    TOUCH_KEY_COUNT,
};

/* Configure the pins, calibrate the baselines and start background scanning. */
int touch_rc_init(void);

/* Debounced state: true while the key is held. Safe to call from any thread. */
bool touch_rc_is_pressed(enum touch_key key);

#endif /* TOUCH_RC_H_ */
