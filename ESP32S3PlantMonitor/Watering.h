#ifndef WATERING_H
#define WATERING_H

#include <Arduino.h>
#include "Plants.h"

// Per-cycle watering safety caps: a minimum gap between waterings and a daily
// (rolling 24 h) total-volume cap, both persisted to flash so they survive a
// reboot. Enforced on every pump run, manual or automatic.

void initWatering();   // load persisted counters at boot

// How many seconds this cycle may actually run right now: <= requested, trimmed
// to the remaining daily budget, or 0 if blocked (min gap / cap reached).
// `reason` is set to a short string for logging.
int allowedWaterSeconds(int cycleIndex, int requestedSeconds, const char*& reason);

// Record that a cycle just ran its pump for `seconds`, and persist.
void recordWatering(int cycleIndex, int seconds);

// Reporting getters: when this cycle last watered (seconds, 0 = never) and how
// many pump-seconds it has used in the current rolling-24 h budget window.
unsigned long lastWateredEpoch(int cycleIndex);
int           secondsUsedToday(int cycleIndex);

#endif
