#include "crash_report.h"
#include "esphome/core/application.h"
#include "esphome/core/defines.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/components/logger/logger.h"
#ifdef USE_ESP32_CRASH_HANDLER
#include "esphome/components/esp32/crash_handler.h"
#endif
#include <cstring>
#include <ctime>

namespace esphome::crash_report {

static const char *const TAG = "crash_report";
static const uint32_t PREF_KEY = 0x43524831;  // "CRH1"
static const uint32_t MAGIC = 0x43524831;
// Unix time later than this means the clock has been set (2024-01-01).
static const time_t CLOCK_SET = 1704067200;

CrashReport *global_crash_report = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

// The crash handler's lines as logged, without colour codes or the "[E][tag:line]: " prefix.
void CrashReport::on_log_(void *self, uint8_t level, const char *tag, const char *message, size_t len) {
  auto *me = static_cast<CrashReport *>(self);
  if (!me->capturing_ || tag == nullptr || strcmp(tag, "esp32.crash") != 0) return;
  std::string line;
  for (size_t i = 0; i < len; i++) {
    if (message[i] == '\033') {  // colour code: ESC [ ... m
      while (i < len && message[i] != 'm') i++;
      continue;
    }
    line += message[i];
  }
  size_t p = line.find("]: ");
  if (p != std::string::npos) line.erase(0, p + 3);
  while (!line.empty() && (line.back() == '\n' || line.back() == '\r' || line.back() == ' ')) line.pop_back();
  if (!line.empty()) me->capture_ += line + "\n";
}

void CrashReport::setup() {
  global_crash_report = this;
  this->pref_ = global_preferences->make_preference<CrashStore>(PREF_KEY, true);
  if (!this->pref_.load(&this->store_) || this->store_.magic != MAGIC) {
    memset(&this->store_, 0, sizeof(this->store_));
    this->store_.magic = MAGIC;
  }
  this->store_.text[TEXT_LEN - 1] = 0;
  this->disable_loop();
  if (!this->store_.enabled) return;

#ifdef USE_ESP32_CRASH_HANDLER
  // ESPHome keeps the record until an ESPHome API client has read it, so the same crash can be
  // here again after a plain restart: it is only saved when it differs from the one kept.
  if (!esp32::crash_handler_has_data() || logger::global_logger == nullptr) return;
  logger::global_logger->add_log_callback(this, CrashReport::on_log_);
  this->capturing_ = true;
  esp32::crash_handler_log();
  this->capturing_ = false;
  if (this->capture_.empty()) return;  // the logger's level for esp32.crash drops the lines

  std::string text = std::string("Read by firmware ") + ESPHOME_PROJECT_VERSION + " (" + this->board_ + ")\n" + this->capture_;
  this->capture_.clear();
  this->capture_.shrink_to_fit();
  if (text.size() >= TEXT_LEN) text.resize(TEXT_LEN - 1);
  std::lock_guard<std::mutex> lock(this->mu_);
  if (strcmp(text.c_str(), this->store_.text) == 0) return;
  memset(this->store_.text, 0, TEXT_LEN);
  memcpy(this->store_.text, text.data(), text.size());
  this->store_.when = 0;
  this->save_();
  this->need_time_ = true;
  this->enable_loop();
  ESP_LOGW(TAG, "Crash on the previous start saved to the crash report");
#endif
}

// Dates the crash once the clock is set: it happened just before this start.
void CrashReport::loop() {
  if (!this->need_time_) { this->disable_loop(); return; }
  time_t now = ::time(nullptr);
  if (now < CLOCK_SET) return;
  std::lock_guard<std::mutex> lock(this->mu_);
  if (this->store_.text[0] && this->store_.when == 0) {
    this->store_.when = (uint32_t) (now - millis() / 1000);
    this->save_();
  }
  this->need_time_ = false;
  this->disable_loop();
}

void CrashReport::dump_config() {
  ESP_LOGCONFIG(TAG, "Crash report: %s, %s", this->store_.enabled ? "on" : "off",
                this->store_.text[0] ? "a crash is kept" : "no crash kept");
}

void CrashReport::save_() {
  this->pref_.save(&this->store_);
  global_preferences->sync();
}

bool CrashReport::enabled() const {
  std::lock_guard<std::mutex> lock(this->mu_);
  return this->store_.enabled;
}

void CrashReport::set_enabled(bool on) {
  std::lock_guard<std::mutex> lock(this->mu_);
  if (this->store_.enabled == (on ? 1 : 0)) return;
  this->store_.enabled = on ? 1 : 0;
  this->save_();
  ESP_LOGI(TAG, "Crash report turned %s", on ? "on" : "off");
}

void CrashReport::clear() {
  std::lock_guard<std::mutex> lock(this->mu_);
  memset(this->store_.text, 0, TEXT_LEN);
  this->store_.when = 0;
  this->save_();
  ESP_LOGI(TAG, "Crash report cleared");
}

std::string CrashReport::json() const {
  std::lock_guard<std::mutex> lock(this->mu_);
  std::string t = "\"";
  for (const char *c = this->store_.text; *c; c++) {
    switch (*c) {
      case '"': t += "\\\""; break;
      case '\\': t += "\\\\"; break;
      case '\n': t += "\\n"; break;
      default:
        if ((unsigned char) *c >= 0x20) t += *c;
    }
  }
  t += "\"";
  return std::string("{\"on\":") + (this->store_.enabled ? "true" : "false") + ",\"text\":" + t +
         ",\"when\":" + to_string(this->store_.when) + ",\"board\":\"" + this->board_ + "\"}";
}

}  // namespace esphome::crash_report
