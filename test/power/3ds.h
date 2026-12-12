#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef uint8_t u8;
typedef uint64_t u64;
typedef int Result;
#define R_SUCCEEDED(rc) ((rc)>=0)
#define R_FAILED(rc) ((rc)<0)
#define GSPLCD_SCREEN_BOTH 3
typedef struct {
    struct { u8 ticksPerFrame, frameTransitionDelay, numLastFrameRepeats, pad; } animation;
    u8 redPattern[32], greenPattern[32], bluePattern[32];
} MCU_InfoLedPattern;
u64 osGetTime(void);
void aptSetSleepAllowed(bool allowed);
bool aptIsSleepAllowed(void);
Result PTMU_GetShellState(u8 *open);
Result PTMU_GetBatteryLevel(u8 *level);
Result PTMU_GetAdapterState(bool *plugged);
Result gspLcdInit(void);
void gspLcdExit(void);
Result GSPLCD_PowerOnBacklight(unsigned screens);
Result GSPLCD_PowerOffBacklight(unsigned screens);
Result mcuHwcInit(void);
void mcuHwcExit(void);
u8 mcuTicksFromMs(unsigned ms);
Result MCUHWC_SetInfoLedPattern(const MCU_InfoLedPattern *p);
