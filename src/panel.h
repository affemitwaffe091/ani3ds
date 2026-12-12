#ifndef ANI_PANEL_H
#define ANI_PANEL_H
#include "vp.h"
#include "panel_input.h"
void panel_open(const char *episode);
void panel_draw(const vp_state *s);
panel_action panel_input(u32 keys, double *seek, int *refresh);
#endif
