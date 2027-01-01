#include "battery_time.h"

#include <cstdlib>

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome::battery_time {

static const char *const TAG = "battery_time";
static const uint32_t MAGIC = 0x42544D31;  // "BTM1"
static const uint8_t NOT_CHOSEN = 255;

// The page and the apps match these words, so keep them. In the order of Status.
static const char *const WORDS[] = {"",          "Full",           "Nearly full",    "Time to full", "Charging slowly",
                                    "Holding steady", "Working it out", "Time left", "Over 2 days left", "At or under cutoff", "Timing a charge", "Over 2 days to full"};

void Cutoff::control(float value) { this->parent_->choose_cutoff(value); }

void BatteryTime::setup() {
  this->pref_ = global_preferences->make_preference<Saved>(fnv1_hash("battery_time"), true);
  if (!this->pref_.load(&this->saved_) || this->saved_.magic != MAGIC) {
    this->saved_ = Saved{};
    this->saved_.magic = MAGIC;
    this->saved_.cutoff = NOT_CHOSEN;
  }
  this->amps_->add_on_state_callback([this](float amps) { this->current_.add(amps, millis()); });
  this->type_->add_on_state_callback([this](size_t) { this->update_cutoff_(); });
  this->solar_log_->add_on_state_callback([this](const std::string &log) { this->read_solar_log_(log); });
  this->update_cutoff_();
  // As it happens, so no reading from after is counted with those from before.
  this->mains_->add_on_state_callback([this](bool) { this->check_plugs_(millis()); });
  this->car_->add_on_state_callback([this](bool) { this->check_plugs_(millis()); });
  this->set_interval(10000, [this]() { this->tick_(); });
}

void BatteryTime::dump_config() {
  ESP_LOGCONFIG(TAG, "Battery time: counts down to %.0f%%%s", this->cutoff_->state,
                this->saved_.cutoff == NOT_CHOSEN ? " (from the battery type)" : "");
}

int BatteryTime::type_index_() const {
  auto i = this->type_->active_index();
  return i.has_value() ? (int) *i : -1;
}

void BatteryTime::choose_cutoff(float value) {
  if (!(value >= 0 && value <= 90))
    return;
  const int type = this->type_index_();
  if (type < 0) {  // nothing to tie it to yet
    ESP_LOGW(TAG, "Cutoff not set: the battery type isn't known yet");
    this->update_cutoff_();
    return;
  }
  this->saved_.cutoff = (uint8_t) std::lround(value);
  this->saved_.lithium = lithium(type);
  this->pref_.save(&this->saved_);
  this->update_cutoff_();
}

void BatteryTime::update_cutoff_() {
  const int type = this->type_index_();
  const float v = this->saved_.cutoff != NOT_CHOSEN ? this->saved_.cutoff : start_cutoff(type);
  this->cutoff_->publish_state(v);
}

// A new battery type: the owner's cutoff goes if it was for the other chemistry, and so does the timed
// charge. Only once the type has held for a minute, as RedVision can refuse a change made here.
void BatteryTime::check_type_(uint32_t now) {
  const int type = this->type_index_();
  const bool differs = type >= 0 && this->saved_.type != type + 1;
  if (differs && !this->type_differs_)
    this->type_ms_ = now;
  this->type_differs_ = differs;
  if (!differs || now - this->type_ms_ < 60000)
    return;
  this->type_differs_ = false;
  if (this->saved_.cutoff != NOT_CHOSEN && this->saved_.lithium != (uint8_t) lithium(type))
    this->saved_.cutoff = NOT_CHOSEN;
  this->saved_.top_up_hours = 0;
  this->saved_.type = type + 1;
  this->top_up_ = TopUp();
  this->pref_.save(&this->saved_);
  this->update_cutoff_();
}

void BatteryTime::check_plugs_(uint32_t now) {
  if (!this->mains_->has_state() || !this->car_->has_state())
    return;
  const int8_t plugs = (this->mains_->state ? 1 : 0) | (this->car_->state ? 2 : 0);
  if (this->plugs_ >= 0 && plugs != this->plugs_)
    this->current_.restart(now);
  this->plugs_ = plugs;
}

// The hour up to sunset has solar in it, which makes the night look longer than it is. Once solar has
// been off for half an hour, only the slots since count. Most clouds are shorter than that.
void BatteryTime::check_sun_(uint32_t now) {
  if (this->solar_->state) {
    this->sunny_ = true;
    this->dark_ms_ = now;
  } else if (this->sunny_ && now - this->dark_ms_ >= (CYCLE + 1) * SLOT_MS) {
    this->sunny_ = false;
    this->current_.keep(CYCLE);
  }
}

void BatteryTime::read_solar_log_(const std::string &log) {
  float wh[24];
  uint8_t n = 0;
  const char *p = log.c_str();
  while (n < 24 && *p != 0) {
    char *end;
    const float v = strtof(p, &end);
    if (end == p)
      break;
    wh[n++] = v;
    p = *end == ',' ? end + 1 : end;
  }
  this->sun_hours_ = sun_hours(wh, n);
  this->sun_ms_ = millis();
}

float BatteryTime::sun_left_(uint32_t now) {
  const float hours = (now - this->sun_ms_) / 3600000.0f;
  // The display sends the log every 15 minutes. An old one says nothing about today.
  if (hours > 6)
    this->sun_hours_ = NAN;
  return this->sun_hours_ - hours;
}

void BatteryTime::publish_(sensor::Sensor *s, float minutes) {
  if (!std::isnan(minutes)) {
    const float step = minutes < 120 ? 5 : minutes < 600 ? 30 : 60;
    minutes = std::max(5.0f, std::round(minutes / step) * step);
  }
  if (!s->has_state() || (std::isnan(minutes) != std::isnan(s->state)) || (!std::isnan(minutes) && minutes != s->state))
    s->publish_state(minutes);
}

void BatteryTime::tick_() {
  const uint32_t now = millis();
  this->check_type_(now);
  this->check_plugs_(now);
  this->current_.roll(now);
  this->check_sun_(now);
  const int type = this->type_index_();
  const bool mains = this->mains_->state, car = this->car_->state, solar = this->solar_->state;
  const float cap = this->capacity_->has_state() ? this->capacity_->state : NAN;
  const float soc = this->soc_->has_state() ? this->soc_->state : NAN;
  const bool charging = this->charger_->has_state() && this->charger_->state > std::min(2.0f, 0.005f * cap);

  if (type >= 0 && !lithium(type) && !this->current_.stale(now)) {
    const float took = this->top_up_.tick(soc, this->current_.last(), charging, now);
    if (!std::isnan(took)) {
      // Half the last one, half those before, as no two charges are the same.
      this->saved_.top_up_hours = this->saved_.top_up_hours > 0 ? (this->saved_.top_up_hours + took) / 2 : took;
      this->pref_.save(&this->saved_);
      ESP_LOGI(TAG, "The last 20%% of the charge took %.1f h", took);
    }
  }

  const Inputs in{soc,
                  cap,
                  type >= 0 ? this->cutoff_->state : NAN,
                  charging,
                  solar && !mains && !car,
                  this->sun_left_(now),
                  type >= 0 && !lithium(type),
                  this->saved_.top_up_hours > 0 ? this->saved_.top_up_hours : NAN};
  const Result r = estimate(this->current_, in, now);
  publish_(this->left_, r.status == LEFT || r.status == DAYS ? r.minutes : NAN);
  publish_(this->to_full_, r.status == TO_FULL ? r.minutes : NAN);
  if (!this->status_->has_state() || this->status_->state != WORDS[r.status])
    this->status_->publish_state(WORDS[r.status]);
}

}  // namespace esphome::battery_time
