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

// Auth token appended as ?auth=... so a locked-down database still accepts the
// board. Defined in Secrets.h; defaulted empty here so it always compiles. An
// empty token sends no ?auth= and only works while the DB rules are public.
#ifndef FIREBASE_AUTH_TOKEN
#define FIREBASE_AUTH_TOKEN ""
#endif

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

// Air temperature + humidity sensor: DHT22 (white vented shell) or DHT11 (blue),
// a 3-pin module (+ / OUT / -). OUT is a single digital data line.
#define DHT_PIN          4      // sensor OUT -> GPIO4  (board label "D4")
#define DHT_TYPE         DHT22  // white shell = DHT22; if yours is blue, use DHT11

// --- Shared environment comfort band (all plants share one air sensor) --
#define TEMP_MIN         12.0   // degrees C
#define TEMP_MAX         35.0

// --- Fault detection ----------------------------------------------------
// A soil raw reading pinned to either rail isn't a real moisture value -- the
// sensor is disconnected or shorted. Report it as a fault instead of acting on
// it. (12-bit ADC range is 0..4095.)
#define SOIL_RAW_FAULT_LOW    40     // raw <= this: dead / shorted sensor
#define SOIL_RAW_FAULT_HIGH   4055   // raw >= this: disconnected / open sensor
// Consecutive failed DHT reads before the air sensor is flagged faulty.
#define DHT_FAULT_STREAK      5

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

// --- Autonomous watering (Phase 2) --------------------------------------
// When 1, the board decides on its own when to water, from the soil readings,
// with NO WiFi needed. Each sensor cycle it checks every plant; if one is below
// its triggerLow and no sibling on that same pump is at its hardCeiling, it runs
// that pump for one dose (WATERING_PUMP_SECONDS), bounded by the safety caps
// above. Leave this 0 until the pumps are bench-tested AND you have done a
// supervised multi-day soak test to tune the dose + thresholds -- then set it
// to 1 for the unattended run.
#define AUTO_WATER_ENABLED   0

// Local time zone for timestamps. Accounts for Germany's DST rules
#define TZ_GERMANY "CET-1CEST,M3.5.0,M10.5.0/3"

// --- Network resilience -------------------------------------------------
// WiFi connect attempts are time-bounded so a down network never freezes the
// board; the control loop keeps running offline and retries periodically.
#define WIFI_CONNECT_TIMEOUT_MS 20000UL  // give up a connect attempt after 20 s
#define WIFI_RETRY_INTERVAL     30000UL  // wait 30 s between reconnect attempts
#define FIREBASE_TIMEOUT_MS      8000    // per HTTP request (connect + read); TLS is slow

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
