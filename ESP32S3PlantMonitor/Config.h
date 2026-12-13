#ifndef CONFIG_H
#define CONFIG_H

// WiFi credentials should be in Secrets.h
#if __has_include("Secrets.h")
  #include "Secrets.h"
#else
  #error "Secrets.h is missing -- copy Secrets.example.h to Secrets.h and put your WiFi details in it"
#endif

// Firebase
#define FIREBASE_URL \
  "https://plant-health-monitor-esp32-default-rtdb.europe-west1.firebasedatabase.app"

// Device identity
#define DEVICE_NAME     "P.I.X.A.L."  // shown on the display and serial log
#define DEVICE_HOSTNAME "PIXAL"        // WiFi hostname: no dots (a DNS label)

#define PLANT_ID "basil-1"

// Pins
#define LED_PIN 48
#define ADC_PIN 1
#define RELAY_PUMP_PIN 2
// GPIO 4 was the grow-light relay; freed up here, reused as pump #2 in Phase 1
#define WATER_LEVEL_PIN 5

#define I2C_SDA 8
#define I2C_SCL 9

// Display
#define TFT_CS    10
#define TFT_DC     7
#define TFT_RST    6
#define TFT_MOSI  11
#define TFT_SCK   12
#define TFT_MISO  13

// Soil moisture calibration
#define SOIL_DRY 2650
#define SOIL_WET 950

// Comfortable ranges for the plant
#define MOISTURE_HEALTHY_MIN  40.0   // %
// Basil base temp ~10.9-12.1 C, optimal MDT 32.6-35.5 C: doi.org/10.1371/journal.pone.0294905
#define TEMP_MIN              12.0   // degrees C
#define TEMP_MAX              35.0

// Watering. THIS FILE IS THE SINGLE SOURCE OF TRUTH
#define WATERING_THRESHOLD    40.0
#define WATERING_PUMP_SECONDS 2

// Standalone fallback watering
#define FALLBACK_ENABLED  1
#define FALLBACK_GRACE_MS 180000UL   // 3 minutes of unbroken dryness

// Local time zone for timestamps. Accounts for Germany's DST rules
#define TZ_GERMANY "CET-1CEST,M3.5.0,M10.5.0/3"

// Timing
#define SENSOR_INTERVAL 30000UL

// Display
#define SENSOR_SCREEN_MS 8000UL
#define SCAN_SCREEN_MS 1500UL
#define LOOP_INTERVAL 2000UL

#endif