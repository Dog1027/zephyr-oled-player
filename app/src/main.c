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
    uint16_t egg1 = anim_egg_count(1);
    uint16_t egg2 = anim_egg_count(2);

    player_set_eggs(&player, egg1, egg2, CONFIG_APP_EASTER_EGG2_FRAME);
    if (egg1 || egg2) {
        LOG_INF("Easter eggs: %u + %u frames, egg 2 from frame %d", egg1, egg2,
                CONFIG_APP_EASTER_EGG2_FRAME);
    }
    if (egg2 && CONFIG_APP_EASTER_EGG2_FRAME >= player.frame_count) {
        LOG_WRN("CONFIG_APP_EASTER_EGG2_FRAME=%d is past the last frame: egg 2 never starts",
                CONFIG_APP_EASTER_EGG2_FRAME);
    }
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
