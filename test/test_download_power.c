#include <3ds.h>
#include <assert.h>
#include <stdio.h>
#include "download_power.h"
static bool sleep_ok = true, plugged, lit = true;
static int changes, flashes, stops, shell_error, led_error;
static u64 now = 10000;
static u8 open = 1, level = 4;
void app_log(const char *fmt, ...) { (void)fmt; }
u64 osGetTime(void) { return now; }
void aptSetSleepAllowed(bool allow) { sleep_ok = allow; changes++; }
bool aptIsSleepAllowed(void) { return sleep_ok; }
Result PTMU_GetShellState(u8 *v) { *v = open; return shell_error; }
Result PTMU_GetBatteryLevel(u8 *v) { *v = level; return 0; }
Result PTMU_GetAdapterState(bool *v) { *v = plugged; return 0; }
Result gspLcdInit(void) { return 0; }
void gspLcdExit(void) {}
Result GSPLCD_PowerOnBacklight(unsigned mask) { assert(mask==3); lit=true; return 0; }
Result GSPLCD_PowerOffBacklight(unsigned mask) { assert(mask==3); lit=false; return 0; }
Result mcuHwcInit(void) { return led_error; }
void mcuHwcExit(void) {}
u8 mcuTicksFromMs(unsigned ms) { assert(ms==100); return 50; }
#ifdef ANI3DS_TEST_LEGACY_MCU
Result MCUHWC_SetInfoLedPattern(const InfoLedPattern *p)
{
    assert((p->delay+1)*32 == 512*5/2);
    bool green=p->greenPattern[0]!=0;
    assert(p->loopDelay == (green && !open ? 0 : 255));
    assert(!p->smoothing && !p->blinkSpeed);
#else
Result MCUHWC_SetInfoLedPattern(const MCU_InfoLedPattern *p)
{
    assert((p->animation.ticksPerFrame+1)*32 == 512*5/2);
    bool green=p->greenPattern[0]!=0;
    assert(p->animation.numLastFrameRepeats == (green && !open ? 0 : 255));
#endif
    for(int i=0;i<32;i++) {
        assert(!p->redPattern[i] && !p->bluePattern[i]);
        assert(p->greenPattern[i]==(green && i<2 ? 255 : 0));
    }
    if(green) flashes++; else stops++;
    return 0;
}
int main(void)
{
    assert(!download_power_tick(0,0,1,1) && changes==0);
    assert(!download_power_tick(1,0,0,1) && changes==0);
    assert(!download_power_tick(1,0,1,1) && !sleep_ok);
    open=0; now+=200;
    assert(download_power_tick(1,0,1,1) && !lit && changes==1);
    now+=1000;
    assert(download_power_tick(1,0,1,1) && !sleep_ok && !flashes);
    assert(download_power_tick(0,1,1,1) && flashes==1 && sleep_ok);
    now+=23000;
    assert(download_power_tick(0,0,1,1) && sleep_ok && changes==2 && !stops && flashes==1);
    open=1; now+=100;
    assert(!download_power_tick(0,0,1,1) && lit && flashes==1 && stops==1);
    download_power_tick(1,0,1,1);
    download_power_tick(0,0,1,1);
    assert(sleep_ok && flashes==1);
    level=1; now+=5100;
    download_power_tick(1,0,1,1);
    assert(sleep_ok);
    plugged=true; now+=5100;
    download_power_tick(1,0,1,1);
    assert(!sleep_ok);
    open=0; now+=200;
    download_power_tick(0,1,1,0);
    assert(sleep_ok && flashes==1);
    download_power_tick(1,0,1,1);
    led_error=-1;
    download_power_tick(0,1,1,1);
    assert(sleep_ok && flashes==1);
    download_power_tick(1,0,1,1);
    shell_error=-1; now+=200;
    assert(!download_power_tick(1,0,1,1) && sleep_ok && lit);
    shell_error=0;
    download_power_tick(1,0,1,1);
    download_power_reset();
    assert(sleep_ok && lit && !download_power_held());
    open=1; led_error=0;
    assert(!download_power_tick(0,1,1,1) && flashes==2 && stops==1);
    download_power_reset();
    assert(stops==1);
    puts("Download sleep, backlights, low power, LED pattern and cleanup passed");
}
