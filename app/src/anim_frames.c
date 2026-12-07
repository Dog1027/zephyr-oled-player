#include <string.h>
#include <zephyr/sys/util.h>
#include <zephyr/toolchain.h>

#include "anim_frames.h"

#ifdef ANIM_HAS_ASSET

/* Generated at build time from app/assets/anim.bin; stays in flash. */
static const uint8_t anim_data[] = {
#include "anim.bin.inc"
};

#define ANIM_COUNT (sizeof(anim_data) / FRAME_SIZE)

BUILD_ASSERT(sizeof(anim_data) % FRAME_SIZE == 0, "anim.bin size must be a multiple of 1024");
BUILD_ASSERT(ANIM_COUNT >= 1 && ANIM_COUNT <= UINT16_MAX, "anim.bin frame count out of range");

uint16_t anim_frame_count(void)
{
    return ANIM_COUNT;
}

void anim_frame_get(uint16_t idx, uint8_t *buf)
{
    memcpy(buf, &anim_data[(size_t)idx * FRAME_SIZE], FRAME_SIZE);
}

#else /* !ANIM_HAS_ASSET */

/*
 * Test pattern, 30 s at 30 FPS: border, a filled square in the top-left corner
 * (orientation / mirroring check), a sweeping vertical line and a progress bar.
 */
#define TEST_FRAME_COUNT 900

static void set_px(uint8_t *buf, int x, int y)
{
    buf[(y / 8) * FRAME_WIDTH + x] |= BIT(y % 8);
}

uint16_t anim_frame_count(void)
{
    return TEST_FRAME_COUNT;
}

void anim_frame_get(uint16_t idx, uint8_t *buf)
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

#endif /* ANIM_HAS_ASSET */
