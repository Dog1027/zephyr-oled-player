/*
 * Hold-to-play frame player state machine (hardware independent).
 *
 * Key A held: play forward; key B held: play backward; neither or both: hold.
 *
 * Global rule, in every mode: playback can never reverse past frame 0 at power-on.
 *
 * Without loop, playback stops at the first and last frame.
 * With loop, playback follows a timeline that starts at power-on: playing forward past
 * the last frame continues at frame 0 of the next round, and playing backward rewinds
 * through earlier rounds, down to that power-on frame 0.
 *
 * Easter eggs (loop only): up to PLAYER_EGGS clips that replace the animation, played in
 * order (egg 1, then 2, then 3; a missing egg is skipped).
 *  - Each egg has a start frame and a direction. The next egg in line starts when playback
 *    crosses its start frame in that direction (one frame from it), provided the chain is
 *    armed: playing forward across a round boundary (last frame -> frame 0) arms it, so
 *    nothing happens in the first round.
 *  - A forward egg replaces the frames after its start frame, played forward. A reverse egg
 *    replaces the frames before it and plays backwards from its last frame. Clips are
 *    always stored in forward order, aligned with the frames they replace.
 *  - The eggs follow the timeline: releasing the keys freezes them, the other key steps
 *    them back, and back at the start frame they hide (and can start again).
 *  - Played through, the next egg is in line. After the last one the chain starts over
 *    at the first egg, but only once armed again by another forward round.
 */
#ifndef PLAYER_H_
#define PLAYER_H_

#include <stdbool.h>
#include <stdint.h>

#define PLAYER_EGGS 3

struct player_egg {
    uint16_t count; /* clip length, 0 = none */
    uint16_t start; /* animation frame it starts from */
    int8_t dir;     /* +1: starts playing forward from start; -1: reversing from it */
};

struct player {
    uint16_t frame_count;
    uint16_t frame_idx; /* frame to show: pos, or pos % frame_count with loop */
    uint32_t pos;       /* frames played along the timeline since the start */
    bool loop;
    int8_t dir; /* +1 forward, -1 backward, 0 paused */

    struct player_egg eggs[PLAYER_EGGS];
    uint8_t egg_next;    /* index of the egg in line */
    bool egg_armed;      /* a forward round boundary was crossed since the chain started */
    bool egg_running;    /* the egg in line is replacing the animation */
    uint32_t egg_anchor; /* pos it started from */
    uint8_t egg;         /* egg to show instead of frame_idx: 1..PLAYER_EGGS, 0 = none */
    uint16_t egg_idx;    /* frame of that egg, in its file (forward) order */
};

void player_init(struct player *p, uint16_t frame_count, bool loop);

/*
 * Set easter egg `egg` (1..PLAYER_EGGS): `count` frames, started by crossing frame `start`
 * in direction `dir`. Call before the first player_step. Without loop the eggs never
 * start: no round boundary can be crossed.
 */
void player_set_egg(struct player *p, uint8_t egg, uint16_t count, uint16_t start, int8_t dir);

/* Direction for the current key state: +1 (A only), -1 (B only) or 0. */
int8_t player_dir_from_keys(bool key_a, bool key_b);

/* Apply dir for one frame period. Returns true if what to show changed. */
bool player_step(struct player *p, int8_t dir);

#endif /* PLAYER_H_ */
