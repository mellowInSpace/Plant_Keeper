#include "Sensors.h"
#include "Config.h"
#include <Wire.h>
#include <Adafruit_BME280.h>

Adafruit_BME280 bme;

bool initSensors() {
    Serial.println("[init] I2C...");
    Wire.begin(I2C_SDA, I2C_SCL);

    Serial.println("[init] BME280...");
    if (bme.begin(0x76, &Wire)) {
        Serial.println("BME280 found at 0x76");
    } else if (bme.begin(0x77, &Wire)) {
        Serial.println("BME280 found at 0x77");
    } else {
        Serial.println("BME280 not found!");
        return false;
    }

    Serial.println("[init] soil sensors + float...");
    analogReadResolution(12);
    for (int i = 0; i < NUM_PLANTS; i++) {
        analogSetPinAttenuation(PLANTS[i].adcPin, ADC_11db);
    }
    pinMode(WATER_LEVEL_PIN, INPUT_PULLUP);

    return true;
}

EnvReading readEnvironment() {
    EnvReading env;
    env.temperature    = bme.readTemperature();
    env.humidity       = bme.readHumidity();
    env.pressure       = bme.readPressure() / 100.0;
    env.waterTankEmpty = isWaterTankEmpty();
    return env;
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
