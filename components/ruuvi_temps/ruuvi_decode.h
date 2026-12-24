#pragma once
// Ruuvi data format 5 (RAWv2), the broadcast a RuuviTag sends. No ESPHome code in here, so
// tests/ruuvi_decode_test.cpp can check it against Ruuvi's published examples on any computer.
// https://docs.ruuvi.com/communication/bluetooth-advertisements/data-format-5-rawv2

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace esphome::ruuvi_temps {

static constexpr uint16_t RUUVI_COMPANY_ID = 0x0499;
static constexpr size_t FORMAT5_SIZE = 24;

struct Reading {
  float temperature;  // C, NAN when the tag says it has none
  float battery;      // V, NAN when the tag says it has none
};

/// data: the manufacturer data after the company id. False if it isn't a format 5 broadcast.
inline bool decode_format5(const uint8_t *data, size_t len, Reading &out) {
  if (len != FORMAT5_SIZE || data[0] != 5)
    return false;
  // Big-endian. 0x8000 means "no temperature": read as a number it would be -163.84 C.
  const uint16_t t = (uint16_t) ((data[1] << 8) | data[2]);
  out.temperature = t == 0x8000 ? NAN : (float) (int16_t) t * 0.005f;
  // The top 11 bits are mV above 1.6 V, all ones for "not known". The rest is transmit power.
  const uint16_t mv = (uint16_t) (((data[13] << 8) | data[14]) >> 5);
  out.battery = mv == 0x7FF ? NAN : (float) (1600 + mv) / 1000.0f;
  return true;
}

/// "CB:B8:33:4C:88:4F" to a number, first byte highest. 0 if it isn't exactly an address.
inline uint64_t parse_mac(const char *s, size_t len) {
  if (len != 17)
    return 0;
  uint64_t v = 0;
  for (size_t i = 0; i < 17; i++) {
    const char c = s[i];
    if (i % 3 == 2) {
      if (c != ':')
        return 0;
      continue;
    }
    uint8_t d;
    if (c >= '0' && c <= '9')
      d = c - '0';
    else if (c >= 'A' && c <= 'F')
      d = c - 'A' + 10;
    else if (c >= 'a' && c <= 'f')
      d = c - 'a' + 10;
    else
      return 0;
    v = (v << 4) | d;
  }
  return v;
}

static constexpr size_t NAME_LETTERS = 13;  // what fits on a car's screen

/// How much of a setting, "address use name", to keep so the name has at most NAME_LETTERS letters.
/// Counts UTF-8 characters, so a letter is never cut in half.
inline size_t setup_length(const char *s, size_t len) {
  size_t i = 0;
  for (int spaces = 0; i < len && spaces < 2; i++)
    spaces += s[i] == ' ';
  for (size_t letters = 0; i < len; i++) {
    if (((uint8_t) s[i] & 0xC0) != 0x80 && ++letters > NAME_LETTERS)
      break;
  }
  return i;
}

}  // namespace esphome::ruuvi_temps
