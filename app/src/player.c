#include "player.h"

void player_init(struct player *p, uint16_t frame_count, bool loop)
{
    *p = (struct player){
        .frame_count = frame_count,
        .loop = loop,
        .egg_state = PLAYER_EGG_IDLE,
    };
}

void player_set_eggs(struct player *p, uint16_t egg1_count, uint16_t egg2_count,
                     uint16_t egg2_frame)
{
    if (!p->loop) {
        return;
    }

    p->egg_count[0] = egg1_count;
    p->egg_count[1] = egg2_count;
    p->egg2_frame = egg2_frame;
}

int8_t player_dir_from_keys(bool key_a, bool key_b)
{
    if (key_a == key_b) {
        return 0;
    }

    return key_a ? 1 : -1;
}

/* Update the easter eggs after pos moved by one frame from prev_pos. */
static void egg_update(struct player *p, uint32_t prev_pos)
{
    bool forward = p->pos > prev_pos;
    uint16_t prev_frame = prev_pos % p->frame_count;

    if (p->egg_count[0] == 0 && p->egg_count[1] == 0) {
        return;
    }

    switch (p->egg_state) {
    case PLAYER_EGG_IDLE:
        if (!forward && prev_frame == 0) {
            p->egg_state = p->egg_count[0] ? PLAYER_EGG_1 : PLAYER_EGG_WAIT_2;
            p->egg_anchor = prev_pos;
        }
        break;
    case PLAYER_EGG_1:
        if (p->pos >= p->egg_anchor) {
            p->egg_state = PLAYER_EGG_IDLE; /* back at the boundary: hidden */
        } else if (p->egg_anchor - p->pos > p->egg_count[0]) {
            p->egg_state = p->egg_count[1] ? PLAYER_EGG_WAIT_2 : PLAYER_EGG_IDLE;
        }
        break;
    case PLAYER_EGG_WAIT_2:
        if (forward && prev_frame == p->egg2_frame) {
            p->egg_state = PLAYER_EGG_2;
            p->egg_anchor = prev_pos;
        }
        break;
    case PLAYER_EGG_2:
        if (p->pos <= p->egg_anchor) {
            p->egg_state = PLAYER_EGG_WAIT_2; /* back at egg2_frame: hidden */
        } else if (p->pos - p->egg_anchor > p->egg_count[1]) {
            p->egg_state = PLAYER_EGG_IDLE;
        }
        break;
    }

    if (p->egg_state == PLAYER_EGG_1) {
        p->egg = 1;
        p->egg_idx = p->egg_anchor - p->pos - 1;
    } else if (p->egg_state == PLAYER_EGG_2) {
        p->egg = 2;
        p->egg_idx = p->pos - p->egg_anchor - 1;
    } else {
        p->egg = 0;
        p->egg_idx = 0;
    }
}

bool player_step(struct player *p, int8_t dir)
{
    uint32_t end = p->loop ? UINT32_MAX : p->frame_count - 1u; /* last allowed pos */
    uint32_t prev_pos = p->pos;
    uint16_t prev_frame = p->frame_idx;
    uint8_t prev_egg = p->egg;
    uint16_t prev_egg_idx = p->egg_idx;

    p->dir = dir;

    if (dir > 0 && p->pos < end) {
        p->pos++;
    } else if (dir < 0 && p->pos > 0) { /* never before the power-on frame 0 */
        p->pos--;
    } else {
        return false;
    }

    p->frame_idx = p->pos % p->frame_count;
    egg_update(p, prev_pos);

    return p->frame_idx != prev_frame || p->egg != prev_egg || p->egg_idx != prev_egg_idx;
}
