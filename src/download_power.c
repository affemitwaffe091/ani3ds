#include <3ds.h>
#include "download_power.h"
#include "app.h"

/* Do not keep the CPU or Wi-Fi awake for an idle/paused queue. Only the
 * foreground GUI owns this state. libctru checks the shell again when sleep
 * is re-enabled, including when a transfer finished with the lid closed. */
static bool held, closed, dark, battery_ok;
static u64 poll_at, battery_at;
static bool repeating;

static void set_hold(bool on)
{
    if (held == on) return;
    if (on && !aptIsSleepAllowed()) return; /* another owner */
    held = on;
    app_log("download: lid hold %s", on ? "on" : "off");
    aptSetSleepAllowed(!on);
}

bool download_power_held(void) { return held; }

static bool power_ok(void)
{
    u8 level = 0;
    bool plugged = false;
    return (R_SUCCEEDED(PTMU_GetBatteryLevel(&level)) && level > 1) ||
           (R_SUCCEEDED(PTMU_GetAdapterState(&plugged)) && plugged);
}

static void backlights(bool enable)
{
    if (dark == !enable || R_FAILED(gspLcdInit())) return;
    Result rc = enable ? GSPLCD_PowerOnBacklight(GSPLCD_SCREEN_BOTH)
                       : GSPLCD_PowerOffBacklight(GSPLCD_SCREEN_BOTH);
    gspLcdExit();
    if (R_SUCCEEDED(rc)) dark = !enable;
    app_log("download: backlights %s %08lx", enable ? "on" : "off", (unsigned long)rc);
}

/* The MCU plays this sequence on its own, including during sleep.
 * 32 frames x 40 ticks / 512 Hz = 2.5 s. Two green frames make one pulse.
 * On an open console a single pulse is enough. Never touch the power LED. */
static bool led_pattern(bool green, bool repeat)
{
    /* libctru 2.7.0 uses the legacy field names. Both APIs send
     * the same four animation bytes and three 32-byte RGB arrays. */
#if defined(ANI3DS_TEST_LEGACY_MCU) || (defined(__3DS__) && !__has_include(<3ds/services/mcu_common.h>))
    InfoLedPattern p = {0};
    p.delay = 39;
    p.loopDelay = repeat ? 0 : 0xff;
#else
    MCU_InfoLedPattern p = {0};
    p.animation.ticksPerFrame = 39; /* hardware stores ticks minus one */
    p.animation.numLastFrameRepeats = repeat ? 0 : 0xff;
#endif
    if (green) p.greenPattern[0] = p.greenPattern[1] = 255;
    Result rc = mcuHwcInit();
    if (R_SUCCEEDED(rc)) {
        rc = MCUHWC_SetInfoLedPattern(&p);
        mcuHwcExit();
    }
    app_log("download: green LED %s %08lx",
            repeat ? "repeat" : green ? "once" : "off", (unsigned long)rc);
    return R_SUCCEEDED(rc);
}

void download_power_reset(void)
{
    poll_at = battery_at = 0;
    if (repeating && led_pattern(false, false)) repeating = false;
    closed = false;
    backlights(true);
    set_hold(false);
}

bool download_power_tick(bool active, bool completed, bool allow_lid, bool blink)
{
    bool want = active && allow_lid;
    if (!want && !completed && !held && !dark && !closed && !repeating) return false;
    u64 now = osGetTime();
    if (completed || now >= battery_at) {
        battery_ok = power_ok();
        battery_at = now + 5000;
    }
    if (now >= poll_at || completed || (!want && held)) {
        u8 open = 1;
        if (R_FAILED(PTMU_GetShellState(&open))) {
            download_power_reset();
            return false;
        }
        if (closed != !open) app_log("download: lid %s", open ? "open" : "closed");
        closed = !open;
        poll_at = now + 100;
        backlights(open != 0);
    }
    if (repeating && (!closed || !blink || !battery_ok || active) &&
        led_pattern(false, false)) repeating = false;
    if (completed && blink && battery_ok)
        repeating = led_pattern(true, closed) && closed;
    set_hold(battery_ok && want);
    return closed;
}
