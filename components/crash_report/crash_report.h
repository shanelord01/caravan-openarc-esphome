#pragma once
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include <mutex>
#include <string>

namespace esphome::crash_report {

static const size_t TEXT_LEN = 1400;

// What the unit keeps across restarts and power cycles.
struct CrashStore {
  uint32_t magic;
  uint8_t enabled;  // the owner turned the report on (Settings)
  uint32_t when;    // about when it crashed (Unix time of the restart after it), 0 if not known yet
  char text[TEXT_LEN];
} __attribute__((packed));

class CrashReport : public Component {
 public:
  void set_board(const char *board) { this->board_ = board; }
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::LATE; }

  // For the Settings page (called from the web server's task).
  bool enabled() const;
  void set_enabled(bool on);
  void clear();
  std::string json() const;

 protected:
  static void on_log_(void *self, uint8_t level, const char *tag, const char *message, size_t len);
  void save_();

  const char *board_{""};
  ESPPreferenceObject pref_;
  CrashStore store_{};
  std::string capture_;
  bool capturing_{false};
  bool need_time_{false};
  mutable std::mutex mu_;
};

extern CrashReport *global_crash_report;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

}  // namespace esphome::crash_report
