#ifndef SENSORS_H
#define SENSORS_H

#include <Arduino.h>
#include "Plants.h"

// One shared air/environment reading (BME280 + float switch).
struct EnvReading {
    float temperature;
    float humidity;
    float pressure;
    bool  waterTankEmpty;
};

bool initSensors();

EnvReading readEnvironment();

// Calibrated soil moisture % for one plant; `raw` returns the raw ADC value.
float readPlantMoisture(const PlantConfig& plant, int& raw);

bool isWaterTankEmpty();

#endif
