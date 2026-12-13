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
#define DEVICE_NAME     "P.I.X.A.L."  // shown in the serial log
#define DEVICE_HOSTNAME "PIXAL"        // WiFi hostname: no dots (a DNS label)

// --- Pins (classic ESP32 / WROOM-32) ------------------------------------
// Soil-sensor pins live in the plant table (Plants.cpp); all on ADC1
// (GPIO 32-39) so they keep working while WiFi is on. NOTE: GPIO 6-11 are
// reserved for the flash chip on this board and must never be used.

// The classic ESP32 DevKit has no onboard RGB LED. This drives an OPTIONAL
// external NeoPixel; with nothing attached the status colors just stay dark.
#define LED_PIN          13

// Two pumps, one per watering cycle (see CYCLES[] in Plants.cpp)
#define PUMP_A_PIN       25   // Cycle A "moist": lychee + monstera
#define PUMP_B_PIN       26   // Cycle B "dry":   poinsettia x2

#define WATER_LEVEL_PIN  27   // float switch, LOW = tank empty

#define I2C_SDA          21   // BME280 (shared air temperature + humidity)
#define I2C_SCL          22

// --- Shared environment comfort band (all plants share one air sensor) --
#define TEMP_MIN         12.0   // degrees C
#define TEMP_MAX         35.0

// --- Watering -----------------------------------------------------------
// Per-plant moisture thresholds live in the plant table (Plants.cpp).
// These are the shared pump settings.
#define WATERING_PUMP_SECONDS 2    // default run if a request gives no duration
#define PUMP_MIN_SECONDS      1
#define PUMP_MAX_SECONDS     30

// --- Watering safety caps (per cycle, enforced on EVERY pump run) --------
// Backstop against a stuck sensor, a bug, or an abusive Firebase trigger
// overwatering a plant or draining the reservoir. Counters live in flash, so
// they survive reboots. The values below are bench-test friendly; TIGHTEN for
// the real 3-month run -- suggested DAILY_CAP_SECONDS 30-60, MIN_WATER_GAP_SEC
// 1800-3600. Tune the cap to your pump's flow rate and reservoir size.
#define DAILY_CAP_SECONDS   120      // max total pump-seconds per cycle per rolling 24 h
#define MIN_WATER_GAP_SEC    60UL    // min seconds between waterings of one cycle

// Local time zone for timestamps. Accounts for Germany's DST rules
#define TZ_GERMANY "CET-1CEST,M3.5.0,M10.5.0/3"

// --- Network resilience -------------------------------------------------
// WiFi connect attempts are time-bounded so a down network never freezes the
// board; the control loop keeps running offline and retries periodically.
#define WIFI_CONNECT_TIMEOUT_MS 20000UL  // give up a connect attempt after 20 s
#define WIFI_RETRY_INTERVAL     30000UL  // wait 30 s between reconnect attempts
#define FIREBASE_TIMEOUT_MS      4000    // per HTTP request (connect + read)

// Hardware watchdog: reboot if the loop ever hangs. Must exceed the longest
// blocking call (a pump run, PUMP_MAX_SECONDS).
#define WATCHDOG_TIMEOUT_S         60

// --- Timing -------------------------------------------------------------
// Real deployment uses 30 min (Phase 3). Kept short here for bench testing.
#define SENSOR_INTERVAL  30000UL      // 30 s  (-> 1800000UL = 30 min later)

// How often to poll Firebase for a manual pump request
#define PUMP_POLL_INTERVAL 10000UL    // 10 s

// How long each loop iteration pauses before polling again
#define LOOP_INTERVAL    2000UL

#endif
