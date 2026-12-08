#include "player.h"

void player_init(struct player *p, uint16_t frame_count, bool loop, uint16_t egg_count)
{
    p->frame_count = frame_count;
    p->frame_idx = 0;
    p->pos = 0;
    p->loop = loop;
    p->dir = 0;

    p->egg_count = loop ? egg_count : 0;
    p->egg_idx = PLAYER_NO_EGG;
    p->egg_armed = false;
    p->egg_active = false;
    p->egg_anchor = 0;
}

int8_t player_dir_from_keys(bool key_a, bool key_b)
{
    if (key_a == key_b) {
        return 0;
    }

    return key_a ? 1 : -1;
}

/* Update the easter egg after pos moved by one frame from prev_pos. */
static void egg_update(struct player *p, uint32_t prev_pos)
{
    if (p->egg_count == 0) {
        return;
    }

    if (p->pos > prev_pos && p->pos % p->frame_count == 0) {
        /* Played forward across a round boundary. */
        p->egg_armed = true;
    } else if (p->pos < prev_pos && prev_pos % p->frame_count == 0 && p->egg_armed) {
        /* Reversed across a round boundary while armed: start the egg there. */
        p->egg_armed = false;
        p->egg_active = true;
        p->egg_anchor = prev_pos;
    }

    p->egg_idx = PLAYER_NO_EGG;
    if (!p->egg_active) {
        return;
    }

    if (p->pos + p->egg_count < p->egg_anchor) {
        /* Reversed through every egg frame: it is over until armed again. */
        p->egg_active = false;
    } else if (p->pos < p->egg_anchor) {
        p->egg_idx = (int32_t)(p->egg_anchor - 1 - p->pos);
    }
}

bool player_step(struct player *p, int8_t dir)
{
    uint32_t end = p->loop ? UINT32_MAX : p->frame_count - 1u; /* last allowed pos */
    uint32_t prev_pos = p->pos;
    uint16_t prev_frame = p->frame_idx;
    int32_t prev_egg = p->egg_idx;

    p->dir = dir;

    if (dir > 0 && p->pos < end) {
        p->pos++;
    } else if (dir < 0 && p->pos > 0) {
        p->pos--;
    } else {
        return false;
    }

    p->frame_idx = p->pos % p->frame_count;
    egg_update(p, prev_pos);

    return p->frame_idx != prev_frame || p->egg_idx != prev_egg;
}
