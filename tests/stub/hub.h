#pragma once
#define USE_TEXT_SENSOR
// Stands in for the hub (redarc_rbus.h is empty off the ESP32): included before anything else.
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>
#include "esphome/components/sensor/sensor.h"
namespace esphome::redarc_rbus {
static const uint8_t SLOT_MODULES = 4;
static const uint8_t SLOT_OUTPUTS = 12;
class RawListener {
 public:
  virtual void on_raw(uint32_t raw) = 0;
};
class RedarcRbusSwitch {
 public:
  bool state{false};
  bool hidden{false};  // an output not in use
  bool fresh{true};    // no state yet
  bool is_internal() const { return this->hidden; }
  void add_on_state_callback(std::function<void(bool)> &&f) { this->cb_.push_back(std::move(f)); }
  void publish_state(bool on) { this->state = on; this->fresh = false; for (auto &f : this->cb_) f(on); }
  void reset() { this->cb_.clear(); this->state = false; this->fresh = true; }
  // As the real one: shown as soon as it is sent. "write" is the van.
  std::function<bool(bool)> write;
  void turn_on() { if (!this->write || this->write(true)) this->publish_state(true); }
  void turn_off() { if (!this->write || this->write(false)) this->publish_state(false); }
 private:
  std::vector<std::function<void(bool)>> cb_;
};
class RedarcRbus {
 public:
  struct OutputEnergy { RedarcRbusSwitch *sw; uint8_t module; uint8_t output; sensor::Sensor *energy; };
  std::vector<OutputEnergy> outputs;
  std::set<int> fridges;  // module * SLOT_OUTPUTS + output, by name
  const std::vector<OutputEnergy> &output_energy() const { return this->outputs; }
  bool link{true};
  const char *block{nullptr};
  const char *master{"on"};
  bool held{false}, holding{false};
  int watch_m{-1}, watch_o{-1};
  int8_t seen{-1};
  bool ready() const { return this->link; }
  const char *master_block() const { return this->block; }
  const char *master_state() const { return this->master; }
  bool outputs_held() const { return this->held; }
  bool output_reported(uint8_t, uint8_t) const { return true; }
  std::function<int8_t(uint8_t, uint8_t)> reported;
  int8_t output_state(uint8_t m, uint8_t o) const { return this->link && this->reported ? this->reported(m, o) : -1; }
  uint32_t layout{1};
  uint8_t modules{4};
  uint32_t layout_id(uint8_t n) const { return this->layout * 10 + std::min(n, this->modules); }
  uint8_t layout_modules() const { return this->modules; }
  bool reading{false}, kept{false};
  bool reading_names() const { return this->reading; }
  void keep_layout(bool on) { this->kept = on; }
  void hold_link(bool on) { this->holding = on; }
  void watch_output(uint8_t m, uint8_t o) { this->watch_m = m; this->watch_o = o; this->seen = -1; }
  int8_t watched() const { return this->seen; }
  bool slot_cycles(uint8_t m, uint8_t o) const { return this->fridges.count(m * SLOT_OUTPUTS + o) != 0; }
};
}  // namespace esphome::redarc_rbus
