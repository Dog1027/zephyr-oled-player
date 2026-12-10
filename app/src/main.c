#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/logging/log.h>
#include <zephyr/app_version.h>

#include "anim_frames.h"
#include "player.h"
#include "touch_rc.h"

LOG_MODULE_REGISTER(app, LOG_LEVEL_INF);

static const struct device *const display = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

/* The SPI DMA can only read internal RAM, so frames are copied here from flash first. */
static uint8_t frame_buf[FRAME_SIZE];

static int show_frame(const struct player *p)
{
    static const struct display_buffer_descriptor desc = {
        .buf_size = FRAME_SIZE,
        .width = FRAME_WIDTH,
        .height = FRAME_HEIGHT,
        .pitch = FRAME_WIDTH,
    };

    if (p->egg) {
        anim_egg_get(p->egg, p->egg_idx, frame_buf);
    } else {
        anim_frame_get(p->frame_idx, frame_buf);
    }

    return display_write(display, 0, 0, &desc, frame_buf);
}

static int display_setup(void)
{
    struct display_capabilities caps;

    if (!device_is_ready(display)) {
        LOG_ERR("Display %s not ready", display->name);
        return -ENODEV;
    }

    display_get_capabilities(display, &caps);
    if (caps.x_resolution != FRAME_WIDTH || caps.y_resolution != FRAME_HEIGHT ||
        caps.screen_info != SCREEN_INFO_MONO_VTILED) {
        LOG_ERR("Unexpected display: %ux%u, screen_info 0x%x", caps.x_resolution,
                caps.y_resolution, caps.screen_info);
        return -ENOTSUP;
    }

    return 0;
}

#ifdef CONFIG_APP_EASTER_EGG
BUILD_ASSERT(ANIM_EGGS == PLAYER_EGGS);

/* Easter egg 1 reverses from frame 0, egg 2 plays forward from frame X, egg 3 reverses from Y. */
static const struct player_egg egg_cfg[ANIM_EGGS] = {
    {.start = 0, .dir = -1},
    {.start = CONFIG_APP_EASTER_EGG2_FRAME, .dir = 1},
    {.start = CONFIG_APP_EASTER_EGG3_FRAME, .dir = -1},
};

/* First frame (mod n) of the span an egg replaces, its start frame included. */
static uint16_t egg_span_first(const struct player_egg *e, uint16_t n)
{
    return e->dir > 0 ? e->start : (e->start + n - e->count % n) % n;
}

/* Whether the spans of two eggs (count + 1 frames each, start frame included) overlap. */
static bool eggs_overlap(const struct player_egg *a, const struct player_egg *b, uint16_t n)
{
    uint16_t fa = egg_span_first(a, n);
    uint16_t fb = egg_span_first(b, n);

    return (fb + n - fa) % n <= a->count || (fa + n - fb) % n <= b->count;
}

static void setup_eggs(struct player *p)
{
    uint16_t n = p->frame_count;
    struct player_egg eggs[ANIM_EGGS];

    for (int i = 0; i < ANIM_EGGS; i++) {
        eggs[i] = egg_cfg[i];
        eggs[i].count = anim_egg_count(i + 1);
        if (eggs[i].count == 0) {
            continue;
        }

        player_set_egg(p, i + 1, eggs[i].count, eggs[i].start, eggs[i].dir);
        LOG_INF("Easter egg %d: %u frames, %s from frame %u", i + 1, eggs[i].count,
                eggs[i].dir > 0 ? "forward" : "reversing", eggs[i].start);
        if (eggs[i].start >= n) {
            LOG_WRN("Easter egg %d starts past the last frame: it never plays", i + 1);
        }
        for (int j = 0; j < i; j++) {
            if (eggs[j].count && eggs_overlap(&eggs[j], &eggs[i], n)) {
                LOG_WRN("Easter eggs %d and %d overlap", j + 1, i + 1);
            }
        }
    }
}
#endif

/* Direction for the next frame period: from the touch keys, or ping-pong in autoplay mode. */
static int8_t next_dir(const struct player *p, int8_t prev_dir)
{
    if (!IS_ENABLED(CONFIG_APP_AUTOPLAY)) {
        return player_dir_from_keys(touch_rc_is_pressed(TOUCH_KEY_A),
                                    touch_rc_is_pressed(TOUCH_KEY_B));
    }

    if (p->frame_idx + 1 >= p->frame_count) {
        return -1;
    }
    if (p->frame_idx == 0) {
        return 1;
    }

    return prev_dir;
}

int main(void)
{
    struct player player;
    int ret;

    LOG_INF("OLED player v%s on %s", APP_VERSION_STRING, CONFIG_BOARD_TARGET);

    ret = display_setup();
    if (ret < 0) {
        return 0;
    }

    if (IS_ENABLED(CONFIG_APP_AUTOPLAY)) {
        LOG_WRN("Autoplay mode: touch input is ignored");
    } else {
        ret = touch_rc_init();
        if (ret < 0) {
            LOG_ERR("Touch init failed (%d)", ret);
            return 0;
        }
    }

    anim_init();
    player_init(&player, anim_frame_count(), IS_ENABLED(CONFIG_APP_LOOP));
    LOG_INF("%u frames at %d FPS%s", player.frame_count, ANIM_FPS,
            player.loop ? ", looping" : "");
#ifdef CONFIG_APP_EASTER_EGG
    setup_eggs(&player);
#endif

    ret = show_frame(&player);
    if (ret < 0) {
        LOG_ERR("display_write failed (%d)", ret);
    }
    display_blanking_off(display);

    /* Frame n is due at start + n / ANIM_FPS s; absolute deadlines keep the long-term rate exact. */
    int64_t start = k_uptime_ticks();
    uint32_t n = 0;

    while (true) {
        n++;
        int64_t deadline = start + (int64_t)n * CONFIG_SYS_CLOCK_TICKS_PER_SEC / ANIM_FPS;

        if (k_uptime_ticks() > deadline + CONFIG_SYS_CLOCK_TICKS_PER_SEC / ANIM_FPS) {
            /* Fell more than a frame behind: resync instead of bursting to catch up. */
            start = k_uptime_ticks();
            n = 0;
            continue;
        }
        k_sleep(K_TIMEOUT_ABS_TICKS(deadline));

        if (!player_step(&player, next_dir(&player, player.dir))) {
            continue;
        }

        ret = show_frame(&player);
        if (ret < 0) {
            LOG_ERR("display_write failed (%d)", ret);
        }
    }

    return 0;
}
