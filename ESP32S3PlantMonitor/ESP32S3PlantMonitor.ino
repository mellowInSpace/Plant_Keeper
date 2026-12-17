#include <Arduino.h>
#include <esp_task_wdt.h>
#include <Preferences.h>

#include "Config.h"
#include "Plants.h"
#include "Led.h"
#include "Sensors.h"
#include "Firebase.h"
#include "Watering.h"
#include <WiFi.h>

// ---------------------------------------------------------------------------
// Firmware core.
//
// Reads all four plants + the shared air sensor, publishes readings, per-cycle
// watering status and any sensor faults to Firebase, and waters either pump:
//   - automatically from the soil readings (autoWaterCheck, when
//     AUTO_WATER_ENABLED), and
//   - on a manual request from the dashboard.
// A dashboard master switch (/control/enabled) can stop all watering remotely.
//
// Resilience: sensing + autonomous watering always run, even with no WiFi;
// network work is best-effort and time-bounded; the safety caps work offline;
// and a hardware watchdog reboots on any hang.
// ---------------------------------------------------------------------------

unsigned long lastSensorSend = 0;
unsigned long lastPumpPoll   = 0;
unsigned long lastWifiTry    = 0;

// Static config + stale-trigger clearing, done once after the first time we
// get online (which may be later than boot if WiFi starts down).
bool bootSyncDone = false;

// Dashboard master switch. Mirrors /control/enabled, cached to flash so a STOP
// survives reboots and WiFi drops. When false, ALL watering is blocked (auto +
// manual) but sensing and reporting continue.
Preferences controlPrefs;
bool systemEnabled = true;


int clampDuration(int seconds) {
    if (seconds < PUMP_MIN_SECONDS) return PUMP_MIN_SECONDS;
    if (seconds > PUMP_MAX_SECONDS) return PUMP_MAX_SECONDS;
    return seconds;
}


// Runs one cycle's pump, blocking. Every run passes through the safety caps
// (minimum gap + daily volume budget) and refuses on an empty tank.
void runPump(int cycleIndex, int requestedSeconds) {

    const CycleConfig& cycle = CYCLES[cycleIndex];

    // Dashboard master stop: one choke point that blocks every watering path.
    if (!systemEnabled) {
        Serial.printf("[pump %s] BLOCKED -- system stopped from dashboard\n", cycle.id);
        digitalWrite(cycle.pumpPin, LOW);
        return;
    }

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


// Read the dashboard master switch (/control/enabled), cache any change to
// flash so a STOP survives reboots/WiFi loss, and publish what the board is
// actually doing back to /control/boardState so you can confirm it from away.
void pollControl() {
    bool val = checkSystemEnabled(systemEnabled);  // keep last-known on read fail
    if (val != systemEnabled) {
        systemEnabled = val;
        controlPrefs.putBool("enabled", systemEnabled);
        Serial.printf("[control] system %s from dashboard\n",
                      systemEnabled ? "ENABLED" : "STOPPED");
    }
    publishBoardState(systemEnabled ? "running" : "stopped");
}


// --- TEMPORARY bench test for pump bring-up -------------------------------
// Type 'a' or 'b' in the Serial Monitor to pulse that cycle's pump for 2 s.
// This toggles the relay DIRECTLY and bypasses the watering safety caps, so it
// tests hardware only. REMOVE once dashboard/auto watering is verified.
void handleSerialPumpTest() {
    if (!Serial.available()) return;
    char c = Serial.read();

    int pin;
    const char* label;
    if (c == 'a' || c == 'A')      { pin = PUMP_A_PIN; label = "A (lychee + monstera)"; }
    else if (c == 'b' || c == 'B') { pin = PUMP_B_PIN; label = "B (poinsettias)"; }
    else return;  // ignore newlines and any other keys

    Serial.printf("[BENCH] pump %s ON for 4 s\n", label);
    digitalWrite(pin, HIGH);
    for (int i = 0; i < 4; i++) { esp_task_wdt_reset(); delay(1000); }
    digitalWrite(pin, LOW);
    Serial.printf("[BENCH] pump %s OFF\n", label);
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
    esp_task_wdt_reset();  // publishing can block on slow TLS; keep the dog fed

    for (int i = 0; i < NUM_PLANTS; i++) {
        int raw;
        float moisture = readPlantMoisture(PLANTS[i], raw);
        const char* fault = soilRawFault(raw) ? "sensor" : "";

        Serial.printf("  %-13s %5.1f %%  (raw %4d, cycle %s)%s\n",
                      PLANTS[i].name, moisture, raw, CYCLES[PLANTS[i].cycle].id,
                      fault[0] ? "  <-- SENSOR FAULT" : "");

        if (online) publishPlantLive(PLANTS[i], moisture, raw, fault);
        esp_task_wdt_reset();
    }

    // Per-cycle status: when each pump last watered + budget used today.
    for (int i = 0; i < NUM_CYCLES; i++) {
        if (online) publishCycleStatus(CYCLES[i], lastWateredEpoch(i),
                                       secondsUsedToday(i));
        esp_task_wdt_reset();
    }

    Serial.println("-------------------------------------------");
}


// --- Autonomous watering brain (Phase 2) ----------------------------------
// For each cycle (= one pump shared by its plants): if any plant on it has
// dropped below its triggerLow ("wants water") AND no plant on it is at its
// hardCeiling ("a wet sibling would be overwatered"), run that pump one dose.
// runPump() then applies the safety caps (min gap + daily budget) and the
// empty-tank check, so even a stuck sensor can't pump non-stop. Fully offline.
void autoWaterCheck() {
    for (int c = 0; c < NUM_CYCLES; c++) {
        bool wantsWater  = false;   // someone on this cycle is thirsty
        bool siblingFull = false;   // someone on this cycle is at its ceiling

        for (int i = 0; i < NUM_PLANTS; i++) {
            if (PLANTS[i].cycle != c) continue;
            int raw;
            float m = readPlantMoisture(PLANTS[i], raw);
            if (m <  PLANTS[i].triggerLow)  wantsWater  = true;
            if (m >= PLANTS[i].hardCeiling) siblingFull = true;
        }

        if (wantsWater && !siblingFull) {
            Serial.printf("[auto] cycle %s: a plant is below trigger -> watering\n",
                          CYCLES[c].id);
            runPump(c, WATERING_PUMP_SECONDS);
        } else if (wantsWater && siblingFull) {
            Serial.printf("[auto] cycle %s: thirsty plant, but a sibling is full -- holding\n",
                          CYCLES[c].id);
        }
    }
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
    // The Arduino core (3.x+) already starts the Task Watchdog, so RECONFIGURE
    // its timeout rather than calling init again -- init errors with "TWDT
    // already initialized" and leaves the short default timeout in place, which
    // then reboots the board mid-WiFi-connect.
    esp_task_wdt_config_t wdt = {
        .timeout_ms     = WATCHDOG_TIMEOUT_S * 1000,
        .idle_core_mask = 0,
        .trigger_panic  = true,
    };
    esp_task_wdt_reconfigure(&wdt);
#else
    esp_task_wdt_init(WATCHDOG_TIMEOUT_S, true);
#endif
    esp_task_wdt_add(NULL);
}


void setup() {

    Serial.begin(9600);   // 9600 is rock-solid on this board; 115200 garbled
    delay(1000);
    Serial.println();
    Serial.println(DEVICE_NAME);

    startWatchdog();

    initLED();
    initWatering();   // load persisted per-cycle water counters

    // Restore the dashboard master switch from flash (default enabled).
    controlPrefs.begin("control", false);
    systemEnabled = controlPrefs.getBool("enabled", true);
    Serial.printf("[control] system starts %s\n",
                  systemEnabled ? "ENABLED" : "STOPPED");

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

    // TEMP: pump bench test over serial ('a' / 'b'). Remove after bring-up.
    handleSerialPumpTest();

    // Best-effort WiFi: retry on an interval, but never block the loop waiting.
    if (!isWiFiConnected() && millis() - lastWifiTry >= WIFI_RETRY_INTERVAL) {
        lastWifiTry = millis();
        initWiFi();
    }

    // One-time sync once we're online (handles an offline boot too).
    if (isWiFiConnected() && !bootSyncDone) {
        bootSync();
    }

    // Dashboard polling (only meaningful online), on an interval: first the
    // master switch, then any manual pump request.
    if (isWiFiConnected() && millis() - lastPumpPoll >= PUMP_POLL_INTERVAL) {
        lastPumpPoll = millis();
        pollControl();
        handleManualPumps();
    }

    // Scan always runs; publishing happens only when online.
    if (millis() - lastSensorSend >= SENSOR_INTERVAL) {
        lastSensorSend = millis();
        setLED(0, 0, 255);
        scanAndPublish();
#if AUTO_WATER_ENABLED
        autoWaterCheck();
#endif
        setLED(0, 0, 0);
    }

    delay(LOOP_INTERVAL);
}
