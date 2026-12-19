#include <Arduino.h>
#include <strings.h>
#include <ESP8266WiFi.h>
#include <AsyncMqttClient.h>
#include <Servo.h>

#define ENABLE_WEB_INTERFACE true
#if ENABLE_WEB_INTERFACE
    #include <ESPAsyncWebServer.h>
    #include <ArduinoJson.h>
    #include "dashboard.h"
#endif

constexpr char FW_VERSION[] = "1.2.0";
#define LOG_EVENT(fmt, ...) Serial.printf("[%lu ms] " fmt "\r\n", millis(), ##__VA_ARGS__)

constexpr char WIFI_SSID[] = "WiFi-SSID";
constexpr char WIFI_PASS[] = "WiFi-Password";

constexpr char MQTT_HOST[] = "mqtt.example.org";
constexpr uint16_t MQTT_PORT = 1883;
constexpr char MQTT_USER[] = "mqtt-user";
constexpr char MQTT_PASS[] = "mqtt-password";
constexpr char MQTT_ID[] = "ThermoTap";
constexpr char MQTT_TOPIC[] = "thermotap/trigger";
constexpr char MQTT_ALIVE_TOPIC[] = "thermotap/status/alive";
constexpr uint16_t MQTT_KEEPALIVE_SECONDS = 20;
constexpr char MQTT_TRIGGER_RESET[] = "false";
constexpr uint32_t MQTT_RETRY_MS = 5000;
constexpr uint32_t MQTT_TIMEOUT_MS = 15000;
constexpr uint32_t MQTT_TRIGGER_GUARD_MS = 5000;
constexpr uint32_t MQTT_STATUS_INTERVAL_MS = 60 * 1000 * 5UL;  //5 Min.

// use 180° version of MG90S
constexpr uint8_t SERVO_PIN = D2;
constexpr int SERVO_MIN_US = 500;
constexpr int SERVO_MAX_US = 2500;

constexpr int POS_BUTTON_1 = 30;
constexpr int POS_CENTER   = 95;
constexpr int POS_BUTTON_2 = 180;

static_assert(POS_BUTTON_1 >= 0 && POS_BUTTON_1 <= 180 &&
              POS_BUTTON_2 >= 0 && POS_BUTTON_2 <= 180 &&
              POS_CENTER - 10 >= 0 && POS_CENTER + 10 <= 180,
              "Servo angles must be in the range of 0..180");

constexpr uint32_t MOVE_MS = 400;
constexpr uint32_t PRESS_MS = 400;
constexpr uint32_t WAIT_1_2_MS = 3000;

//###########################################################################

Servo servo;
AsyncMqttClient mqtt;
enum class MqttState { Ready, Connecting, Subscribing, Online, Retry };
MqttState mqttState = MqttState::Ready;
uint32_t mqttStateSince = 0;
uint32_t lastStatusMs = 0;

uint8_t pendingFlashes = 0;
bool wifiConnected = false;
uint32_t connectedAt = 0;


void LedActivity() {
    if (pendingFlashes < 32) ++pendingFlashes;
}

void updateLed() {
    const uint32_t now = millis();
    static uint32_t phaseStart = 0;
    static bool flashing = false;
    bool on;

    if (!wifiConnected) {
        on = (now / 300) % 2 == 0;
        pendingFlashes = 0;
        flashing = false;
    } else if (now - connectedAt < 3000) {
        on = true;
        phaseStart = now;
    } else {
        if (flashing && now - phaseStart >= 80) {
            flashing = false;
            phaseStart = now;
        } else if (!flashing && pendingFlashes && now - phaseStart >= 100) {
            --pendingFlashes;
            flashing = true;
            phaseStart = now;
        }
        on = flashing;
    }

    digitalWrite(LED_BUILTIN, on ? LOW : HIGH);
}

bool publishRetained(const char* topic, const char* value) {
    if (!mqtt.publish(topic, 0, true, value)) {
        LOG_EVENT("MQTT publish failed: %s", topic);
        return false;
    }
    LOG_EVENT("MQTT queued: %s = %s", topic, value);
    LedActivity();
    return true;
}

bool publishDeviceInfo() {
    return publishRetained("thermotap/status/ip", WiFi.localIP().toString().c_str())
        && publishRetained("thermotap/status/restart_reason", ESP.getResetReason().c_str())
        && publishRetained("thermotap/status/mac", WiFi.macAddress().c_str())
        && publishRetained("thermotap/status/fw_version", FW_VERSION);
}

String formattedUptime() {
    const unsigned long seconds = micros64() / 1000000ULL;
    char uptime[20];
    snprintf(uptime, sizeof(uptime), "%luT%02lu:%02lu:%02lu",
             seconds / 86400, seconds / 3600 % 24, seconds / 60 % 60, seconds % 60);
    return String(uptime);
}

bool publishStatus() {
    if (!publishRetained("thermotap/status/rssi", String(WiFi.RSSI()).c_str())
        || !publishRetained("thermotap/status/uptime", formattedUptime().c_str())
        || !publishRetained(MQTT_ALIVE_TOPIC, "true")) {
        return false;
    }
    lastStatusMs = millis();
    return true;
}

struct ServoStep {
    int position;
    uint32_t duration;
};
constexpr ServoStep bootTest[] = {
    {POS_CENTER,    500},
    {POS_CENTER-20, 500},
    {POS_CENTER,    500},
    {POS_CENTER+20, 500},
    {POS_CENTER,    2000}
};
constexpr ServoStep buttonSequence[] = {
    {POS_BUTTON_1, MOVE_MS + PRESS_MS},
    {POS_CENTER, MOVE_MS + WAIT_1_2_MS},
    {POS_BUTTON_2, MOVE_MS + PRESS_MS},
    {POS_CENTER, MOVE_MS}
};
const ServoStep* activeStep = nullptr;
const ServoStep* sequenceEnd = nullptr;
const char* servoAction = nullptr;
bool buttonSequenceRunning = false;
uint32_t stepStarted = 0;
uint16_t subscriptionId = 0;

template<size_t N>
void startServo(const ServoStep (&steps)[N]) {
    buttonSequenceRunning = &steps[0] == &buttonSequence[0];
    servoAction = buttonSequenceRunning ? "button sequence" : "boot test";
    activeStep = steps;
    sequenceEnd = steps + N;
    servo.attach(SERVO_PIN, SERVO_MIN_US, SERVO_MAX_US, activeStep->position);
    stepStarted = millis();
    LOG_EVENT("Servo %s started at %d deg", servoAction, activeStep->position);
}

void updateServo() {
    if (!activeStep || millis() - stepStarted < activeStep->duration) return;
    if (++activeStep == sequenceEnd) {
        servo.detach();
        digitalWrite(SERVO_PIN, LOW);
        LOG_EVENT("Servo %s finished, detached", servoAction);
        activeStep = nullptr;
        if (buttonSequenceRunning) {
            buttonSequenceRunning = false;
            // If offline, the next MQTT connection publishes the reset.
            if (mqtt.connected() && !publishRetained(MQTT_TOPIC, MQTT_TRIGGER_RESET)) {
                mqtt.disconnect(true);
            }
        }
    } else {
        servo.write(activeStep->position);
        stepStarted = millis();
        LOG_EVENT("Servo target %d deg", activeStep->position);
    }
}

bool triggerButtons() {
    if (activeStep) return false;
    startServo(buttonSequence);
    return true;
}

bool isTrigger(const char* payload, size_t length) {
    return (length == 4 && strncasecmp(payload, "true", 4) == 0) ||
           (length == 2 && strncasecmp(payload, "on", 2) == 0) ||
           (length == 1 && payload[0] == '1');
}

void onMessage(char* topic, char* payload, AsyncMqttClientMessageProperties properties,
               size_t length, size_t index, size_t total) {
    if (index == 0) LedActivity();
    if (strcmp(topic, MQTT_TOPIC) != 0 || index != 0 || length != total ||
        !isTrigger(payload, length)) return;

    const char* result;
    if (properties.retain) result = "ignored: retained";
    else if (properties.dup) result = "ignored: duplicate";
    else if (mqttState != MqttState::Online || millis() - mqttStateSince < MQTT_TRIGGER_GUARD_MS)
        result = "ignored: connecting";
    else if (!triggerButtons()) result = "ignored: busy";
    else {
        LOG_EVENT("MQTT trigger %.*s: accepted", int(length), payload);
        return;
    }
    LOG_EVENT("MQTT trigger %.*s: %s", int(length), payload, result);
}

void scheduleRetry() {
    mqttStateSince = millis();
    mqttState = MqttState::Retry;
}

void onMqttConnect(bool) {
    mqttState = MqttState::Subscribing;
    mqttStateSince = millis();
    LOG_EVENT("MQTT connected, trigger guard %lu ms", (unsigned long)MQTT_TRIGGER_GUARD_MS);
    subscriptionId = mqtt.subscribe(MQTT_TOPIC, 0);
    if (!subscriptionId) LOG_EVENT("MQTT subscribe failed: %s", MQTT_TOPIC);
    if (!subscriptionId || (!buttonSequenceRunning && !publishRetained(MQTT_TOPIC, MQTT_TRIGGER_RESET))
        || !publishDeviceInfo() || !publishStatus()) {
        mqtt.disconnect(true);
        scheduleRetry();
    }
}

#if ENABLE_WEB_INTERFACE
AsyncWebServer web(80);
void startWeb() {
    web.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
        auto* res = req->beginResponse(200, "text/html; charset=utf-8",
            reinterpret_cast<const uint8_t*>(DASHBOARD), sizeof(DASHBOARD) - 1);
        res->addHeader("Cache-Control", "no-store");
        res->addHeader("X-Frame-Options", "DENY");
        req->send(res);
    });
    web.on("/api/status", HTTP_GET, [](AsyncWebServerRequest* req) {
        JsonDocument status;
        status["ip"] = WiFi.localIP().toString();
        status["mac"] = WiFi.macAddress();
        status["rssi"] = WiFi.RSSI();
        status["fw_version"] = FW_VERSION;
        status["restart_reason"] = ESP.getResetReason();
        status["uptime"] = formattedUptime();
        status["mqtt_host"] = String(MQTT_HOST) + ":" + String(MQTT_PORT);
        status["alive"] = mqtt.connected();
        status["wifi"] = WiFi.status() == WL_CONNECTED;
        status["servo"] = activeStep ? servoAction : "idle";
        status["trigger"] = buttonSequenceRunning;
        auto* res = req->beginResponseStream("application/json");
        res->addHeader("Cache-Control", "no-store");
        serializeJson(status, *res);
        req->send(res);
    });
    web.on("/api/trigger", HTTP_POST, [](AsyncWebServerRequest* req) {
        // A cross-origin HTML form cannot supply this header. Do not enable CORS.
        if (req->header("X-ThermoTap") != "trigger") {
            req->send(403);
            return;
        }
        const bool accepted = triggerButtons();
        LOG_EVENT("Web trigger: %s", accepted ? "accepted" : "busy");
        req->send(accepted ? 202 : 409, "text/plain", accepted ? "Accepted" : "Busy");
    });
    web.begin();
}
#endif

void setup() {
    Serial.begin(115200);
    LOG_EVENT("ThermoTap FW %s, reset: %s", FW_VERSION, ESP.getResetReason().c_str());
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, LOW);
    pinMode(SERVO_PIN, OUTPUT);
    digitalWrite(SERVO_PIN, LOW);
    startServo(bootTest);

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    LOG_EVENT("Try to connect WiFi-STA: %s", WIFI_SSID);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    mqtt.setServer(MQTT_HOST, MQTT_PORT);
    mqtt.setClientId(MQTT_ID);
    mqtt.setCleanSession(true);
    mqtt.setKeepAlive(MQTT_KEEPALIVE_SECONDS);
    mqtt.setWill(MQTT_ALIVE_TOPIC, 0, true, "false");
    if (MQTT_USER[0]) mqtt.setCredentials(MQTT_USER, MQTT_PASS);
    mqtt.onConnect(onMqttConnect);
    mqtt.onSubscribe([](uint16_t id, uint8_t qos) {
        if (mqttState != MqttState::Subscribing || id != subscriptionId) return;
        if (qos > 2) {
            LOG_EVENT("MQTT subscription rejected: %s", MQTT_TOPIC);
            return;
        }
        mqttState = MqttState::Online;
        LOG_EVENT("MQTT subscribed: %s", MQTT_TOPIC);
    });
    mqtt.onDisconnect([](AsyncMqttClientDisconnectReason reason) {
        LOG_EVENT("MQTT disconnected, reason code %u", unsigned(reason));
        scheduleRetry();
    });
    mqtt.onMessage(onMessage);
}

void loop() {
    const bool online = WiFi.status() == WL_CONNECTED;
    if (online && !wifiConnected) {
#if ENABLE_WEB_INTERFACE
        static bool webStarted = false;
        if (!webStarted) {
            startWeb();
            webStarted = true;
        }
        LOG_EVENT("Web: http://%s/", WiFi.localIP().toString().c_str());
#endif
        connectedAt = millis();
        LOG_EVENT("WiFi connected, IP %s, RSSI %ld dBm",
                  WiFi.localIP().toString().c_str(), long(WiFi.RSSI()));
        mqttState = MqttState::Ready;
    }
    if (!online && wifiConnected) {
        LOG_EVENT("WiFi disconnected, reconnecting");
        mqttState = MqttState::Ready;
        mqtt.disconnect(true);
    }
    wifiConnected = online;
    updateServo();
    updateLed();
    if (!online) return;

    const uint32_t elapsed = millis() - mqttStateSince;
    if (mqttState == MqttState::Ready ||
        (mqttState == MqttState::Retry && elapsed >= MQTT_RETRY_MS)) {
        mqttState = MqttState::Connecting;
        mqttStateSince = millis();
        LOG_EVENT("Try to connect MQTT host: %s:%u", MQTT_HOST, unsigned(MQTT_PORT));
        mqtt.connect();
    } else if (elapsed >= MQTT_TIMEOUT_MS && (mqttState == MqttState::Connecting ||
               mqttState == MqttState::Subscribing)) {
        LOG_EVENT("MQTT timeout: %s", mqttState == MqttState::Connecting ? "connect" : "subscribe");
        mqtt.disconnect(true);
        scheduleRetry();
    } else if (mqttState == MqttState::Online &&
               millis() - lastStatusMs >= MQTT_STATUS_INTERVAL_MS && !publishStatus()) {
        mqtt.disconnect(true);
        scheduleRetry();
    }
}
