#include "load_split.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome {
namespace redarc_rbus {

static const char *const TAG = "load_split";

static const uint32_t LEARNED_MAGIC = 0x4C534C31;  // "LSL1"
static const uint32_t ENERGY_MAGIC = 0x4C534531;   // "LSE1"

// Readings used either side of a change: the 10 s before it, and from 5 s to 16 s after it, so
// the averaged current has settled.
static const uint32_t BEFORE_MS = 10000;
static const uint32_t BEFORE_GAP_MS = 500;
static const uint32_t STREAMING_MS = 7000;  // readings must reach back this far before the change
static const uint32_t SETTLE_MS = 5000;
static const uint32_t AFTER_MS = 16000;
static const uint32_t TICK_MS = 10000;
static const uint32_t PUBLISH_MS = 60000;
static const uint32_t SAVE_MS = 600000;  // 10 min, so a crash or power cut loses little energy
// Energy keeps adding up through gaps in the readings this long, from the last ones it had (the
// unit may only connect every few minutes).
static const uint32_t STALE_MS = 30 * 60 * 1000;
static const float DEFAULT_VOLTS = 13.2f;

static bool within(uint32_t t, uint32_t from, uint32_t to) {
  return (int32_t) (t - from) >= 0 && (int32_t) (to - t) >= 0;
}

void LoadSplit::setup() {
  this->learned_pref_ = global_preferences->make_preference<Learned>(fnv1_hash("redarc_load_learned"), true);
  if (!this->learned_pref_.load(&this->learned_) || this->learned_.magic != LEARNED_MAGIC) {
    this->learned_ = Learned{};
    this->learned_.magic = LEARNED_MAGIC;
  }
  this->energy_pref_ = global_preferences->make_preference<Energy>(fnv1_hash("redarc_load_energy"), true);
  if (!this->energy_pref_.load(&this->energy_) || this->energy_.magic != ENERGY_MAGIC) {
    this->energy_ = Energy{};
    this->energy_.magic = ENERGY_MAGIC;
  }

  if (this->hub_ != nullptr) {
    for (const auto &e : this->hub_->output_energy()) {
      const uint8_t idx = e.rogue * SLOT_OUTPUTS + e.output;
      if (idx >= MAX_OUTPUTS)
        continue;
      const uint8_t i = this->outputs_.size();
      // An output not in use is hidden by the hub, and so is its energy.
      if (e.energy != nullptr && e.sw->is_internal())
        e.energy->set_internal(true);
      this->outputs_.push_back({e.sw, e.energy, idx, false, false});
      e.sw->add_on_state_callback([this, i](bool on) { this->changed_(i, on); });
    }
  }
  this->pending_.reserve(8);
  const uint32_t now = millis();
  this->last_tick_ = this->last_publish_ = this->last_save_ = now;
  this->publish_energy_();
}

void LoadSplit::on_raw(uint32_t raw) {
  float amps = ((int32_t) raw - 10000) * 0.1f;
  if (amps < 0)
    amps = 0;
  const uint32_t now = millis();
  this->load_ = amps;
  this->load_ms_ = now;
  if (this->ring_len_ > 0) {
    const Sample &last = this->ring_[(this->ring_head_ + RING - 1) % RING];
    if (now - last.ms < 500)
      return;
  }
  this->ring_[this->ring_head_] = {now, amps};
  this->ring_head_ = (this->ring_head_ + 1) % RING;
  if (this->ring_len_ < RING)
    this->ring_len_++;
}

void LoadSplit::changed_(uint8_t out, bool on) {
  Output &o = this->outputs_[out];
  if (!o.known) {  // its first state, at start-up: not a change
    o.known = true;
    o.on = on;
    return;
  }
  if (on == o.on)
    return;
  o.on = on;
  const uint32_t now = millis();
  this->recent_[this->recent_head_] = now;
  this->recent_head_ = (this->recent_head_ + 1) % (sizeof(this->recent_) / sizeof(this->recent_[0]));
  if (this->pending_.size() < 8)
    this->pending_.push_back({out, on, now});
}

bool LoadSplit::mean_(uint32_t from, uint32_t to, float &mean, uint32_t &first) const {
  float sum = 0;
  uint8_t n = 0;
  bool have_first = false;
  for (uint8_t k = 0; k < this->ring_len_; k++) {
    const Sample &s = this->ring_[(this->ring_head_ + RING - this->ring_len_ + k) % RING];
    if (!within(s.ms, from, to))
      continue;
    if (!have_first) {
      first = s.ms;
      have_first = true;
    }
    sum += s.amps;
    n++;
  }
  if (n < 3)
    return false;
  mean = sum / n;
  return true;
}

void LoadSplit::judge_(const Pending &p) {
  const Output &o = this->outputs_[p.out];
  const unsigned rogue = o.idx / SLOT_OUTPUTS + 1, output = o.idx % SLOT_OUTPUTS + 1;
  for (uint32_t r : this->recent_) {
    if (r != 0 && r != p.ms && within(r, p.ms - BEFORE_MS, p.ms + AFTER_MS)) {
      ESP_LOGD(TAG, "Rogue %u Output %u: another output changed at the same time, not learned", rogue, output);
      return;
    }
  }
  float before, after;
  uint32_t first_before = 0, first_after = 0;
  if (!this->mean_(p.ms - BEFORE_MS, p.ms - BEFORE_GAP_MS, before, first_before) ||
      !within(first_before, p.ms - BEFORE_MS, p.ms - STREAMING_MS) ||
      !this->mean_(p.ms + SETTLE_MS, p.ms + AFTER_MS, after, first_after)) {
    ESP_LOGD(TAG, "Rogue %u Output %u: no steady readings around the change, not learned", rogue, output);
    return;
  }
  float step = p.on ? after - before : before - after;
  if (step < -0.3f) {
    ESP_LOGD(TAG, "Rogue %u Output %u: the load went the wrong way (%.1f A), not learned", rogue, output, step);
    return;
  }
  step = std::max(0.0f, std::min(step, 60.0f));
  const uint16_t n = this->learned_.count[o.idx];
  float &a = this->learned_.amps[o.idx];
  a = n == 0 ? step : a + (step - a) * (n < 4 ? 1.0f / (n + 1) : 0.25f);
  if (n < 60000)
    this->learned_.count[o.idx] = n + 1;
  this->learned_pref_.save(&this->learned_);
  ESP_LOGI(TAG, "Rogue %u Output %u turned %s: load %.1f A to %.1f A, now %.2f A (%u times)", rogue, output,
           p.on ? "on" : "off", before, after, a, this->learned_.count[o.idx]);
}

void LoadSplit::loop() {
  const uint32_t now = millis();
  for (size_t k = 0; k < this->pending_.size();) {
    if (now - this->pending_[k].ms >= AFTER_MS + 500) {
      const Pending p = this->pending_[k];
      this->pending_.erase(this->pending_.begin() + k);
      this->judge_(p);
    } else {
      k++;
    }
  }
  if (now - this->last_tick_ >= TICK_MS)
    this->tick_(now);
}

void LoadSplit::tick_(uint32_t now) {
  const float hours = (now - this->last_tick_) / 3600000.0f;
  this->last_tick_ = now;
  if (std::isnan(this->load_) || now - this->load_ms_ > STALE_MS)
    return;
  float volts = DEFAULT_VOLTS;
  if (this->voltage_ != nullptr && this->voltage_->has_state() && this->voltage_->state > 9.0f &&
      this->voltage_->state < 17.0f)
    volts = this->voltage_->state;

  float on_amps = 0;
  for (const auto &o : this->outputs_)
    if (o.on && this->learned_.count[o.idx] > 0)
      on_amps += this->learned_.amps[o.idx];
  // When the outputs that are on add up to more than the whole load, each gets its share of it.
  const float k = on_amps > this->load_ && on_amps > 0 ? this->load_ / on_amps : 1.0f;
  for (const auto &o : this->outputs_)
    if (o.on && this->learned_.count[o.idx] > 0)
      this->energy_.wh[o.idx] += this->learned_.amps[o.idx] * k * volts * hours;
  const float mixed = std::max(0.0f, this->load_ - on_amps * k);
  this->energy_.mixed_wh += mixed * volts * hours;
  this->energy_.load_wh += this->load_ * volts * hours;

  const float load_w = this->load_ * volts, mixed_w = mixed * volts;
  if (this->load_power_ != nullptr && (std::isnan(this->last_load_w_) || std::fabs(load_w - this->last_load_w_) >= 1.0f)) {
    this->load_power_->publish_state(load_w);
    this->last_load_w_ = load_w;
  }
  if (this->mixed_power_ != nullptr &&
      (std::isnan(this->last_mixed_w_) || std::fabs(mixed_w - this->last_mixed_w_) >= 1.0f)) {
    this->mixed_power_->publish_state(mixed_w);
    this->last_mixed_w_ = mixed_w;
  }
  if (now - this->last_publish_ >= PUBLISH_MS) {
    this->last_publish_ = now;
    this->publish_energy_();
  }
  if (now - this->last_save_ >= SAVE_MS) {
    this->last_save_ = now;
    this->save_energy_();
  }
}

void LoadSplit::publish_energy_() {
  for (const auto &o : this->outputs_)
    if (o.energy != nullptr && !o.energy->is_internal())
      o.energy->publish_state(this->energy_.wh[o.idx]);
  if (this->load_energy_ != nullptr)
    this->load_energy_->publish_state(this->energy_.load_wh);
  if (this->mixed_energy_ != nullptr)
    this->mixed_energy_->publish_state(this->energy_.mixed_wh);
}

void LoadSplit::save_energy_() {
  this->energy_.magic = ENERGY_MAGIC;
  this->energy_pref_.save(&this->energy_);
}

void LoadSplit::on_shutdown() {
  this->save_energy_();
  global_preferences->sync();
}

std::string LoadSplit::learned_text() const {
  std::string s;
  char buf[24];
  for (uint8_t idx = 0; idx < MAX_OUTPUTS; idx++) {
    if (this->learned_.count[idx] == 0)
      continue;
    snprintf(buf, sizeof(buf), "%u.%u=%.2f/%u;", idx / SLOT_OUTPUTS + 1, idx % SLOT_OUTPUTS + 1,
             this->learned_.amps[idx], this->learned_.count[idx]);
    s += buf;
  }
  return s;
}

void LoadSplit::forget() {
  this->learned_ = Learned{};
  this->learned_.magic = LEARNED_MAGIC;
  this->learned_pref_.save(&this->learned_);
  ESP_LOGI(TAG, "Learned loads cleared");
}

void LoadSplit::dump_config() {
  ESP_LOGCONFIG(TAG, "Load split:");
  ESP_LOGCONFIG(TAG, "  Outputs watched: %u", (unsigned) this->outputs_.size());
  LOG_SENSOR("  ", "Load Power", this->load_power_);
  LOG_SENSOR("  ", "Load Energy", this->load_energy_);
  LOG_SENSOR("  ", "Mixed Power", this->mixed_power_);
  LOG_SENSOR("  ", "Mixed Energy", this->mixed_energy_);
}

}  // namespace redarc_rbus
}  // namespace esphome
