#include "Firebase.h"
#include "Config.h"
#include "Led.h"

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>

const char* wifiStatusName(wl_status_t status) {

    if (status == WL_CONNECTED) {
        return "connected";
    }

    if (status == WL_NO_SSID_AVAIL) {
        return "network not found -- wrong SSID, or it is 5 GHz "
               "(this board is 2.4 GHz only)";
    }

    if (status == WL_CONNECT_FAILED) {
        return "connection refused -- usually a wrong password";
    }

    if (status == WL_CONNECTION_LOST) {
        return "connection lost";
    }

    if (status == WL_DISCONNECTED) {
        return "not connected -- still trying to associate "
               "(wrong password or the network is out of range)";
    }

    if (status == WL_IDLE_STATUS) {
        return "idle, no attempt in progress yet";
    }

    if (status == WL_SCAN_COMPLETED) {
        return "scan finished";
    }

    return "unknown status";
}


// WiFi. Time-bounded: returns after WIFI_CONNECT_TIMEOUT_MS even if it never
// connects, so a down network can never freeze the control loop.
bool initWiFi() {

    WiFi.mode(WIFI_STA);
    WiFi.setHostname(DEVICE_HOSTNAME);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    Serial.printf("Connecting to WiFi \"%s\"\n", WIFI_SSID);

    unsigned long attemptStart = millis();

    while (WiFi.status() != WL_CONNECTED &&
           millis() - attemptStart < WIFI_CONNECT_TIMEOUT_MS) {
        setLED(255, 0, 0);
        delay(250);
        setLED(0, 0, 0);
        delay(250);
    }

    if (WiFi.status() != WL_CONNECTED) {
        Serial.printf("[wifi] still offline after %lu s: %s -- continuing\n",
                      (millis() - attemptStart) / 1000UL,
                      wifiStatusName(WiFi.status()));
        return false;
    }

    Serial.printf("WiFi connected -- IP %s, %d dBm\n",
                  WiFi.localIP().toString().c_str(),
                  WiFi.RSSI());

    setLED(0, 255, 0);
    delay(500);
    setLED(0, 0, 0);

    // NTP. Local German time
    configTzTime(
        TZ_GERMANY,
        "pool.ntp.org",
        "time.nist.gov"
    );

    return true;
}


bool isWiFiConnected() {
    return WiFi.status() == WL_CONNECTED;
}


String firebaseRequest(
    const String& method,
    const String& path,
    const String& data
) {

    // Firebase is HTTPS, so the request needs a TLS client. setInsecure() skips
    // certificate validation -- fine for a hobby project against your own DB,
    // but it does mean the connection isn't verified (pin the root CA later if
    // you want it fully locked down). Both client and http are static, and the
    // connection is kept alive (setReuse) so repeated requests to the same host
    // reuse ONE TLS session instead of doing a slow handshake every time -- the
    // handshake-per-request was the main cause of the read timeouts.
    static WiFiClientSecure client;
    static bool clientReady = false;
    if (!clientReady) {
        client.setInsecure();
        clientReady = true;
    }

    static HTTPClient http;
    http.setReuse(true);

    // Append the auth token (?auth=...) so a locked-down database accepts us.
    // Empty token -> no query string, which only works on public rules.
    String url = String(FIREBASE_URL) + path;
    if (strlen(FIREBASE_AUTH_TOKEN) > 0) {
        url += "?auth=";
        url += FIREBASE_AUTH_TOKEN;
    }

    http.begin(client, url);
    http.setConnectTimeout(FIREBASE_TIMEOUT_MS);
    http.setTimeout(FIREBASE_TIMEOUT_MS);

    if (method == "PUT" || method == "POST") {
        http.addHeader("Content-Type", "application/json");
    }

    int code;

    if (method == "GET") {
        code = http.GET();
    }
    else if (method == "PUT") {
        code = http.PUT(data);
    }
    else if (method == "POST") {
        code = http.POST(data);
    }
    else {
        http.end();
        return "";
    }

    String response = "";

    if (code > 0) {
        response = http.getString();
    } else {
        Serial.printf("[firebase] %s %s failed (%d)\n",
                      method.c_str(), path.c_str(), code);
    }

    http.end();

    return response;
}


// Current UNIX time, or 0 if NTP has not answered yet.
static unsigned long nowEpoch() {
    time_t now;
    time(&now);
    return (unsigned long)now;
}


// --- Publishing ---

// Static plant info, so the dashboard knows each plant's cycle and thresholds.
// Written once at boot under /plants/<id>/config, separate from live readings.
void publishPlantConfig(const PlantConfig& plant) {

    JsonDocument doc;
    doc["name"]  = plant.name;
    doc["cycle"] = CYCLES[plant.cycle].id;

    JsonObject t = doc["thresholds"].to<JsonObject>();
    t["criticalLow"] = plant.criticalLow;
    t["triggerLow"]  = plant.triggerLow;
    t["safeHigh"]    = plant.safeHigh;
    t["hardCeiling"] = plant.hardCeiling;

    String json;
    serializeJson(doc, json);

    firebaseRequest(
        "PUT",
        String("/plants/") + plant.id + "/config.json",
        json
    );
}


void publishPlantLive(const PlantConfig& plant, float moisture, int raw,
                      const char* fault) {

    JsonDocument doc;
    doc["moisture"]  = round(moisture * 10) / 10.0;
    doc["raw"]       = raw;
    doc["fault"]     = fault;        // "" when the sensor looks healthy
    doc["timestamp"] = nowEpoch();

    String json;
    serializeJson(doc, json);

    // Current value
    firebaseRequest(
        "PUT",
        String("/plants/") + plant.id + "/live.json",
        json
    );

    // History
    firebaseRequest(
        "POST",
        String("/history/") + plant.id + ".json",
        json
    );
}


void publishEnvironment(const EnvReading& env) {

    JsonDocument doc;
    doc["temperature"]      = round(env.temperature * 10) / 10.0;
    doc["humidity"]         = round(env.humidity * 10) / 10.0;
    doc["pressure"]         = round(env.pressure * 10) / 10.0;
    doc["water_tank_empty"] = env.waterTankEmpty;
    doc["env_sensor_ok"]    = env.airSensorOk;
    doc["timestamp"]        = nowEpoch();

    String json;
    serializeJson(doc, json);

    firebaseRequest("PUT", "/environment.json", json);
}


void publishCycleStatus(const CycleConfig& cycle,
                        unsigned long lastWatered, int secondsUsedToday) {

    JsonDocument doc;
    doc["lastWatered"]      = lastWatered;        // epoch seconds, 0 = never
    doc["secondsUsedToday"] = secondsUsedToday;   // of the daily budget
    doc["timestamp"]        = nowEpoch();

    String json;
    serializeJson(doc, json);

    firebaseRequest("PUT", String("/cycles/") + cycle.id + "/status.json", json);
}


void publishBoardState(const char* stateStr) {
    // A bare JSON string value, e.g. "running" -> needs the surrounding quotes.
    firebaseRequest("PUT", "/control/boardState.json",
                    String("\"") + stateStr + "\"");
}


// --- Manual pump control ---

// True if the dashboard has set this cycle's pump trigger with a run duration.
bool checkCyclePump(const CycleConfig& cycle, int& duration) {

    String response = firebaseRequest(
        "GET",
        String("/cycles/") + cycle.id + "/pump.json"
    );

    if (response == "") {
        return false;
    }

    JsonDocument doc;

    if (deserializeJson(doc, response)) {
        Serial.printf("[pump %s] JSON error\n", cycle.id);
        return false;
    }

    bool trigger = doc["trigger"] | false;
    duration     = doc["duration"] | 0;

    return trigger && duration > 0;
}


void clearCycleTrigger(const CycleConfig& cycle) {
    firebaseRequest(
        "PUT",
        String("/cycles/") + cycle.id + "/pump/trigger.json",
        "false"
    );
}


bool checkSystemEnabled(bool defaultVal) {

    String response = firebaseRequest("GET", "/control/enabled.json");

    // Missing node ("null") or a failed/empty read -> keep the last-known state.
    if (response == "" || response == "null") {
        return defaultVal;
    }

    JsonDocument doc;
    if (deserializeJson(doc, response)) {
        return defaultVal;
    }

    return doc.as<bool>();
}
