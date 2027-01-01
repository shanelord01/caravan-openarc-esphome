#pragma once
// Just enough of ESPHome to run the load split on a computer. See tests/load_split_test.cpp.
#include <cstdint>
namespace esphome {
namespace setup_priority { static const float LATE = -100.0f; }
class Component {
 public:
  virtual ~Component() = default;
  virtual void setup() {}
  virtual void loop() {}
  virtual void on_shutdown() {}
  virtual void dump_config() {}
  void mark_failed() {}
  virtual float get_setup_priority() const { return 0; }
};
}  // namespace esphome
