#ifndef PLANTS_H
#define PLANTS_H

#include <Arduino.h>

#define NUM_PLANTS  4
#define NUM_CYCLES  2

// Which watering cycle (= which pump) a plant belongs to.
// Unscoped on purpose so it can index CYCLES[] directly.
enum CycleId {
    CYCLE_A_MOIST = 0,   // lychee + monstera
    CYCLE_B_DRY   = 1    // poinsettia x2
};

// Static, per-plant configuration. This table is the single source of truth
// for plant care; nothing else hard-codes a threshold.
//
// Moisture thresholds are in calibrated percent (0 = dry endpoint,
// 100 = wet endpoint), ordered: criticalLow < triggerLow < safeHigh < hardCeiling.
//   criticalLow  -- emergency dry, the plant is suffering
//   triggerLow   -- "wants water"
//   safeHigh     -- comfortable ceiling; above this a sibling is near-critical-high
//   hardCeiling  -- never push past this (overwatering damage)
//
// soilDryRaw / soilWetRaw are this sensor's raw ADC endpoints, set during
// calibration (Step 3). The values below are placeholders -- replace per pot.
struct PlantConfig {
    const char* id;          // Firebase key, e.g. "lychee-1"
    const char* name;        // human label
    uint8_t     adcPin;      // soil-sensor pin (ADC1)
    CycleId     cycle;
    int         soilDryRaw;  // calibrate: raw reading in bone-dry soil
    int         soilWetRaw;  // calibrate: raw reading in freshly watered soil
    float       criticalLow;
    float       triggerLow;
    float       safeHigh;
    float       hardCeiling;
};

// A watering cycle = one pump shared by the plants assigned to it.
struct CycleConfig {
    const char* id;          // Firebase key, e.g. "a_moist"
    const char* name;        // human label
    uint8_t     pumpPin;
};

extern const PlantConfig PLANTS[NUM_PLANTS];
extern const CycleConfig CYCLES[NUM_CYCLES];

#endif
