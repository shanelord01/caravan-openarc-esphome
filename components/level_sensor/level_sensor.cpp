#include "level_sensor.h"

#ifdef USE_ESP32

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome::level_sensor {

static const char *const TAG = "level_sensor";
static const uint32_t MAGIC = 0x4C564C31;  // "LVL1"

static const char *const SERVICE = "31FC26C2-E5DE-11EB-BA80-0242AC130004";
static const char *const ROLL = "31FC29C4-E5DE-11EB-BA80-0242AC130004";   // degrees, + is right side high
static const char *const PITCH = "31FC28D4-E5DE-11EB-BA80-0242AC130004";  // degrees, - is hitch end low

static const uint32_t OPEN_MS = 30000;        // a car screen asks every 10 seconds
static const uint32_t STALE_MS = 4000;        // the sensor sends about five readings a second
static const uint32_t TRY_MS = 20000;         // then say there is no reading, and keep trying
static const uint32_t STILL_MS = 10 * 60000;  // let go after this long without the van moving
static const float STILL_DEG = 0.3f;
static const uint32_t LOOK_MS = 4000;         // listen this long, then show the nearest
static const uint32_t FIND_MS = 20000;        // nothing heard in this long: none found
static const uint32_t FIRST_MS = 15000;       // the display gets this long to connect before the sensor is tried
static const uint32_t FAILED_MS = 30000;      // and this long after a failed try, if it's still waiting

static uint64_t to_u64(const uint8_t a[6]) {
  uint64_t v = 0;
  for (int i = 0; i < 6; i++)
    v = v << 8 | a[i];
  return v;
}

void LevelSensor::setup() {
  static_assert(sizeof(Saved) == 28 && offsetof(Saved, hitch) == 20);  // settings in flash have to keep loading
  this->pref_ = global_preferences->make_preference<Saved>(fnv1_hash("level_sensor"), true);
  if (!this->pref_.load(&this->saved_) || this->saved_.magic != MAGIC) {
    this->saved_ = Saved{};
    this->saved_.magic = MAGIC;
    this->saved_.hitch = NAN;
  }
  this->parent()->enabled = false;  // set_enabled() would leave a disconnect waiting for the first connection
  this->parent()->set_auto_connect(true);
  this->status_->publish_state(this->has_() ? "Set up" : "Not set up");
}

void LevelSensor::dump_config() {
  ESP_LOGCONFIG(TAG, "Level sensor: %s", this->has_() ? "set up" : "not set up");
}

bool LevelSensor::has_() const { return to_u64(this->saved_.addr) != 0; }

bool LevelSensor::live_(uint32_t now) const {
  return this->has_roll_ && this->has_pitch_ && now - this->roll_ms_ < STALE_MS && now - this->pitch_ms_ < STALE_MS;
}

void LevelSensor::forget_readings_() {
  this->roll_.clear();
  this->pitch_.clear();
  this->has_roll_ = this->has_pitch_ = false;
  this->side_.on = this->front_.on = this->ready_.on = this->rain_.on = false;
  this->moved_roll_ = this->moved_pitch_ = NAN;
}

// Main loop, not holding mu_: turning the client off can call back into this.
void LevelSensor::want_(bool on, uint64_t addr) {
  auto *c = this->parent();
  if (on && this->wanted_ && addr != this->target_)
    on = false;  // let go of the one before first
  if (on == this->wanted_)
    return;
  const auto st = c->state();
  if (on) {
    // Its address can only change between connections.
    if (st != espbt::ClientState::IDLE)
      return;
    c->set_address(addr);
    this->target_ = addr;
    ESP_LOGI(TAG, "Connecting to the level sensor");
  } else {
    ESP_LOGI(TAG, "Letting go of the level sensor");
  }
  this->wanted_ = on;
  c->set_enabled(on);
}

// Main loop. While one Bluetooth client is connecting the other can't, so the display goes first.
bool LevelSensor::hold_(uint32_t now) {
  const auto *d = this->display_;
  const bool waits = d->enabled && d->get_address() != 0 && !this->display_->connected();
  if (waits && !this->display_waits_)
    this->display_ms_ = now;
  this->display_waits_ = waits;
  if (this->failed_ && now - this->failed_ms_ >= FAILED_MS)
    this->failed_ = false;
  return waits && (now - this->display_ms_ < FIRST_MS || this->failed_);
}

void LevelSensor::loop() {
  bool on = false, save = false, has;
  uint64_t addr = 0;
  Saved saved;
  // The apps and the page word themselves from this, so match the options in caravan-common.yaml.
  const auto i = this->fitted_->active_index();
  {
    std::lock_guard<std::mutex> lock(this->mu_);
    const uint32_t now = millis();  // holding mu_, here and below, so no time saved by another task is later than it
    const auto st = this->parent()->state();
    const bool idle = st == espbt::ClientState::IDLE;
    const bool hold = this->hold_(now) && idle;
    this->motor_ = i.has_value() && (*i == 2 || *i == 3);  // Motorhome, 4WD
    if (this->open_ && now - this->open_ms_ >= OPEN_MS) {
      this->open_ = this->paused_ = false;
      this->find_ = FIND_NO;
    }
    if (this->find_ != FIND_NO && now - this->find_seen_ms_ >= OPEN_MS)
      this->find_ = FIND_NO;
    if (this->find_ == FIND_LOOK) {
      if (!idle)
        this->find_ms_ = now;  // it can't listen until the one before has let go
      const uint32_t t = now - this->find_ms_;
      if (this->trial_ != 0 && t >= LOOK_MS) {
        this->find_ = FIND_TRIAL;
        this->try_ms_ = now;
        this->other_ = false;
      }
    }
    addr = this->find_ == FIND_TRIAL ? this->trial_ : this->find_ == FIND_LOOK ? 0 : to_u64(this->saved_.addr);
    if (this->live_(now)) {
      this->try_ms_ = now;
      if (!(std::fabs(this->roll_.v - this->moved_roll_) < STILL_DEG &&
            std::fabs(this->pitch_.v - this->moved_pitch_) < STILL_DEG)) {
        this->moved_roll_ = this->roll_.v;
        this->moved_pitch_ = this->pitch_.v;
        this->moved_ms_ = now;
      } else if (now - this->moved_ms_ >= STILL_MS) {
        this->paused_ = true;
      }
    }
    on = this->open_ && !this->paused_ && !this->other_ && addr != 0;
    // Connected, but no readings come: let go, and connect again.
    const bool ready = st == espbt::ClientState::ESTABLISHED;
    if (!on || this->live_(now) || ready != this->was_ready_ || (st != espbt::ClientState::CONNECTED && !ready))
      this->quiet_ms_ = now;
    else if (now - this->quiet_ms_ >= quiet_limit(ready, this->again_))
      on = false;
    this->was_ready_ = ready;
    this->again_ = false;
    if (hold) {
      if (on && !this->wanted_ && !this->failed_)
        this->try_ms_ = now;  // not trying yet
      on = false;
    }
    if (!on || addr != this->target_)
      this->forget_readings_();
    if (this->dirty_) {
      this->dirty_ = false;
      save = true;
      saved = this->saved_;
    }
    has = this->has_();
  }
  this->want_(on, addr);
  if (save) {
    this->pref_.save(&saved);
    global_preferences->sync();
    const char *s = has ? "Set up" : "Not set up";
    if (this->status_->state != s)
      this->status_->publish_state(s);
  }
}

// Every Bluetooth advert comes through here. Only looks while the owner is finding a sensor.
bool LevelSensor::parse_device(const espbt::ESPBTDevice &device) {
  std::lock_guard<std::mutex> lock(this->mu_);
  if (this->find_ != FIND_LOOK)
    return false;
  static const auto UUID = espbt::ESPBTUUID::from_raw(SERVICE);
  bool ours = false;
  for (const auto &u : device.get_service_uuids())
    ours = ours || u == UUID;
  if (!ours)
    return false;
  const uint64_t a = device.address_uint64();
  for (uint8_t i = 0; i < this->skips_; i++) {
    if (this->skip_[i] == a)
      return false;
  }
  if (this->trial_ == 0 || device.get_rssi() > this->trial_rssi_) {
    this->trial_ = a;
    this->trial_type_ = device.get_address_type();
    this->trial_rssi_ = device.get_rssi();
  }
  return false;
}

// Main loop. Reads only: nothing is written to the sensor but the standard request for its readings.
void LevelSensor::gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                                      esp_ble_gattc_cb_param_t *param) {
  switch (event) {
    case ESP_GATTC_OPEN_EVT:
      this->failed_ = param->open.status != ESP_GATT_OK && param->open.status != ESP_GATT_ALREADY_OPEN;
      this->failed_ms_ = millis();
      break;
    case ESP_GATTC_SEARCH_CMPL_EVT: {
      this->registered_ = 0;
      if (param->search_cmpl.status != ESP_GATT_OK)
        break;  // no readings will come, so loop() lets go and connects again
      const auto service = espbt::ESPBTUUID::from_raw(SERVICE);
      auto *roll = this->parent()->get_characteristic(service, espbt::ESPBTUUID::from_raw(ROLL));
      auto *pitch = this->parent()->get_characteristic(service, espbt::ESPBTUUID::from_raw(PITCH));
      if (roll == nullptr || pitch == nullptr) {
        ESP_LOGW(TAG, "This sensor has no level readings");
        std::lock_guard<std::mutex> lock(this->mu_);
        this->other_ = true;
        break;
      }
      this->roll_handle_ = roll->handle;
      this->pitch_handle_ = pitch->handle;
      for (uint16_t h : {this->roll_handle_, this->pitch_handle_}) {
        const auto err = this->parent()->register_for_notify(h);
        if (err != ESP_OK)
          ESP_LOGW(TAG, "Can't ask for readings: %d", err);
      }
      break;
    }
    case ESP_GATTC_REG_FOR_NOTIFY_EVT:
      if (param->reg_for_notify.status != ESP_GATT_OK)
        ESP_LOGW(TAG, "Can't ask for readings: %d", param->reg_for_notify.status);
      if (++this->registered_ == 2)
        this->node_state = espbt::ClientState::ESTABLISHED;
      break;
    case ESP_GATTC_NOTIFY_EVT: {
      if (param->notify.conn_id != this->parent()->get_conn_id())
        break;
      const float v = tilt(param->notify.value, param->notify.value_len);
      if (std::isnan(v))
        break;
      std::lock_guard<std::mutex> lock(this->mu_);
      const uint32_t now = millis();
      if (param->notify.handle == this->roll_handle_) {
        this->roll_.add(v);
        this->roll_ms_ = now;
        this->has_roll_ = true;
      } else if (param->notify.handle == this->pitch_handle_) {
        this->pitch_.add(v);
        this->pitch_ms_ = now;
        this->has_pitch_ = true;
        this->read_ms_ = now | 1;  // 0 means never
      }
      break;
    }
    case ESP_GATTC_DISCONNECT_EVT:
    case ESP_GATTC_CLOSE_EVT: {
      std::lock_guard<std::mutex> lock(this->mu_);
      this->forget_readings_();
      this->roll_handle_ = this->pitch_handle_ = 0;
      break;
    }
    default:
      break;
  }
}

// The hitch height and the rain position belong to one sensor, where it is mounted.
void LevelSensor::forget_saved_() {
  this->saved_.hitch = NAN;
  this->saved_.hitch_at = 0;
  this->saved_.rain_roll = this->saved_.rain_pitch = 0;
}

const char *LevelSensor::act(const std::string &act, const std::string &val) {
  std::lock_guard<std::mutex> lock(this->mu_);
  const uint32_t now = millis();
  const bool rain = val == "rain";  // save and clear are for the hitch height without it
  if ((act == "save" || act == "clear") && !rain && !val.empty())
    return "Unknown request.";
  if (act == "save") {
    if (!this->has_() || this->find_ != FIND_NO || !this->live_(now))
      return "No reading from the level sensor. Try again.";
    if (rain) {
      this->saved_.rain_roll = pack(this->roll_.v);
      this->saved_.rain_pitch = pack(this->pitch_.v);
      this->rain_.on = true;
    } else {
      if (this->no_hitch_())
        return "There is no hitch to save.";
      this->saved_.hitch = this->pitch_.v;
      const auto t = this->time_->utcnow();
      this->saved_.hitch_at = t.is_valid() ? (uint32_t) t.timestamp : 0;
      this->ready_.on = true;
    }
  } else if (act == "clear" && rain) {
    this->saved_.rain_roll = this->saved_.rain_pitch = 0;
  } else if (act == "clear") {
    this->saved_.hitch = NAN;
    this->saved_.hitch_at = 0;
  } else if (act == "find" || act == "no") {
    if (act == "find")
      this->skips_ = 0;
    else if (this->find_ == FIND_TRIAL && this->skips_ < SKIPS)
      this->skip_[this->skips_++] = this->trial_;
    this->find_ = FIND_LOOK;
    this->find_ms_ = this->find_seen_ms_ = this->open_ms_ = now;
    this->open_ = true;
    this->paused_ = this->other_ = false;
    this->trial_ = 0;
    this->trial_rssi_ = -127;
    return nullptr;
  } else if (act == "cancel") {
    this->find_ = FIND_NO;
    this->other_ = false;
    return nullptr;
  } else if (act == "use") {
    if (this->find_ != FIND_TRIAL || !this->live_(now))
      return "No reading from the level sensor. Try again.";
    for (int i = 0; i < 6; i++)
      this->saved_.addr[i] = this->trial_ >> (40 - 8 * i);
    this->saved_.addr_type = this->trial_type_;
    this->forget_saved_();
    this->find_ = FIND_NO;
    this->other_ = false;
  } else if (act == "remove") {
    memset(this->saved_.addr, 0, sizeof(this->saved_.addr));
    this->forget_saved_();
    this->find_ = FIND_NO;
    this->other_ = false;
  } else if (act == "units") {
    if (val != "mm" && val != "in")
      return "Unknown request.";
    this->saved_.inches = val == "in";
  } else if (act == "width" || act == "length") {
    char *end;
    const long v = strtol(val.c_str(), &end, 10);  // mm, 0 to clear
    const long most = act == "width" ? 4000 : 15000;
    if (val.empty() || *end != 0 || v < 0 || v > most || (v != 0 && v < 1000))
      return "That size doesn't look right.";
    (act == "width" ? this->saved_.width : this->saved_.length) = v;
  } else {
    return "Unknown request.";
  }
  this->dirty_ = true;
  return nullptr;
}

// state: "off" not set up, "connecting", "live", "none" no reading, "paused", "finding", "nothing" none
// found, "other" a sensor without the readings. The apps and the page match these words.
std::string LevelSensor::json(bool open, bool wake, bool admin) {
  std::lock_guard<std::mutex> lock(this->mu_);
  const uint32_t now = millis();
  if (admin && this->find_ != FIND_NO)
    this->find_seen_ms_ = now;
  if (open) {
    if (wake)
      this->again_ = true;
    if (!this->open_ || wake) {
      this->try_ms_ = this->moved_ms_ = now;
      this->paused_ = this->other_ = false;
    }
    this->open_ = true;
    this->open_ms_ = now;
  }
  // Only the admin sees the sensor being tried out: it may be a neighbour's.
  const bool trying = this->find_ != FIND_NO;
  const bool live = this->live_(now) && this->open_ && !this->paused_ && this->find_ != FIND_LOOK && (admin || !trying);
  const char *state = trying && !admin         ? (this->has_() ? "connecting" : "off")
                      : this->find_ == FIND_LOOK ? (now - this->find_ms_ < FIND_MS ? "finding" : "nothing")
                      : this->find_ == FIND_NO && !this->has_() ? "off"
                      : this->paused_                           ? "paused"
                      : live                                    ? "live"
                      : this->other_                            ? "other"
                      : now - this->try_ms_ < TRY_MS            ? "connecting"
                                                                : "none";
  const bool in = this->saved_.inches;
  std::string j = std::string("{\"state\":\"") + state + "\",\"set\":" + (this->has_() ? "true" : "false") +
                  ",\"motor\":" + (this->motor_ ? "true" : "false") + ",\"units\":\"" + (in ? "in" : "mm") + "\"";
  if (admin) {
    j += ",\"trial\":" + std::string(this->find_ == FIND_TRIAL ? "true" : "false") +
         ",\"width\":" + to_string(this->saved_.width) + ",\"length\":" + to_string(this->saved_.length);
    if (this->read_ms_ != 0)
      j += ",\"ago\":" + to_string((now - this->read_ms_) / 1000);  // seconds since the last reading
  }
  const bool saved = !std::isnan(this->saved_.hitch) && !this->motor_;
  // How it sits, never what to do about it: a lean can be on purpose, to drain the roof.
  // lean: the low side, nose: "up" or "down", both "" when level. by: how far one end is over the
  // other, in the owner's units, or "" with no size entered.
  auto way = [in](const char *key, const char *word, float deg, uint16_t size) {
    const bool level = *word == 0;
    return std::string("{\"") + key + "\":\"" + word + "\",\"deg\":\"" + degrees_text(deg) + "\",\"by\":\"" +
           (level || size == 0 ? "" : length_text(rise(deg, size), in)) + "\"}";
  };
  auto sits = [&](float roll, float pitch, bool flat, bool even) {
    return "\"side\":" + way("lean", flat ? "" : roll > 0 ? "left" : "right", roll, this->saved_.width) +
           ",\"front\":" + way("nose", even ? "" : pitch < 0 ? "down" : "up", pitch, this->saved_.length);
  };
  if (live) {
    char buf[80];
    const float roll = this->roll_.v, pitch = this->pitch_.v;
    snprintf(buf, sizeof(buf), ",\"roll\":%.2f,\"pitch\":%.2f", roll, pitch);
    j += buf;
    const bool flat = this->side_.tell(roll), even = this->front_.tell(pitch);
    j += "," + sits(roll, pitch, flat, even);
  }
  if (this->has_rain_()) {
    const float roll = unpack(this->saved_.rain_roll), pitch = unpack(this->saved_.rain_pitch);
    j += ",\"rain\":{" + sits(roll, pitch, std::fabs(roll) <= LEVEL_IN, std::fabs(pitch) <= LEVEL_IN);
    if (live)
      j += std::string(",\"here\":") +
           (this->rain_.tell(std::max(std::fabs(this->roll_.v - roll), std::fabs(this->pitch_.v - pitch))) ? "true" : "false");
    j += "}";
  }
  if (saved) {
    j += ",\"hitch\":{\"at\":" + to_string(this->saved_.hitch_at);
    if (live) {
      const float go = hitch_to_go(this->pitch_.v, this->saved_.hitch, this->saved_.length);
      const bool ready = this->ready_.tell(go);
      j += std::string(",\"do\":\"") + (ready ? "" : go > 0 ? "raise" : "lower") + "\",\"by\":\"" +
           (ready ? "" : this->saved_.length ? length_text(go, in) : degrees_text(this->saved_.hitch - this->pitch_.v)) + "\"";
    }
    j += "}";
  }
  return j + "}";
}

}  // namespace esphome::level_sensor

#endif
