#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "protocol.h"

#define POLE_ID        1
#define ESPNOW_CHANNEL 9
#define SEND_EVERY_MS  1000

const int UPPER_POWER = 26, UPPER_SENSE = 32;
const int LOWER_POWER = 27, LOWER_SENSE = 33;
const uint8_t BROADCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

uint8_t seq = 0;
uint16_t openCount = 0;
bool lastCoverOpen = false, lastUpper = true;
uint32_t lastSend = 0;

bool readStable(int pin) {
  digitalRead(pin); delay(10);
  return digitalRead(pin) == HIGH;
}

void sendNow(bool upper, bool coverOpen) {
  Packet p = {PKT_MAGIC, POLE_ID, seq++, upper, coverOpen, openCount};
  esp_now_send(BROADCAST, (uint8_t*)&p, sizeof p);
  lastSend = millis();
}

void setup() {
  Serial.begin(115200);
  pinMode(UPPER_POWER, OUTPUT); digitalWrite(UPPER_POWER, HIGH);
  pinMode(LOWER_POWER, OUTPUT); digitalWrite(LOWER_POWER, HIGH);
  pinMode(UPPER_SENSE, INPUT_PULLDOWN);
  pinMode(LOWER_SENSE, INPUT_PULLDOWN);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) { Serial.println("esp_now_init failed"); ESP.restart(); }

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, BROADCAST, 6);
  peer.channel = 0;
  peer.encrypt = false;
  esp_now_add_peer(&peer);

  lastUpper = readStable(UPPER_SENSE);
  lastCoverOpen = !readStable(LOWER_SENSE);
}

void loop() {
  bool upper = readStable(UPPER_SENSE);
  bool coverOpen = !readStable(LOWER_SENSE);

  if (coverOpen && !lastCoverOpen) openCount++;
  bool changed = (upper != lastUpper) || (coverOpen != lastCoverOpen);
  lastUpper = upper; lastCoverOpen = coverOpen;

  if (changed || millis() - lastSend >= SEND_EVERY_MS) {
    sendNow(upper, coverOpen);
    if (changed) {Serial.printf("pole %d: upper=%d Cover = %s\n", POLE_ID, upper, coverOpen ? "OPENED" : "CLOSED");}
  }
  delay(20);
}
