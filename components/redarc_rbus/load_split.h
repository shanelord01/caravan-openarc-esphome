#pragma once

#include <string>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "esphome/components/sensor/sensor.h"
#include "redarc_rbus.h"

namespace esphome {
namespace redarc_rbus {

// Splits the system's one load current between the IO module outputs.
//
// Each time an output turns on or off while the display is streaming, the step in the load
// current is that output's draw: the readings from 3 s after the change, against those before it,
// each up to the next or back to the last change of any output. An output turned on and off again
// within about 10 s, with nothing else changing in between, is read as one pulse: the load while it was
// on against the load before and after. Each result is averaged into what is already known for that
// output and saved. A change is skipped when other outputs changed too close to it, or when the
// readings around it are missing.
//
// A fridge or freezer (by its RedVision name) is learned at the most it draws with its compressor
// running: a switch-on is also read up to 50 s later, as the compressor starts by itself, and the
// higher of the two counts. Its figure only goes up, as its draw climbs for minutes once the
// compressor runs. A result far over it counts once a second agrees, as their mean. A result far
// under it is the compressor resting, and set aside.
//
// The baseline is the load no output accounts for: gear that is always on, and fans and the like not
// wired to an IO module output. It is measured again whenever every output that is on has been
// learned and isn't a fridge, as the load less what they draw, and kept otherwise. The outputs that
// are on share the load above the baseline: the others take what they draw first, scaled down
// together if they add up to more, and a fridge takes what is left, up to the most it draws. The
// mixed load is the rest, never less than the baseline unless the whole load is.
//
// Energy for each output, the mixed load and the whole load is added up every 10 seconds, for
// the Home Assistant Energy dashboard, and saved every 10 minutes so a restart loses little. So is
// the energy into and out of the battery, and in from the car (DC-DC) and mains chargers.
class LoadSplit : public Component, public RawListener {
 public:
  static const uint8_t MAX_OUTPUTS = SLOT_MODULES * SLOT_OUTPUTS;

  void set_hub(RedarcRbus *hub) { this->hub_ = hub; }
  void set_voltage_sensor(sensor::Sensor *s) { this->voltage_ = s; }
  void set_load_power_sensor(sensor::Sensor *s) { this->load_power_ = s; }
  void set_load_energy_sensor(sensor::Sensor *s) { this->load_energy_ = s; }
  void set_mixed_power_sensor(sensor::Sensor *s) { this->mixed_power_ = s; }
  void set_mixed_energy_sensor(sensor::Sensor *s) { this->mixed_energy_ = s; }
  // Battery power (W, negative while discharging), and the energy in and out of the battery.
  void set_battery_power_source(sensor::Sensor *s) { this->battery_power_ = s; }
  void set_battery_charge_energy_sensor(sensor::Sensor *s) { this->flow_sensors_[CHARGE] = s; }
  void set_battery_discharge_energy_sensor(sensor::Sensor *s) { this->flow_sensors_[DISCHARGE] = s; }
  // Car (DC-DC) and mains charger inputs: their volts and amps, and the power and energy in.
  void set_car_sources(sensor::Sensor *v, sensor::Sensor *a) { this->in_v_[CAR] = v; this->in_a_[CAR] = a; }
  void set_mains_sources(sensor::Sensor *v, sensor::Sensor *a) { this->in_v_[MAINS] = v; this->in_a_[MAINS] = a; }
  void set_car_power_sensor(sensor::Sensor *s) { this->in_power_[CAR] = s; }
  void set_mains_power_sensor(sensor::Sensor *s) { this->in_power_[MAINS] = s; }
  void set_car_energy_sensor(sensor::Sensor *s) { this->flow_sensors_[CAR_IN] = s; }
  void set_mains_energy_sensor(sensor::Sensor *s) { this->flow_sensors_[MAINS_IN] = s; }

  void setup() override;
  void loop() override;
  void on_shutdown() override;
  void dump_config() override;
  // After the hub, which hides the outputs not in use at its own setup.
  float get_setup_priority() const override { return setup_priority::LATE; }

  // Each streamed load current reading (PGN 127616, averaged current).
  void on_raw(uint32_t raw) override;

  // What each output draws, for the page: "base=amps;" with the baseline once it is known, then
  // "module.output=amps/times;" for each output learned, with "f" after the times for a fridge.
  std::string learned_text() const;
  // Forget what was learned (the energy totals stay).
  void forget();

 protected:
  struct Output {
    RedarcRbusSwitch *sw;
    sensor::Sensor *energy;
    uint8_t idx;  // module * SLOT_OUTPUTS + output, both from 0
    bool on;
    bool known;
    bool cycles;  // a fridge or freezer, by its RedVision name: looked up again every tick
  };
  struct Sample {
    uint32_t ms;
    float amps;
  };
  struct Change {
    uint8_t out;  // index into outputs_
    bool on;
    uint32_t ms;
    bool has_before;  // the steady load just before it, worked out when it happened
    float before;
  };
  struct Base {
    uint32_t magic;
    float amps;
  };
  struct Learned {
    uint32_t magic;
    float amps[MAX_OUTPUTS];
    uint16_t count[MAX_OUTPUTS];
  };
  enum { CHARGE, DISCHARGE, CAR_IN, MAINS_IN, FLOWS };
  enum { CAR, MAINS, INPUTS };
  struct Flows {
    uint32_t magic;
    double wh[FLOWS];
  };
  struct Energy {
    uint32_t magic;
    double wh[MAX_OUTPUTS];
    double load_wh;
    double mixed_wh;
  };

  void changed_(uint8_t out, bool on);
  bool neighbours_(const Change &c, uint32_t &prev, bool &has_prev, uint32_t &next, bool &has_next) const;
  bool before_(const Change &c, float &mean) const;
  bool after_(const Change &c, float &mean) const;
  bool late_(const Change &c, float &mean) const;
  bool cycles_(uint8_t out) const { return this->outputs_[out].cycles; }
  bool pulse_(const Change &on, const Change &off);
  void edge_(const Change &c);
  void learn_(uint8_t out, float step, const char *how, float from, float to);
  bool mean_(uint32_t from, uint32_t to, uint8_t min_n, float &mean) const;
  bool median_(uint32_t from, uint32_t to, uint8_t min_n, float &median) const;
  void update_base_(uint32_t now);
  void tick_(uint32_t now);
  void publish_energy_();
  void add_flows_(float hours);
  void save_energy_();

  RedarcRbus *hub_{nullptr};
  sensor::Sensor *voltage_{nullptr};
  sensor::Sensor *load_power_{nullptr};
  sensor::Sensor *load_energy_{nullptr};
  sensor::Sensor *mixed_power_{nullptr};
  sensor::Sensor *mixed_energy_{nullptr};
  sensor::Sensor *battery_power_{nullptr};
  sensor::Sensor *in_v_[INPUTS]{};
  sensor::Sensor *in_a_[INPUTS]{};
  sensor::Sensor *in_power_[INPUTS]{};
  float last_in_w_[INPUTS]{NAN, NAN};
  sensor::Sensor *flow_sensors_[FLOWS]{};
  Flows flows_{};
  ESPPreferenceObject flows_pref_;

  std::vector<Output> outputs_;
  static const uint8_t RING = 120;  // one reading every 0.5 s at most: 60 s
  Sample ring_[RING]{};
  uint8_t ring_head_{0};
  uint8_t ring_len_{0};
  float load_{NAN};
  uint32_t load_ms_{0};  // when the last reading came

  std::vector<Change> pending_;  // changes still to learn from, oldest first
  static const uint8_t HIST = 32;
  Change hist_[HIST]{};  // the last changes of any output
  uint8_t hist_head_{0};
  uint8_t hist_len_{0};

  Learned learned_{};
  uint8_t odd_[MAX_OUTPUTS]{};       // results in a row far from what is learned, for each output
  float odd_amps_[MAX_OUTPUTS]{};    // and their average
  Energy energy_{};
  float base_{NAN};  // the baseline load, NAN until measured
  ESPPreferenceObject base_pref_;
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
