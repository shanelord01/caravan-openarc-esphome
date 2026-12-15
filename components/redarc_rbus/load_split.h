#pragma once

#include <string>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "esphome/components/sensor/sensor.h"
#include "redarc_rbus.h"

namespace esphome {
namespace redarc_rbus {

// Splits the system's one load current between the Rogue outputs.
//
// Each time an output turns on or off while the display is streaming, the step in the load
// current is that output's draw. It is averaged into what is already known for that output and
// saved. A step is skipped when another output changed in the same few seconds, or when the
// readings around it are missing. What no output accounts for is the mixed load: gear that is
// always on, loads that cycle by themselves and anything not wired to a Rogue.
//
// Energy for each output, the mixed load and the whole load is added up every 10 seconds, for
// the Home Assistant Energy dashboard, and saved every 10 minutes so a restart loses little.
class LoadSplit : public Component, public RawListener {
 public:
  static const uint8_t MAX_OUTPUTS = SLOT_ROGUES * SLOT_OUTPUTS;

  void set_hub(RedarcRbus *hub) { this->hub_ = hub; }
  void set_voltage_sensor(sensor::Sensor *s) { this->voltage_ = s; }
  void set_load_power_sensor(sensor::Sensor *s) { this->load_power_ = s; }
  void set_load_energy_sensor(sensor::Sensor *s) { this->load_energy_ = s; }
  void set_mixed_power_sensor(sensor::Sensor *s) { this->mixed_power_ = s; }
  void set_mixed_energy_sensor(sensor::Sensor *s) { this->mixed_energy_ = s; }

  void setup() override;
  void loop() override;
  void on_shutdown() override;
  void dump_config() override;
  // After the hub, which hides the outputs not in use at its own setup.
  float get_setup_priority() const override { return setup_priority::LATE; }

  // Each streamed load current reading (PGN 127616, averaged current).
  void on_raw(uint32_t raw) override;

  // What each output draws, for the page: "rogue.output=amps/times;" for each output learned.
  std::string learned_text() const;
  // Forget what was learned (the energy totals stay).
  void forget();

 protected:
  struct Output {
    RedarcRbusSwitch *sw;
    sensor::Sensor *energy;
    uint8_t idx;  // rogue * SLOT_OUTPUTS + output, both from 0
    bool on;
    bool known;
  };
  struct Sample {
    uint32_t ms;
    float amps;
  };
  struct Pending {
    uint8_t out;  // index into outputs_
    bool on;
    uint32_t ms;
  };
  struct Learned {
    uint32_t magic;
    float amps[MAX_OUTPUTS];
    uint16_t count[MAX_OUTPUTS];
  };
  struct Energy {
    uint32_t magic;
    double wh[MAX_OUTPUTS];
    double load_wh;
    double mixed_wh;
  };

  void changed_(uint8_t out, bool on);
  void judge_(const Pending &p);
  bool mean_(uint32_t from, uint32_t to, float &mean, uint32_t &first) const;
  void tick_(uint32_t now);
  void publish_energy_();
  void save_energy_();

  RedarcRbus *hub_{nullptr};
  sensor::Sensor *voltage_{nullptr};
  sensor::Sensor *load_power_{nullptr};
  sensor::Sensor *load_energy_{nullptr};
  sensor::Sensor *mixed_power_{nullptr};
  sensor::Sensor *mixed_energy_{nullptr};

  std::vector<Output> outputs_;
  static const uint8_t RING = 72;  // one reading every 0.5 s at most: 36 s
  Sample ring_[RING]{};
  uint8_t ring_head_{0};
  uint8_t ring_len_{0};
  float load_{NAN};
  uint32_t load_ms_{0};  // when the last reading came

  std::vector<Pending> pending_;
  uint32_t recent_[8]{};  // when outputs last changed, any of them
  uint8_t recent_head_{0};

  Learned learned_{};
  Energy energy_{};
  ESPPreferenceObject learned_pref_;
  ESPPreferenceObject energy_pref_;
  uint32_t last_tick_{0};
  uint32_t last_publish_{0};
  uint32_t last_save_{0};
  float last_load_w_{NAN};
  float last_mixed_w_{NAN};
};

}  // namespace redarc_rbus
}  // namespace esphome
