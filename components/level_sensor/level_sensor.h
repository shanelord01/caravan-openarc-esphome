#pragma once

#ifdef USE_ESP32

#include <mutex>
#include <string>

#include "esphome/components/ble_client/ble_client.h"
#include "esphome/components/esp32_ble_tracker/esp32_ble_tracker.h"
#include "esphome/components/select/select.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/time/real_time_clock.h"
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "level_math.h"

namespace esphome::level_sensor {

namespace espbt = esphome::esp32_ble_tracker;

static const uint8_t SKIPS = 8;  // sensors the owner said weren't theirs, in one search

class LevelSensor : public Component, public ble_client::BLEClientNode, public espbt::ESPBTDeviceListener {
 public:
  void set_time(time::RealTimeClock *t) { this->time_ = t; }
  void set_display(ble_client::BLEClient *c) { this->display_ = c; }
  void set_fitted_in(select::Select *s) { this->fitted_ = s; }
  void set_status(text_sensor::TextSensor *t) { this->status_ = t; }

  void setup() override;
  void loop() override;
  void dump_config() override;
  // After the Bluetooth client has set itself up, which turns it on.
  float get_setup_priority() const override { return setup_priority::LATE; }

  bool parse_device(const espbt::ESPBTDevice &device) override;
  void gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if, esp_ble_gattc_cb_param_t *param) override;

  /// For the page and the apps, asked from the web server's task. open: a Level screen is showing, so
  /// keep reading. wake: someone tapped Carry on or Try again.
  std::string json(bool open, bool wake, bool admin);
  /// A tap on the page or in an app, from the web server's task. Null when done, or why not.
  const char *act(const std::string &act, const std::string &val);

 protected:
  struct Saved {
    uint32_t magic;
    uint8_t addr[6];  // all 0: no sensor
    uint8_t addr_type;
    uint8_t inches;
    uint16_t width;   // mm, wheel to wheel. 0: not entered
    uint16_t length;  // mm, wheels to jockey wheel, or front to back wheels
    uint16_t rain_roll, rain_pitch;  // the saved rain position, see pack()
    float hitch;      // the saved pitch, NAN when there is none
    uint32_t hitch_at;  // Unix time, 0 when the clock wasn't set
  };
  enum Find : uint8_t { FIND_NO, FIND_LOOK, FIND_TRIAL };

  bool has_() const;
  bool has_rain_() const { return packed(this->saved_.rain_roll) && packed(this->saved_.rain_pitch); }
  void forget_saved_();
  bool no_hitch_() const { return this->motor_; }
  bool live_(uint32_t now) const;
  void want_(bool on, uint64_t addr);
  bool hold_(uint32_t now);
  void forget_readings_();

  time::RealTimeClock *time_{nullptr};
  ble_client::BLEClient *display_{nullptr};
  select::Select *fitted_{nullptr};
  text_sensor::TextSensor *status_{nullptr};
  ESPPreferenceObject pref_;

  // Main loop only.
  uint16_t roll_handle_{0}, pitch_handle_{0};
  uint8_t registered_{0};
  bool wanted_{false};
  uint64_t target_{0};
  bool display_waits_{false};
  uint32_t display_ms_{0};  // since when the display has been waiting to connect
  bool failed_{false};      // the last try to connect to the sensor failed
  uint32_t failed_ms_{0};
  uint32_t quiet_ms_{0};    // since when it has been connected with no readings
  bool was_ready_{false};   // its services have been read, so readings should come

  // Shared with the web server's task, under mu_.
  std::mutex mu_;
  Saved saved_{};
  bool dirty_{false};       // saved_ has to go to flash
  bool motor_{false};       // a motorhome or 4WD: it has no hitch to raise
  Smooth roll_, pitch_;
  Flat side_, front_;
  Ready ready_;
  Flat rain_;               // at the saved rain position
  uint32_t roll_ms_{0}, pitch_ms_{0};
  bool has_roll_{false}, has_pitch_{false};
  uint32_t read_ms_{0};     // the last reading, 0 for none since the unit started
  uint32_t open_ms_{0};     // when a Level screen last asked
  bool open_{false};
  bool paused_{false};
  bool again_{false};       // Try again was tapped
  uint32_t moved_ms_{0};    // since when it has stood still
  float moved_roll_{NAN}, moved_pitch_{NAN};
  uint32_t try_ms_{0};      // since when it has been trying to connect
  bool other_{false};       // connected, but it has none of the values
  Find find_{FIND_NO};
  uint32_t find_ms_{0};
  uint32_t find_seen_ms_{0};  // when the admin finding a sensor last asked
  uint64_t trial_{0};       // the sensor being shown to the owner
  uint8_t trial_type_{0};
  int trial_rssi_{-127};
  uint64_t skip_[SKIPS]{};
  uint8_t skips_{0};
};

}  // namespace esphome::level_sensor

#endif
