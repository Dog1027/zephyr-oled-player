#include "player.h"

void player_init(struct player *p, uint16_t frame_count, bool loop)
{
    p->frame_count = frame_count;
    p->frame_idx = 0;
    p->pos = 0;
    p->loop = loop;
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
    uint32_t end = p->loop ? UINT32_MAX : p->frame_count - 1u; /* last allowed pos */
    uint16_t prev = p->frame_idx;

    p->dir = dir;

    if (dir > 0 && p->pos < end) {
        p->pos++;
    } else if (dir < 0 && p->pos > 0) {
        p->pos--;
    } else {
        return false;
    }

    p->frame_idx = p->pos % p->frame_count;

    return p->frame_idx != prev;
}
