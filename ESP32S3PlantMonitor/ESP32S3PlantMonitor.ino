#include <Arduino.h>
#include <esp_task_wdt.h>

#include "Config.h"
#include "Plants.h"
#include "Led.h"
#include "Sensors.h"
#include "Firebase.h"
#include "Watering.h"
#include <WiFi.h>

// ---------------------------------------------------------------------------
// Phase 1: the firmware "core".
//
// This reads all four plants and the shared air sensor, publishes everything
// to Firebase, and runs either pump on a manual request from the dashboard.
// It does NOT yet decide on its own when to water -- the cross-plant
// arbitration and safety logic (including the daily water cap) come in Phase 2.
//
// Resilience: sensing always runs, even with no WiFi; network work is
// best-effort and time-bounded, and a hardware watchdog reboots on any hang.
// ---------------------------------------------------------------------------

unsigned long lastSensorSend = 0;
unsigned long lastPumpPoll   = 0;
unsigned long lastWifiTry    = 0;

// Static config + stale-trigger clearing, done once after the first time we
// get online (which may be later than boot if WiFi starts down).
bool bootSyncDone = false;


int clampDuration(int seconds) {
    if (seconds < PUMP_MIN_SECONDS) return PUMP_MIN_SECONDS;
    if (seconds > PUMP_MAX_SECONDS) return PUMP_MAX_SECONDS;
    return seconds;
}


// Runs one cycle's pump, blocking. Every run passes through the safety caps
// (minimum gap + daily volume budget) and refuses on an empty tank.
void runPump(int cycleIndex, int requestedSeconds) {

    const CycleConfig& cycle = CYCLES[cycleIndex];

    int seconds = clampDuration(requestedSeconds);

    // Safety caps first -- may block, or trim to the remaining daily budget.
    const char* reason;
    seconds = allowedWaterSeconds(cycleIndex, seconds, reason);
    if (seconds <= 0) {
        Serial.printf("[pump %s] SKIPPED -- %s\n", cycle.id, reason);
        return;
    }

    if (isWaterTankEmpty()) {
        Serial.printf("[pump %s] BLOCKED -- water tank is empty\n", cycle.id);
        digitalWrite(cycle.pumpPin, LOW);
        return;
    }

    Serial.printf("[pump %s] ON for %d s (%s) -- %s\n",
                  cycle.id, seconds, reason, cycle.name);

    digitalWrite(cycle.pumpPin, HIGH);
    delay(seconds * 1000UL);
    digitalWrite(cycle.pumpPin, LOW);

    Serial.printf("[pump %s] OFF\n", cycle.id);

    recordWatering(cycleIndex, seconds);
}


// Dashboard-driven watering: if a cycle's pump trigger is set, clear it and
// run that pump. (Automatic, sensor-driven watering is Phase 2.)
void handleManualPumps() {

    for (int i = 0; i < NUM_CYCLES; i++) {
        int duration = 0;
        if (checkCyclePump(CYCLES[i], duration)) {
            clearCycleTrigger(CYCLES[i]);
            runPump(i, duration);
        }
    }
}


// One full scan: read the air, read every plant, log it, and publish when
// online. Reading always happens so the board keeps working offline.
void scanAndPublish() {

    bool online = isWiFiConnected();

    Serial.println();
    Serial.printf("---------------- SCAN (%s) ----------------\n",
                  online ? "online" : "OFFLINE");

    EnvReading env = readEnvironment();
    Serial.printf("Air   : %.1f C   %.0f %%RH   %.1f hPa   tank: %s\n",
                  env.temperature, env.humidity, env.pressure,
                  env.waterTankEmpty ? "EMPTY" : "ok");
    if (online) publishEnvironment(env);

    for (int i = 0; i < NUM_PLANTS; i++) {
        int raw;
        float moisture = readPlantMoisture(PLANTS[i], raw);

        Serial.printf("  %-13s %5.1f %%  (raw %4d, cycle %s)\n",
                      PLANTS[i].name, moisture, raw, CYCLES[PLANTS[i].cycle].id);

        if (online) publishPlantLive(PLANTS[i], moisture, raw);
    }

    Serial.println("-------------------------------------------");
}


// Publish each plant's static config and clear any stale pump triggers, so a
// leftover "true" in Firebase can't fire a pump. Runs once, after first online.
void bootSync() {
    for (int i = 0; i < NUM_PLANTS; i++) {
        publishPlantConfig(PLANTS[i]);
    }
    for (int i = 0; i < NUM_CYCLES; i++) {
        clearCycleTrigger(CYCLES[i]);
    }
    bootSyncDone = true;
    Serial.println("[sync] plant config published, pump triggers cleared");
}


void startWatchdog() {
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    esp_task_wdt_config_t wdt = {
        .timeout_ms    = WATCHDOG_TIMEOUT_S * 1000,
        .idle_core_mask = 0,
        .trigger_panic = true,
    };
    esp_task_wdt_init(&wdt);
#else
    esp_task_wdt_init(WATCHDOG_TIMEOUT_S, true);
#endif
    esp_task_wdt_add(NULL);
}


void setup() {

    Serial.begin(115200);
    delay(1000);
    Serial.println();
    Serial.println(DEVICE_NAME);

    startWatchdog();

    initLED();
    initWatering();   // load persisted per-cycle water counters

    // Both pumps off
    pinMode(PUMP_A_PIN, OUTPUT);
    digitalWrite(PUMP_A_PIN, LOW);
    pinMode(PUMP_B_PIN, OUTPUT);
    digitalWrite(PUMP_B_PIN, LOW);

    // Sensors. Keep retrying, but feed the watchdog so a missing BME280 shows a
    // clear, repeating message instead of silently rebooting in a loop.
    while (!initSensors()) {
        Serial.println("Sensor initialization failed. Retrying in 3 seconds...");
        setLED(255, 80, 0);
        esp_task_wdt_reset();
        delay(3000);
    }
    Serial.println("Sensors ready");

    // WiFi is best-effort; if it's down we still run and retry in the loop.
    Serial.println("Connecting WiFi...");
    if (initWiFi()) {
        Serial.print("IP: ");
        Serial.println(WiFi.localIP().toString());
    } else {
        Serial.println("Booting offline -- will sync when WiFi returns.");
    }

    lastSensorSend = millis() - SENSOR_INTERVAL;
}


void loop() {

    esp_task_wdt_reset();

    // Best-effort WiFi: retry on an interval, but never block the loop waiting.
    if (!isWiFiConnected() && millis() - lastWifiTry >= WIFI_RETRY_INTERVAL) {
        lastWifiTry = millis();
        initWiFi();
    }

    // One-time sync once we're online (handles an offline boot too).
    if (isWiFiConnected() && !bootSyncDone) {
        bootSync();
    }

    // Manual pump requests (only meaningful online), polled on an interval.
    if (isWiFiConnected() && millis() - lastPumpPoll >= PUMP_POLL_INTERVAL) {
        lastPumpPoll = millis();
        handleManualPumps();
    }

    // Scan always runs; publishing happens only when online.
    if (millis() - lastSensorSend >= SENSOR_INTERVAL) {
        lastSensorSend = millis();
        setLED(0, 0, 255);
        scanAndPublish();
        setLED(0, 0, 0);
    }

    delay(LOOP_INTERVAL);
}
