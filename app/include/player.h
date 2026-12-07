/*
 * Hold-to-play frame player state machine (hardware independent).
 *
 * Key A held: play forward; key B held: play backward; neither or both: hold.
 * Playback stops at the first / last frame; it never wraps.
 */
#ifndef PLAYER_H_
#define PLAYER_H_

#include <stdbool.h>
#include <stdint.h>

struct player {
    uint16_t frame_count;
    uint16_t frame_idx;
    int8_t dir; /* +1 forward, -1 backward, 0 paused */
};

void player_init(struct player *p, uint16_t frame_count);

/* Direction for the current key state: +1 (A only), -1 (B only) or 0. */
int8_t player_dir_from_keys(bool key_a, bool key_b);

/* Apply dir for one frame period. Returns true if frame_idx changed. */
bool player_step(struct player *p, int8_t dir);

#endif /* PLAYER_H_ */
