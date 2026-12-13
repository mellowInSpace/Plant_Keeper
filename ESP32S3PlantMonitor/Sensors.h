#ifndef SENSORS_H
#define SENSORS_H

#include <Arduino.h>

struct SensorData {
    float temperature;
    float humidity;
    float pressure;
    float soilMoisture;
    int soilRaw;
    bool waterTankEmpty;

};

bool initSensors();

SensorData readSensors();
bool isWaterTankEmpty();

#endif