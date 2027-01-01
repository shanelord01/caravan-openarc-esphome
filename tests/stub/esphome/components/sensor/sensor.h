#pragma once
#include <cmath>
namespace esphome::sensor {
class Sensor {
 public:
  float state{NAN};
  bool has_state() const { return !std::isnan(state); }
  void publish_state(float v) { state = v; }
  bool is_internal() const { return internal_; }
  void set_internal(bool v) { internal_ = v; }
 private:
  bool internal_{false};
};
}  // namespace esphome::sensor
