/*
 * Hold-to-play frame player state machine (hardware independent).
 *
 * Key A held: play forward; key B held: play backward; neither or both: hold.
 *
 * Without loop, playback stops at the first and last frame.
 * With loop, playback follows a timeline that starts at power-on: playing forward past
 * the last frame continues at frame 0 of the next round, and playing backward rewinds
 * through earlier rounds but stops at the very start (round 1, frame 0).
 */
#ifndef PLAYER_H_
#define PLAYER_H_

#include <stdbool.h>
#include <stdint.h>

struct player {
    uint16_t frame_count;
    uint16_t frame_idx; /* frame to show: pos, or pos % frame_count with loop */
    uint32_t pos;       /* frames played along the timeline since the start */
    bool loop;
    int8_t dir; /* +1 forward, -1 backward, 0 paused */
};

void player_init(struct player *p, uint16_t frame_count, bool loop);

/* Direction for the current key state: +1 (A only), -1 (B only) or 0. */
int8_t player_dir_from_keys(bool key_a, bool key_b);

/* Apply dir for one frame period. Returns true if frame_idx changed. */
bool player_step(struct player *p, int8_t dir);

#endif /* PLAYER_H_ */
