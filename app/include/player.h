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
 * Easter eggs: two clips shown instead of the animation, in sequence.
 *  - Idle: reversing one frame from frame 0 of a round starts egg 1 (the first round
 *    can't be reversed past frame 0, so a full round must be played first).
 *  - Egg 1 follows the timeline: each frame reversed advances it by one frame, playing
 *    forward steps it back. Back at the round boundary it hides and the player is idle
 *    again. Reversed through all its frames, it ends and egg 2 is unlocked.
 *  - Egg 2 unlocked: playing forward one frame from frame egg2_frame starts egg 2. It
 *    follows the timeline the other way: forward advances it, reversing steps it back
 *    (back at egg2_frame it hides and stays unlocked). Played through, the player is idle.
 * A missing egg (0 frames) is passed straight through.
 */
#ifndef PLAYER_H_
#define PLAYER_H_

#include <stdbool.h>
#include <stdint.h>

enum player_egg_state {
    PLAYER_EGG_IDLE,
    PLAYER_EGG_1,      /* egg 1 running */
    PLAYER_EGG_WAIT_2, /* egg 1 done, waiting for egg2_frame */
    PLAYER_EGG_2,      /* egg 2 running */
};

struct player {
    uint16_t frame_count;
    uint16_t frame_idx; /* frame to show: pos, or pos % frame_count with loop */
    uint32_t pos;       /* frames played along the timeline since the start */
    bool loop;
    int8_t dir; /* +1 forward, -1 backward, 0 paused */

    uint16_t egg_count[2]; /* clip lengths of egg 1 and 2, 0 = none */
    uint16_t egg2_frame;   /* playing forward from this frame starts egg 2 */
    enum player_egg_state egg_state;
    uint32_t egg_anchor;   /* pos the running egg started from */
    uint8_t egg;           /* egg to show instead of frame_idx: 1 or 2, 0 = none */
    uint16_t egg_idx;      /* frame of that egg */
};

void player_init(struct player *p, uint16_t frame_count, bool loop);

/* Enable the easter eggs. Without loop they never start: frame 0 can't be reversed from. */
void player_set_eggs(struct player *p, uint16_t egg1_count, uint16_t egg2_count,
                     uint16_t egg2_frame);

/* Direction for the current key state: +1 (A only), -1 (B only) or 0. */
int8_t player_dir_from_keys(bool key_a, bool key_b);

/* Apply dir for one frame period. Returns true if what to show changed. */
bool player_step(struct player *p, int8_t dir);

#endif /* PLAYER_H_ */
