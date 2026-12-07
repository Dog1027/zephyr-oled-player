#include <zephyr/ztest.h>

#include "player.h"

#define N 5

static struct player p;

static void before(void *fixture)
{
    ARG_UNUSED(fixture);
    player_init(&p, N);
}

ZTEST_SUITE(player, NULL, NULL, before, NULL, NULL);

ZTEST(player, test_init)
{
    zassert_equal(p.frame_idx, 0);
    zassert_equal(p.dir, 0);
    zassert_equal(p.frame_count, N);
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
    player_init(&p, 1);
    zassert_false(player_step(&p, 1));
    zassert_false(player_step(&p, -1));
    zassert_equal(p.frame_idx, 0);
}
