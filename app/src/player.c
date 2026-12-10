#include "player.h"

void player_init(struct player *p, uint16_t frame_count, bool loop)
{
    *p = (struct player){
        .frame_count = frame_count,
        .loop = loop,
    };
}

/* Index of the first egg with frames from index `from` on, or PLAYER_EGGS if none. */
static uint8_t egg_from(const struct player *p, uint8_t from)
{
    while (from < PLAYER_EGGS && p->eggs[from].count == 0) {
        from++;
    }

    return from;
}

void player_set_egg(struct player *p, uint8_t egg, uint16_t count, uint16_t start, int8_t dir)
{
    p->eggs[egg - 1] = (struct player_egg){.count = count, .start = start, .dir = dir};
    p->egg_next = egg_from(p, 0);
}

int8_t player_dir_from_keys(bool key_a, bool key_b)
{
    if (key_a == key_b) {
        return 0;
    }

    return key_a ? 1 : -1;
}

/* Update the easter eggs after pos moved by one frame (in direction dir) from prev_pos. */
static void egg_update(struct player *p, uint32_t prev_pos, int8_t dir)
{
    if (p->egg_next == PLAYER_EGGS) {
        return; /* no eggs */
    }

    const struct player_egg *e = &p->eggs[p->egg_next];

    if (dir > 0 && p->pos % p->frame_count == 0) {
        p->egg_armed = true;
    }

    if (!p->egg_running && p->egg_armed && dir == e->dir &&
        prev_pos % p->frame_count == e->start) {
        p->egg_running = true;
        p->egg_anchor = prev_pos;
    }

    /* Frames played from the start frame, in the egg's direction. */
    int64_t played = e->dir * ((int64_t)p->pos - p->egg_anchor);

    if (p->egg_running && played <= 0) {
        p->egg_running = false; /* back at the start frame: hidden */
    } else if (p->egg_running && played > e->count) {
        p->egg_running = false; /* played through: next egg in line */
        p->egg_next = egg_from(p, p->egg_next + 1);
        if (p->egg_next == PLAYER_EGGS) {
            p->egg_next = egg_from(p, 0); /* start over, after another forward round */
            p->egg_armed = false;
        }
    }

    if (p->egg_running) {
        p->egg = p->egg_next + 1;
        p->egg_idx = e->dir > 0 ? played - 1 : e->count - played;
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
    egg_update(p, prev_pos, dir);

    return p->frame_idx != prev_frame || p->egg != prev_egg || p->egg_idx != prev_egg_idx;
}
