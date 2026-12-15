#pragma once
#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/preferences.h"
#ifdef USE_OTA_STATE_LISTENER
#include "esphome/components/ota/ota_backend.h"
#endif
#include <mutex>
#include <string>

namespace esphome::crash_report {

static const size_t TEXT_LEN = 1400;
static const size_t CRASHES = 3;    // crashes kept, newest first
static const size_t RESTARTS = 12;  // restarts kept, newest first
static const size_t BY_LEN = 100;   // what asked for a software restart, or the fault
static const size_t FAULT_LEN = 160;  // ESP-IDF's message as the firmware stopped

// One crash, as ESPHome's crash handler logged it. Slot 0 also keeps the owner's on/off choice.
struct CrashStore {
  uint32_t magic;
  uint8_t enabled;  // the owner turned the report on (Settings); slot 0 only
  uint32_t when;    // about when it crashed (Unix time of the restart after it), 0 if not known yet
  char text[TEXT_LEN];
} __attribute__((packed));

// One restart: when it started again, how long it had run before, and why.
struct RestartEntry {
  uint32_t when;    // Unix time of the start after the restart, 0 if not known yet
  uint32_t ran;     // seconds it had run before the restart, UINT32_MAX if not known
  uint8_t reason;   // esp_reset_reason()
  uint8_t crash;    // 1 if a crash record was saved for this restart
  uint8_t fault;    // 1 if by is the message the firmware stopped with
  uint16_t free_kb, big_kb, min_kb;  // memory just before, UINT16_MAX if not known
  char by[BY_LEN];  // what asked for a software restart, or the fault; "" if not recorded
} __attribute__((packed));

// A planned restart's note, also saved to flash just before the restart. The note in memory is
// lost when a firmware update moves it, so the next start falls back to this one.
struct FlashNote {
  uint32_t magic;
  uint32_t ran;  // seconds it had run
  uint16_t free_kb, big_kb, min_kb;
  char by[BY_LEN];
} __attribute__((packed));

struct RestartLog {
  uint32_t magic;
  uint8_t count;
  RestartEntry entry[RESTARTS];
} __attribute__((packed));

// Notes why the unit is about to restart itself, so the next start can report it. Call it just
// before App.safe_reboot() or App.reboot(). Kept in memory that survives a restart, not flash.
void note_restart(const char *why);

class CrashReport : public Component
#ifdef USE_OTA_STATE_LISTENER
    ,
                    public ota::OTAGlobalStateListener
#endif
{
 public:
  void set_board(const char *board) { this->board_ = board; }
  void setup() override;
  void loop() override;
  void dump_config() override;
  void on_shutdown() override;
  // Early, straight after the logger, so a crash while the rest starts up is not reported with the
  // notes of the restart before it.
  float get_setup_priority() const override { return setup_priority::BUS; }
#ifdef USE_OTA_STATE_LISTENER
  void on_ota_global_state(ota::OTAState state, float progress, uint8_t error, ota::OTAComponent *component) override;
#endif

  // For the Settings page (called from the web server's task).
  bool enabled() const;
  void set_enabled(bool on);
  void clear();
  std::string json() const;

  // The last restart in words, for the "Last Restart" sensor.
  std::string last_restart() const;

 protected:
  static void on_log_(void *self, uint8_t level, const char *tag, const char *message, size_t len);
  void save_crashes_();
  void save_log_();
  bool read_crash_(const std::string &extra);

  const char *board_{""};
  ESPPreferenceObject pref_[CRASHES];
  ESPPreferenceObject log_pref_;
  ESPPreferenceObject note_pref_;
  bool enabled_{false};
  uint32_t crash_when_[CRASHES]{};
  std::string crash_text_[CRASHES];  // only as long as each record, empty when none
  RestartLog log_{};
  std::string capture_;
  bool capturing_{false};
  bool need_time_{false};
  uint32_t last_alive_{0};
  mutable std::mutex mu_;
};

extern CrashReport *global_crash_report;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

}  // namespace esphome::crash_report
