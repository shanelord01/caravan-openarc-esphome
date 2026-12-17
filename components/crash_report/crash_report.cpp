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
#include <esp_attr.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <esp_task_wdt.h>
#include <esp_private/cache_utils.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <algorithm>
#include <cstring>
#include <ctime>
#include <memory>

namespace esphome::crash_report {

static const char *const TAG = "crash_report";
// Slot 0 keeps the key the single crash report used, so an update keeps the owner's choice and
// the crash already saved.
static const uint32_t PREF_KEY[CRASHES] = {0x43524831, 0x43524832, 0x43524833};  // "CRH1".."CRH3"
static const uint32_t MAGIC = 0x43524831;
static const uint32_t LOG_KEY = 0x52535432;  // "RST2"
static const uint32_t LOG_MAGIC = 0x52535432;
static const uint32_t NOTE_KEY = 0x4E4F5431;  // "NOT1"
static const uint32_t NOTE_MAGIC = 0x4E4F5431;
// Unix time later than this means the clock has been set (2024-01-01).
static const time_t CLOCK_SET = 1704067200;

// esp_reset_reason() in words, indexed by its value (ESP-IDF 5.5 esp_system.h).
static const char *const REASONS[] = {
    "Unknown cause",
    "Power on",
    "Reset pin",
    "Software restart",
    "Crash",
    "Interrupt watchdog (the firmware froze)",
    "Task watchdog (the firmware stalled)",
    "Other watchdog",
    "Woke from deep sleep",
    "Brownout (the supply voltage dropped)",
    "SDIO reset",
    "USB reset",
    "JTAG reset",
    "eFuse error",
    "Power glitch",
    "CPU lock-up",
};
static const uint8_t NUM_REASONS = sizeof(REASONS) / sizeof(REASONS[0]);

// Kept in memory that a restart, crash or watchdog leaves alone but a power cut clears. Each part
// carries its own check, so the garbage after power-on is never read as a note.
static const uint32_t ALIVE_MAGIC = 0x414C5645;  // "ALVE"
static const uint32_t BY_MAGIC = 0x42594259;     // "BYBY"
static const uint32_t FAULT_MAGIC = 0x464C5431;  // "FLT1"
static const uint32_t MEM_MAGIC = 0x4D454D31;    // "MEM1"
static const size_t NAME_LEN = CONFIG_FREERTOS_MAX_TASK_NAME_LEN + 1;
struct RtcNote {
  uint32_t alive_magic;
  uint32_t alive;  // seconds since this start, updated every second
  uint32_t alive_check;
  uint32_t by_magic;
  char by[BY_LEN];
  // Written as the firmware stops: ESP-IDF's abort message, or the tasks the watchdog caught, and
  // the task each core was running. ESPHome's crash record keeps neither.
  uint32_t fault_magic;
  char fault[FAULT_LEN];
  char running[2][NAME_LEN];
  // Memory, updated every second.
  uint32_t mem_magic;
  uint16_t free_kb, big_kb, min_kb;
  uint16_t mem_check;
};
static RtcNote rtc_note __attribute__((section(".noinit")));  // NOLINT

CrashReport *global_crash_report = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

}  // namespace esphome::crash_report

// No library calls in the three functions below: they run as the firmware stops, sometimes in an
// interrupt or with flash unreadable, so they are kept in IRAM and copy bytes by hand.
namespace {
using esphome::crash_report::rtc_note;

IRAM_ATTR void put(char *dst, size_t cap, size_t &n, const char *src) {
  if (src == nullptr) return;
  for (size_t i = 0; src[i] && n < cap - 1; i++) dst[n++] = src[i];
  dst[n] = 0;
}

IRAM_ATTR void note_running() {
  for (int core = 0; core < portNUM_PROCESSORS && core < 2; core++) {
    size_t n = 0;
    rtc_note.running[core][0] = 0;
    TaskHandle_t t = xTaskGetCurrentTaskHandleForCore(core);
    if (t != nullptr) put(rtc_note.running[core], esphome::crash_report::NAME_LEN, n, pcTaskGetName(t));
  }
}

size_t twdt_n = 0;
int twdt_part = 0;
IRAM_ATTR void twdt_line(void *, const char *msg) {
  // ESP-IDF sends a heading, then "\n - ", name and core for each task that stalled.
  if (twdt_part++ == 0) return;
  if (msg[0] == '\n') {
    put(rtc_note.fault, esphome::crash_report::FAULT_LEN, twdt_n, twdt_part > 2 ? ", " : " ");
    return;
  }
  put(rtc_note.fault, esphome::crash_report::FAULT_LEN, twdt_n, msg);
}
}  // namespace

// Every abort goes through esp_system_abort with ESP-IDF's message: a stack overflow (naming the
// task), a failed assert (file, line and test), abort() (where it was called), a failed
// allocation. Wrapped (linker --wrap, set in __init__.py) to keep the message for the next start.
extern "C" [[noreturn]] void __real_esp_system_abort(const char *details);
extern "C" [[noreturn]] IRAM_ATTR void __wrap_esp_system_abort(const char *details) {
  size_t n = 0;
  rtc_note.fault[0] = 0;
  put(rtc_note.fault, esphome::crash_report::FAULT_LEN, n, details);
  // The task lookups are in flash. A stack overflow can come mid flash write, with the cache off.
  if (spi_flash_cache_enabled()) note_running();
  else rtc_note.running[0][0] = rtc_note.running[1][0] = 0;
  rtc_note.fault_magic = esphome::crash_report::FAULT_MAGIC;
  __real_esp_system_abort(details);
}

// ESP-IDF calls this when the task watchdog fires, before it stops the firmware.
extern "C" IRAM_ATTR void esp_task_wdt_isr_user_handler(void) {
  twdt_n = 0;
  twdt_part = 0;
  rtc_note.fault[0] = 0;
  put(rtc_note.fault, esphome::crash_report::FAULT_LEN, twdt_n, "Task watchdog, did not respond:");
  esp_task_wdt_print_triggered_tasks(twdt_line, nullptr, nullptr);
  note_running();
  rtc_note.fault_magic = esphome::crash_report::FAULT_MAGIC;
}

// Every restart ends in esp_restart. ESPHome's own restarts have noted why by now. One made
// directly by other code (a library's restart endpoint, say) is put down to the task that made it.
extern "C" [[noreturn]] void __real_esp_restart(void);
extern "C" [[noreturn]] void __wrap_esp_restart(void) {
  if (rtc_note.by_magic != esphome::crash_report::BY_MAGIC) {
    size_t n = 0;
    rtc_note.by[0] = 0;
    put(rtc_note.by, esphome::crash_report::BY_LEN, n, "restarted directly by task ");
    put(rtc_note.by, esphome::crash_report::BY_LEN, n, pcTaskGetName(nullptr));
    rtc_note.by_magic = esphome::crash_report::BY_MAGIC;
  }
  __real_esp_restart();
}

namespace esphome::crash_report {

void note_restart(const char *why) {
  if (why == nullptr) return;
  strncpy(rtc_note.by, why, BY_LEN - 1);
  rtc_note.by[BY_LEN - 1] = 0;
  rtc_note.by_magic = BY_MAGIC;
  ESP_LOGW(TAG, "Restarting: %s", rtc_note.by);
}

static std::string ran_words(uint32_t s) {
  char b[32];
  if (s < 60) snprintf(b, sizeof(b), "%us", (unsigned) s);
  else if (s < 3600) snprintf(b, sizeof(b), "%um", (unsigned) (s / 60));
  else if (s < 86400) snprintf(b, sizeof(b), "%uh %um", (unsigned) (s / 3600), (unsigned) (s / 60 % 60));
  else snprintf(b, sizeof(b), "%ud %uh", (unsigned) (s / 86400), (unsigned) (s / 3600 % 24));
  return b;
}

// Why one restart happened, in words.
static std::string why_words(const RestartEntry &e) {
  std::string w = e.reason < NUM_REASONS ? REASONS[e.reason] : "Unknown cause";
  if (e.by[0] == 0) {
    if (e.reason == ESP_RST_SW) w += ", cause not recorded";
  } else if (e.reason == ESP_RST_SW) {
    w += ": ";
    w += e.by;
  } else if (e.fault) {
    w += ": ";
    w += e.by;
  } else if (e.reason == ESP_RST_WDT) {
    // ESPHome notes that some ESP32-S3 boards report a software restart as this watchdog.
    w += " just after a restart was asked for (";
    w += e.by;
    w += "), which some ESP32-S3 boards report this way";
  } else {
    w += " while restarting (";
    w += e.by;
    w += ")";
  }
  return w;
}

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

  // This start: the chip's reason, and what the last run left in memory.
  RestartEntry e{};
  uint8_t reason = (uint8_t) esp_reset_reason();
  e.reason = reason;
  e.ran = UINT32_MAX;
  if (rtc_note.alive_magic == ALIVE_MAGIC && rtc_note.alive_check == (rtc_note.alive ^ ALIVE_MAGIC))
    e.ran = rtc_note.alive;
  if (rtc_note.by_magic == BY_MAGIC) {
    rtc_note.by[BY_LEN - 1] = 0;
    memcpy(e.by, rtc_note.by, BY_LEN);
  }
  e.free_kb = e.big_kb = e.min_kb = UINT16_MAX;
  if (rtc_note.mem_magic == MEM_MAGIC &&
      rtc_note.mem_check == (uint16_t) (rtc_note.free_kb ^ rtc_note.big_kb ^ rtc_note.min_kb ^ 0x5A5A)) {
    e.free_kb = rtc_note.free_kb;
    e.big_kb = rtc_note.big_kb;
    e.min_kb = rtc_note.min_kb;
  }
  // The planned restart's note in flash fills what memory lost, as after a firmware update. It is
  // cleared at once, so it only ever describes the restart just before this start, and used only
  // when this start followed a software restart (a crash after it is its own cause).
  this->note_pref_ = global_preferences->make_preference<FlashNote>(NOTE_KEY, true);
  {
    FlashNote n{};
    if (this->note_pref_.load(&n) && n.magic == NOTE_MAGIC) {
      bool planned = reason == ESP_RST_SW || (reason == ESP_RST_WDT && rtc_note.fault_magic != FAULT_MAGIC);
      n.by[BY_LEN - 1] = 0;
      if (planned) {
        if (e.by[0] == 0) memcpy(e.by, n.by, BY_LEN);
        if (e.ran == UINT32_MAX) e.ran = n.ran;
        if (e.free_kb == UINT16_MAX) {
          e.free_kb = n.free_kb;
          e.big_kb = n.big_kb;
          e.min_kb = n.min_kb;
        }
      }
      n = FlashNote{};   // cleared in flash, so the note counts only once
      this->note_pref_.save(&n);
    }
  }
  // What the firmware said as it stopped. It replaces a restart that was asked for, as the fault
  // is what happened.
  std::string fault;
  if (rtc_note.fault_magic == FAULT_MAGIC) {
    rtc_note.fault[FAULT_LEN - 1] = 0;
    rtc_note.running[0][NAME_LEN - 1] = 0;
    rtc_note.running[1][NAME_LEN - 1] = 0;
    const char *f = rtc_note.fault;
    if (strncmp(f, "***ERROR*** ", 12) == 0) f += 12;
    fault = f;
    while (!fault.empty() && (fault.back() == '\n' || fault.back() == ' ')) fault.pop_back();
    snprintf(e.by, BY_LEN, "%s", fault.c_str());
    e.fault = 1;
    fault = "Stopped with: " + fault + "\nRunning: core 0 " + (rtc_note.running[0][0] ? rtc_note.running[0] : "?") +
            ", core 1 " + (rtc_note.running[1][0] ? rtc_note.running[1] : "?") + "\n";
  }
  if (e.free_kb != UINT16_MAX) {
    char m[96];
    snprintf(m, sizeof(m), "Memory before: %u KB free, largest block %u KB, lowest %u KB\n", e.free_kb, e.big_kb,
             e.min_kb);
    fault += m;
  }
  memset(&rtc_note, 0, sizeof(rtc_note));
  rtc_note.alive_magic = ALIVE_MAGIC;
  rtc_note.alive_check = ALIVE_MAGIC;

  // The crashes kept, each only as long as its text.
  auto buf = std::make_unique<CrashStore>();
  for (size_t i = 0; i < CRASHES; i++) {
    this->pref_[i] = global_preferences->make_preference<CrashStore>(PREF_KEY[i], true);
    memset(buf.get(), 0, sizeof(CrashStore));
    if (!this->pref_[i].load(buf.get()) || buf->magic != MAGIC) continue;
    buf->text[TEXT_LEN - 1] = 0;
    if (i == 0) this->enabled_ = buf->enabled;
    this->crash_when_[i] = buf->when;
    this->crash_text_[i] = buf->text;
  }
  buf.reset();

  this->log_pref_ = global_preferences->make_preference<RestartLog>(LOG_KEY, true);
  if (!this->log_pref_.load(&this->log_) || this->log_.magic != LOG_MAGIC || this->log_.count > RESTARTS) {
    memset(&this->log_, 0, sizeof(this->log_));
    this->log_.magic = LOG_MAGIC;
  }

  bool saved_crash = this->enabled_ && this->read_crash_(fault);
  e.crash = saved_crash ? 1 : 0;
  {
    std::lock_guard<std::mutex> lock(this->mu_);
    memmove(&this->log_.entry[1], &this->log_.entry[0], sizeof(RestartEntry) * (RESTARTS - 1));
    this->log_.entry[0] = e;
    if (this->log_.count < RESTARTS) this->log_.count++;
    this->save_log_();
  }
  this->need_time_ = true;

  std::string w = why_words(e);
  if (e.ran != UINT32_MAX) w += ", after running " + ran_words(e.ran);
  if (reason == ESP_RST_POWERON) ESP_LOGI(TAG, "Last restart: %s", w.c_str());
  else ESP_LOGW(TAG, "Last restart: %s", w.c_str());
  if (saved_crash) ESP_LOGW(TAG, "Crash on the previous start saved to the crash report");

#ifdef USE_OTA_STATE_LISTENER
  ota::get_global_ota_callback()->add_global_state_listener(this);
#endif
}

// Copies ESPHome's crash record, if it has one and it is new, to the front of the list.
bool CrashReport::read_crash_(const std::string &extra) {
#ifdef USE_ESP32_CRASH_HANDLER
  // ESPHome keeps the record until an ESPHome API client has read it, so the same crash can be
  // here again after a plain restart: it is only saved when it differs from the newest one kept.
  if (!esp32::crash_handler_has_data() || logger::global_logger == nullptr) return false;
  logger::global_logger->add_log_callback(this, CrashReport::on_log_);
  this->capturing_ = true;
  esp32::crash_handler_log();
  this->capturing_ = false;
  if (this->capture_.empty()) return false;  // the logger's level for esp32.crash drops the lines

  std::string text = std::string("Read by firmware ") + ESPHOME_PROJECT_VERSION + " (" + this->board_ + ")\n";
  // The notes above belong to the last restart, so they go with the record only if that restart was
  // the crash: ESPHome keeps its record until an API client reads it, so it can be older.
  uint8_t r = (uint8_t) esp_reset_reason();
  if (r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT) text += extra;
  else text += "Older crash, from before the last restart\n";
  text += this->capture_;
  this->capture_.clear();
  this->capture_.shrink_to_fit();
  if (text.size() >= TEXT_LEN) text.resize(TEXT_LEN - 1);
  std::lock_guard<std::mutex> lock(this->mu_);
  if (text == this->crash_text_[0]) return false;
  for (size_t i = CRASHES - 1; i > 0; i--) {
    this->crash_text_[i] = std::move(this->crash_text_[i - 1]);
    this->crash_when_[i] = this->crash_when_[i - 1];
  }
  this->crash_text_[0] = std::move(text);
  this->crash_when_[0] = 0;
  this->save_crashes_();
  return true;
#else
  return false;
#endif
}

void CrashReport::loop() {
  uint32_t now_ms = millis();
  if (now_ms - this->last_alive_ >= 1000) {
    this->last_alive_ = now_ms;
    rtc_note.alive = now_ms / 1000;
    rtc_note.alive_check = rtc_note.alive ^ ALIVE_MAGIC;
    rtc_note.free_kb = (uint16_t) (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
    rtc_note.big_kb = (uint16_t) (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024);
    rtc_note.min_kb = (uint16_t) (heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024);
    rtc_note.mem_check = (uint16_t) (rtc_note.free_kb ^ rtc_note.big_kb ^ rtc_note.min_kb ^ 0x5A5A);
    rtc_note.mem_magic = MEM_MAGIC;
  }
  // Dates this start, and a crash saved on it, once the clock is set.
  if (!this->need_time_) return;
  time_t now = ::time(nullptr);
  if (now < CLOCK_SET) return;
  std::lock_guard<std::mutex> lock(this->mu_);
  uint32_t started = (uint32_t) (now - now_ms / 1000);
  if (this->log_.count > 0 && this->log_.entry[0].when == 0) {
    this->log_.entry[0].when = started;
    this->save_log_();
  }
  if (this->log_.entry[0].crash && !this->crash_text_[0].empty() && this->crash_when_[0] == 0) {
    this->crash_when_[0] = started;
    this->save_crashes_();
  }
  this->need_time_ = false;
}

// Any restart ESPHome makes goes through here. One that nothing noted is put down to the part
// of the firmware that was running when it was asked for.
void CrashReport::on_shutdown() {
  rtc_note.alive = millis() / 1000;
  rtc_note.alive_check = rtc_note.alive ^ ALIVE_MAGIC;
  if (rtc_note.by_magic != BY_MAGIC) {
    Component *c = App.get_current_component();
    if (c != nullptr) snprintf(rtc_note.by, BY_LEN, "asked by %s", LOG_STR_ARG(c->get_component_log_str()));
    else snprintf(rtc_note.by, BY_LEN, "asked by ESPHome");
    rtc_note.by_magic = BY_MAGIC;
    ESP_LOGW(TAG, "Restarting, %s", rtc_note.by);
  }
  // The same note in flash, for a start that cannot read the one in memory.
  FlashNote n{};
  n.magic = NOTE_MAGIC;
  n.ran = rtc_note.alive;
  n.free_kb = (uint16_t) (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
  n.big_kb = (uint16_t) (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024);
  n.min_kb = (uint16_t) (heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024);
  if (rtc_note.by_magic == BY_MAGIC) memcpy(n.by, rtc_note.by, BY_LEN);
  n.by[BY_LEN - 1] = 0;
  this->note_pref_.save(&n);
  global_preferences->sync();
}

#ifdef USE_OTA_STATE_LISTENER
void CrashReport::on_ota_global_state(ota::OTAState state, float progress, uint8_t error,
                                      ota::OTAComponent *component) {
  if (state == ota::OTA_STARTED)  // a download needs room for TLS: show how close it came
    ESP_LOGI(TAG, "Update starting: internal RAM %u KB free, largest block %u KB, PSRAM %u KB free",
             (unsigned) (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned) (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned) (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
  if (state == ota::OTA_COMPLETED) note_restart("Firmware update installed");
}
#endif

void CrashReport::dump_config() {
  size_t n = 0;
  for (auto &t : this->crash_text_) n += t.empty() ? 0 : 1;
  ESP_LOGCONFIG(TAG, "Crash report: %s, %u crash(es) kept, %u restart(s) logged", this->enabled_ ? "on" : "off",
                (unsigned) n, (unsigned) this->log_.count);
}

void CrashReport::save_crashes_() {
  auto buf = std::make_unique<CrashStore>();
  for (size_t i = 0; i < CRASHES; i++) {
    memset(buf.get(), 0, sizeof(CrashStore));
    buf->magic = MAGIC;
    buf->enabled = i == 0 ? this->enabled_ : 0;
    buf->when = this->crash_when_[i];
    memcpy(buf->text, this->crash_text_[i].data(), std::min(this->crash_text_[i].size(), TEXT_LEN - 1));
    this->pref_[i].save(buf.get());
  }
  global_preferences->sync();
}

void CrashReport::save_log_() {
  this->log_pref_.save(&this->log_);
  global_preferences->sync();
}

bool CrashReport::enabled() const {
  std::lock_guard<std::mutex> lock(this->mu_);
  return this->enabled_;
}

void CrashReport::set_enabled(bool on) {
  std::lock_guard<std::mutex> lock(this->mu_);
  if (this->enabled_ == on) return;
  this->enabled_ = on;
  this->save_crashes_();
  ESP_LOGI(TAG, "Crash report turned %s", on ? "on" : "off");
}

void CrashReport::clear() {
  std::lock_guard<std::mutex> lock(this->mu_);
  for (size_t i = 0; i < CRASHES; i++) {
    this->crash_text_[i].clear();
    this->crash_text_[i].shrink_to_fit();
    this->crash_when_[i] = 0;
  }
  this->save_crashes_();
  // The restart list keeps this start, so the page still says why it last restarted.
  if (this->log_.count > 1) this->log_.count = 1;
  memset(&this->log_.entry[1], 0, sizeof(RestartEntry) * (RESTARTS - 1));
  this->save_log_();
  ESP_LOGI(TAG, "Crash report cleared");
}

static void json_str(std::string &out, const char *s) {
  out += '"';
  for (const char *c = s; *c; c++) {
    switch (*c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      default:
        if ((unsigned char) *c >= 0x20) out += *c;
    }
  }
  out += '"';
}

std::string CrashReport::json() const {
  std::lock_guard<std::mutex> lock(this->mu_);
  std::string j = std::string("{\"on\":") + (this->enabled_ ? "true" : "false") + ",\"board\":\"" + this->board_ +
                  "\",\"restarts\":[";
  for (size_t i = 0; i < this->log_.count; i++) {
    const RestartEntry &e = this->log_.entry[i];
    if (i) j += ',';
    j += "{\"when\":" + to_string(e.when) + ",\"ran\":" + (e.ran == UINT32_MAX ? std::string("-1") : to_string(e.ran)) +
         ",\"crash\":" + (e.crash ? "true" : "false") + ",\"free\":" +
         (e.free_kb == UINT16_MAX ? std::string("-1") : to_string(e.free_kb)) + ",\"big\":" +
         (e.big_kb == UINT16_MAX ? std::string("-1") : to_string(e.big_kb)) + ",\"why\":";
    json_str(j, why_words(e).c_str());
    j += '}';
  }
  j += "],\"crashes\":[";
  bool first = true;
  for (size_t i = 0; i < CRASHES; i++) {
    if (this->crash_text_[i].empty()) continue;
    if (!first) j += ',';
    first = false;
    j += "{\"when\":" + to_string(this->crash_when_[i]) + ",\"text\":";
    json_str(j, this->crash_text_[i].c_str());
    j += '}';
  }
  return j + "]}";
}

std::string CrashReport::last_restart() const {
  std::lock_guard<std::mutex> lock(this->mu_);
  if (this->log_.count == 0) return "Not known";
  const RestartEntry &e = this->log_.entry[0];
  std::string w = why_words(e);
  if (e.ran != UINT32_MAX) w += ", after running " + ran_words(e.ran);
  if (w.size() > 250) w.resize(250);
  return w;
}

}  // namespace esphome::crash_report
