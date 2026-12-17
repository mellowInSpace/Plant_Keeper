#ifndef SENSORS_H
#define SENSORS_H

#include <Arduino.h>
#include "Plants.h"

// One shared air/environment reading (DHT temp/humidity + float switch).
// pressure is unused with a DHT (stays 0); kept so the struct/schema is stable.
struct EnvReading {
    float temperature;
    float humidity;
    float pressure;
    bool  waterTankEmpty;
    bool  airSensorOk;      // false after DHT_FAULT_STREAK consecutive bad reads
};

bool initSensors();

EnvReading readEnvironment();

// Calibrated soil moisture % for one plant; `raw` returns the raw ADC value.
float readPlantMoisture(const PlantConfig& plant, int& raw);

// True if a raw ADC value is pinned to a rail -> the soil sensor is
// disconnected or shorted (not a believable moisture reading).
bool soilRawFault(int raw);

bool isWaterTankEmpty();

#endif
