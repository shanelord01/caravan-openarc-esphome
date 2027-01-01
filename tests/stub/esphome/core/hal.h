#pragma once
#include <cstdint>
namespace esphome {
inline uint32_t stub_now = 1000;
inline uint32_t millis() { return stub_now; }
}  // namespace esphome
