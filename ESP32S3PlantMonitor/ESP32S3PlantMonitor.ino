#include <Arduino.h>

#include "Config.h"
#include "Led.h"
#include "Sensors.h"
#include "Firebase.h"
#include <WiFi.h>
unsigned long lastSensorSend = 0;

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

// The board has no screen; health is only logged and (later) published.
enum class PlantState { HEALTHY, MODERATE_STRESSED, HIGH_STRESSED };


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
        digitalWrite(RELAY_PUMP_PIN, LOW);
        return;
    }
    Serial.printf("[pump] ON for %d s -- requested by %s\n",
                  seconds, waterSourceName(source));

    digitalWrite(RELAY_PUMP_PIN, HIGH);
    delay(seconds * 1000UL);
    digitalWrite(RELAY_PUMP_PIN, LOW);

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


// The verdict the backend published. A failed read keeps whatever we had.
void pollHealth() {

    String slug = checkHealthState();

    if (slug == "" || slug == healthSlug) {
        return;
    }

    healthSlug = slug;

    Serial.printf("[health] %s\n", plantStateName(plantStateFromSlug(slug)));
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

    // Sensors
    while (!initSensors()) {
        Serial.println("Sensor initialization failed.");
        Serial.println("Retrying in 3 seconds...");
        setLED(255, 80, 0);
        delay(3000);
    }
    Serial.println("Sensors ready");

    // WiFi
    Serial.println("Connecting WiFi...");
    initWiFi();

    Serial.print("IP: ");
    Serial.println(WiFi.localIP().toString());

    lastSensorSend = millis() - SENSOR_INTERVAL;

}


void loop() {
    int pump_duration = 0;

    // WiFi
    if (!isWiFiConnected()) {
        setLED(255, 0, 0);
        initWiFi();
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

        SensorData data = readSensors();

        // Must run before the report
        updateDryClock(data.soilMoisture);
        haveReading = true;

        logSensorReport(data);

        // Blue LED while sending
        setLED(0, 0, 255);
        sendSensorData(data);
        setLED(0, 0, 0);
        lastSensorSend = millis();
    }

    // Health
    pollHealth();

    delay(LOOP_INTERVAL);
}
