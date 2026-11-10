#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_arduino_version.h>
#include <PubSubClient.h>
#include <time.h>
#include <string.h>
#include <stdio.h>
#include "protocol.h"

#define WIFI_SSID  "AISFibre_B8_306_2.4G"
#define WIFI_PASS  "TU@B8306"
#define TB_HOST    "eu.thingsboard.cloud"
#define TB_TOKEN   "mz09b65la6udzvsml8be"

#define NUM_POLES   3
#define OFFLINE_MS  3500
#define HEARTBEAT_MS 10000   // resend everything every 10 s so ThingsBoard keeps updating

struct PoleData {
  bool seen = false;
  uint32_t lastRx = 0;

  bool upper = false;
  bool coverOpen = false;

  uint16_t openCount = 0;
};

PoleData pole[NUM_POLES];

portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

struct Sent {
  int online = -1;
  int power = -1;
  int cover = -1;
  int count = -1;
};

Sent sent[NUM_POLES];

WiFiClient net;
PubSubClient mqtt(net);

uint32_t lastTry = 0;
uint32_t lastPublish = 0;

void handlePacket(const uint8_t* data, int len) {

  Serial.printf(
    "\n[ESP-NOW] Packet received! len=%d, expected=%d\n",
    len,
    (int)sizeof(Packet)
  );

  // Check packet size
  if (len != sizeof(Packet)) {
    Serial.println("[ESP-NOW] ERROR: Invalid packet size");
    return;
  }

  // Copy packet
  Packet p;
  memcpy(&p, data, sizeof(Packet));

  // Check magic
  if (p.magic != PKT_MAGIC) {
    Serial.println("[ESP-NOW] ERROR: Invalid magic");
    return;
  }

  // Check Pole ID
  if (p.pole_id < 1 || p.pole_id > NUM_POLES) {

    Serial.printf(
      "[ESP-NOW] ERROR: Invalid Pole ID = %d\n",
      p.pole_id
    );

    return;
  }

  // Update pole data
  portENTER_CRITICAL(&mux);

  PoleData& d = pole[p.pole_id - 1];

  d.lastRx = millis();
  d.seen = true;

  d.upper = (p.upper_ok != 0);
  d.coverOpen = (p.cover_open != 0);

  d.openCount = p.open_count;

  portEXIT_CRITICAL(&mux);

  // Debug output
  Serial.printf(
    "[ESP-NOW] Pole %d | Light=%d | Cover=%d | Count=%u | Seq=%u\n",
    p.pole_id,
    p.upper_ok,
    p.cover_open,
    (unsigned)p.open_count,
    p.seq
  );
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3

void onRecv(
  const esp_now_recv_info_t* info,
  const uint8_t* data,
  int len
) {
  handlePacket(data, len);
}

#else

void onRecv(
  const uint8_t* mac,
  const uint8_t* data,
  int len
) {
  handlePacket(data, len);
}

#endif

void publishChanges() {

  const uint32_t now = millis();

  // Heartbeat: force every pole to be included again
  if (now - lastPublish >= HEARTBEAT_MS) {
    for (int i = 0; i < NUM_POLES; i++) sent[i] = Sent();
  }

  char buf[1024];
  int n = 0;

  bool any = false;

  Sent next[NUM_POLES];

  // Copy previous sent state
  for (int i = 0; i < NUM_POLES; i++) {
    next[i] = sent[i];
  }

  n += snprintf(
    buf + n,
    sizeof(buf) - n,
    "{"
  );

  // Check all poles
  for (int i = 0; i < NUM_POLES; i++) {

    PoleData d;

    portENTER_CRITICAL(&mux);
    d = pole[i];
    portEXIT_CRITICAL(&mux);

    // Check online status
    const bool online =
      d.seen && (now - d.lastRx) <= OFFLINE_MS;

    if (!online) {

      if (sent[i].online != 0) {

        if (any) {
          n += snprintf(
            buf + n,
            sizeof(buf) - n,
            ","
          );
        }

        n += snprintf(
          buf + n,
          sizeof(buf) - n,
          "\"p%d_online\":false",
          i + 1
        );

        next[i] = Sent();
        next[i].online = 0;

        any = true;
      }
    }

    else {

      // Check whether data changed
      if (
        sent[i].online != 1 ||
        sent[i].power != d.upper ||
        sent[i].cover != d.coverOpen ||
        sent[i].count != d.openCount
      ) {

        if (any) {
          n += snprintf(
            buf + n,
            sizeof(buf) - n,
            ","
          );
        }

        n += snprintf(
          buf + n,
          sizeof(buf) - n,

          "\"p%d_online\":true,"
          "\"p%d_light_ok\":%s,"
          "\"p%d_cover_open\":%s,"
          "\"p%d_open_count\":%u",

          i + 1,

          i + 1,
          d.upper ? "true" : "false",

          i + 1,
          d.coverOpen ? "true" : "false",

          i + 1,
          (unsigned)d.openCount
        );

        next[i].online = 1;
        next[i].power = d.upper;
        next[i].cover = d.coverOpen;
        next[i].count = d.openCount;

        any = true;
      }
    }
  }

  n += snprintf(
    buf + n,
    sizeof(buf) - n,
    "}"
  );

  // Nothing changed
  if (!any) {
    return;
  }

  // Check JSON buffer
  if (n < 0 || n >= (int)sizeof(buf)) {
    Serial.println("[MQTT] ERROR: JSON buffer overflow");
    return;
  }

  // Publish normal Device telemetry
  if (
    mqtt.publish(
      "v1/devices/me/telemetry",
      buf
    )
  ) {
    lastPublish = now;
    for (int i = 0; i < NUM_POLES; i++) {
      sent[i] = next[i];
    }
    Serial.println("\n========== TELEMETRY SENT ==========");
    Serial.println(buf);
    Serial.println("====================================");
  }

  else {
    Serial.println("[MQTT] ERROR: Publish failed");
  }
}
void setup() {
  Serial.begin(115200);
  delay(1000);
  WiFi.mode(WIFI_STA);
  Serial.println("[WiFi] Connecting...");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }

  Serial.println();
  Serial.print("HUB MAC: ");
  Serial.println(WiFi.macAddress());
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
  Serial.printf(
    "Wi-Fi OK, channel = %d\n",
    WiFi.channel()
  );
  configTime(
    0,
    0,
    "pool.ntp.org",
    "time.google.com"
  );
  Serial.println("[NTP] Time synchronization started");
  Serial.println("[ESP-NOW] Initializing...");

  if (esp_now_init() != ESP_OK) {

    Serial.println("[ESP-NOW] ERROR: Initialization failed");

    ESP.restart();
  }
  Serial.println("[ESP-NOW] Initialized successfully");
  esp_err_t result = esp_now_register_recv_cb(onRecv);

  if (result != ESP_OK) {

    Serial.println("[ESP-NOW] ERROR: Callback registration failed");

    ESP.restart();
  }

  Serial.println("[ESP-NOW] Receive callback registered");
  mqtt.setServer(TB_HOST, 1883);
  mqtt.setBufferSize(768);
  Serial.println("[MQTT] Server configured");
  Serial.println();
  Serial.println("================================");
  Serial.println("   HUB INITIALIZATION COMPLETE");
  Serial.println("================================");
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[WiFi] Disconnected. Reconnecting...");
    WiFi.reconnect();
    delay(1000);
    return;
  }
  if (!mqtt.connected()) {
    if (millis() - lastTry >= 5000) {
      lastTry = millis();
      Serial.println("[MQTT] Connecting to ThingsBoard...");
      if (
        mqtt.connect(
          "streetlight-hub",
          TB_TOKEN,
          NULL
        )
      ) {

        Serial.println("[MQTT] Connected successfully");
        for (int i = 0; i < NUM_POLES; i++) sent[i] = Sent();  // resync after reconnect
        lastPublish = 0;

      }

      else {

        Serial.printf(
          "[MQTT] Connection failed. rc=%d\n",
          mqtt.state()
        );
      }
    }

    return;
  }
  mqtt.loop();
  publishChanges();
  delay(100);
}