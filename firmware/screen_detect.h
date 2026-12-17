// Tells which screen chip an M5Stack AtomS3R has: ST7735 (units made from 14 May 2026) or
// GC9107 (earlier units). The screen has no MISO line, so the display ID (command 0x04) is read
// back over the MOSI line, driven by hand before the SPI bus takes the pins. The sequence, IDs
// and the slower second try follow M5Stack's M5GFX board detection (MIT licence).
// Used by caravan-screen.yaml at boot.
#pragma once

#include <cstdint>
#include "driver/gpio.h"
#include "esp_rom_sys.h"

namespace caravan_screen {

enum Chip : int { CHIP_UNKNOWN = 0, CHIP_ST7735 = 1, CHIP_GC9107 = 2 };

static constexpr gpio_num_t PIN_SCLK = GPIO_NUM_15;
static constexpr gpio_num_t PIN_MOSI = GPIO_NUM_21;
static constexpr gpio_num_t PIN_DC = GPIO_NUM_42;
static constexpr gpio_num_t PIN_CS = GPIO_NUM_14;
static constexpr gpio_num_t PIN_RST = GPIO_NUM_48;

struct Result {
  int chip{CHIP_UNKNOWN};
  uint32_t id{0};       // the 32 bits read (first byte in the low bits), 0 if not read
  bool slow{false};     // matched on the slower second read
};

inline Result &result() {
  static Result r;
  return r;
}

inline void out_(gpio_num_t pin, int level) {
  gpio_reset_pin(pin);
  gpio_set_direction(pin, GPIO_MODE_OUTPUT);
  gpio_set_level(pin, level);
}

inline void clock_(uint32_t half_us) {
  esp_rom_delay_us(half_us);
  gpio_set_level(PIN_SCLK, 1);
  esp_rom_delay_us(half_us);
  gpio_set_level(PIN_SCLK, 0);
  esp_rom_delay_us(half_us);
}

// Bit i of a transfer: most significant bit first within each byte, first byte lowest.
inline uint32_t bit_(uint32_t i) { return (i & ~7u) + 7 - (i & 7); }

inline uint32_t read_id_(uint32_t half_us) {
  out_(PIN_CS, 1);
  out_(PIN_SCLK, 0);
  out_(PIN_MOSI, 0);
  out_(PIN_DC, 1);
  gpio_set_level(PIN_CS, 0);
  // Command 0x04 (read display ID), DC low.
  gpio_set_level(PIN_DC, 0);
  const uint32_t cmd = 0x04;
  for (uint32_t i = 0; i < 8; i++) {
    gpio_set_level(PIN_MOSI, (cmd >> bit_(i)) & 1);
    clock_(half_us);
  }
  // Read: DC high, MOSI turned round to an input, one dummy clock, then 32 bits.
  gpio_set_level(PIN_DC, 1);
  gpio_set_direction(PIN_MOSI, GPIO_MODE_INPUT);
  clock_(half_us);
  uint32_t value = 0;
  for (uint32_t i = 0; i < 32; i++) {
    esp_rom_delay_us(half_us);
    if (gpio_get_level(PIN_MOSI)) value |= 1u << bit_(i);
    gpio_set_level(PIN_SCLK, 1);
    esp_rom_delay_us(half_us);
    gpio_set_level(PIN_SCLK, 0);
  }
  gpio_set_level(PIN_CS, 1);
  out_(PIN_MOSI, 0);
  return value;
}

inline int match_(uint32_t id) {
  if ((id & 0xFFFF) == 0x7683 || (id & 0xFFFF) == 0x897C) return CHIP_ST7735;
  if ((id & 0xFFFFFF) == 0x079100) return CHIP_GC9107;
  return CHIP_UNKNOWN;
}

// Run once at boot, before the SPI bus is set up. Resets the panel, then reads its ID.
inline const Result &detect() {
  Result &r = result();
  out_(PIN_RST, 0);
  esp_rom_delay_us(2000);
  gpio_set_level(PIN_RST, 1);
  esp_rom_delay_us(10000);
  r.id = read_id_(1);
  r.chip = match_(r.id);
  if (r.chip == CHIP_UNKNOWN) {
    // Some GC9107 batches only answer at a slow clock.
    r.id = read_id_(5);
    r.chip = match_(r.id);
    r.slow = r.chip != CHIP_UNKNOWN;
  }
  // Hand the pins back idle; the SPI bus and the display set them up again.
  gpio_set_level(PIN_CS, 1);
  return r;
}

}  // namespace caravan_screen
