/* Placeholder until the RC touch driver is implemented: no key is ever pressed. */
#include "touch_rc.h"

int touch_rc_init(void)
{
    return 0;
}

bool touch_rc_is_pressed(enum touch_key key)
{
    (void)key;
    return false;
}
