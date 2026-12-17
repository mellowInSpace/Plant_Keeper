#include "Sensors.h"
#include "Config.h"
#include <DHT.h>
#include <math.h>

DHT dht(DHT_PIN, DHT_TYPE);

bool initSensors() {
    // Soil sensors (ADC) + float switch.
    analogReadResolution(12);
    for (int i = 0; i < NUM_PLANTS; i++) {
        analogSetPinAttenuation(PLANTS[i].adcPin, ADC_11db);
    }
    pinMode(WATER_LEVEL_PIN, INPUT_PULLUP);

    Serial.println("[init] DHT temperature/humidity sensor...");
    dht.begin();
    delay(2000);  // DHT needs ~1-2 s after power-up before its first valid read

    for (int i = 0; i < 3; i++) {
        if (!isnan(dht.readTemperature())) {
            Serial.println("DHT found.");
            return true;
        }
        Serial.println("  waiting for DHT...");
        delay(2200);  // a DHT22 allows a new read only about every 2 s
    }
    Serial.println("DHT not responding -- check wiring: + to 3V3, - to GND, OUT to D4");
    return false;
}

EnvReading readEnvironment() {
    // Keep the last good reading so an occasional failed DHT read (which returns
    // NaN) doesn't publish garbage or leave a hole in the history.
    static float lastTemp = 20.0f;
    static float lastHum  = 50.0f;

    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t)) lastTemp = t;
    if (!isnan(h)) lastHum  = h;

    // Track consecutive total failures so a genuinely dead/unplugged DHT is
    // reported, while an occasional single NaN (normal) is not.
    static int failStreak = 0;
    if (isnan(t) && isnan(h)) failStreak++;
    else                      failStreak = 0;

    EnvReading env;
    env.temperature    = lastTemp;
    env.humidity       = lastHum;
    env.pressure       = 0.0f;   // the DHT has no pressure sensor
    env.waterTankEmpty = isWaterTankEmpty();
    env.airSensorOk    = (failStreak < DHT_FAULT_STREAK);
    return env;
}

bool soilRawFault(int raw) {
    return raw <= SOIL_RAW_FAULT_LOW || raw >= SOIL_RAW_FAULT_HIGH;
}

// Linear map between this sensor's dry and wet raw endpoints, clamped 0-100.
float readPlantMoisture(const PlantConfig& plant, int& raw) {
    raw = analogRead(plant.adcPin);

    int span = plant.soilDryRaw - plant.soilWetRaw;
    if (span == 0) {
        // Misconfigured calibration -- avoid dividing by zero.
        return 0.0f;
    }

    float moisture = ((float)(plant.soilDryRaw - raw) / (float)span) * 100.0f;
    return constrain(moisture, 0.0f, 100.0f);
}

bool isWaterTankEmpty() {
    return digitalRead(WATER_LEVEL_PIN) == LOW;
}
