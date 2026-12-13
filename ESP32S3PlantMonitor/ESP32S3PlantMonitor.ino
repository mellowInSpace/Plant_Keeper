#include <Arduino.h>

#include "Config.h"
#include "Led.h"
#include "Sensors.h"
#include "Firebase.h"
#include "Display.h"
#include <WiFi.h>
unsigned long lastSensorSend = 0;
Display display;

// What Firebase said about the pump on the most recent poll.
// This is for the serial log
bool lastPumpTrigger = false;

// Who last asked for water, so the log can say what is actually in charge.
enum class WaterSource { NONE, REMOTE, FALLBACK };

WaterSource lastWaterSource = WaterSource::NONE;
unsigned long lastWaterMs = 0;

// When the soil first dropped below WATERING_THRESHOLD and stayed there
unsigned long dryStartMs = 0; // 0 means "not currently dry"

// When the board last saw someone else set the pump flag.
// Proof the backend is alive (0 means it's not)
unsigned long lastRemoteMs = 0;

// False until this session has actually measured the soil.
bool haveReading = false;

String healthSlug = "";


PlantState plantStateFromSlug(const String& slug) {

    if (slug == "moderate_stress") {
        return PlantState::MODERATE_STRESSED;
    }

    if (slug == "high_stress") {
        return PlantState::HIGH_STRESSED;
    }

    return PlantState::HEALTHY;
}


const char* plantStateName(PlantState state) {

    if (state == PlantState::HEALTHY) {
        return "HEALTHY";
    }

    if (state == PlantState::MODERATE_STRESSED) {
        return "MODERATE STRESS";
    }

    return "HIGH STRESS";
}


// millis() since a recorded moment, in whole seconds
unsigned long secondsSince(unsigned long since) {
    return (millis() - since) / 1000UL;
}


const char* waterSourceName(WaterSource source) {

    if (source == WaterSource::REMOTE) {
        return "backend";
    }

    if (source == WaterSource::FALLBACK) {
        return "board fallback";
    }

    return "nothing yet";
}


// Runs the pump and blocks for the duration
void runPump(int seconds, WaterSource source) {
    if (isWaterTankEmpty()) {
        Serial.println("[pump] BLOCKED -- water tank is empty");
        display.showTankEmptyWarning(3000);
        digitalWrite(RELAY_PUMP_PIN, LOW);
        return;
    }
    Serial.printf("[pump] ON for %d s -- requested by %s\n",
                  seconds, waterSourceName(source));

    display.showPumping(seconds);

    digitalWrite(RELAY_PUMP_PIN, HIGH);
    display.updateFor(seconds * 1000UL);
    digitalWrite(RELAY_PUMP_PIN, LOW);

    display.clearOverride();
    Serial.println("[pump] OFF");

    lastWaterSource = source;
    lastWaterMs = millis();

    // restart fallback clock
    dryStartMs = 0;
}


// Tracks how long the soil has been below the threshold without a break
void updateDryClock(float moisture) {

    if (moisture >= WATERING_THRESHOLD) {
        dryStartMs = 0;
        return;
    }

    if (dryStartMs == 0) {
        dryStartMs = millis();
    }
}


// True once the soil has been dry longer than the backend had to react

bool fallbackDue() {

    if (!FALLBACK_ENABLED) {
        return false;
    }

    if (dryStartMs == 0) {
        return false;
    }

    return (millis() - dryStartMs) >= FALLBACK_GRACE_MS;
}


// The face follows the backend's verdict. A failed read leaves the last one up
// rather than reverting to a happy face the model never asked for.
void pollHealth() {

    String slug = checkHealthState();

    if (slug == "" || slug == healthSlug) {
        return;
    }

    healthSlug = slug;

    PlantState state = plantStateFromSlug(slug);

    display.setPlantState(state);

    Serial.printf("[health] %s\n", plantStateName(state));
}


void logSensorReport(const SensorData& data) {

    Serial.println();
    Serial.println("------------- READING -------------");
    Serial.printf("Temperature : %.1f C\n",   data.temperature);
    Serial.printf("Humidity    : %.1f %%\n",  data.humidity);
    Serial.printf("Pressure    : %.1f hPa\n", data.pressure);
    Serial.printf("Soil        : %.1f %% (raw ADC %d)\n",
                  data.soilMoisture, data.soilRaw);

    Serial.println("-----------------------------------");
    Serial.printf("State       : %s\n",
                  healthSlug == ""
                      ? "waiting for the backend"
                      : plantStateName(plantStateFromSlug(healthSlug)));
    Serial.println("-----------------------------------");
}



void setup() {

    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println(DEVICE_NAME);


    // LED
    initLED();

    // Relay
    pinMode(RELAY_PUMP_PIN, OUTPUT);
    digitalWrite(RELAY_PUMP_PIN, LOW);

    display.begin();
    display.showBoot("Display ready", true);

    // Sensors
    while (!initSensors()) {
        Serial.println("Sensor initialization failed.");
        Serial.println("Retrying in 3 seconds...");
        setLED(255, 80, 0);
        // Animates the startup bar while waiting, instead of freezing it
        display.showBoot(
            "Sensors not found",
            false
        );

        display.updateFor(3000);
    }
    display.showBoot(
        "Sensors ready",
        true
    );
    delay(500);
    // WiFi

    display.showBoot("Connecting WiFi...", true, false);
    initWiFi();

    // Fetch the IP address and format it into a string
    String ipStatus = "IP: " + WiFi.localIP().toString();

    // Display the IP on the screen and hold it long enough to read
    display.showBoot(ipStatus.c_str(), true);
    delay(1000);

    lastSensorSend = millis() - SENSOR_INTERVAL;

}


void loop() {
    int pump_duration = 0;

    // WiFi
    if (!isWiFiConnected()) {
        setLED(255, 0, 0);
        display.showConnecting();
        initWiFi();
        display.clearOverride();
    }


    bool pumpTriggered = checkPump(pump_duration);

    if (pumpTriggered && !haveReading) {
        firebaseRequest(
        "PUT",
        "/pump/trigger.json",
        "false");
        pumpTriggered = false;
    }

    if (pumpTriggered != lastPumpTrigger) {
        Serial.print("[pump] trigger is now ");
        Serial.println(pumpTriggered ? "TRUE" : "false");

        if (pumpTriggered) {
            lastRemoteMs = millis();
        }

        lastPumpTrigger = pumpTriggered;
    }

    if (pumpTriggered) {
        // Cleared first
        firebaseRequest(
        "PUT",
        "/pump/trigger.json",
        "false");
        runPump(pump_duration, WaterSource::REMOTE);
    }
    else if (fallbackDue()) {
        // The backend had its window and did nothing. Water anyway.
        Serial.printf(
            "[fallback] dry for %lu s with no backend response -- watering\n",
            secondsSince(dryStartMs));
        runPump(WATERING_PUMP_SECONDS, WaterSource::FALLBACK);
    }

    // Sensors every SENSOR_INTERVAL seconds
    if (
        millis() - lastSensorSend
        >= SENSOR_INTERVAL
    ) {
        Serial.println("Reading sensors...");

        // readSensors() only takes about 200 ms
        display.showScanning();
        display.updateFor(SCAN_SCREEN_MS);

        SensorData data = readSensors();

        // Must run before the report
        updateDryClock(data.soilMoisture);
        haveReading = true;

        logSensorReport(data);

        // Show what was just measured, then fall back to the face on its own.
        display.showSensors(data, SENSOR_SCREEN_MS);

        // Blue LED while sending
        setLED(0, 0, 255);
        sendSensorData(data);
        setLED(0, 0, 0);
        lastSensorSend = millis();
    }

    // Health
    pollHealth();

    display.setSystemStatus(lastSensorSend);
    // Keeps the screen animating instead of freezing on one frame.
    display.updateFor(LOOP_INTERVAL);
}
