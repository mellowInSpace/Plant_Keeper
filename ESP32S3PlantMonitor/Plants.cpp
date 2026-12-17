#include "Plants.h"
#include "Config.h"

// SINGLE SOURCE OF TRUTH for plant care.
//
// Thresholds are starting points from species care guides; calibrate the
// soilDryRaw / soilWetRaw endpoints to your own pots in Step 3, then tune the
// percentages over the first week.
//
//   id             name            pin  cycle          dryRaw wetRaw  crit trig safe ceil
const PlantConfig PLANTS[NUM_PLANTS] = {
    { "lychee-1",     "Lychee",       32, CYCLE_A_MOIST, 2491,  898,    35,  45,  75,  85 },
    { "monstera-1",   "Monstera",     33, CYCLE_A_MOIST, 2505,  925,    25,  35,  65,  75 },
    { "poinsettia-1", "Poinsettia 1", 34, CYCLE_B_DRY,   2493,  884,    20,  30,  60,  70 },
    { "poinsettia-2", "Poinsettia 2", 35, CYCLE_B_DRY,   2486,  873,    20,  30,  60,  70 },
};

const CycleConfig CYCLES[NUM_CYCLES] = {
    { "a_moist", "Moist (lychee + monstera)", PUMP_A_PIN },
    { "b_dry",   "Dry (poinsettias)",         PUMP_B_PIN },
};
