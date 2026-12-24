#pragma once

#include <string>

#include "esphome/components/ble_device_base/ble_device.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text/text.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "ruuvi_decode.h"

namespace esphome::ruuvi_temps {

/// One sensor the owner has set up. Its text entity holds the tag's address, what it is for and, for
/// "custom", a name: "CB:B8:33:4C:88:4F custom Bait fridge". Empty for none. Only the address
/// matters here. The page and the apps read the rest.
class Place {
 public:
  Place(int number, text::Text *setup) : number_(number), setup_(setup) {}
  void set_temperature(sensor::Sensor *s) { this->temperature_ = s; }
  void set_last_heard(sensor::Sensor *s) { this->last_heard_ = s; }
  void set_signal(sensor::Sensor *s) { this->signal_ = s; }
  void set_battery(sensor::Sensor *s) { this->battery_ = s; }

 protected:
  friend class RuuviTemps;

  int number_;
  text::Text *setup_;
  sensor::Sensor *temperature_{nullptr};
  sensor::Sensor *last_heard_{nullptr};
  sensor::Sensor *signal_{nullptr};
  sensor::Sensor *battery_{nullptr};

  uint64_t mac_{0};        // 0: no tag chosen
  uint64_t heard_ms_{0};   // when the tag was last heard, 0 for not yet
  uint64_t chosen_ms_{0};  // when this tag was chosen (or the unit started)
  Reading last_{NAN, NAN};
  int rssi_{0};
  bool stale_{true};       // nothing heard within the timeout: the readings are unknown
  uint64_t shown_ms_{0};   // when the readings were last published
  // For the log line every 10 minutes.
  uint32_t count_{0};
  uint32_t longest_gap_ms_{0};
};

class RuuviTemps final : public Component, public ble_device_base::ESPBTDeviceListener {
 public:
  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::LATE; }
  bool parse_device(const ble_device_base::ESPBTDevice &device) override;

  void set_timeout_ms(uint32_t ms) { this->timeout_ms_ = ms; }
  void set_found(text_sensor::TextSensor *s) { this->found_ = s; }
  void add_place(Place *p) { this->places_.push_back(p); }

 protected:
  struct Nearby {
    uint64_t mac;
    uint64_t heard_ms;
    float temperature;
    float rssi;   // smoothed over about 8 broadcasts: single ones vary by several dB
    float shown;  // the temperature in the list as last published
  };
  static constexpr size_t MAX_NEARBY = 6;
  static constexpr size_t MAX_PLACES = 4;   // as __init__.py allows

  void choose_(Place &p, const std::string &setup);
  void tick_();
  void show_(Place &p, uint64_t now);
  void note_nearby_(uint64_t mac, const Reading &r, int rssi, uint64_t now);
  void show_nearby_(uint64_t now);
  void log_places_();

  StaticVector<Place *, MAX_PLACES> places_;
  text_sensor::TextSensor *found_{nullptr};
  uint32_t timeout_ms_{600000};
  Nearby nearby_[MAX_NEARBY]{};
  bool nearby_changed_{true};     // a tag joined or left the list since it was published
  uint64_t nearby_shown_ms_{0};
};

}  // namespace esphome::ruuvi_temps
