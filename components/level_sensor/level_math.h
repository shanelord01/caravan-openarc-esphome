#pragma once

// How a tilt is shown: by how much, and when it counts as level or at the saved
// hitch height. No ESPHome in here, so tests/level_sensor_test.cpp can run it on a computer.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace esphome::level_sensor {

static const float LEVEL_IN = 0.2f;    // degrees: level from here
static const float LEVEL_OUT = 0.3f;   // and until here, so it doesn't flicker
static const float HITCH_LENGTH = 4500;  // mm, to judge the hitch by while no size is entered
static const float HITCH_LOW = 5;      // mm under the saved height that still reads Ready, once it has
static const float HITCH_HIGH = 25;    // mm over it that reads Ready

inline float rise(float deg, float mm) { return std::sin(deg * 0.01745329252f) * mm; }

// "25 mm" in steps of 5, or "1¼ in" in quarters. Never 0: this is only asked when it isn't level.
inline std::string length_text(float mm, bool inches) {
  mm = std::fabs(mm);
  char buf[24];
  if (!inches) {
    snprintf(buf, sizeof(buf), "%d mm", std::max(5, (int) std::lround(mm / 5) * 5));
    return buf;
  }
  static const char *const PART[] = {"", "\u00bc", "\u00bd", "\u00be"};
  const int q = std::max(1, (int) std::lround(mm / 25.4f * 4));
  if (q < 4)
    snprintf(buf, sizeof(buf), "%s in", PART[q]);
  else
    snprintf(buf, sizeof(buf), "%d%s in", q / 4, PART[q % 4]);
  return buf;
}

inline std::string degrees_text(float deg) {
  char buf[16];
  snprintf(buf, sizeof(buf), "%.1f\u00b0", std::max(0.1f, std::fabs(deg)));
  return buf;
}

// Smooths the readings, about five a second, over roughly the last second.
struct Smooth {
  float v{NAN};
  void add(float x) { this->v = std::isnan(this->v) ? x : this->v + (x - this->v) * 0.25f; }
  void clear() { this->v = NAN; }
};

// Level or not, without flickering at the edge.
struct Flat {
  bool on{false};
  bool tell(float deg) { return this->on = std::fabs(deg) <= (this->on ? LEVEL_OUT : LEVEL_IN); }
};

// A saved tilt in two bytes, in hundredths of a degree. Under 1000 is none: 0 in new settings, and a test
// version kept a length of up to 500 in the same place.
inline uint16_t pack(float deg) { return 10000 + std::lround(deg * 100); }
inline bool packed(uint16_t v) { return v >= 1000 && v <= 19000; }
inline float unpack(uint16_t v) { return (v - 10000) / 100.0f; }

// How far the hitch has to go up (+) or down (-) to be back at the saved height, in mm.
inline float hitch_to_go(float pitch, float saved, float length) {
  const float l = length > 0 ? length : HITCH_LENGTH;
  return rise(saved, l) - rise(pitch, l);
}

// Ready is at the saved height or a little over, as the coupling has to clear the ball.
struct Ready {
  bool on{false};
  bool tell(float to_go) { return this->on = to_go <= (this->on ? HITCH_LOW : 0) && to_go >= -HITCH_HIGH; }
};

// A value from the sensor: a big-endian float. NAN when it isn't one, or isn't a tilt.
inline float tilt(const uint8_t *data, size_t len) {
  if (len != 4)
    return NAN;
  const uint32_t raw = (uint32_t) data[0] << 24 | (uint32_t) data[1] << 16 | (uint32_t) data[2] << 8 | data[3];
  float f;
  static_assert(sizeof(f) == sizeof(raw));
  __builtin_memcpy(&f, &raw, sizeof(f));
  return std::isfinite(f) && std::fabs(f) <= 90 ? f : NAN;
}

// How long to stay connected with no readings, in ms. ready: its services have been read, so it should be
// sending about five a second. Before that a weak signal needs longer. again: someone asked to try again.
inline uint32_t quiet_limit(bool ready, bool again) { return ready ? (again ? 4000 : 8000) : (again ? 10000 : 20000); }

}  // namespace esphome::level_sensor
