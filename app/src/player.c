#include "player.h"

void player_init(struct player *p, uint16_t frame_count)
{
    p->frame_count = frame_count;
    p->frame_idx = 0;
    p->dir = 0;
}

int8_t player_dir_from_keys(bool key_a, bool key_b)
{
    if (key_a == key_b) {
        return 0;
    }

    return key_a ? 1 : -1;
}

bool player_step(struct player *p, int8_t dir)
{
    p->dir = dir;

    if (dir > 0 && p->frame_idx + 1 < p->frame_count) {
        p->frame_idx++;
        return true;
    }

    if (dir < 0 && p->frame_idx > 0) {
        p->frame_idx--;
        return true;
    }

    return false;
}
