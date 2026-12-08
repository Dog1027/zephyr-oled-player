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
