// pole.ino - ESP32 ติดเสาไฟแต่ละต้น
// วงบน : GPIO26 (OUTPUT HIGH) -> สาย -> node -> GPIO32 (INPUT_PULLDOWN)
//        node -> 220R -> LED -> GND   (สายขาด = LED ดับ + GPIO32 อ่าน LOW)
// วงล่าง: GPIO27 (OUTPUT HIGH) -> microswitch C ... NO -> GPIO33 (INPUT_PULLDOWN)
// แก้ 2 ค่าบน: POLE_ID (1,2,3 ต่างกันแต่ละบอร์ด) และ ESPNOW_CHANNEL (ต้องตรงกับช่อง Wi-Fi ของ router)
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "protocol.h"

#define POLE_ID        1
#define ESPNOW_CHANNEL 6        // ดูช่องจาก Serial ของ hub แล้วใส่ให้ตรง
#define SEND_EVERY_MS  1000     // ความถี่ส่ง heartbeat (ส่งทันทีด้วยเมื่อสถานะเปลี่ยน)

const int UPPER_POWER = 26, UPPER_SENSE = 32;
const int LOWER_POWER = 27, LOWER_SENSE = 33;
const uint8_t BROADCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

uint8_t seq = 0;
uint16_t openCount = 0;
bool lastCoverOpen = false, lastUpper = true;
uint32_t lastSend = 0;

bool readStable(int pin) {      // อ่าน 2 ครั้งห่างกัน 10 ms กัน noise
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
  peer.channel = 0;             // 0 = ใช้ช่องปัจจุบัน
  peer.encrypt = false;
  esp_now_add_peer(&peer);

  lastUpper = readStable(UPPER_SENSE);
  lastCoverOpen = !readStable(LOWER_SENSE);   // ไมโครสวิตช์ถูกกด = ฝาปิด
}

void loop() {
  bool upper = readStable(UPPER_SENSE);
  bool coverOpen = !readStable(LOWER_SENSE);

  if (coverOpen && !lastCoverOpen) openCount++;
  bool changed = (upper != lastUpper) || (coverOpen != lastCoverOpen);
  lastUpper = upper; lastCoverOpen = coverOpen;

  if (changed || millis() - lastSend >= SEND_EVERY_MS) {
    sendNow(upper, coverOpen);
    if (changed) Serial.printf("pole %d: upper=%d cover_open=%d\n", POLE_ID, upper, coverOpen);
  }
  delay(20);
}
