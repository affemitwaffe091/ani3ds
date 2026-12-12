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
typedef struct {
    u8 delay, smoothing, loopDelay, blinkSpeed;
    u8 redPattern[32], greenPattern[32], bluePattern[32];
} InfoLedPattern;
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
#ifdef ANI3DS_TEST_LEGACY_MCU
Result MCUHWC_SetInfoLedPattern(const InfoLedPattern *p);
#else
Result MCUHWC_SetInfoLedPattern(const MCU_InfoLedPattern *p);
#endif
