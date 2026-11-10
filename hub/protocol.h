#pragma once
#include <stdint.h>

struct __attribute__((packed)) Packet {
  uint8_t magic;
  uint8_t pole_id;
  uint8_t seq;
  uint8_t upper_ok;
  uint8_t cover_open;
  uint16_t open_count;
};
#define PKT_MAGIC 0xA5