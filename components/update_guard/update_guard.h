#pragma once

#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/preferences.h"
#include "esphome/components/ota/ota_backend.h"
#include "esphome/components/redarc_rbus/load_split.h"
#include "esphome/components/redarc_rbus/redarc_rbus.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/time/real_time_clock.h"
#include "esphome/components/update/update_entity.h"
#include "esphome/components/wifi/wifi_component.h"
#include "automatic.h"
#include "image_tag.h"
#include "trial.h"

#include <atomic>
#include <esp_event.h>
#include <esp_partition.h>
#include <functional>

namespace esphome::update_guard {

// See __init__.py.
class UpdateGuard : public PollingComponent, public ota::OTAGlobalStateListener {
 public:
  void set_hub(redarc_rbus::RedarcRbus *hub) { this->hub_ = hub; }
  void set_loads(redarc_rbus::LoadSplit *loads) { this->loads_ = loads; }
  void set_ota(ota::OTAComponent *ota) { this->ota_ = ota; }
  void set_update(update::UpdateEntity *update) { this->update_ = update; }
  void set_tailscale(std::function<bool()> &&on, std::function<bool()> &&ok) {
    this->tailscale_on_ = std::move(on);
    this->tailscale_ok_ = std::move(ok);
  }
  void set_tailcat(std::function<bool()> &&on, std::function<bool()> &&ok) {
    this->tailcat_on_ = std::move(on);
    this->tailcat_ok_ = std::move(ok);
  }

  void set_last_update(text_sensor::TextSensor *s) { this->last_update_ = s; }
  // Whether the setting is on, and whether the timezone is known.
  void set_automatic(time::RealTimeClock *clock, std::function<bool()> &&on, std::function<bool()> &&zone) {
    this->clock_ = clock;
    this->automatic_on_ = std::move(on);
    this->zone_known_ = std::move(zone);
  }

  // Straight after the crash report has read why the unit restarted, before most of the rest
  // starts, and before lean_update, which restarts the unit when an update is asked for.
  float get_setup_priority() const override { return setup_priority::BUS - 1.0f; }
  void setup() override;
  void update() override;
  void dump_config() override;
  void on_ota_global_state(ota::OTAState state, float progress, uint8_t error,
                           ota::OTAComponent *component) override;

  // The last update, and whether it stayed.
  const Record &record() const { return this->record_; }

  // From safe mode, which starts none of the other components: a version on trial that keeps
  // crashing too early for setup() to count it.
  static void on_safe_mode();

 protected:
  uint8_t remote_on_() const;
  uint8_t remote_ok_() const;
  void save_();
  bool refuse_(const esp_partition_t *next, const ImageTag &tag, bool offered);
  void note_offer_();
  void watch_(uint32_t seconds);
  void automatic_();
  void show_last_update_();
  static void on_wifi_lost_(void *arg, esp_event_base_t base, int32_t id, void *data);

  redarc_rbus::RedarcRbus *hub_{nullptr};
  redarc_rbus::LoadSplit *loads_{nullptr};
  update::UpdateEntity *update_{nullptr};
  ota::OTAComponent *ota_{nullptr};
  std::function<bool()> tailscale_on_, tailscale_ok_, tailcat_on_, tailcat_ok_;
  ESPPreferenceObject pref_;
  Record record_{};
  Clocks clocks_{};
  uint32_t last_ms_{0};
  uint32_t saved_trial_s_{0};
  // Written by the system's event task.
  std::atomic<uint32_t> net_ms_{0};  // when a network in range last refused the unit
  std::atomic<uint32_t> net_{0};     // hash of its name, 0 if none has
  bool listening_{false};
  uint32_t online_ms_{0};     // when the update check last got an answer
  bool online_{false};
  uint32_t asked_ms_{0};      // when this last asked for one
  bool asked_{false};
  // Installing updates automatically.
  text_sensor::TextSensor *last_update_{nullptr};
  time::RealTimeClock *clock_{nullptr};
  std::function<bool()> automatic_on_, zone_known_;
  ESPPreferenceObject offer_pref_;
  Offer offer_{};
  uint32_t uses_{0};          // the page and display counters when last looked at
  uint32_t busy_ms_{0};       // when one of them last changed
  uint32_t auto_asked_ms_{0};
  bool auto_asked_{false};
  bool installing_{false};    // the update starting now was not asked for by anyone
};

}  // namespace esphome::update_guard
