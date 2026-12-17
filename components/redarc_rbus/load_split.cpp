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

static const uint32_t LEARNED_MAGIC = 0x4C534C32;  // "LSL2"
static const uint32_t ENERGY_MAGIC = 0x4C534532;   // "LSE2"
// As saved before IO modules had 12 output slots: 4 Rogues of 10 outputs.
static const uint32_t LEARNED_MAGIC_V1 = 0x4C534C31;  // "LSL1"
static const uint32_t ENERGY_MAGIC_V1 = 0x4C534531;   // "LSE1"
static const uint8_t V1_OUTPUTS = 10, V1_MAX = 40;
struct LearnedV1 {
  uint32_t magic;
  float amps[V1_MAX];
  uint16_t count[V1_MAX];
};
struct EnergyV1 {
  uint32_t magic;
  double wh[V1_MAX];
  double load_wh;
  double mixed_wh;
};
static const uint32_t FLOWS_MAGIC = 0x4C534631;    // "LSF1"

// Readings used either side of a change: from SETTLE_MS after it, while the averaged current
// settles, up to AFTER_MS, and the BEFORE_MS before it. Each window also stops short of any other
// change, and needs WINDOW_MS of readings to count.
static const uint32_t BEFORE_MS = 10000;
static const uint32_t GAP_MS = 500;
static const uint32_t SETTLE_MS = 3000;
static const uint32_t AFTER_MS = 10000;
static const uint32_t WINDOW_MS = 2000;
// An output turned off this soon after it turned on, with nothing else changing, is one pulse.
static const uint32_t PULSE_MS = AFTER_MS + 500;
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
  this->learned_pref_ = global_preferences->make_preference<Learned>(fnv1_hash("redarc_load_learned2"), true);
  if (!this->learned_pref_.load(&this->learned_) || this->learned_.magic != LEARNED_MAGIC) {
    this->learned_ = Learned{};
    this->learned_.magic = LEARNED_MAGIC;
    // Carry over what was learned before, output for output.
    auto old = global_preferences->make_preference<LearnedV1>(fnv1_hash("redarc_load_learned"), true);
    LearnedV1 v1{};
    if (old.load(&v1) && v1.magic == LEARNED_MAGIC_V1) {
      for (uint8_t i = 0; i < V1_MAX; i++) {
        const uint8_t idx = (i / V1_OUTPUTS) * SLOT_OUTPUTS + i % V1_OUTPUTS;
        this->learned_.amps[idx] = v1.amps[i];
        this->learned_.count[idx] = v1.count[i];
      }
      this->learned_pref_.save(&this->learned_);
      ESP_LOGI(TAG, "Learned loads carried over to the module slots");
    }
  }
  this->energy_pref_ = global_preferences->make_preference<Energy>(fnv1_hash("redarc_load_energy2"), true);
  if (!this->energy_pref_.load(&this->energy_) || this->energy_.magic != ENERGY_MAGIC) {
    this->energy_ = Energy{};
    this->energy_.magic = ENERGY_MAGIC;
    auto old = global_preferences->make_preference<EnergyV1>(fnv1_hash("redarc_load_energy"), true);
    EnergyV1 v1{};
    if (old.load(&v1) && v1.magic == ENERGY_MAGIC_V1) {
      for (uint8_t i = 0; i < V1_MAX; i++)
        this->energy_.wh[(i / V1_OUTPUTS) * SLOT_OUTPUTS + i % V1_OUTPUTS] = v1.wh[i];
      this->energy_.load_wh = v1.load_wh;
      this->energy_.mixed_wh = v1.mixed_wh;
      this->energy_pref_.save(&this->energy_);
    }
  }
  // Kept apart from the load energy, so adding them didn't reset those totals.
  this->flows_pref_ = global_preferences->make_preference<Flows>(fnv1_hash("redarc_energy_flows"), true);
  if (!this->flows_pref_.load(&this->flows_) || this->flows_.magic != FLOWS_MAGIC) {
    this->flows_ = Flows{};
    this->flows_.magic = FLOWS_MAGIC;
  }

  if (this->hub_ != nullptr) {
    for (const auto &e : this->hub_->output_energy()) {
      const uint8_t idx = e.module * SLOT_OUTPUTS + e.output;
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
  this->pending_.reserve(HIST);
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
  const Change c{out, on, millis()};
  this->hist_[this->hist_head_] = c;
  this->hist_head_ = (this->hist_head_ + 1) % HIST;
  if (this->hist_len_ < HIST)
    this->hist_len_++;
  if (this->pending_.size() < HIST)
    this->pending_.push_back(c);
}

// The mean of the readings in [from, to], if there are at least min_n of them.
bool LoadSplit::mean_(uint32_t from, uint32_t to, uint8_t min_n, float &mean) const {
  if ((int32_t) (to - from) < (int32_t) WINDOW_MS / 2)
    return false;
  float sum = 0;
  uint8_t n = 0;
  uint32_t first = 0, last = 0;
  for (uint8_t k = 0; k < this->ring_len_; k++) {
    const Sample &s = this->ring_[(this->ring_head_ + RING - this->ring_len_ + k) % RING];
    if (within(s.ms, from, to)) {
      if (n == 0)
        first = s.ms;
      last = s.ms;
      sum += s.amps;
      n++;
    }
  }
  // The readings must cover at least half the window, so a display that has only just connected
  // doesn't stand in for it with a couple of readings.
  if (n < min_n || last - first < (to - from) / 2)
    return false;
  mean = sum / n;
  return true;
}

// The changes of any output just before and just after c. A change at the same moment counts as
// both, so neither window has room.
bool LoadSplit::neighbours_(const Change &c, uint32_t &prev, bool &has_prev, uint32_t &next, bool &has_next) const {
  has_prev = has_next = false;
  for (uint8_t k = 0; k < this->hist_len_; k++) {
    const Change &h = this->hist_[k];
    if (h.ms == c.ms && h.out == c.out && h.on == c.on)
      continue;
    const int32_t d = (int32_t) (h.ms - c.ms);
    if (d <= 0 && (!has_prev || (int32_t) (h.ms - prev) > 0)) {
      prev = h.ms;
      has_prev = true;
    }
    if (d >= 0 && (!has_next || (int32_t) (next - h.ms) > 0)) {
      next = h.ms;
      has_next = true;
    }
  }
  return true;
}

bool LoadSplit::before_(const Change &c, float &mean) const {
  uint32_t prev = 0, next = 0;
  bool hp, hn;
  this->neighbours_(c, prev, hp, next, hn);
  uint32_t from = c.ms - BEFORE_MS;
  // With the history full, a change in the window may have dropped out of it: then it can't be
  // known to be quiet.
  if (this->hist_len_ == HIST && (int32_t) (this->hist_[this->hist_head_].ms - from) > 0)
    return false;
  if (hp && (int32_t) (prev + SETTLE_MS - from) > 0)
    from = prev + SETTLE_MS;
  const uint32_t to = c.ms - GAP_MS;
  return (int32_t) (to - from) >= (int32_t) WINDOW_MS && this->mean_(from, to, 2, mean);
}

bool LoadSplit::after_(const Change &c, float &mean) const {
  uint32_t prev = 0, next = 0;
  bool hp, hn;
  this->neighbours_(c, prev, hp, next, hn);
  const uint32_t from = c.ms + SETTLE_MS;
  uint32_t to = c.ms + AFTER_MS;
  if (hn && (int32_t) (to - (next - GAP_MS)) > 0)
    to = next - GAP_MS;
  return (int32_t) (to - from) >= (int32_t) WINDOW_MS && this->mean_(from, to, 2, mean);
}

void LoadSplit::learn_(uint8_t out, float step, const char *how, float from, float to) {
  const Output &o = this->outputs_[out];
  const unsigned module = o.idx / SLOT_OUTPUTS + 1, output = o.idx % SLOT_OUTPUTS + 1;
  if (step < -0.3f) {
    ESP_LOGD(TAG, "Module %u Output %u %s: the load went the wrong way (%.1f A), not learned", module, output, how,
             step);
    return;
  }
  step = std::max(0.0f, std::min(step, 60.0f));
  const uint16_t n = this->learned_.count[o.idx];
  float &a = this->learned_.amps[o.idx];
  // Once an output is known, a result far from it is most likely something else starting or
  // stopping by itself at the same moment (a fridge compressor, a pump), so it is set aside. Three
  // in a row means the output itself has changed, and the learning starts again from them.
  auto far = [](float x, float y) { return std::fabs(x - y) > std::max(0.5f, y * 0.5f); };
  if (n >= 4 && far(step, a)) {
    uint8_t &odd = this->odd_[o.idx];
    float &odd_a = this->odd_amps_[o.idx];
    // Odd results count towards a new figure only while they agree with each other.
    if (odd == 0 || far(step, odd_a)) {
      odd = 1;
      odd_a = step;
    } else {
      odd_a += (step - odd_a) / (odd + 1);
      odd++;
    }
    if (odd < 3) {
      ESP_LOGD(TAG, "Module %u Output %u %s: %.1f A is far from the %.2f A learned, set aside", module, output, how,
               step, a);
      return;
    }
    ESP_LOGI(TAG, "Module %u Output %u: three results near %.2f A, far from %.2f A, learning it again", module, output,
             odd_a, a);
    this->learned_.count[o.idx] = 0;
    step = odd_a;
  }
  this->odd_[o.idx] = 0;
  const uint16_t m = this->learned_.count[o.idx];
  a = m == 0 ? step : a + (step - a) * (m < 4 ? 1.0f / (m + 1) : 0.25f);
  if (m < 60000)
    this->learned_.count[o.idx] = m + 1;
  this->learned_pref_.save(&this->learned_);
  ESP_LOGI(TAG, "Module %u Output %u %s: load %.1f A to %.1f A, now %.2f A (%u times)", module, output, how, from, to,
           a, this->learned_.count[o.idx]);
}

// One change on its own: the readings after it against those before.
void LoadSplit::edge_(const Change &c) {
  float before, after;
  if (!this->before_(c, before) || !this->after_(c, after)) {
    const Output &o = this->outputs_[c.out];
    ESP_LOGD(TAG, "Module %u Output %u turned %s: no steady readings either side, not learned",
             o.idx / SLOT_OUTPUTS + 1, o.idx % SLOT_OUTPUTS + 1, c.on ? "on" : "off");
    return;
  }
  this->learn_(c.out, c.on ? after - before : before - after, c.on ? "turned on" : "turned off", before, after);
}

// An output on, then off, with nothing else changing between: the load while it was on, against the
// load before it went on and after it went off (either, if only one is steady).
bool LoadSplit::pulse_(const Change &on, const Change &off) {
  float during, before = 0, after = 0;
  const bool hb = this->before_(on, before), ha = this->after_(off, after);
  if (!(hb || ha) || !this->mean_(on.ms + SETTLE_MS, off.ms - GAP_MS, 2, during))
    return false;
  const float base = hb && ha ? (before + after) / 2 : (hb ? before : after);
  this->learn_(on.out, during - base, "on and off", base, during);
  return true;
}

void LoadSplit::loop() {
  const uint32_t now = millis();
  while (!this->pending_.empty()) {
    const Change c = this->pending_.front();
    // A pulse: this output turned on and then off, with no other change between.
    const Change *off = nullptr;
    if (c.on && this->pending_.size() > 1) {
      const Change &n = this->pending_[1];
      uint32_t prev = 0, next = 0;
      bool hp, hn;
      this->neighbours_(c, prev, hp, next, hn);
      // Only when the history shows nothing else changed between them.
      if (n.out == c.out && !n.on && (uint32_t) (n.ms - c.ms) <= PULSE_MS && hn && next == n.ms)
        off = &this->pending_[1];
    }
    const uint32_t last = off != nullptr ? off->ms : c.ms;
    if (now - last < AFTER_MS + 500)
      break;  // wait for the readings after it
    if (off != nullptr) {
      const Change o = *off;
      this->pending_.erase(this->pending_.begin(), this->pending_.begin() + 2);
      // Too short or unsteady to read as a pulse is too short to read as two changes as well.
      this->pulse_(c, o);
    } else {
      this->pending_.erase(this->pending_.begin());
      this->edge_(c);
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
  this->add_flows_(hours);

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

static bool reading(const sensor::Sensor *s, float &v) {
  if (s == nullptr || !s->has_state() || std::isnan(s->state))
    return false;
  v = s->state;
  return true;
}

// The battery and charger inputs, from their latest readings, over the same time as the load.
void LoadSplit::add_flows_(float hours) {
  float w;
  if (reading(this->battery_power_, w)) {
    this->flows_.wh[CHARGE] += (double) std::max(0.0f, w) * hours;
    this->flows_.wh[DISCHARGE] += (double) std::max(0.0f, -w) * hours;
  }
  for (uint8_t i = 0; i < INPUTS; i++) {
    float v, a;
    if (!reading(this->in_v_[i], v) || !reading(this->in_a_[i], a))
      continue;
    // Mains is AC: volts times amps is close to the power drawn, a little over it.
    const float p = std::max(0.0f, v * a);
    this->flows_.wh[i == CAR ? CAR_IN : MAINS_IN] += p * hours;
    if (this->in_power_[i] != nullptr && (std::isnan(this->last_in_w_[i]) || std::fabs(p - this->last_in_w_[i]) >= 1.0f)) {
      this->in_power_[i]->publish_state(p);
      this->last_in_w_[i] = p;
    }
  }
}

void LoadSplit::publish_energy_() {
  for (uint8_t i = 0; i < FLOWS; i++)
    if (this->flow_sensors_[i] != nullptr)
      this->flow_sensors_[i]->publish_state(this->flows_.wh[i]);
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
  this->flows_.magic = FLOWS_MAGIC;
  this->flows_pref_.save(&this->flows_);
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
  for (auto &d : this->odd_)
    d = 0;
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
  LOG_SENSOR("  ", "Battery Charge Energy", this->flow_sensors_[CHARGE]);
  LOG_SENSOR("  ", "Battery Discharge Energy", this->flow_sensors_[DISCHARGE]);
  LOG_SENSOR("  ", "Car Energy", this->flow_sensors_[CAR_IN]);
  LOG_SENSOR("  ", "Mains Energy", this->flow_sensors_[MAINS_IN]);
}

}  // namespace redarc_rbus
}  // namespace esphome
