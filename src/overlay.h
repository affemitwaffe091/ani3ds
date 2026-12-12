#ifndef OVERLAY_H
#define OVERLAY_H
#include <3ds/types.h>
/* draw subtitle text (UTF-8, '\n' separated; NULL = nothing) onto the top framebuffer */
void overlay_draw(u16 *fb, const char *text);
void overlay_reset(void);
/* subtitle text size in percent of the default glyph height (default 100, OVERLAY_MIN_PCT..200) */
#define OVERLAY_MIN_PCT 75
void overlay_set_size(int pct);
int overlay_size(void);
void overlay_set_position(int position);
int overlay_position(void);
int overlay_y(int rows);
/* the text as a 400-wide mask for GPU drawing: per pixel high nibble = text coverage 0-15,
 * low nibble = black outline coverage 0-15 (text wins) */
const u8 *overlay_mask(const char *text, int *rows, int *changed);
#endif
