#pragma once

#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/climate_ir/climate_ir.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/text/text.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/time/real_time_clock.h"
#include "webasto_ir.h"

namespace esphome::webasto_ac {

// Webasto Cool Top Trail (Zone RV vans) by infrared. Every frame carries the whole state:
// mode, fan, set point, power and the clock. The aircon can't reply, so the entity shows
// what was last sent. Nothing is sent at start-up, only when someone changes a setting.
class WebastoAC final : public climate_ir::ClimateIR {
 public:
  WebastoAC()
      : climate_ir::ClimateIR(16, 30, 1.0f, true, true,
                              {climate::CLIMATE_FAN_AUTO, climate::CLIMATE_FAN_LOW, climate::CLIMATE_FAN_MEDIUM,
                               climate::CLIMATE_FAN_HIGH},
                              {}, {climate::CLIMATE_PRESET_NONE, climate::CLIMATE_PRESET_SLEEP}) {}

  void set_mains_connected(binary_sensor::BinarySensor *s) { this->mains_ = s; }
  void set_inverter(switch_::Switch *s) { this->inverter_ = s; }
  void set_link_status(text_sensor::TextSensor *s) { this->link_ = s; }
  void set_enabled(switch_::Switch *s) { this->enabled_ = s; }

  // Turns it off, or on in the mode it last ran in: the S3R screen's long press. The same rules
  // as a change from the page apply (control()).
  void toggle() {
    auto call = this->make_call();
    call.set_mode(this->mode == climate::CLIMATE_MODE_OFF ? this->last_on_mode_ : climate::CLIMATE_MODE_OFF);
    call.perform();
  }
  void set_time(time::RealTimeClock *t) { this->time_ = t; }
  void set_status(text_sensor::TextSensor *s) { this->status_ = s; }
  void set_van_template(text::Text *t) { this->van_template_ = t; }

  void setup() override {
    climate_ir::ClimateIR::setup();
    if (this->mode != climate::CLIMATE_MODE_OFF) this->last_on_mode_ = this->mode;
    this->status_->publish_state("Nothing sent since start-up");
  }

 protected:
  void control(const climate::ClimateCall &call) override {
    const char *why = this->refuse_(call);
    if (why != nullptr) {
      ESP_LOGW("webasto_ac", "Not sent: %s", why);
      this->status_->publish_state(std::string("Not sent: ") + why);
      this->publish_state();  // put the controls back to what was last sent
      return;
    }
    // While off, a set point, fan or sleep change is kept for the next Turn on, not sent: sending
    // it would be an Off frame, which would switch off an aircon started from the handheld remote.
    if (this->mode == climate::CLIMATE_MODE_OFF && !call.get_mode().has_value()) {
      if (call.get_target_temperature().has_value()) this->target_temperature = *call.get_target_temperature();
      if (call.get_fan_mode().has_value()) this->fan_mode = call.get_fan_mode();
      if (call.get_preset().has_value()) this->preset = call.get_preset();
      this->publish_state();
      return;
    }
    climate_ir::ClimateIR::control(call);
  }

  // Why a change must not be sent, or nullptr.
  const char *refuse_(const climate::ClimateCall &call) {
    // The same rules for every change from the page, the screen or Home Assistant.
    if (!this->enabled_->state) return "air conditioner control is off in Settings";
    if (this->van_template_->state.rfind("Zone RV", 0) != 0) return "the air conditioner needs the Zone RV van template";
    // Off needs neither 240 V nor the display link: an Off frame is safe to send at any time, and
    // a running aircon must always be stoppable without its handheld remote.
    if (call.get_mode().has_value() && *call.get_mode() == climate::CLIMATE_MODE_OFF) return nullptr;
    // It needs 240 V: mains power or the inverter on, read from a live link to the display (values
    // from before a dropped link may be stale). This guards commands only: it doesn't turn a
    // running aircon off when power goes.
    if (this->link_->state != "Streaming") return "the unit isn't connected to the display";
    bool mains = this->mains_->has_state() && this->mains_->state;
    if (!mains && !this->inverter_->state) return "no mains power and the inverter is off";
    return nullptr;
  }

  static uint8_t bcd_(int v) { return ((v / 10) << 4) | (v % 10); }

  void transmit_state() override {
    using namespace climate;
    if (this->mode != CLIMATE_MODE_OFF) this->last_on_mode_ = this->mode;
    ClimateMode m = this->last_on_mode_;  // off keeps the mode it last ran in, as the handheld remote does

    uint8_t mode_code = 0x8;
    switch (m) {
      case CLIMATE_MODE_DRY: mode_code = 0x1; break;
      case CLIMATE_MODE_COOL: mode_code = 0x2; break;
      case CLIMATE_MODE_FAN_ONLY: mode_code = 0x4; break;
      case CLIMATE_MODE_HEAT_COOL: mode_code = 0xA; break;
      default: mode_code = 0x8; break;
    }
    uint8_t fan_code = 0x1;
    switch (this->fan_mode.value_or(CLIMATE_FAN_AUTO)) {
      case CLIMATE_FAN_LOW: fan_code = 0x8; break;
      case CLIMATE_FAN_MEDIUM: fan_code = 0x4; break;
      case CLIMATE_FAN_HIGH: fan_code = 0x2; break;
      default: fan_code = 0x1; break;
    }
    // The remote's own rules: dry runs on low fan, and auto fan exists only in heat and cool.
    // The entity takes the same values, so it shows what was sent.
    if (m == CLIMATE_MODE_DRY) fan_code = 0x8, this->fan_mode = CLIMATE_FAN_LOW;
    else if ((m == CLIMATE_MODE_FAN_ONLY || m == CLIMATE_MODE_HEAT_COOL) && fan_code == 0x1)
      fan_code = 0x2, this->fan_mode = CLIMATE_FAN_HIGH;

    int temp = (int) lroundf(this->target_temperature);
    temp = clamp(temp, 16, 30);
    bool sleep = this->preset.value_or(CLIMATE_PRESET_NONE) == CLIMATE_PRESET_SLEEP &&
                 (m == CLIMATE_MODE_HEAT || m == CLIMATE_MODE_COOL);
    if (!sleep) this->preset = CLIMATE_PRESET_NONE;

    ESPTime now = this->time_->now();
    bool clock = now.is_valid();

    webasto_ir::Frame f{};
    f[0] = 0x16;
    f[1] = (fan_code << 4) | mode_code;
    f[2] = clock ? bcd_(now.minute) : 0;
    f[3] = clock ? bcd_(now.hour) : 0;
    f[4] = 0x09;  // timer hours 09 and 10, both timers off: the values the remote sends
    f[5] = 0x10;
    f[6] = bcd_(temp);
    f[7] = sleep ? 0x02 : 0x00;
    f[10] = this->mode == CLIMATE_MODE_OFF ? 0x0C : 0x08;
    f[14] = clock ? bcd_(now.second) : 0;  // f[8,9,11,12,13,15]: timers 0 min, Celsius, panel on and unlocked
    for (size_t start : {0u, 8u}) f[start + 7] = (webasto_ir::checksum(f, start) << 4) | (f[start + 7] & 15);

    auto raw = webasto_ir::encode(f);
    if (raw.empty()) {
      this->status_->publish_state("Not sent: frame failed its check");
      return;
    }
    auto tx = this->transmitter_->transmit();
    tx.get_data()->set_data(raw);
    tx.get_data()->set_carrier_frequency(38000);
    tx.perform();
    ESP_LOGI("webasto_ac", "Sent %s", webasto_ir::format(f).c_str());

    char buf[40];
    if (clock) snprintf(buf, sizeof(buf), "Sent at %02d:%02d", now.hour, now.minute);
    else snprintf(buf, sizeof(buf), "Sent (clock not set)");
    this->status_->publish_state(buf);
  }

  binary_sensor::BinarySensor *mains_{nullptr};
  switch_::Switch *inverter_{nullptr};
  text_sensor::TextSensor *link_{nullptr};
  switch_::Switch *enabled_{nullptr};
  time::RealTimeClock *time_{nullptr};
  text_sensor::TextSensor *status_{nullptr};
  text::Text *van_template_{nullptr};
  climate::ClimateMode last_on_mode_{climate::CLIMATE_MODE_HEAT_COOL};
};

}  // namespace esphome::webasto_ac
