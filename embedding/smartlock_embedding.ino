/**
 * ============================================================
 * ESP32 SMART LOCK CONTROLLER + HIVEHQ CLOUD MQTT
 * ============================================================
 * Features:
 * - AP + STA mode
 * - Async HTTP server
 * - HiveMQ Cloud MQTT control
 * - Active LOW relay support
 * - Auto lock timeout (RTOS task)
 * - WiFi reconnect watchdog
 * - Lock safety (busy flag)
 * ============================================================
 */

#ifdef ESP32
#include <WiFi.h>
#include <AsyncTCP.h>
#endif

#include <ESPAsyncWebServer.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>

/* ===================== CONFIG ===================== */

// WiFi credentials
// const char* WIFI_SSID     = "COLIVE_3rd Floor";
// const char* WIFI_PASSWORD = "Propex@work";

const char* WIFI_SSID     = "uday";
const char* WIFI_PASSWORD = "hello1234";


// AP credentials
const char* AP_SSID     = "ESP32-LOCK";
const char* AP_PASSWORD = "12345678";

// AP network
IPAddress AP_IP(192, 168, 4, 41);
IPAddress AP_GATEWAY(192, 168, 4, 41);
IPAddress AP_SUBNET(255, 255, 255, 0);

// GPIO
constexpr uint8_t LED_PIN  = 2;
constexpr uint8_t LOCK_PIN = 19;

// Relay logic (ACTIVE LOW)
constexpr uint8_t RELAY_ON  = LOW;
constexpr uint8_t RELAY_OFF = HIGH;

// Unlock duration
constexpr uint32_t UNLOCK_TIME_MS = 5000;

/* ===================== MQTT (HiveMQ Cloud) ===================== */

const char* MQTT_SERVER = "c2dc0425495f4effa0542e477c2a3f82.s1.eu.hivemq.cloud";   // <-- CHANGE THIS
const int   MQTT_PORT   = 8883;

const char* MQTT_USER   = "udaycolive";      // <-- CHANGE THIS
const char* MQTT_PASS   = "Colive@98";      // <-- CHANGE THIS

// Topics
const char* TOPIC_LOCK_CMD   = "esp32/lock/cmd";
const char* TOPIC_LOCK_STATE = "esp32/lock/state";
const char* TOPIC_STATUS     = "esp32/status";

/* ===================== GLOBALS ===================== */

AsyncWebServer server(80);

WiFiClientSecure espClient;
PubSubClient mqtt(espClient);

volatile bool lockBusy = false;

// WiFi watchdog
unsigned long lastWifiCheck = 0;
const unsigned long WIFI_RETRY_INTERVAL = 5000;
bool wifiConnectedFlag = false;

/* ===================== LOCK CONTROL ===================== */

void lockClose() {
  digitalWrite(LOCK_PIN, RELAY_OFF);
  Serial.println("[LOCK] CLOSED");
  mqtt.publish(TOPIC_LOCK_STATE, "CLOSED");
}

void lockOpen() {
  digitalWrite(LOCK_PIN, RELAY_ON);
  Serial.println("[LOCK] OPENED");
  mqtt.publish(TOPIC_LOCK_STATE, "OPEN");
}

/* ===================== AUTO LOCK TASK ===================== */

void autoLockTask(void *parameter) {

  delay(UNLOCK_TIME_MS);

  lockClose();

  lockBusy = false;

  vTaskDelete(NULL);
}

/* ===================== MQTT CALLBACK ===================== */

void mqttCallback(char* topic, byte* payload, unsigned int length) {

  String msg;
  for (int i = 0; i < length; i++) {
    msg += (char)payload[i];
  }

  Serial.print("[MQTT] ");
  Serial.print(topic);
  Serial.print(" -> ");
  Serial.println(msg);

  if (String(topic) == TOPIC_LOCK_CMD) {

    if (msg == "OPEN") {

      if (!lockBusy) {
        lockBusy = true;

        lockOpen();

        mqtt.publish(TOPIC_LOCK_STATE, "OPEN");

        xTaskCreate(autoLockTask, "AutoLock", 2048, NULL, 1, NULL);
      }

    } 
    else if (msg == "CLOSE") {

      lockClose();
      lockBusy = false;

      mqtt.publish(TOPIC_LOCK_STATE, "CLOSED");
    }
  }
}

/* ===================== MQTT RECONNECT ===================== */

void reconnectMQTT() {

  while (!mqtt.connected()) {

    Serial.print("[MQTT] Connecting...");

    String clientId = "ESP32Lock-" + String(random(0xffff), HEX);

    if (mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASS)) {

      Serial.println("connected");

      mqtt.subscribe(TOPIC_LOCK_CMD);

      mqtt.publish(TOPIC_STATUS, "ONLINE");

    } else {

      Serial.print("failed, rc=");
      Serial.print(mqtt.state());
      Serial.println(" retry in 5s");

      delay(5000);
    }
  }
}

/* ===================== WIFI HANDLING ===================== */

void connectWiFi() {

  WiFi.mode(WIFI_AP_STA);

  // AP mode
  WiFi.softAPConfig(AP_IP, AP_GATEWAY, AP_SUBNET);
  WiFi.softAP(AP_SSID, AP_PASSWORD);

  Serial.println("[AP MODE ACTIVE]");
  Serial.println(WiFi.softAPIP());

  // STA mode
  WiFi.setAutoReconnect(true);
  WiFi.persistent(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("[STA] Connecting");

  uint8_t timeout = 20;

  while (WiFi.status() != WL_CONNECTED && timeout--) {
    delay(1000);
    Serial.print(".");
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println("[WIFI] CONNECTED");
    Serial.println(WiFi.localIP());

    wifiConnectedFlag = true;

  } else {
    Serial.println("[WIFI] FAILED (AP ONLY)");
    wifiConnectedFlag = false;
  }

  // MQTT TLS (TEST MODE)
  espClient.setInsecure(); // ⚠️ replace with CA cert in production

  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setCallback(mqttCallback);
}

/* ===================== WIFI WATCHDOG ===================== */

void checkWiFi() {

  if (millis() - lastWifiCheck < WIFI_RETRY_INTERVAL)
    return;

  lastWifiCheck = millis();

  if (WiFi.status() == WL_CONNECTED) {

    wifiConnectedFlag = true;
    return;
  }

  wifiConnectedFlag = false;

  Serial.println("[WIFI] RECONNECTING...");

  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

/* ===================== ROUTES ===================== */

void setupRoutes() {

  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send(200, "text/plain", "ESP32 LOCK READY");
  });

  server.on("/led/on", HTTP_GET, [](AsyncWebServerRequest *request) {
    digitalWrite(LED_PIN, LOW);
    request->send(200, "text/plain", "LED ON");
  });

  server.on("/led/off", HTTP_GET, [](AsyncWebServerRequest *request) {
    digitalWrite(LED_PIN, HIGH);
    request->send(200, "text/plain", "LED OFF");
  });

  server.on("/lock/open", HTTP_GET, [](AsyncWebServerRequest *request) {

    if (lockBusy) {
      request->send(429, "text/plain", "LOCK BUSY");
      return;
    }

    lockBusy = true;
    lockOpen();

    request->send(200, "text/plain", "LOCK OPENED");

    xTaskCreate(autoLockTask, "AutoLock", 2048, NULL, 1, NULL);
  });

  server.on("/lock/close", HTTP_GET, [](AsyncWebServerRequest *request) {

    lockClose();
    lockBusy = false;

    request->send(200, "text/plain", "LOCK CLOSED");
  });

  server.onNotFound([](AsyncWebServerRequest *request) {
    request->send(404, "text/plain", "NOT FOUND");
  });
}

/* ===================== HARDWARE INIT ===================== */

void initGPIO() {

  pinMode(LED_PIN, OUTPUT);
  pinMode(LOCK_PIN, OUTPUT);

  digitalWrite(LED_PIN, HIGH);
  lockClose();
}

/* ===================== SETUP ===================== */

void setup() {

  Serial.begin(115200);

  Serial.println("\nESP32 SMART LOCK SYSTEM BOOTING...");

  initGPIO();
  connectWiFi();
  setupRoutes();

  server.begin();

  Serial.println("[SERVER] STARTED");
}

/* ===================== LOOP ===================== */

void loop() {

  checkWiFi();

  if (!mqtt.connected()) {
    reconnectMQTT();
  }

  mqtt.loop();
}