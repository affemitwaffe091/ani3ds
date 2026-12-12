#ifndef ANI_PANEL_H
#define ANI_PANEL_H
#include "vp.h"
#include "panel_input.h"
#include "aniskip.h"
extern int g_autoskip;
int panel_dragging(void);
void panel_open(const char *episode, const skip_track *track);
void panel_draw(const vp_state *s);
panel_action panel_input(u32 keys, double *seek, int *refresh);
#endif
