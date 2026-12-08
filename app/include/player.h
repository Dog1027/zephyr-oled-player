/*
 * Hold-to-play frame player state machine (hardware independent).
 *
 * Key A held: play forward; key B held: play backward; neither or both: hold.
 *
 * Without loop, playback stops at the first and last frame.
 * With loop, playback follows a timeline that starts at power-on: playing forward past
 * the last frame continues at frame 0 of the next round, and playing backward rewinds
 * through earlier rounds but stops at the very start (round 1, frame 0).
 *
 * Easter egg (loop only, egg_count > 0): a second clip OR'd over the animation.
 *  - Playing forward across a round boundary (last frame -> frame 0) arms it.
 *  - Reversing across a round boundary while armed starts it, anchored at that boundary.
 *    The egg follows the timeline: each frame reversed past the boundary advances the egg
 *    by one frame (and playing forward again steps it back; it hides past the boundary).
 *  - Once reversed through all its frames it ends and stays off until it is armed again.
 */
#ifndef PLAYER_H_
#define PLAYER_H_

#include <stdbool.h>
#include <stdint.h>

#define PLAYER_NO_EGG (-1)

struct player {
    uint16_t frame_count;
    uint16_t frame_idx; /* frame to show: pos, or pos % frame_count with loop */
    uint32_t pos;       /* frames played along the timeline since the start */
    bool loop;
    int8_t dir; /* +1 forward, -1 backward, 0 paused */

    uint16_t egg_count;  /* easter egg clip length, 0 = none */
    int32_t egg_idx;     /* egg frame to overlay, or PLAYER_NO_EGG */
    bool egg_armed;
    bool egg_active;
    uint32_t egg_anchor; /* round boundary (pos) the running egg started at */
};

/* egg_count is ignored (no easter egg) without loop. */
void player_init(struct player *p, uint16_t frame_count, bool loop, uint16_t egg_count);

/* Direction for the current key state: +1 (A only), -1 (B only) or 0. */
int8_t player_dir_from_keys(bool key_a, bool key_b);

/* Apply dir for one frame period. Returns true if frame_idx or egg_idx changed. */
bool player_step(struct player *p, int8_t dir);

#endif /* PLAYER_H_ */
