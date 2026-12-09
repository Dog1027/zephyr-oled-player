#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/crc.h>
#include <zephyr/sys/util.h>

#include "anim_frames.h"

LOG_MODULE_REGISTER(anim, LOG_LEVEL_INF);

#define ANIM_FPS 30

/* Test pattern length when no animation is in flash: 30 s at 30 FPS. */
#define TEST_FRAME_COUNT 900

static const struct flash_area *anim_fa;
/* Frames in flash; 0 = use the test pattern. */
static uint16_t flash_frames;
/* Frames of easter egg 1 and 2, stored in that order after the animation frames. */
static uint16_t egg_frames[2];

/* Validate the partition image; returns 0 and sets flash_frames / egg_frames, or a negative errno. */
static int check_flash_anim(const struct flash_area *fa)
{
    uint8_t hdr[ANIM_HDR_SIZE];
    int ret = flash_area_read(fa, 0, hdr, sizeof(hdr));

    if (ret < 0) {
        LOG_ERR("Reading the animation header failed (%d)", ret);
        return ret;
    }
    if (memcmp(hdr, ANIM_HDR_MAGIC, 4) != 0) {
        LOG_WRN("No animation in flash");
        return -ENOENT;
    }

    uint16_t version = sys_get_le16(&hdr[4]);
    uint16_t hdr_size = sys_get_le16(&hdr[6]);
    uint16_t frames = sys_get_le16(&hdr[8]);
    uint16_t width = sys_get_le16(&hdr[10]);
    uint16_t height = sys_get_le16(&hdr[12]);
    uint16_t fps = sys_get_le16(&hdr[14]);
    uint32_t crc = sys_get_le32(&hdr[16]);
    uint16_t egg1 = sys_get_le16(&hdr[20]);
    uint16_t egg2 = sys_get_le16(&hdr[22]);
    size_t total = (size_t)frames + egg1 + egg2;

    if (version != ANIM_HDR_VERSION || hdr_size != ANIM_HDR_SIZE) {
        LOG_ERR("Unsupported animation header (version %u, size %u)", version, hdr_size);
        return -ENOTSUP;
    }
    if (width != FRAME_WIDTH || height != FRAME_HEIGHT) {
        LOG_ERR("Animation is %ux%u, expected %ux%u", width, height, FRAME_WIDTH, FRAME_HEIGHT);
        return -ENOTSUP;
    }
    if (frames == 0 || ANIM_HDR_SIZE + total * FRAME_SIZE > fa->fa_size) {
        LOG_ERR("Animation (%u + %u + %u egg frames) does not fit the partition", frames, egg1,
                egg2);
        return -EINVAL;
    }
    if (fps != ANIM_FPS) {
        LOG_WRN("Animation was made for %u FPS, playing at %d", fps, ANIM_FPS);
    }

    /* Catches an interrupted or partial write. Takes a moment for ~1 MB. */
    static uint8_t chunk[4096];
    uint32_t calc = 0;
    size_t len = total * FRAME_SIZE;
    int64_t t0 = k_uptime_get();

    for (size_t off = 0; off < len; off += sizeof(chunk)) {
        size_t n = MIN(sizeof(chunk), len - off);

        ret = flash_area_read(fa, ANIM_HDR_SIZE + off, chunk, n);
        if (ret < 0) {
            LOG_ERR("Reading the animation failed (%d)", ret);
            return ret;
        }
        calc = crc32_ieee_update(calc, chunk, n);
    }
    if (calc != crc) {
        LOG_ERR("Animation CRC mismatch (0x%08x, header 0x%08x): flash it again", calc, crc);
        return -EBADMSG;
    }
    LOG_INF("Animation in flash: %u frames, easter eggs %u + %u frames, CRC checked in %lld ms",
            frames, egg1, egg2, k_uptime_get() - t0);

    flash_frames = frames;
    egg_frames[0] = egg1;
    egg_frames[1] = egg2;

    return 0;
}

void anim_init(void)
{
    int ret;

    if (IS_ENABLED(CONFIG_APP_TEST_PATTERN)) {
        LOG_INF("CONFIG_APP_TEST_PATTERN=y: using the test pattern");
        return;
    }

    ret = flash_area_open(PARTITION_ID(anim_partition), &anim_fa);
    if (ret < 0) {
        LOG_ERR("Opening anim_partition failed (%d)", ret);
        return;
    }

    ret = check_flash_anim(anim_fa);
    if (ret < 0) {
        LOG_WRN("Using the test pattern; write an animation with `just flash-anim`");
        flash_area_close(anim_fa);
        anim_fa = NULL;
        return;
    }

    if ((egg_frames[0] || egg_frames[1]) && !IS_ENABLED(CONFIG_APP_EASTER_EGG)) {
        LOG_INF("Easter eggs in flash but CONFIG_APP_EASTER_EGG=n: ignored");
        egg_frames[0] = egg_frames[1] = 0;
    }
}

uint16_t anim_frame_count(void)
{
    return flash_frames ? flash_frames : TEST_FRAME_COUNT;
}

static void set_px(uint8_t *buf, int x, int y)
{
    buf[(y / 8) * FRAME_WIDTH + x] |= BIT(y % 8);
}

/*
 * Border, a filled square in the top-left corner (orientation / mirroring check),
 * a sweeping vertical line and a progress bar.
 */
static void test_pattern(uint16_t idx, uint8_t *buf)
{
    memset(buf, 0, FRAME_SIZE);

    for (int x = 0; x < FRAME_WIDTH; x++) {
        set_px(buf, x, 0);
        set_px(buf, x, FRAME_HEIGHT - 1);
    }
    for (int y = 0; y < FRAME_HEIGHT; y++) {
        set_px(buf, 0, y);
        set_px(buf, FRAME_WIDTH - 1, y);
    }

    for (int y = 2; y < 10; y++) {
        for (int x = 2; x < 10; x++) {
            set_px(buf, x, y);
        }
    }

    int line_x = 1 + idx % (FRAME_WIDTH - 2);

    for (int y = 12; y < 52; y++) {
        set_px(buf, line_x, y);
    }

    int bar_end = 2 + (int)idx * (FRAME_WIDTH - 5) / (TEST_FRAME_COUNT - 1);

    for (int y = 55; y < 61; y++) {
        for (int x = 2; x <= bar_end; x++) {
            set_px(buf, x, y);
        }
    }
}

void anim_frame_get(uint16_t idx, uint8_t *buf)
{
    if (!flash_frames) {
        test_pattern(idx, buf);
        return;
    }

    int ret = flash_area_read(anim_fa, ANIM_HDR_SIZE + (off_t)idx * FRAME_SIZE, buf, FRAME_SIZE);

    if (ret < 0) {
        LOG_ERR("Reading frame %u failed (%d)", idx, ret);
        memset(buf, 0, FRAME_SIZE);
    }
}

uint16_t anim_egg_count(uint8_t egg)
{
    return (egg == 1 || egg == 2) ? egg_frames[egg - 1] : 0;
}

void anim_egg_get(uint8_t egg, uint16_t idx, uint8_t *buf)
{
    if (idx >= anim_egg_count(egg)) {
        memset(buf, 0, FRAME_SIZE);
        return;
    }

    /* Egg 2 follows egg 1, which follows the animation. */
    off_t frame = (off_t)flash_frames + (egg == 2 ? egg_frames[0] : 0) + idx;
    int ret = flash_area_read(anim_fa, ANIM_HDR_SIZE + frame * FRAME_SIZE, buf, FRAME_SIZE);

    if (ret < 0) {
        LOG_ERR("Reading easter egg %u frame %u failed (%d)", egg, idx, ret);
        memset(buf, 0, FRAME_SIZE);
    }
}
