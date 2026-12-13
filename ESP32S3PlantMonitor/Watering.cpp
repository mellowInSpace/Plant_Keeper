#include "Watering.h"
#include "Config.h"
#include <Preferences.h>
#include <time.h>

static Preferences prefs;

struct CycleState {
    unsigned long windowStart;   // epoch when the current 24 h window began
    int           secondsUsed;   // pump-seconds used within the window
    unsigned long lastWater;     // epoch of the last watering
};

static CycleState state[NUM_CYCLES];

static unsigned long nowEpoch() {
    time_t t;
    time(&t);
    return (unsigned long)t;
}

// True once NTP has given us a real wall clock (timestamp after 2021-01-01).
// Without it the rolling window and gap can't be tracked, so we fail open.
static bool haveClock() {
    return nowEpoch() > 1609459200UL;
}

static void persist(int i) {
    String k = String("c") + i;
    prefs.putULong((k + "ws").c_str(), state[i].windowStart);
    prefs.putInt((k + "su").c_str(), state[i].secondsUsed);
    prefs.putULong((k + "lw").c_str(), state[i].lastWater);
}

void initWatering() {
    prefs.begin("watering", false);
    for (int i = 0; i < NUM_CYCLES; i++) {
        String k = String("c") + i;
        state[i].windowStart = prefs.getULong((k + "ws").c_str(), 0);
        state[i].secondsUsed = prefs.getInt((k + "su").c_str(), 0);
        state[i].lastWater   = prefs.getULong((k + "lw").c_str(), 0);
    }
}

// Start a fresh 24 h budget window if the current one has elapsed.
static void rollWindow(int i, unsigned long now) {
    if (state[i].windowStart == 0 || now - state[i].windowStart >= 86400UL) {
        state[i].windowStart = now;
        state[i].secondsUsed = 0;
        persist(i);
    }
}

int allowedWaterSeconds(int cycleIndex, int requestedSeconds, const char*& reason) {

    reason = "ok";

    if (requestedSeconds <= 0) {
        reason = "zero request";
        return 0;
    }

    // No wall clock -> can't track caps. Fail open (plants still need water);
    // the single-run clamp in runPump still bounds one pulse.
    if (!haveClock()) {
        reason = "no clock, caps skipped";
        return requestedSeconds;
    }

    unsigned long now = nowEpoch();
    rollWindow(cycleIndex, now);

    // Minimum gap between waterings
    if (state[cycleIndex].lastWater != 0 &&
        now - state[cycleIndex].lastWater < MIN_WATER_GAP_SEC) {
        reason = "too soon (min gap)";
        return 0;
    }

    // Daily volume budget
    int remaining = DAILY_CAP_SECONDS - state[cycleIndex].secondsUsed;
    if (remaining <= 0) {
        reason = "daily cap reached";
        return 0;
    }

    if (requestedSeconds > remaining) {
        reason = "trimmed to daily budget";
        return remaining;
    }

    return requestedSeconds;
}

void recordWatering(int cycleIndex, int seconds) {
    if (!haveClock()) {
        return;
    }
    unsigned long now = nowEpoch();
    rollWindow(cycleIndex, now);
    state[cycleIndex].secondsUsed += seconds;
    state[cycleIndex].lastWater = now;
    persist(cycleIndex);
}
