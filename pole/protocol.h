// protocol.h - ใช้ร่วมกันทั้ง pole และ hub (copy ไปไว้ในโฟลเดอร์ของทั้งสอง sketch)
#pragma once
#include <stdint.h>

struct __attribute__((packed)) Packet {
  uint8_t magic;        // 0xA5 กัน packet แปลกปลอม
  uint8_t pole_id;      // 1..3
  uint8_t seq;          // นับเพิ่มทุกครั้งที่ส่ง (hub ใช้นับ packet หาย)
  uint8_t upper_ok;     // 1 = เส้นไฟ/กระแสผ่านวงบน (GPIO32 HIGH)
  uint8_t cover_open;   // 1 = ฝาเสาเปิด
  uint16_t open_count;  // จำนวนครั้งที่ฝาถูกเปิดนับตั้งแต่ boot
};
#define PKT_MAGIC 0xA5