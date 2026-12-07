/*
 * Animation frame store.
 *
 * Frames are 128x64 1-bit in SH1106 page format (Zephyr SCREEN_INFO_MONO_VTILED):
 * page 0..7, column 0..127, one byte per column per page, bit b = row 8*page+b,
 * 1 = lit. With app/assets/anim.bin present the frames are embedded in flash;
 * without it a generated test pattern is used.
 */
#ifndef ANIM_FRAMES_H_
#define ANIM_FRAMES_H_

#include <stdint.h>

#define FRAME_WIDTH  128
#define FRAME_HEIGHT 64
#define FRAME_SIZE   (FRAME_WIDTH * FRAME_HEIGHT / 8)

/* Number of frames available (at least 1). */
uint16_t anim_frame_count(void);

/* Copy frame idx (< anim_frame_count()) into buf, which must hold FRAME_SIZE bytes in RAM. */
void anim_frame_get(uint16_t idx, uint8_t *buf);

#endif /* ANIM_FRAMES_H_ */
