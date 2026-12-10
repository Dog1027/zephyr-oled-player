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
 * Easter eggs (loop only): up to PLAYER_EGGS clips played in order (egg 1, then 2, then 3;
 * a missing egg is skipped). All of them work the same way, set by struct player_egg:
 *  - The egg in line starts when playback moves one frame from its start frame in its
 *    direction, provided the chain is armed: playing forward across a round boundary
 *    (last frame -> frame 0) arms it, so nothing starts in the first round.
 *  - While it plays the animation timeline stays at the start frame. Keys in the egg's
 *    direction advance the egg; the other key steps it back, and back at the start it
 *    hides (and can start again). A reversing egg shows its clip backwards: clips are
 *    always stored in forward order.
 *  - Played through, the timeline jumps to the egg's resume frame, the nearest one in the
 *    egg's direction (never before the power-on frame 0), and the next egg is in line.
 *    After the last one the chain starts over, once armed again by another forward round.
 */
#ifndef PLAYER_H_
#define PLAYER_H_

#include <stdbool.h>
#include <stdint.h>

#define PLAYER_EGGS 3

/* No resume frame: continue count + 1 frames past the start frame, as if the clip had
 * replaced the frames it covered. */
#define PLAYER_RESUME_AFTER (-1)

struct player_egg {
    uint16_t count; /* clip length, 0 = none */
    uint16_t start; /* animation frame it starts from */
    int8_t dir;     /* +1: started playing forward from start; -1: reversing from it */
    int32_t resume; /* animation frame to continue at, or PLAYER_RESUME_AFTER */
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
    uint16_t egg_played; /* frames of the egg in line played, 0 = not running */
    uint8_t egg;         /* egg to show instead of frame_idx: 1..PLAYER_EGGS, 0 = none */
    uint16_t egg_idx;    /* frame of that egg, in its file (forward) order */
};

void player_init(struct player *p, uint16_t frame_count, bool loop);

/* Set easter egg `egg` (1..PLAYER_EGGS). Call before the first player_step. Without loop
 * the eggs never start: no round boundary can be crossed. */
void player_set_egg(struct player *p, uint8_t egg, const struct player_egg *e);

/* Direction for the current key state: +1 (A only), -1 (B only) or 0. */
int8_t player_dir_from_keys(bool key_a, bool key_b);

/* Apply dir for one frame period. Returns true if what to show changed. */
bool player_step(struct player *p, int8_t dir);

#endif /* PLAYER_H_ */
