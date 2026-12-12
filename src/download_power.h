#ifndef ANI3DS_DOWNLOAD_POWER_H
#define ANI3DS_DOWNLOAD_POWER_H
#include <stdbool.h>

/* GUI thread only. Return true while input and drawing should be suspended. */
bool download_power_tick(bool active, bool completed, bool allow_lid, bool blink);
bool download_power_held(void);
void download_power_reset(void);
#endif
