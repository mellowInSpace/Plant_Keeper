#ifndef FIREBASE_H
#define FIREBASE_H

#include <Arduino.h>
#include "Sensors.h"
#include "Plants.h"

// Attempts to connect, time-bounded (WIFI_CONNECT_TIMEOUT_MS). Returns true if
// connected; the caller carries on regardless, so a down network never blocks.
bool initWiFi();

bool isWiFiConnected();

String firebaseRequest(
    const String& method,
    const String& path,
    const String& data = ""
);

// --- Publishing (board -> Firebase) ---
void publishPlantConfig(const PlantConfig& plant);   // static info, once at boot
void publishPlantLive(const PlantConfig& plant, float moisture, int raw,
                      const char* fault);            // fault = "" when healthy
void publishEnvironment(const EnvReading& env);
// Per-cycle status for the dashboard: when it last watered + budget used today.
void publishCycleStatus(const CycleConfig& cycle,
                        unsigned long lastWatered, int secondsUsedToday);
// What the board is actually doing ("running" / "stopped") -> /control/boardState.
void publishBoardState(const char* stateStr);

// --- Manual pump control (dashboard -> Firebase -> board) ---
bool checkCyclePump(const CycleConfig& cycle, int& duration);
void clearCycleTrigger(const CycleConfig& cycle);

// Dashboard master switch: reads /control/enabled. Returns defaultVal if the
// value is missing or the read fails, so a dropped network keeps the last state.
bool checkSystemEnabled(bool defaultVal);

#endif
