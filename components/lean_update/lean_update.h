#pragma once

#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/components/esp32_ble/ble.h"
#include "esphome/components/http_request/ota/ota_http_request.h"
#include "esphome/components/http_request/update/http_request_update.h"
#include "esphome/components/ota/ota_backend.h"

namespace esphome::lean_update {

// See __init__.py.
class LeanUpdate : public Component, public ota::OTAGlobalStateListener {
 public:
  void set_ble(esp32_ble::ESP32BLE *ble) { this->ble_ = ble; }
  void set_ota(http_request::OtaHttpRequestComponent *ota) { this->ota_ = ota; }
  void set_update(http_request::HttpRequestUpdate *update) { this->update_ = update; }
  void set_time_limit(uint32_t ms) { this->timeout_ms_ = ms; }

  // After esp32_ble's setup, which would otherwise undo the choice made here.
  float get_setup_priority() const override { return setup_priority::BLUETOOTH - 10.0f; }
  void setup() override;
  void loop() override;
  void dump_config() override;
  void on_ota_global_state(ota::OTAState state, float progress, uint8_t error,
                           ota::OTAComponent *component) override;

  // True on the start made only to install an update: Bluetooth stays off.
  bool is_lean() const { return this->lean_; }
  // On a lean start: the download has begun.
  bool is_installing() const { return this->installing_; }

 protected:
  void restart_normally_(const char *why);

  esp32_ble::ESP32BLE *ble_{nullptr};
  http_request::OtaHttpRequestComponent *ota_{nullptr};
  http_request::HttpRequestUpdate *update_{nullptr};
  uint32_t timeout_ms_{300000};
  uint32_t online_ms_{0};      // when the network came up on a lean start
  bool lean_{false};
  uint32_t last_ask_ms_{0};    // when the update check was last asked for
  bool installing_{false};
  bool poller_stopped_{false};
};

extern LeanUpdate *global_lean_update;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

}  // namespace esphome::lean_update
