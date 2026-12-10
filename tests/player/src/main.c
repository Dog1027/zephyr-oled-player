#include <zephyr/ztest.h>

#include "player.h"

#define N 5

static struct player p;

static void before(void *fixture)
{
    ARG_UNUSED(fixture);
    player_init(&p, N, false);
}

ZTEST_SUITE(player, NULL, NULL, before, NULL, NULL);

ZTEST(player, test_init)
{
    zassert_equal(p.frame_idx, 0);
    zassert_equal(p.dir, 0);
    zassert_equal(p.frame_count, N);
    zassert_equal(p.pos, 0);
}

ZTEST(player, test_dir_from_keys)
{
    zassert_equal(player_dir_from_keys(false, false), 0);
    zassert_equal(player_dir_from_keys(true, false), 1);
    zassert_equal(player_dir_from_keys(false, true), -1);
    zassert_equal(player_dir_from_keys(true, true), 0, "both keys must hold");
}

ZTEST(player, test_forward_stops_at_last_frame)
{
    for (int i = 1; i < N; i++) {
        zassert_true(player_step(&p, 1));
        zassert_equal(p.frame_idx, i);
    }

    zassert_false(player_step(&p, 1), "must not wrap past the last frame");
    zassert_equal(p.frame_idx, N - 1);
}

ZTEST(player, test_backward_stops_at_first_frame)
{
    zassert_false(player_step(&p, -1), "must not wrap below frame 0");
    zassert_equal(p.frame_idx, 0);
    zassert_equal(p.dir, -1);
}

ZTEST(player, test_pause_and_reverse)
{
    player_step(&p, 1);
    player_step(&p, 1);
    zassert_equal(p.frame_idx, 2);

    zassert_false(player_step(&p, 0));
    zassert_equal(p.frame_idx, 2, "released keys hold the current frame");

    zassert_true(player_step(&p, -1));
    zassert_equal(p.frame_idx, 1);
}

ZTEST(player, test_single_frame)
{
    player_init(&p, 1, false);
    zassert_false(player_step(&p, 1));
    zassert_false(player_step(&p, -1));
    zassert_equal(p.frame_idx, 0);
}

/* Loop mode: a timeline that wraps forward but can't be rewound before the start. */

static void before_loop(void *fixture)
{
    ARG_UNUSED(fixture);
    player_init(&p, N, true);
}

ZTEST_SUITE(player_loop, NULL, NULL, before_loop, NULL, NULL);

static void step_n(int8_t dir, int n)
{
    for (int i = 0; i < n; i++) {
        player_step(&p, dir);
    }
}

ZTEST(player_loop, test_forward_wraps_to_first_frame)
{
    step_n(1, N - 1);
    zassert_equal(p.frame_idx, N - 1);

    zassert_true(player_step(&p, 1), "must wrap past the last frame");
    zassert_equal(p.frame_idx, 0);
    zassert_equal(p.pos, N);
}

ZTEST(player_loop, test_first_round_cannot_reverse_past_start)
{
    zassert_false(player_step(&p, -1), "round 1 must stop at frame 0");
    zassert_equal(p.frame_idx, 0);
    zassert_equal(p.pos, 0);

    step_n(1, 2);
    step_n(-1, 10);
    zassert_equal(p.frame_idx, 0);
    zassert_equal(p.pos, 0);
}

ZTEST(player_loop, test_reverse_rewinds_into_earlier_rounds)
{
    step_n(1, N + 1); /* round 2, frame 1 */
    zassert_equal(p.frame_idx, 1);

    zassert_true(player_step(&p, -1));
    zassert_equal(p.frame_idx, 0);

    zassert_true(player_step(&p, -1), "must wrap back into round 1");
    zassert_equal(p.frame_idx, N - 1);
    zassert_equal(p.pos, N - 1);
}

ZTEST(player_loop, test_long_rewind_stops_at_start)
{
    step_n(1, 3 * N + 2); /* round 4 */
    step_n(-1, 10 * N);
    zassert_equal(p.pos, 0);
    zassert_equal(p.frame_idx, 0);
    zassert_false(player_step(&p, -1));
}

ZTEST(player_loop, test_single_frame_never_changes)
{
    player_init(&p, 1, true);
    zassert_false(player_step(&p, 1));
    zassert_false(player_step(&p, -1));
    zassert_equal(p.frame_idx, 0);
}

/*
 * Easter eggs, on a longer animation of NE = 12 frames (resume frames: default):
 *   egg 1: M1 = 3 frames, reversing from frame 0
 *   egg 2: M2 = 2 frames, forward from frame X = 2
 *   egg 3: M3 = 2 frames, reversing from frame Y = 7
 */

#define NE 12
#define M1 3
#define M2 2
#define M3 2
#define X  2
#define Y  7
#define AFTER PLAYER_RESUME_AFTER

static void set_egg(uint8_t egg, uint16_t count, uint16_t start, int8_t dir, int32_t resume)
{
    struct player_egg e = {.count = count, .start = start, .dir = dir, .resume = resume};

    player_set_egg(&p, egg, &e);
}

static void set_eggs(uint16_t m1, uint16_t m2, uint16_t m3)
{
    set_egg(1, m1, 0, -1, AFTER);
    set_egg(2, m2, X, 1, AFTER);
    set_egg(3, m3, Y, -1, AFTER);
}

static void before_egg(void *fixture)
{
    ARG_UNUSED(fixture);
    player_init(&p, NE, true);
    set_eggs(M1, M2, M3);
}

ZTEST_SUITE(player_egg, NULL, NULL, before_egg, NULL, NULL);

/* Move to the nearest pos showing `frame`, in direction dir. */
static void go_to_frame(int8_t dir, uint16_t frame)
{
    do {
        player_step(&p, dir);
    } while (p.frame_idx != frame || p.egg);
}

/* One round forward, then reverse through egg 1 (started at pos 12). */
static void play_egg1(void)
{
    step_n(1, NE);
    step_n(-1, M1 + 1);
    zassert_equal(p.egg, 0);
}

/* Then forward through egg 2 (started at pos 14). */
static void play_egg2(void)
{
    play_egg1();
    zassert_equal(p.egg_next, 1, "egg 2 is next");
    go_to_frame(1, X);
    step_n(1, M2 + 1);
    zassert_equal(p.egg, 0);
    zassert_equal(p.egg_next, 2, "egg 3 is next");
}

ZTEST(player_egg, test_needs_loop)
{
    player_init(&p, NE, false);
    set_eggs(M1, M2, M3);
    step_n(1, NE);
    step_n(-1, NE);
    step_n(1, NE);
    zassert_false(p.egg_armed, "no round boundary without loop");
    zassert_equal(p.egg, 0);
}

ZTEST(player_egg, test_nothing_in_the_first_round)
{
    player_step(&p, -1);
    go_to_frame(1, X);
    player_step(&p, 1);
    zassert_equal(p.egg, 0, "not armed before a full round");
    zassert_false(p.egg_armed);
}

ZTEST(player_egg, test_egg1_reversing_from_frame_0)
{
    step_n(1, NE);
    zassert_true(p.egg_armed);
    zassert_equal(p.egg, 0, "nothing while playing forward");

    zassert_true(player_step(&p, -1));
    zassert_equal(p.egg, 1);
    zassert_equal(p.egg_idx, M1 - 1, "a reversing egg starts at its last frame");
    player_step(&p, -1);
    zassert_equal(p.egg_idx, M1 - 2);
    zassert_equal(p.pos, NE, "the timeline waits at the start frame");
}

ZTEST(player_egg, test_egg1_follows_keys)
{
    step_n(1, NE);
    step_n(-1, 2);
    zassert_false(player_step(&p, 0), "released keys freeze it on screen");
    zassert_equal(p.egg, 1);

    player_step(&p, 1);
    zassert_equal(p.egg_idx, M1 - 1, "the other key steps it back");
    player_step(&p, 1);
    zassert_equal(p.egg, 0, "hidden back at the start");
    zassert_equal(p.pos, NE);
    zassert_equal(p.egg_next, 0, "still in line");

    player_step(&p, -1);
    zassert_equal(p.egg, 1, "starts again");
}

ZTEST(player_egg, test_egg1_in_a_later_round)
{
    step_n(1, 3 * NE);
    player_step(&p, -1);
    zassert_equal(p.egg, 1);
    zassert_equal(p.pos, 3 * NE);
}

ZTEST(player_egg, test_default_resume_after_covered_frames)
{
    play_egg1();
    zassert_equal(p.pos, NE - M1 - 1, "continues M1 + 1 frames before the start");
}

ZTEST(player_egg, test_egg2_waits_for_egg1)
{
    step_n(1, NE);
    go_to_frame(1, X);
    player_step(&p, 1);
    zassert_equal(p.egg, 0, "egg 1 has not been played");
}

ZTEST(player_egg, test_egg2_forward_from_x)
{
    play_egg1();
    go_to_frame(1, X);
    zassert_equal(p.egg, 0);

    zassert_true(player_step(&p, 1));
    zassert_equal(p.egg, 2);
    zassert_equal(p.egg_idx, 0, "a forward egg starts at its first frame");
    player_step(&p, 1);
    zassert_equal(p.egg_idx, 1);

    step_n(-1, 2);
    zassert_equal(p.egg, 0, "hidden back at the start");
    zassert_equal(p.frame_idx, X);
    player_step(&p, 1);
    zassert_equal(p.egg, 2, "starts again");
}

ZTEST(player_egg, test_egg2_not_when_reversing_past_x)
{
    play_egg1();
    go_to_frame(-1, X);
    player_step(&p, -1);
    zassert_equal(p.egg, 0);
}

ZTEST(player_egg, test_egg3_waits_for_egg2)
{
    play_egg1();
    go_to_frame(-1, Y); /* backwards, so frame X is not passed playing forward */
    player_step(&p, -1);
    zassert_equal(p.egg, 0, "egg 2 has not been played");
}

ZTEST(player_egg, test_egg3_reversing_from_y)
{
    play_egg2();
    go_to_frame(1, Y);
    zassert_equal(p.egg, 0, "nothing while playing forward past Y");

    zassert_true(player_step(&p, -1));
    zassert_equal(p.egg, 3);
    zassert_equal(p.egg_idx, M3 - 1);
    player_step(&p, -1);
    zassert_equal(p.egg_idx, 0);
}

ZTEST(player_egg, test_after_egg3_needs_another_round)
{
    play_egg2();
    go_to_frame(1, Y);
    step_n(-1, M3 + 1);
    zassert_equal(p.egg, 0, "egg 3 played through");
    zassert_equal(p.egg_next, 0, "starts over at egg 1");
    zassert_false(p.egg_armed);

    go_to_frame(-1, 0);
    player_step(&p, -1);
    zassert_equal(p.egg, 0, "not before another forward round");

    player_step(&p, 1); /* forward across the round boundary */
    zassert_true(p.egg_armed);
    player_step(&p, -1);
    zassert_equal(p.egg, 1, "egg 1 again");
}

ZTEST(player_egg, test_resume_forward_same_round)
{
    set_egg(2, M2, X, 1, 9);
    play_egg2();
    zassert_equal(p.pos, NE + 9, "frame 9 of the round egg 2 started in");
}

ZTEST(player_egg, test_resume_forward_next_round)
{
    set_egg(2, M2, X, 1, 1);
    play_egg2();
    zassert_equal(p.pos, 2 * NE + 1, "frame 1 is behind: the next round's");
}

ZTEST(player_egg, test_resume_reverse)
{
    set_egg(1, M1, 0, -1, 5);
    play_egg1();
    zassert_equal(p.pos, 5, "frame 5 of the round before");
}

ZTEST(player_egg, test_resume_never_before_start)
{
    set_egg(1, 2 * NE, 0, -1, AFTER);
    step_n(1, NE);
    step_n(-1, 2 * NE + 1);
    zassert_equal(p.egg, 0);
    zassert_equal(p.pos, 0);
}

ZTEST(player_egg, test_resume_jump_does_not_arm)
{
    set_egg(3, M3, Y, 1, 1); /* forward, resuming in the next round */
    play_egg2();
    go_to_frame(1, Y);
    step_n(1, M3 + 1);
    zassert_equal(p.egg, 0);
    zassert_equal(p.pos, 2 * NE + 1, "jumped across a round boundary");
    zassert_false(p.egg_armed, "a jump is not playing a round");
}

ZTEST(player_egg, test_missing_egg_skipped)
{
    set_eggs(M1, 0, M3);
    play_egg1();
    zassert_equal(p.egg_next, 2, "egg 3 right after egg 1");
}

ZTEST(player_egg, test_without_egg1)
{
    set_eggs(0, M2, M3);
    go_to_frame(1, X);
    player_step(&p, 1);
    zassert_equal(p.egg, 0, "first round: not armed");

    go_to_frame(1, X); /* next round */
    player_step(&p, 1);
    zassert_equal(p.egg, 2, "egg 2 is first in line");
}

ZTEST(player_egg, test_long_rewind_stops_at_start)
{
    play_egg2();
    step_n(-1, 100);
    zassert_equal(p.pos, 0, "always stops at the power-on frame 0");
}
