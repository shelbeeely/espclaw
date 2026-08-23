/*
 * ESPClaw - components/xteink_x4/src/eink_font5x7.h
 * Minimal built-in 5x7 bitmap font for the e-ink status/chat display.
 *
 * This is NOT FreeInk's text/UI stack (FreeInkUI) — it's a small ESPClaw-
 * owned renderer so the agent's chat text can be drawn onto the raw 1bpp
 * framebuffer FreeInkDisplay exposes (drawImage()/getFrameBuffer()), without
 * pulling in FreeInkUI's much larger reader-UI component tree. Covers space,
 * A-Z (case-folded), 0-9 and a handful of punctuation; anything else falls
 * back to a small placeholder box.
 */
#ifndef ESPCLAW_EINK_FONT5X7_H
#define ESPCLAW_EINK_FONT5X7_H

#include <stdint.h>

#define FONT5X7_WIDTH  5
#define FONT5X7_HEIGHT 7

/* Row-major glyph: 7 rows, each row's low 5 bits used, bit4 = leftmost pixel,
 * 1 = ink (black), 0 = background (white). Caller inverts to FreeInkDisplay's
 * MSB-first/1=white convention when blitting. */
void font5x7_glyph(char c, uint8_t rows[FONT5X7_HEIGHT]);

#endif /* ESPCLAW_EINK_FONT5X7_H */
