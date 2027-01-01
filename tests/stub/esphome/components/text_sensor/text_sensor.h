#pragma once
#include <string>
namespace esphome::text_sensor {
class TextSensor {
 public:
  std::string state;
  int sent{0};
  bool has_state() const { return sent != 0; }
  void publish_state(const std::string &s) { state = s; sent++; }
  bool is_internal() const { return internal_; }
  void set_internal(bool v) { internal_ = v; }
 private:
  bool internal_{false};
};
}  // namespace esphome::text_sensor
