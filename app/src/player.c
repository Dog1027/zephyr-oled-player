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

void player_set_egg(struct player *p, uint8_t egg, const struct player_egg *e)
{
    p->eggs[egg - 1] = *e;
    p->egg_next = egg_from(p, 0);
}

int8_t player_dir_from_keys(bool key_a, bool key_b)
{
    if (key_a == key_b) {
        return 0;
    }

    return key_a ? 1 : -1;
}

/* Timeline position to continue at once egg e, started at pos, has been played through. */
static uint32_t resume_pos(const struct player *p, const struct player_egg *e)
{
    int64_t at;

    if (e->resume == PLAYER_RESUME_AFTER) {
        at = (int64_t)p->pos + e->dir * ((int64_t)e->count + 1);
    } else {
        /* The nearest resume frame past pos, in the egg's direction. */
        at = (int64_t)p->pos - p->pos % p->frame_count + e->resume;
        if (e->dir > 0 && at <= p->pos) {
            at += p->frame_count;
        } else if (e->dir < 0 && at >= p->pos) {
            at -= p->frame_count;
        }
    }

    return at < 0 ? 0 : at; /* never before the power-on frame 0 */
}

/* Step the running egg; returns false if dir does nothing. */
static bool egg_step(struct player *p, int8_t dir)
{
    const struct player_egg *e = &p->eggs[p->egg_next];

    if (dir == 0) {
        return false;
    }

    p->egg_played += dir == e->dir ? 1 : -1;
    if (p->egg_played > e->count) {
        /* Played through: continue at the resume frame, with the next egg in line. */
        p->egg_played = 0;
        p->pos = resume_pos(p, e);
        p->egg_next = egg_from(p, p->egg_next + 1);
        if (p->egg_next == PLAYER_EGGS) {
            p->egg_next = egg_from(p, 0); /* start over, after another forward round */
            p->egg_armed = false;
        }
    }

    return true;
}

/* Move along the timeline, or start the egg in line; returns false if dir does nothing. */
static bool timeline_step(struct player *p, int8_t dir)
{
    uint32_t end = p->loop ? UINT32_MAX : p->frame_count - 1u; /* last allowed pos */

    if (!(dir > 0 && p->pos < end) && !(dir < 0 && p->pos > 0)) {
        return false; /* paused, at the end, or at the power-on frame 0 */
    }

    if (p->egg_next < PLAYER_EGGS) {
        const struct player_egg *e = &p->eggs[p->egg_next];

        if (p->egg_armed && dir == e->dir && p->frame_idx == e->start) {
            p->egg_played = 1; /* the timeline stays at the start frame */
            return true;
        }
    }

    p->pos += dir;
    if (dir > 0 && p->pos % p->frame_count == 0) {
        p->egg_armed = true; /* played forward across a round boundary */
    }

    return true;
}

bool player_step(struct player *p, int8_t dir)
{
    uint16_t prev_frame = p->frame_idx;
    uint8_t prev_egg = p->egg;
    uint16_t prev_egg_idx = p->egg_idx;
    bool moved = p->egg_played ? egg_step(p, dir) : timeline_step(p, dir);

    p->dir = dir;
    if (!moved) {
        return false;
    }

    p->frame_idx = p->pos % p->frame_count;
    if (p->egg_played) {
        const struct player_egg *e = &p->eggs[p->egg_next];

        p->egg = p->egg_next + 1;
        p->egg_idx = e->dir > 0 ? p->egg_played - 1 : e->count - p->egg_played;
    } else {
        p->egg = 0;
        p->egg_idx = 0;
    }

    return p->frame_idx != prev_frame || p->egg != prev_egg || p->egg_idx != prev_egg_idx;
}
