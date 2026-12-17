#include "lean_update.h"
#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "esphome/components/network/util.h"
#ifdef USE_CRASH_REPORT
#include "esphome/components/crash_report/crash_report.h"
#endif

#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <esp_system.h>

namespace esphome::lean_update {

static const char *const TAG = "lean_update";

// Survives a software restart, not a power cut. Cleared as soon as it is read. Two words, the
// second the complement of the first, so leftover RTC memory can't pass for a request.
static RTC_NOINIT_ATTR uint32_t lean_flag[2];
static const uint32_t LEAN_MAGIC = 0x9E3D51C7;
static void set_flag(bool on) {
  lean_flag[0] = on ? LEAN_MAGIC : 0;
  lean_flag[1] = on ? ~LEAN_MAGIC : 0;
}

LeanUpdate *global_lean_update = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

static void log_memory(const char *when) {
  ESP_LOGI(TAG, "%s: internal RAM %u KB free, largest block %u KB", when,
           (unsigned) (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
           (unsigned) (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
}

void LeanUpdate::setup() {
  global_lean_update = this;
  // Only a restart this firmware asked for counts: not a power on, crash or watchdog.
  this->lean_ = lean_flag[0] == LEAN_MAGIC && lean_flag[1] == ~LEAN_MAGIC &&
                esp_reset_reason() == ESP_RST_SW;
  set_flag(false);
  ota::get_global_ota_callback()->add_global_state_listener(this);
  if (!this->lean_) {
    this->ble_->enable();
    this->disable_loop();
    return;
  }
  ESP_LOGW(TAG, "Started only to install an update: Bluetooth stays off");
}

void LeanUpdate::loop() {
  // Only a lean start loops: wait for the network, check for the update, install it. The
  // download itself blocks the loop, so the time limit can't cut it short.
  if (!this->poller_stopped_ && this->update_->is_ready()) {
    // The update entity's 12 hour poll mustn't start a second check (and a second https session)
    // while the update downloads. Stopped once the entity has set up, as that starts its poller.
    this->poller_stopped_ = true;
    this->update_->stop_poller();
  }
  uint32_t now = App.get_loop_component_start_time();
  if (now > this->timeout_ms_) {
    this->restart_normally_("Update not installed in time");
    return;
  }
  if (this->installing_) return;
  if (!network::is_connected()) return;
  if (this->online_ms_ == 0) {
    this->online_ms_ = now;
    log_memory("Lean start online");
  }
  switch (this->update_->state) {
    case update::UPDATE_STATE_AVAILABLE:
      this->installing_ = true;
      log_memory("Installing the update");
      // The download blocks the loop for about 20 s: give the screen 1.5 s to say "Installing"
      // first. The check that found the update has finished, and the poller is stopped, so
      // nothing else starts meanwhile.
      this->set_timeout("install", 1500, [this]() {
        if (this->update_->state != update::UPDATE_STATE_AVAILABLE) {
          this->installing_ = false;   // changed meanwhile: look again on the next loop
          return;
        }
        this->update_->perform(false);
      });
      break;
    case update::UPDATE_STATE_NO_UPDATE:
      this->restart_normally_("No update to install");
      break;
    default:
      // Not known yet: check now, and again every 30 s until the time limit. A check already
      // running is left alone (the update entity refuses a second one).
      if (this->last_ask_ms_ == 0 || now - this->last_ask_ms_ > 30000) {
        this->last_ask_ms_ = now;
        this->update_->update();
      }
      break;
  }
}

void LeanUpdate::on_ota_global_state(ota::OTAState state, float progress, uint8_t error,
                                     ota::OTAComponent *component) {
  if (component != this->ota_) return;  // USB and other uploads go ahead as they are
  if (state == ota::OTA_STARTED && !this->lean_) {
    // Nothing has been downloaded or written yet. Start again lean, and install from there.
    log_memory("Update asked for");
    set_flag(true);
#ifdef USE_CRASH_REPORT
    crash_report::note_restart("Restarting to install an update");
#endif
    ESP_LOGW(TAG, "Restarting with Bluetooth off to install the update");
    App.safe_reboot();
  }
  if (state == ota::OTA_ERROR && this->lean_) this->restart_normally_("Update failed");
}

void LeanUpdate::restart_normally_(const char *why) {
  ESP_LOGW(TAG, "%s: restarting normally", why);
  set_flag(false);
#ifdef USE_CRASH_REPORT
  crash_report::note_restart(why);
#endif
  App.safe_reboot();
}

void LeanUpdate::dump_config() {
  ESP_LOGCONFIG(TAG, "Lean update: %s, time limit %u s", this->lean_ ? "this is a lean start" : "ready",
                (unsigned) (this->timeout_ms_ / 1000));
}

}  // namespace esphome::lean_update
