#pragma once

#include "estimate.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/number/number.h"
#include "esphome/components/select/select.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"

namespace esphome::battery_time {

class BatteryTime;

// The charge the time left counts down to.
class Cutoff : public number::Number {
 public:
  void set_parent(BatteryTime *parent) { this->parent_ = parent; }

 protected:
  void control(float value) override;
  BatteryTime *parent_{nullptr};
};

class BatteryTime : public Component {
 public:
  void set_state_of_charge(sensor::Sensor *s) { this->soc_ = s; }
  void set_current(sensor::Sensor *s) { this->amps_ = s; }
  void set_charger_output_current(sensor::Sensor *s) { this->charger_ = s; }
  void set_capacity(number::Number *n) { this->capacity_ = n; }
  void set_battery_type(select::Select *s) { this->type_ = s; }
  void set_mains_active(binary_sensor::BinarySensor *b) { this->mains_ = b; }
  void set_car_active(binary_sensor::BinarySensor *b) { this->car_ = b; }
  void set_solar_active(binary_sensor::BinarySensor *b) { this->solar_ = b; }
  void set_solar_hourly_log(text_sensor::TextSensor *t) { this->solar_log_ = t; }
  void set_status(text_sensor::TextSensor *t) { this->status_ = t; }
  void set_time_left(sensor::Sensor *s) { this->left_ = s; }
  void set_time_to_full(sensor::Sensor *s) { this->to_full_ = s; }
  void set_cutoff(Cutoff *c) { this->cutoff_ = c; }

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void choose_cutoff(float value);

 protected:
  // Kept in flash. The cutoff is dropped when the battery is changed between lithium and lead-acid.
  struct Saved {
    uint32_t magic;
    float top_up_hours;  // 0 until a lead-acid charge has been timed
    uint8_t cutoff;      // 255 until the owner picks one
    uint8_t lithium;     // the battery it was picked for
    uint8_t type;        // the battery the top-up was timed on, plus 1. 0 until known
    uint8_t spare;
  };

  int type_index_() const;
  void update_cutoff_();
  void read_solar_log_(const std::string &log);
  float sun_left_(uint32_t now);
  void check_type_(uint32_t now);
  void check_plugs_(uint32_t now);
  void check_sun_(uint32_t now);
  void tick_();
  static void publish_(sensor::Sensor *s, float minutes);

  sensor::Sensor *soc_{nullptr};
  sensor::Sensor *amps_{nullptr};
  sensor::Sensor *charger_{nullptr};
  number::Number *capacity_{nullptr};
  select::Select *type_{nullptr};
  binary_sensor::BinarySensor *mains_{nullptr};
  binary_sensor::BinarySensor *car_{nullptr};
  binary_sensor::BinarySensor *solar_{nullptr};
  text_sensor::TextSensor *solar_log_{nullptr};
  text_sensor::TextSensor *status_{nullptr};
  sensor::Sensor *left_{nullptr};
  sensor::Sensor *to_full_{nullptr};
  Cutoff *cutoff_{nullptr};

  Current current_;
  TopUp top_up_;
  Saved saved_{};
  ESPPreferenceObject pref_;
  float sun_hours_{NAN};
  uint32_t sun_ms_{0};
  uint32_t type_ms_{0};  // since when the battery type has differed from the saved one
  bool type_differs_{false};
  uint32_t dark_ms_{0};  // since when solar has been off, while sunny_
  bool sunny_{false};    // the hour may still have solar in it
  int8_t plugs_{-1};  // mains and the car, -1 until both are known
};

}  // namespace esphome::battery_time
