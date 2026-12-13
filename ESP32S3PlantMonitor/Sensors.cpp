#include "Sensors.h"
#include "Config.h"
#include <Wire.h>
#include <Adafruit_BME280.h>

Adafruit_BME280 bme;

bool initSensors() {
    // I2C
    Serial.println("[init] I2C...");
    Wire.begin(I2C_SDA, I2C_SCL);

    // BME280
    Serial.println("[init] BME280...");
    // Try BME280 address 0x76
    if (bme.begin(0x76, &Wire)) {
        Serial.println("BME280 found at 0x76");
    }
    // Try 0x77
    else if (bme.begin(0x77, &Wire)) {
        Serial.println("BME280 found at 0x77");
    }
    else {
        Serial.println("BME280 not found!");
        return false;
    }

    // ADC
    Serial.println("[init] Soil/Water...");
    analogReadResolution(12);
    analogSetPinAttenuation(ADC_PIN, ADC_11db);
    pinMode(WATER_LEVEL_PIN, INPUT_PULLUP);

    return true;
}


// Soil moisture
float readSoilMoisture(int &raw) {
    raw = analogRead(ADC_PIN);
    float moisture =
        ((float)(SOIL_DRY - raw) /
         (float)(SOIL_DRY - SOIL_WET)) * 100.0;
    moisture = constrain(moisture, 0, 100);
    return moisture;
}

bool isWaterTankEmpty() {
    return digitalRead(WATER_LEVEL_PIN) == LOW;
}

// Read all sensors
SensorData readSensors() {
    SensorData data;
    data.temperature = bme.readTemperature();
    data.humidity = bme.readHumidity();
    data.pressure =
        bme.readPressure() / 100.0;
    data.soilMoisture =
        readSoilMoisture(data.soilRaw);
    data.waterTankEmpty = isWaterTankEmpty();

    return data;
}