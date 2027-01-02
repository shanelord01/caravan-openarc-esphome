#include "update_guard.h"
#include "esphome/core/application.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/components/caravan_auth/caravan_auth.h"
#include "esphome/components/redarc_rbus/load_steps.h"
#include "esphome/components/watchdog/watchdog.h"
#ifdef USE_LEAN_UPDATE
#include "esphome/components/lean_update/lean_update.h"
#endif
#ifdef USE_CRASH_REPORT
#include "esphome/components/crash_report/crash_report.h"
#endif

#include <esp_app_desc.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <ctime>

namespace esphome::update_guard {

static const char *const TAG = "update_guard";
static const uint32_t PREF_KEY = 0x55474431;    // "UGD1"
static const uint32_t OFFER_KEY = 0x55474132;   // "UGA2"
static const time_t CLOCK_SET = 1704067200;     // a later Unix time means the clock is set
static const uint32_t SAVE_EVERY_S = 600;       // how much of the trial a power cut can lose
static const uint32_t ASK_EVERY_MS = 20 * 60 * 1000;
static const uint32_t ONLINE_FOR_MS = 30 * 60 * 1000;

extern "C" {
extern const ImageTag openarc_image_tag;
const ImageTag openarc_image_tag __attribute__((used, section(".rodata_custom_desc"))) = {
    IMAGE_TAG_MAGIC, UPDATE_GUARD_BOARD, ESPHOME_PROJECT_VERSION};
}

static const char *const WHY_TEXT[] = {
    "",
    "it stopped in its first minute",
    "the power was cut in its first minute",
    "it kept crashing",
    "it could not join the Wi-Fi",
    "it could not connect to the display",
    "it could not restore remote access",
    "the download was not that version for this unit",
};
static const char *why_text(uint8_t why) {
  return why < sizeof(WHY_TEXT) / sizeof(WHY_TEXT[0]) ? WHY_TEXT[why] : "";
}

static Reset reset_kind() {
  switch (esp_reset_reason()) {
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_CPU_LOCKUP:
      return RESET_CRASH;
    case ESP_RST_POWERON:
    case ESP_RST_EXT:
    case ESP_RST_BROWNOUT:
    case ESP_RST_PWR_GLITCH:
    case ESP_RST_USB:
    case ESP_RST_JTAG:
      return RESET_POWER;
    default:
      return RESET_OTHER;
  }
}

static uint32_t name_hash(const StringRef &ssid) {
  uint32_t h = 2166136261UL;
  for (size_t i = 0; i < ssid.size(); i++) h = (h ^ (uint8_t) ssid[i]) * 16777619UL;
  return h == 0 ? 1 : h;
}

static uint32_t current_net() {
  if (wifi::global_wifi_component == nullptr || !wifi::global_wifi_component->is_connected()) return 0;
  char buf[wifi::SSID_BUFFER_SIZE];
  const char *ssid = wifi::global_wifi_component->wifi_ssid_to(buf);
  return ssid[0] == 0 ? 0 : name_hash(StringRef(ssid));
}

// Start of the SHA-256 of the image in a slot. Checks the whole image, so it takes a second or two.
static bool image_sha(const esp_partition_t *part, uint8_t (&out)[16]) {
  uint8_t sha[32];
  if (part == nullptr || esp_partition_get_sha256(part, sha) != ESP_OK) return false;
  memcpy(out, sha, sizeof(out));
  return true;
}

// Chooses the version before for the next start. False if it isn't there, or can't be used.
static bool choose_previous(const Record &r) {
  const esp_partition_t *running = esp_ota_get_running_partition();
  const esp_partition_t *other = esp_ota_get_next_update_partition(nullptr);
  if (other == nullptr || other == running) return false;
  esp_app_desc_t desc;
  if (esp_ota_get_partition_description(other, &desc) != ESP_OK) {
    ESP_LOGE(TAG, "No earlier version to go back to");
    return false;
  }
  desc.version[sizeof(desc.version) - 1] = 0;
  if (esphome_version(desc.version) < OLDEST_ESPHOME) {
    ESP_LOGE(TAG, "The earlier version (ESPHome %s) can't read the saved settings: staying", desc.version);
    return false;
  }
  watchdog::WatchdogManager watchdog(30000);
  // Another update may have been written over it since, and refused.
  uint8_t sha[16];
  if (!image_sha(other, sha) || memcmp(sha, r.before, sizeof(sha)) != 0) {
    ESP_LOGE(TAG, "The version before is gone: staying");
    return false;
  }
  const esp_err_t err = esp_ota_set_boot_partition(other);
  if (err != ESP_OK) ESP_LOGE(TAG, "Can't go back: %s", esp_err_to_name(err));
  return err == ESP_OK;
}

// True if the unit must now restart into the version before. The record is saved first, so a
// power cut at any point can't start this version's trial again.
static bool prepare_to_go_back(ESPPreferenceObject &pref, Record &r) {
  leave(r);
  pref.save(&r);
  global_preferences->sync();
  if (choose_previous(r)) {
    ESP_LOGE(TAG, "Going back to the version before: %s", why_text(r.why));
#ifdef USE_CRASH_REPORT
    crash_report::note_restart("Going back to the version before the update");
#endif
    return true;
  }
  r.state = GOOD;  // nowhere to go: stop trying
  pref.save(&r);
  global_preferences->sync();
  return false;
}

static Boot this_boot() {
  const esp_partition_t *running = esp_ota_get_running_partition();
  esp_ota_img_states_t image = ESP_OTA_IMG_UNDEFINED;
  esp_ota_get_state_partition(running, &image);
  Boot b{};
  b.version = ESPHOME_PROJECT_VERSION;
  b.slot = running->address;
  b.fresh = image == ESP_OTA_IMG_PENDING_VERIFY;
  const esp_partition_t *other = esp_ota_get_next_update_partition(nullptr);
  esp_ota_img_states_t other_image;
  b.other_known = other != nullptr && esp_ota_get_state_partition(other, &other_image) == ESP_OK;
  if (b.fresh) {
    watchdog::WatchdogManager watchdog(30000);
    if (!image_sha(other, b.other)) memset(b.other, 0, sizeof(b.other));
  }
  b.reset = reset_kind();
  b.steps = redarc_rbus::LoadSteps::unfinished();
  return b;
}

void UpdateGuard::setup() {
  this->pref_ = global_preferences->make_preference<Record>(PREF_KEY, true);
  if (!this->pref_.load(&this->record_)) this->record_ = {};
  this->offer_pref_ = global_preferences->make_preference<Offer>(OFFER_KEY, true);
  if (!this->offer_pref_.load(&this->offer_)) this->offer_ = {};
  switch (on_boot(this->record_, this_boot())) {
    case GO_BACK:
      // Too early for a safe reboot: the rest has not started.
      if (prepare_to_go_back(this->pref_, this->record_)) esp_restart();
      break;
    case SAVE:
      this->save_();
      break;
    default:
      break;
  }
  if (this->record_.state == TRIAL)
    ESP_LOGI(TAG, "Watching %s: %u min of 24 h, %u crash(es)", this->record_.to,
             (unsigned) (this->record_.trial_s / 60), (unsigned) this->record_.crashes);
  if (this->record_.state == TRIAL && this->record_.crashes >= MAX_CRASHES)
    ESP_LOGW(TAG, "It keeps crashing: going back once Step by step has put things back");
  if (this->record_.state == WENT_BACK)
    ESP_LOGW(TAG, "The last update (%s) was undone: %s", this->record_.to, why_text(this->record_.why));

  ota::get_global_ota_callback()->add_global_state_listener(this);
  // The update entity only publishes after a check that got an answer (and while installing).
  this->update_->add_on_state_callback([this]() {
    this->online_ms_ = millis();
    this->online_ = true;
    this->note_offer_();
  });
  this->last_ms_ = millis();
}

void UpdateGuard::save_() {
  this->pref_.save(&this->record_);
  global_preferences->sync();
  this->saved_trial_s_ = this->record_.trial_s;
}

uint8_t UpdateGuard::remote_on_() const {
  return (this->tailscale_on_ && this->tailscale_on_() ? TAILSCALE : 0) |
         (this->tailcat_on_ && this->tailcat_on_() ? TAILCAT : 0);
}

uint8_t UpdateGuard::remote_ok_() const {
  return (this->tailscale_ok_ && this->tailscale_ok_() ? TAILSCALE : 0) |
         (this->tailcat_ok_ && this->tailcat_ok_() ? TAILCAT : 0);
}

void UpdateGuard::update() {
  const uint32_t now = millis();
  const uint32_t seconds = (now - this->last_ms_) / 1000;
  this->last_ms_ += seconds * 1000;
#ifdef USE_LEAN_UPDATE
  // Started only to install an update, with Bluetooth off.
  if (lean_update::global_lean_update != nullptr && lean_update::global_lean_update->is_lean()) return;
#endif

  // When it happened, once the clock is set.
  if (this->record_.when == 0 && this->record_.state >= TRIAL && ::time(nullptr) > CLOCK_SET) {
    this->record_.when = (uint32_t) ::time(nullptr);
    this->save_();
  }
  this->show_last_update_();
  if (this->record_.state == TRIAL) this->watch_(seconds);
  this->automatic_();
}

void UpdateGuard::watch_(uint32_t seconds) {
  const uint32_t now = millis();
  // Not in setup(): the Wi-Fi starts later.
  if (!this->listening_)
    this->listening_ = esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_wifi_lost_, this) == ESP_OK;

  Now n{};
  n.wifi = wifi::global_wifi_component->is_connected();
  n.wifi_net = current_net();
  n.net = this->net_;
  n.net_ago_s = n.net != 0 ? (millis() - this->net_ms_) / 1000 : UINT32_MAX;
  n.display_paired = this->hub_->paired();
  n.display_ok = this->hub_->has_streamed();
  n.display_fails = this->hub_->failed_connects();
  n.remote_on = this->remote_on_();
  n.remote_ok = this->remote_ok_();
  n.steps = !this->loads_->steps_busy() ? NOT_RUNNING : this->loads_->steps_measuring() ? MEASURING : PUTTING_BACK;
  n.internet = this->online_ && now - this->online_ms_ < ONLINE_FOR_MS;

  // Remote access is missing: is the internet there? The update check is the proof.
  const uint8_t lost = this->record_.had & n.remote_on & ~n.remote_ok & ~this->record_.proven;
  if (lost != 0 && n.wifi && now > 5 * 60 * 1000 && (!this->asked_ || now - this->asked_ms_ > ASK_EVERY_MS)) {
    this->asked_ = true;
    this->asked_ms_ = now;
    this->update_->check();
  }

  switch (on_tick(this->record_, this->clocks_, n, seconds)) {
    case GO_BACK:
      if (prepare_to_go_back(this->pref_, this->record_)) App.safe_reboot();
      break;
    case SAVE:
      this->save_();
      if (this->record_.state == GOOD) ESP_LOGI(TAG, "%s has run well for a day", this->record_.to);
      break;
    default:
      if (this->record_.trial_s - this->saved_trial_s_ >= SAVE_EVERY_S) this->save_();
      break;
  }
}

// Each connection that ends, or never starts, gives its reason. Any but "not found" proves that the
// network is in range.
void UpdateGuard::on_wifi_lost_(void *arg, esp_event_base_t base, int32_t id, void *data) {
  auto *self = static_cast<UpdateGuard *>(arg);
  const auto *lost = static_cast<const wifi_event_sta_disconnected_t *>(data);
  switch (lost->reason) {
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
    case WIFI_REASON_BEACON_TIMEOUT:
      return;
    default:
      break;
  }
  // A weak signal is reason enough not to connect.
  if (lost->ssid_len == 0 || lost->ssid_len > sizeof(lost->ssid) || lost->rssi < -75) return;
  const uint32_t net = name_hash(StringRef(reinterpret_cast<const char *>(lost->ssid), lost->ssid_len));
  // The network the update came over is the one that matters, if several are in range.
  if (self->record_.net != 0 && net != self->record_.net) return;
  self->net_ms_ = millis();
  self->net_ = net;
}

void UpdateGuard::on_ota_global_state(ota::OTAState state, float progress, uint8_t error,
                                      ota::OTAComponent *component) {
  if (state == ota::OTA_STARTED) {
#ifdef USE_LEAN_UPDATE
    // The start made to install it has Bluetooth off and may not have remote access up yet: keep
    // what was noted before it.
    if (lean_update::global_lean_update != nullptr && lean_update::global_lean_update->is_lean()) return;
#endif
    this->record_.next_had = (this->remote_on_() & this->remote_ok_()) | (this->hub_->has_streamed() ? DISPLAY_LINK : 0);
    this->record_.next_net = current_net();
    this->record_.by_itself = (this->record_.by_itself & 1) | (this->installing_ ? 2 : 0);
    this->installing_ = false;
    this->save_();
  } else if (state == ota::OTA_COMPLETED) {
    const esp_partition_t *next = esp_ota_get_boot_partition();
    if (next == nullptr) return;
    Record &r = this->record_;
    r.state = INSTALLED;
    r.why = WHY_NONE;
    r.slot = next->address;
    r.when = 0;
    r.had = r.next_had;
    r.net = r.next_net;
    r.by_itself >>= 1;
    copy_version(r.from, ESPHOME_PROJECT_VERSION);
    const bool offered = component == this->ota_;
    ImageTag tag{};
    if (esp_partition_read(next, IMAGE_TAG_OFFSET, &tag, sizeof(tag)) != ESP_OK || tag.magic != IMAGE_TAG_MAGIC) tag = {};
    // A file put on by hand has only its own word for its version, if it is ours at all.
    copy_version(r.to, offered ? this->update_->update_info.latest_version.c_str() : tag.version);
    if (this->refuse_(next, tag, offered)) {
      if (!offered) copy_version(r.to, "unknown");
      went_back(r, WHY_REFUSED);
    }
    this->save_();
  }
}

// The update is written, its signature is good and it starts next. If it isn't for this board, or
// isn't the version the manifest said, wipe its start and choose this version again. Wiped first:
// the bootloader starts the other slot when one won't load, so a power cut can't start it. A file
// put on by hand, at the unit's own hotspot, may be any version. Without signing there is nothing to protect, and any image goes.
bool UpdateGuard::refuse_(const esp_partition_t *next, const ImageTag &tag, bool offered) {
#ifdef USE_OTA_SIGNED_VERIFICATION_MULTI_KEY
  if (tag_matches(tag, openarc_image_tag.board,
                  offered ? this->update_->update_info.latest_version.c_str() : tag.version))
    return false;
  const esp_partition_t *running = esp_ota_get_running_partition();
  if (next == running) return false;
  watchdog::WatchdogManager watchdog(30000);
  const bool wiped = esp_partition_erase_range(next, 0, next->erase_size) == ESP_OK;
  const bool chosen = esp_ota_set_boot_partition(running) == ESP_OK;
  if (chosen) esp_ota_mark_app_valid_cancel_rollback();  // chosen again, not on its first start again
  ESP_LOGE(TAG, "Not installed: the download isn't %s for %s",
           offered ? this->update_->update_info.latest_version.c_str() : "firmware", openarc_image_tag.board);
  return wiped || chosen;
#else
  return false;
#endif
}

// Each update check that got an answer.
void UpdateGuard::note_offer_() {
  const char *latest;
  if (this->update_->state == update::UPDATE_STATE_AVAILABLE) {
    latest = this->update_->update_info.latest_version.c_str();
  } else if (this->update_->state == update::UPDATE_STATE_NO_UPDATE) {
    latest = "";
  } else {
    return;
  }
  const time_t t = ::time(nullptr);
  if (!note_offer(this->offer_, latest, t > CLOCK_SET ? (uint32_t) t : 0)) return;
  this->offer_pref_.save(&this->offer_);
  global_preferences->sync();
}

void UpdateGuard::automatic_() {
  if (this->clock_ == nullptr) return;
  this->installing_ = false;  // it would have started by now
  const uint32_t now = millis();
  // A page left open, as on a kiosk tablet, is not use. Opening it is, and so is any change.
  const uint32_t uses = caravan_auth::page_uses() + this->hub_->changes();
  if (uses != this->uses_) {
    this->uses_ = uses;
    this->busy_ms_ = now;
  }
  // Seen before the clock was set: the wait starts now.
  if (this->offer_.version[0] != 0 && this->offer_.seen == 0) this->note_offer_();

  const time_t t = ::time(nullptr);
  Night n{};
  n.on = this->automatic_on_();
  n.unix_time = t > CLOCK_SET ? (uint32_t) t : 0;
  n.zone = this->zone_known_();
  n.hour = this->clock_->now().hour;
  n.running = ESPHOME_PROJECT_VERSION;
  n.bad = this->record_.bad;
  n.trial = this->record_.state == TRIAL;
  n.quiet_s = (now - this->busy_ms_) / 1000;
  n.checked_s = this->online_ ? (now - this->online_ms_) / 1000 : UINT32_MAX;
  n.asked_s = this->auto_asked_ ? (now - this->auto_asked_ms_) / 1000 : UINT32_MAX;
  switch (next_step(this->offer_, n)) {
    case CHECK_FIRST:
      this->auto_asked_ = true;
      this->auto_asked_ms_ = now;
      this->update_->check();
      break;
    case INSTALL:
      if (this->update_->state != update::UPDATE_STATE_AVAILABLE) break;
      // Counted first: a try that ends badly must not be made again tonight.
      this->offer_.tried = n.unix_time;
      this->offer_.tries++;
      this->offer_pref_.save(&this->offer_);
      global_preferences->sync();
      ESP_LOGI(TAG, "Installing %s automatically", this->offer_.version);
      this->installing_ = true;
      this->update_->perform();
      break;
    default:
      break;
  }
}

// What Home Assistant and the page show. The page reads this text apart (lastUpdate() in
// web/caravan_ui.js), so change both together.
void UpdateGuard::show_last_update_() {
  if (this->last_update_ == nullptr) return;
  const Record &r = this->record_;
  std::string s;
  if (r.state != TRIAL && r.state != GOOD && r.state != WENT_BACK) {
    s = "None yet";
  } else {
    s = r.to[0] != 0 ? r.to : "Update";
    s += r.state == WENT_BACK ? " undone" : (r.by_itself & 1) ? " installed automatically" : " installed";
    if (r.when != 0) {
      char when[24];
      ESPTime::from_epoch_local(r.when).strftime(when, sizeof(when), "%Y-%m-%d %H:%M");
      s += " ";
      s += when;
    }
    if (r.state == WENT_BACK) {
      s += ": ";
      s += why_text(r.why);
    }
  }
  if (!this->last_update_->has_state() || this->last_update_->state != s) this->last_update_->publish_state(s);
}

void UpdateGuard::on_safe_mode() {
  if (reset_kind() != RESET_CRASH) return;  // power switched on and off ten times
  ESPPreferenceObject pref = global_preferences->make_preference<Record>(PREF_KEY, true);
  Record r{};
  if (!pref.load(&r) || r.magic != RECORD_MAGIC || r.state != TRIAL) return;
  if (r.slot != esp_ota_get_running_partition()->address) return;
  r.why = WHY_CRASHES;
  if (prepare_to_go_back(pref, r)) esp_restart();
}

void UpdateGuard::dump_config() {
  ESP_LOGCONFIG(TAG, "Update guard: %s for %s, state %u, last update %s -> %s", openarc_image_tag.version,
                openarc_image_tag.board, (unsigned) this->record_.state,
                this->record_.from[0] ? this->record_.from : "?", this->record_.to[0] ? this->record_.to : "none");
}

}  // namespace esphome::update_guard
