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

/* Easter eggs: N = 5 frames per round, egg 1 has M1 = 3 frames, egg 2 has M2 = 2 frames
 * and starts when playing forward from frame X = 2. */

#define M1 3
#define M2 2
#define X  2

static void before_egg(void *fixture)
{
    ARG_UNUSED(fixture);
    player_init(&p, N, true);
    player_set_eggs(&p, M1, M2, X);
}

ZTEST_SUITE(player_egg, NULL, NULL, before_egg, NULL, NULL);

/* Two rounds forward, then reverse through egg 1: ends at pos 2N - M1 - 1 = 6 (frame 1). */
static void finish_egg1(void)
{
    step_n(1, 2 * N);
    step_n(-1, M1 + 1);
    zassert_equal(p.egg_state, PLAYER_EGG_WAIT_2);
    zassert_equal(p.pos, 2 * N - M1 - 1);
}

ZTEST(player_egg, test_needs_loop)
{
    player_init(&p, N, false);
    player_set_eggs(&p, M1, M2, X);
    step_n(1, N);
    step_n(-1, N);
    step_n(1, N);
    zassert_equal(p.egg_state, PLAYER_EGG_IDLE, "no easter eggs without loop");
    zassert_equal(p.egg, 0);
}

ZTEST(player_egg, test_first_round_cannot_start_egg1)
{
    player_step(&p, -1);
    zassert_equal(p.egg, 0);

    step_n(1, 2);
    step_n(-1, 5);
    zassert_equal(p.pos, 0, "stops at the very start");
    zassert_equal(p.egg, 0);
    zassert_equal(p.egg_state, PLAYER_EGG_IDLE);
}

ZTEST(player_egg, test_egg1_starts_reversing_from_frame_0)
{
    step_n(1, N);
    zassert_equal(p.frame_idx, 0);
    zassert_equal(p.egg, 0, "nothing while playing forward");

    zassert_true(player_step(&p, -1));
    zassert_equal(p.egg, 1);
    zassert_equal(p.egg_idx, M1 - 1, "egg 1 starts at its last frame");
}

ZTEST(player_egg, test_egg1_follows_timeline)
{
    step_n(1, N);
    step_n(-1, 2);
    zassert_equal(p.egg_idx, M1 - 2);

    zassert_false(player_step(&p, 0), "released keys freeze egg 1 on screen");
    zassert_equal(p.egg, 1);
    zassert_equal(p.egg_idx, M1 - 2);

    player_step(&p, 1);
    zassert_equal(p.egg_idx, M1 - 1, "playing forward steps egg 1 back");
    player_step(&p, 1);
    zassert_equal(p.egg, 0, "hidden back at frame 0");
    zassert_equal(p.egg_state, PLAYER_EGG_IDLE);

    player_step(&p, -1);
    zassert_equal(p.egg, 1, "reversing again starts it again");
    zassert_equal(p.egg_idx, M1 - 1);
}

ZTEST(player_egg, test_egg1_starts_in_a_later_round)
{
    step_n(1, 3 * N);
    player_step(&p, -1);
    zassert_equal(p.egg, 1);
    zassert_equal(p.egg_anchor, 3 * N);
}

ZTEST(player_egg, test_egg1_ends_and_unlocks_egg2)
{
    step_n(1, 2 * N);
    step_n(-1, M1);
    zassert_equal(p.egg, 1);
    zassert_equal(p.egg_idx, 0, "reversed down to its first frame");

    player_step(&p, -1);
    zassert_equal(p.egg, 0, "reversed past its last frame");
    zassert_equal(p.egg_state, PLAYER_EGG_WAIT_2);

    step_n(-1, 3); /* across the round boundary at pos N */
    zassert_equal(p.egg, 0, "egg 1 is locked while waiting for egg 2");
    zassert_equal(p.egg_state, PLAYER_EGG_WAIT_2);
}

ZTEST(player_egg, test_egg2_starts_playing_forward_from_frame_x)
{
    finish_egg1();
    player_step(&p, 1);
    zassert_equal(p.frame_idx, X);
    zassert_equal(p.egg, 0, "starts only once past frame X");

    zassert_true(player_step(&p, 1));
    zassert_equal(p.egg, 2);
    zassert_equal(p.egg_idx, 0);
}

ZTEST(player_egg, test_egg2_not_when_reversing_past_frame_x)
{
    finish_egg1();
    step_n(1, N);      /* pos 11, frame 1, past X once already (that started egg 2) */
    step_n(-1, N + 1); /* back to pos 6 */
    zassert_equal(p.egg_state, PLAYER_EGG_WAIT_2, "hid when reversed back to frame X");

    step_n(-1, 3);     /* frame 3, 2, 1: reversing past frame X does nothing */
    zassert_equal(p.egg, 0);
}

ZTEST(player_egg, test_egg2_follows_timeline)
{
    finish_egg1();
    step_n(1, 2);
    player_step(&p, 1);
    zassert_equal(p.egg_idx, 1);

    player_step(&p, -1);
    zassert_equal(p.egg_idx, 0, "reversing steps egg 2 back");
    player_step(&p, -1);
    zassert_equal(p.egg, 0, "hidden back at frame X");
    zassert_equal(p.egg_state, PLAYER_EGG_WAIT_2);

    player_step(&p, 1);
    zassert_equal(p.egg, 2, "playing forward again starts it again");
    zassert_equal(p.egg_idx, 0);
}

ZTEST(player_egg, test_egg2_ends_and_starts_over)
{
    finish_egg1();
    step_n(1, 1 + M2);
    zassert_equal(p.egg, 2);
    zassert_equal(p.egg_idx, M2 - 1);

    player_step(&p, 1);
    zassert_equal(p.egg, 0, "played through");
    zassert_equal(p.egg_state, PLAYER_EGG_IDLE);
    zassert_equal(p.frame_idx, 0);

    player_step(&p, -1);
    zassert_equal(p.egg, 1, "reversing from frame 0 starts egg 1 again");
}

ZTEST(player_egg, test_long_rewind_stops_at_start)
{
    finish_egg1();
    step_n(1, 1 + M2 + 1);
    step_n(-1, 100);
    zassert_equal(p.pos, 0, "always stops at the power-on frame 0");
}

ZTEST(player_egg, test_without_egg2)
{
    player_set_eggs(&p, M1, 0, X);
    step_n(1, 2 * N);
    step_n(-1, M1 + 1);
    zassert_equal(p.egg_state, PLAYER_EGG_IDLE, "back to idle right after egg 1");

    step_n(1, N - 1 - 1); /* pos 2N - M1 - 1 + 3 = 9, frame 4 */
    player_step(&p, 1);   /* frame 0 */
    player_step(&p, -1);
    zassert_equal(p.egg, 1, "egg 1 can start again");
}

ZTEST(player_egg, test_without_egg1)
{
    player_set_eggs(&p, 0, M2, X);
    step_n(1, N);
    player_step(&p, -1);
    zassert_equal(p.egg, 0);
    zassert_equal(p.egg_state, PLAYER_EGG_WAIT_2, "an empty egg 1 is passed straight through");
}
