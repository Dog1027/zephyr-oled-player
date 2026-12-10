/*
 * Animation frame store.
 *
 * Frames are 128x64 1-bit in SH1106 page format (Zephyr SCREEN_INFO_MONO_VTILED):
 * page 0..7, column 0..127, one byte per column per page, bit b = row 8*page+b,
 * 1 = lit. They are read from the anim_partition flash partition, which
 * `just flash-anim` writes as a header followed by the frames. Without a valid
 * animation there (or with CONFIG_APP_TEST_PATTERN) a generated test pattern is used.
 */
#ifndef ANIM_FRAMES_H_
#define ANIM_FRAMES_H_

#include <stdint.h>

#define FRAME_WIDTH  128
#define FRAME_HEIGHT 64
#define FRAME_SIZE   (FRAME_WIDTH * FRAME_HEIGHT / 8)

/* Fixed playback rate. */
#define ANIM_FPS 30

/*
 * Partition image header, little-endian. Must match the flash-anim recipe in the justfile.
 *   0 magic "OANI"   4 version   6 header size   8 frames   10 width   12 height
 *  14 fps           16 crc32    20, 22, 24 frames of easter eggs 1, 2, 3   26..31 zero
 * The animation frames follow the header, then the frames of the easter eggs (if any).
 * crc32 (IEEE, as zlib.crc32) covers all frame data after the header.
 */
#define ANIM_HDR_MAGIC   "OANI"
#define ANIM_HDR_VERSION 1
#define ANIM_HDR_SIZE    32
#define ANIM_EGGS        3

/* Find the animation in flash (or fall back to the test pattern). Call once before the rest. */
void anim_init(void);

/* Number of frames available (at least 1). */
uint16_t anim_frame_count(void);

/* Copy frame idx (< anim_frame_count()) into buf, which must hold FRAME_SIZE bytes in RAM. */
void anim_frame_get(uint16_t idx, uint8_t *buf);

/* Number of frames of easter egg 1..ANIM_EGGS in flash (0 = none). */
uint16_t anim_egg_count(uint8_t egg);

/* Copy frame idx (< anim_egg_count(egg)) of easter egg 1..ANIM_EGGS into buf (FRAME_SIZE bytes). */
void anim_egg_get(uint8_t egg, uint16_t idx, uint8_t *buf);

#endif /* ANIM_FRAMES_H_ */
