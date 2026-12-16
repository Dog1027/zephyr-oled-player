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

#ifdef CONFIG_APP_START_HINT
/* A ">" chevron, 6x9, bit 13 = leftmost column; each next one is 4 columns right. */
static const uint16_t hint_chevron[] = {
    0x3000, 0x1800, 0x0c00, 0x0600, 0x0300, 0x0600, 0x0c00, 0x1800, 0x3000,
};
#define HINT_CHEVRONS 3
#define HINT_W 14
#define HINT_H ((int)ARRAY_SIZE(hint_chevron))
#define HINT_X (FRAME_WIDTH - HINT_W - 2)
#define HINT_Y 2
#define HINT_PHASES (HINT_CHEVRONS + 1) /* ">", ">>", ">>>", nothing */

static int hint_shown = -1; /* phase on screen, -1 = none */

static int hint_phase(void)
{
    return (k_uptime_get() / CONFIG_APP_START_HINT_STEP_MS) % HINT_PHASES;
}

static void set_pixel(int x, int y, bool on)
{
    uint8_t *b = &frame_buf[(y / 8) * FRAME_WIDTH + x];
    uint8_t bit = BIT(y % 8);

    *b = on ? (*b | bit) : (*b & ~bit);
}

static bool hint_at(int phase, int col, int row)
{
    if (col < 0 || col >= HINT_W || row < 0 || row >= HINT_H) {
        return false;
    }

    /* Phase n shows the first n + 1 chevrons; the last phase none. */
    uint16_t bits = 0;

    for (int i = 0; phase < HINT_CHEVRONS && i <= phase; i++) {
        bits |= hint_chevron[row] >> (4 * i);
    }

    return bits & BIT(HINT_W - 1 - col);
}

/* The chevrons of this phase with a one-pixel dark outline, so they show on any background. */
static void draw_start_hint(int phase)
{
    for (int row = -1; row <= HINT_H; row++) {
        for (int col = -1; col <= HINT_W; col++) {
            bool near = false;

            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    near |= hint_at(phase, col + dx, row + dy);
                }
            }
            if (near) {
                set_pixel(HINT_X + col, HINT_Y + row, hint_at(phase, col, row));
            }
        }
    }
}
#endif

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
#ifdef CONFIG_APP_START_HINT
        hint_shown = p->pos == 0 ? hint_phase() : -1;
        if (hint_shown >= 0) {
            draw_start_hint(hint_shown);
        }
#endif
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

    /* The driver turns the panel on with whatever noise is in its RAM at power-up:
     * keep it dark until the first frame is written. */
    display_blanking_on(display);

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

#define EGG_CFG(n)                                                                        \
    {                                                                                     \
        .start = CONFIG_APP_EASTER_EGG##n##_FRAME,                                        \
        .dir = IS_ENABLED(CONFIG_APP_EASTER_EGG##n##_REVERSE) ? -1 : 1,                   \
        .resume = CONFIG_APP_EASTER_EGG##n##_RESUME_FRAME,                                \
    }

static const struct player_egg egg_cfg[ANIM_EGGS] = {EGG_CFG(1), EGG_CFG(2), EGG_CFG(3)};

static void setup_eggs(struct player *p)
{
    for (int i = 0; i < ANIM_EGGS; i++) {
        struct player_egg e = egg_cfg[i];

        e.count = anim_egg_count(i + 1);
        if (e.count == 0) {
            continue;
        }

        player_set_egg(p, i + 1, &e);
        LOG_INF("Easter egg %d: %u frames, %s from frame %u, resuming at %d", i + 1, e.count,
                e.dir > 0 ? "forward" : "reversing", e.start, e.resume);
        if (e.start >= p->frame_count || e.resume >= p->frame_count) {
            LOG_WRN("Easter egg %d: start or resume frame past the last frame", i + 1);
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

        bool changed = player_step(&player, next_dir(&player, player.dir));

#ifdef CONFIG_APP_START_HINT
        /* Animate the hint while waiting at the start frame. */
        changed |= player.pos == 0 && !player.egg && hint_phase() != hint_shown;
#endif
        if (!changed) {
            continue;
        }

        ret = show_frame(&player);
        if (ret < 0) {
            LOG_ERR("display_write failed (%d)", ret);
        }
    }

    return 0;
}
