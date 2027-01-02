#include "load_split.h"
#include "load_steps.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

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
static const uint32_t LOADS_MAGIC = 0x4C534C33;       // "LSL3"
static const uint32_t SAVED_BASE_MAGIC = 0x4C534253;  // "LSBS"
static const uint32_t REST_MAGIC = 0x4C535233;  // "LSR3"
static const uint32_t REST_ALONE = 0x4C535232;  // "LSR2": not the saved baseline's, so only comparable with itself
static const uint32_t ITEMS_MAGIC = 0x4C534931;       // "LSI1"
static const uint32_t FLOWS_MAGIC = 0x4C534631;    // "LSF1"
static const uint32_t BASE_MAGIC = 0x4C534231;     // "LSB1"
// Outputs go off and come back with Storage mode or master power this long before or after the news of it.
static const uint32_t SYSTEM_MS = 15000;
static const uint32_t LEFT_MAGIC = 0x4C535231;     // "LSR1"

// Readings used either side of a change: from SETTLE_MS after it, while the averaged current
// settles, up to AFTER_MS, and the BEFORE_MS before it. Each window also stops short of any other
// change, and needs WINDOW_MS of readings to count.
static const uint32_t BEFORE_MS = 10000;
static const uint32_t GAP_MS = 500;
static const uint32_t SETTLE_MS = 3000;
static const uint32_t AFTER_MS = 10000;
static const uint32_t WINDOW_MS = 2000;
// A fridge's switch-on is also read later, as its compressor often starts 10 to 40 s after power
// reaches it: the last LATE_WINDOW_MS of readings before the next change, or before LATE_MS.
static const uint32_t LATE_MS = 50000;
static const uint32_t LATE_WINDOW_MS = 5000;
// An output turned off this soon after it turned on, with nothing else changing, is one pulse.
static const uint32_t PULSE_MS = AFTER_MS + 500;
static const uint32_t TICK_MS = 10000;
static const uint32_t PUBLISH_MS = 60000;
static const uint32_t SAVE_MS = 600000;  // 10 min, so a crash or power cut loses little energy
// Energy keeps adding up through gaps in the readings this long, from the last ones it had (the
// unit may only connect every few minutes).
static const uint32_t STALE_MS = 30 * 60 * 1000;
static const float DEFAULT_VOLTS = 13.2f;
static const uint32_t AVERAGE_MS = 30000;            // the load shared out is the average of this long
static const uint32_t AGED_MS = 10 * 60 * 1000;      // from here an output draws its settled figure
static const uint32_t CHARGING_MS = 2 * 60 * 60 * 1000;  // the longest an own battery is taken to be filling
static const uint32_t RING_MS = 60000;               // the readings kept
// What an output did through a gap in the readings longer than this isn't known.
static const uint32_t MISSED_MS = 2 * 60 * 1000;
static const uint32_t PUMPING_MS = 30 * 60 * 1000;   // the longest a tap is taken to be open
static const uint32_t DOUBT_MS = 5 * 60 * 1000;      // and when it could be a fridge instead
// Readings that spread more than this, or than a tenth of the step they show, are too jumpy to learn
// from. The display sends the load in steps of 0.1 A.
static const float JUMPY_A = 0.2f;
static const float JUMPY_PART = 0.1f;

// Is x far from y? Then something else most likely started or stopped at the same moment.
static bool far(float x, float y) { return std::fabs(x - y) > std::max(0.5f, y * 0.5f); }
static uint16_t to_h(float amps) { return (uint16_t) lroundf(std::max(0.0f, std::min(amps, 600.0f)) * 100); }
static float amps_of(uint16_t h) { return h * 0.01f; }

static bool within(uint32_t t, uint32_t from, uint32_t to) {
  return (int32_t) (t - from) >= 0 && (int32_t) (to - t) >= 0;
}

void LoadSplit::setup() {
  this->loads_ = RAMAllocator<Loads>().allocate(1);
  this->odd_ = RAMAllocator<Odd>().allocate(MAX_OUTPUTS);
  if (this->loads_ == nullptr || this->odd_ == nullptr) {
    ESP_LOGE(TAG, "Not enough memory");
    this->mark_failed();
    return;
  }
  *this->loads_ = Loads{};
  std::fill_n(this->odd_, MAX_OUTPUTS, Odd{});
  this->loads_pref_ = global_preferences->make_preference<Loads>(fnv1_hash("redarc_load_learned3"), true);
  if (!this->loads_pref_.load(this->loads_) || this->loads_->magic != LOADS_MAGIC) {
    *this->loads_ = Loads{};
    this->loads_->magic = LOADS_MAGIC;
    // What earlier firmware learned comes over as one reading, so the next clear one replaces it. Its
    // own copy stays, for going back to that firmware.
    auto old = global_preferences->make_preference<LearnedV2>(fnv1_hash("redarc_load_learned2"), true);
    auto v2 = std::make_unique<LearnedV2>();
    auto older = global_preferences->make_preference<LearnedV1>(fnv1_hash("redarc_load_learned"), true);
    LearnedV1 v1{};
    auto take = [this](uint8_t idx, float amps, uint16_t count) {
      if (count == 0 || !std::isfinite(amps))
        return;
      Load &l = this->loads_->of[idx];
      l.start = to_h(amps);
      l.start_n = l.count = 1;
    };
    if (old.load(v2.get()) && v2->magic == LEARNED_MAGIC) {
      for (uint8_t i = 0; i < MAX_OUTPUTS; i++)
        take(i, v2->amps[i], v2->count[i]);
      ESP_LOGI(TAG, "Learned loads carried over, as one reading each");
    } else if (older.load(&v1) && v1.magic == LEARNED_MAGIC_V1) {
      for (uint8_t i = 0; i < V1_MAX; i++)
        take((i / V1_OUTPUTS) * SLOT_OUTPUTS + i % V1_OUTPUTS, v1.amps[i], v1.count[i]);
      ESP_LOGI(TAG, "Learned loads carried over to the module slots");
    }
    this->save_loads_();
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
  this->base_pref_ = global_preferences->make_preference<Base>(fnv1_hash("redarc_load_base"), true);
  Base b{};
  if (this->base_pref_.load(&b) && b.magic == BASE_MAGIC && std::isfinite(b.amps) && b.amps >= 0)
    this->base_ = b.amps;
  this->saved_base_pref_ = global_preferences->make_preference<Base>(fnv1_hash("redarc_load_saved_base"), true);
  if (this->saved_base_pref_.load(&b) && b.magic == SAVED_BASE_MAGIC && std::isfinite(b.amps) && b.amps >= 0)
    this->saved_base_ = b.amps;
  this->rest_pref_ = global_preferences->make_preference<Rest>(fnv1_hash("redarc_load_rest"), true);
  if (!this->rest_pref_.load(&this->rest_) || (this->rest_.magic != REST_MAGIC && this->rest_.magic != REST_ALONE) ||
      !std::isfinite(this->rest_.amps))
    this->rest_ = Rest{};
  this->items_pref_ = global_preferences->make_preference<Items>(fnv1_hash("redarc_load_items"), true);
  this->load_items_();
  // Kept apart from the load energy, so adding them didn't reset those totals.
  this->flows_pref_ = global_preferences->make_preference<Flows>(fnv1_hash("redarc_energy_flows"), true);
  if (!this->flows_pref_.load(&this->flows_) || this->flows_.magic != FLOWS_MAGIC) {
    this->flows_ = Flows{};
    this->flows_.magic = FLOWS_MAGIC;
  }

  if (this->hub_ != nullptr) {
    this->outputs_.reserve(this->hub_->output_energy().size());
    for (const auto &e : this->hub_->output_energy()) {
      const uint8_t idx = e.module * SLOT_OUTPUTS + e.output;
      if (idx >= MAX_OUTPUTS)
        continue;
      const uint8_t i = this->outputs_.size();
      // An output not in use is hidden by the hub, and so is its energy.
      if (e.energy != nullptr && e.sw->is_internal())
        e.energy->set_internal(true);
      this->outputs_.push_back({e.sw, e.energy, idx, false, false, false, false, false, false, 0});
      e.sw->add_on_state_callback([this, i](bool on) { this->changed_(i, on); });
    }
  }
#ifdef USE_TEXT_SENSOR
  // A module with no output in use is left out of Home Assistant, as its switches are.
  for (uint8_t m = 0; m < MAX_OUTPUTS / SLOT_OUTPUTS; m++)
    if (this->module_sensors_[m] != nullptr &&
        std::none_of(this->outputs_.begin(), this->outputs_.end(),
                     [m](const Output &o) { return o.idx / SLOT_OUTPUTS == m && !o.sw->is_internal(); }))
      this->module_sensors_[m]->set_internal(true);
#endif
  this->pending_.reserve(HIST);
  this->load_left_();
  // Step by step was under way when the unit stopped: put back what it turned off.
  if (this->hub_ != nullptr && LoadSteps::unfinished()) {
    this->steps_ = new LoadSteps(this);  // NOLINT
    this->steps_->resume();
  }
  const uint32_t now = millis();
  this->last_tick_ = this->last_publish_ = this->last_save_ = now;
  this->publish_energy_();
  this->show_figures_();
}

bool LoadSplit::steps_measuring() const { return this->steps_ != nullptr && this->steps_->measuring(); }

void LoadSplit::load_left_() {
  this->left_pref_ = global_preferences->make_preference<Left>(fnv1_hash("redarc_load_left"), true);
  if (!this->left_pref_.load(&this->left_) || this->left_.magic != LEFT_MAGIC)
    this->left_ = Left{LEFT_MAGIC, 0, 0, 0, 0};
  if (this->hub_ == nullptr)
    return;
  const uint8_t modules = this->hub_->layout_modules();
  const bool same = modules >= this->left_.modules &&
                    this->hub_->layout_id(this->left_.modules) == this->left_.layout;
  if (same && modules == this->left_.modules)
    return;
  if (!same) {
    // A place may be another output now: the owner says again what powers the unit and the Wi-Fi.
    if (this->left_.modules != 0) {
      for (uint8_t f : {FEEDS_POWER, FEEDS_WIFI})
        this->loads_->of[0].feeds &= ~(f << FEEDS_KNOWN);
      this->loads_->of[0].feeds &= ~(PUMPS_ONE | PUMPS_EACH);
      for (uint8_t i = 0; i < MAX_OUTPUTS; i++)
        this->set_with_(i, 0);
      this->save_loads_();
    }
    this->left_.off = this->left_.on = 0;
  }
  this->left_.layout = this->hub_->layout_id(modules);
  this->left_.modules = modules;
  this->left_pref_.save(&this->left_);
}

bool LoadSplit::system_off_() const {
  const char *block = this->hub_->master_block(), *master = this->hub_->master_state();
  return (block != nullptr && strcmp(block, "storage_mode") == 0) ||
         (master != nullptr && (strcmp(master, "off") == 0 || strcmp(master, "partly") == 0));
}

bool LoadSplit::system_lately_() const {
  return this->system_off_() || (this->system_seen_ && millis() - this->system_ms_ < SYSTEM_MS);
}

// Someone may have put it right since.
void LoadSplit::check_left_(uint32_t now) {
  if ((this->left_.off | this->left_.on) == 0 || this->steps_busy_ || now - this->left_ms_ < 1000)
    return;
  this->left_ms_ = now;
  const Left was = this->left_;
  uint64_t gone = 0;
  for (uint8_t i = 0; i < MAX_OUTPUTS; i++) {
    const uint64_t bit = 1ULL << i;
    if (((was.off | was.on) & bit) == 0)
      continue;
    const int8_t is = this->hub_->output_state(i / SLOT_OUTPUTS, i % SLOT_OUTPUTS);
    if (is == 1)
      this->left_.off &= ~bit;
    if (is == 0)
      gone |= was.on & bit;
  }
  if ((gone & ~this->gone_) != 0)
    this->gone_ms_ = now;
  this->gone_ = gone;
  // Not when the system turned it off, which can be told a little later: it may come back on with the rest.
  if (gone != 0 && !this->system_lately_() && now - this->gone_ms_ >= SYSTEM_MS)
    this->left_.on &= ~gone;
  if (this->left_.off != was.off || this->left_.on != was.on)
    this->left_pref_.save(&this->left_);
}

void LoadSplit::on_raw(uint32_t raw) {
  std::lock_guard<std::recursive_mutex> lock(this->mu_);
  float amps = ((int32_t) raw - 10000) * 0.1f;
  if (amps < 0)
    amps = 0;
  const uint32_t now = millis();
  if (now - this->load_ms_ > MISSED_MS) {
    // An output that is on may have been off and on again meanwhile.
    for (auto &o : this->outputs_) {
      o.on_ms = now;
      o.aged = o.seen_on = o.charging = false;
    }
  }
  if (now - this->load_ms_ > RING_MS)
    this->ring_len_ = 0;
  const bool room = this->ring_len_ == 0 || now - this->ring_ms_ >= 500;
  this->load_ = amps;
  this->load_ms_ = now;
  if (!room)
    return;
  this->ring_ms_ = now;
  this->ring_[this->ring_head_] = {(uint16_t) (now >> 3), (uint16_t) std::min<long>(lroundf(amps * 10), 65535)};
  this->ring_head_ = (this->ring_head_ + 1) % RING;
  if (this->ring_len_ < RING)
    this->ring_len_++;
}

LoadSplit::Output *LoadSplit::output_(uint8_t idx) {
  for (auto &o : this->outputs_)
    if (o.idx == idx)
      return &o;
  return nullptr;
}

void LoadSplit::changed_(uint8_t out, bool on) {
  std::lock_guard<std::recursive_mutex> lock(this->mu_);
  Output &o = this->outputs_[out];
  const uint32_t now = millis();
  if (!o.known) {  // its first state, at start-up: not a change
    o.known = true;
    o.on = on;
    o.on_ms = now;
    return;
  }
  if (on == o.on)
    return;
  const bool aged = o.on && (o.aged || now - o.on_ms >= AGED_MS);
  o.on = on;
  o.on_ms = now;
  o.aged = false;
  o.seen_on = on;
  o.charging = on && this->loads_->of[o.idx].choice == CHOICE_BATTERY;
  this->look_up_(o);  // the names may have come in since the last tick
  if (!this->steps_busy_ && this->drop_linked_(o, on, now))
    return;
  Change c{out, on, false, aged, now, {}};
  this->hist_[this->hist_head_] = {out, on, now};
  this->hist_head_ = (this->hist_head_ + 1) % HIST;
  if (this->hist_len_ < HIST)
    this->hist_len_++;
  if (this->steps_ != nullptr)
    this->steps_->changed(o.idx, on);
  if (this->steps_busy_)
    return;  // Step by step measures for itself
  // The readings before it are read now: by the time the late readings are in, the oldest of them
  // may have dropped out of the ring.
  c.has_before = this->before_(c, c.before);
  if (this->pending_.size() < HIST)
    this->pending_.push_back(c);
}

// Does this output's draw count as another's? One that turned on by itself with an output that is on.
bool LoadSplit::carried_(const Output &o) const {
  return std::any_of(this->outputs_.begin(), this->outputs_.end(),
                     [&](const Output &x) { return x.on && (this->with_(x.idx) >> o.idx & 1) != 0; });
}

uint64_t LoadSplit::with_(uint8_t idx) const {
  const Load &l = this->loads_->of[idx];
  uint64_t m = 0;
  if (l.choice == CHOICE_BATTERY)
    return m;
  for (uint8_t i = 0; i < LINKS; i++) {
    const uint8_t to = l.drops[1 + i / 2] >> (i % 2 * 8) & 0xFF;
    if (to < MAX_OUTPUTS)
      m |= 1ULL << to;
  }
  return m;
}

void LoadSplit::set_with_(uint8_t idx, uint64_t with) {
  Load &l = this->loads_->of[idx];
  if (l.choice == CHOICE_BATTERY)
    return;
  l.drops[1] = l.drops[2] = NO_AMPS;
  for (uint8_t i = 0; i < LINKS && with != 0; i++, with &= with - 1) {
    const uint8_t shift = i % 2 * 8;
    l.drops[1 + i / 2] = (l.drops[1 + i / 2] & ~(0xFF << shift)) | __builtin_ctzll(with) << shift;
  }
}

// Two linked outputs change as one, in either order: only the change of the one that leads is kept. True
// if this change is the other's.
bool LoadSplit::drop_linked_(const Output &o, bool on, uint32_t now) {
  if (this->hist_len_ == 0)
    return false;
  const uint8_t newest = (this->hist_head_ + HIST - 1) % HIST;
  const Past &h = this->hist_[newest];
  if (h.on != on || now - h.ms > FOLLOW_MS)
    return false;
  const uint8_t other = this->outputs_[h.out].idx;
  if ((this->with_(other) >> o.idx & 1) != 0)
    return true;
  if ((this->with_(o.idx) >> other & 1) == 0)
    return false;
  if (!this->pending_.empty() && this->pending_.back().out == h.out && this->pending_.back().ms == h.ms)
    this->pending_.pop_back();
  this->hist_head_ = newest;
  this->hist_len_--;
  return false;
}

// The owner's choice decides whether it is a fridge. Without one, its RedVision name does.
void LoadSplit::look_up_(Output &o) {
  const uint8_t choice = this->loads_->of[o.idx].choice;
  o.cycles = choice != CHOICE_NONE ? choice == CHOICE_FRIDGE
                                   : this->hub_ != nullptr && this->hub_->slot_cycles(o.idx / SLOT_OUTPUTS, o.idx % SLOT_OUTPUTS);
}

// When a reading in the ring came. All of them are under 8 minutes old, so its short time is enough.
uint32_t LoadSplit::sample_ms_(const Sample &s, uint32_t now) const {
  return now - ((uint32_t) (uint16_t) ((uint16_t) (now >> 3) - s.at) << 3);
}

// The readings in [from, to]: their mean and how far they spread, if there are at least min_n.
bool LoadSplit::window_(uint32_t from, uint32_t to, uint8_t min_n, Window &w) const {
  if ((int32_t) (to - from) < (int32_t) WINDOW_MS / 2)
    return false;
  const uint32_t now = millis();
  float sum = 0, sq = 0;
  uint8_t n = 0;
  uint32_t first = 0, last = 0;
  for (uint8_t k = 0; k < this->ring_len_; k++) {
    const Sample &s = this->ring_[(this->ring_head_ + RING - this->ring_len_ + k) % RING];
    const uint32_t ms = this->sample_ms_(s, now);
    if (!within(ms, from, to))
      continue;
    if (n == 0)
      first = ms;
    last = ms;
    const float a = s.tenths * 0.1f;
    sum += a;
    sq += a * a;
    n++;
  }
  // The readings must cover at least half the window, so a display that has only just connected
  // doesn't stand in for it with a couple of readings.
  if (n == 0 || n < min_n || last - first < (to - from) / 2)
    return false;
  w.mean = sum / n;
  w.sd = std::sqrt(std::max(0.0f, sq / n - w.mean * w.mean));
  w.n = n;
  return true;
}

// The median of the readings in [from, to], if there are at least min_n of them covering at least
// half of it: one odd reading doesn't move it.
bool LoadSplit::median_(uint32_t from, uint32_t to, uint8_t min_n, float &median) const {
  if ((int32_t) (to - from) < (int32_t) WINDOW_MS / 2)
    return false;
  const uint32_t now = millis();
  uint16_t v[RING];
  uint8_t n = 0;
  uint32_t first = 0, last = 0;
  for (uint8_t k = 0; k < this->ring_len_; k++) {
    const Sample &s = this->ring_[(this->ring_head_ + RING - this->ring_len_ + k) % RING];
    const uint32_t ms = this->sample_ms_(s, now);
    if (within(ms, from, to)) {
      if (n == 0)
        first = ms;
      last = ms;
      v[n++] = s.tenths;
    }
  }
  if (n < min_n || n == 0 || last - first < (to - from) / 2)
    return false;
  std::nth_element(v, v + n / 2, v + n);
  median = v[n / 2] * 0.1f;
  return true;
}

// The changes of any output just before and just after c. A change at the same moment counts as
// both, so neither window has room.
bool LoadSplit::neighbours_(const Change &c, uint32_t &prev, bool &has_prev, uint32_t &next, bool &has_next) const {
  has_prev = has_next = false;
  for (uint8_t k = 0; k < this->hist_len_; k++) {
    const Past &h = this->hist_[k];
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

// Are these readings steady enough to show a step this big?
static bool steady(float sd, float step) { return sd <= std::max(JUMPY_A, std::fabs(step) * JUMPY_PART); }

bool LoadSplit::before_(const Change &c, Window &w) const {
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
  return (int32_t) (to - from) >= (int32_t) WINDOW_MS && this->window_(from, to, 2, w);
}

// The readings after a change. A load that moves one way from what it was and then holds still is
// read where it holds: some take a few seconds to start.
bool LoadSplit::after_(const Change &c, Window &w) const {
  uint32_t prev = 0, next = 0;
  bool hp, hn;
  this->neighbours_(c, prev, hp, next, hn);
  const uint32_t from = c.ms + SETTLE_MS;
  uint32_t to = c.ms + AFTER_MS;
  if (hn && (int32_t) (to - (next - GAP_MS)) > 0)
    to = next - GAP_MS;
  if ((int32_t) (to - from) < (int32_t) WINDOW_MS || !this->window_(from, to, 2, w))
    return false;
  if (!c.has_before || steady(w.sd, w.mean - c.before.mean) || to - from < 6000)
    return true;
  Window end;
  const uint32_t mid = to - (to - from) / 2;
  if (!this->window_(mid, to, 2, end) || !steady(end.sd, 0))
    return true;
  const float lo = std::min(c.before.mean, end.mean) - JUMPY_A, hi = std::max(c.before.mean, end.mean) + JUMPY_A;
  const uint32_t now = millis();
  for (uint8_t k = 0; k < this->ring_len_; k++) {
    const Sample &s = this->ring_[(this->ring_head_ + RING - this->ring_len_ + k) % RING];
    const float a = s.tenths * 0.1f;
    if (within(this->sample_ms_(s, now), from, mid) && (a < lo || a > hi))
      return true;  // it went somewhere else on the way: too jumpy, as w says
  }
  w = end;
  return true;
}

// The late readings after a switch-on: the last LATE_WINDOW_MS before the next change of any
// output, or before LATE_MS.
bool LoadSplit::late_(const Change &c, Window &w) const {
  uint32_t prev = 0, next = 0;
  bool hp, hn;
  this->neighbours_(c, prev, hp, next, hn);
  const uint32_t start = c.ms + SETTLE_MS;
  uint32_t to = c.ms + LATE_MS;
  if (hn && (int32_t) (to - (next - GAP_MS)) > 0)
    to = next - GAP_MS;
  if ((int32_t) (to - start) < (int32_t) WINDOW_MS)
    return false;
  const uint32_t from = (int32_t) (to - start) > (int32_t) LATE_WINDOW_MS ? to - LATE_WINDOW_MS : start;
  return this->window_(from, to, 2, w);
}

// A result for an output, as its starting figure or its settled one.
void LoadSplit::learn_(uint8_t out, float step, bool settled, const char *how, float from, float to) {
  const Output &o = this->outputs_[out];
  const unsigned module = o.idx / SLOT_OUTPUTS + 1, output = o.idx % SLOT_OUTPUTS + 1;
  if (step < -0.3f) {
    ESP_LOGD(TAG, "Module %u Output %u %s: the load went the wrong way (%.1f A), not learned", module, output, how,
             step);
    return;
  }
  step = std::max(0.0f, std::min(step, 60.0f));
  Load &l = this->loads_->of[o.idx];
  Odd &odd = this->odd_[o.idx];
  const Load was = l;
  if (this->cycles_(out)) {
    this->learn_fridge_(l, odd, step);
  } else if (this->check_measured_(l, odd, step, settled)) {
    return;
  } else if (settled) {
    this->learn_settled_(l, odd, step);
  } else {
    this->learn_start_(l, odd, step);
  }
  if (memcmp(&was, &l, sizeof(l)) == 0) {
    ESP_LOGD(TAG, "Module %u Output %u %s: %.1f A to %.1f A, set aside", module, output, how, from, to);
    return;
  }
  if (l.count < 250)
    l.count++;
  this->save_loads_();
  ESP_LOGI(TAG, "Module %u Output %u %s: load %.1f A to %.1f A, now %.2f A at first, %.2f A settled", module, output,
           how, from, to, l.start == NO_AMPS ? NAN : amps_of(l.start), l.settled == NO_AMPS ? NAN : amps_of(l.settled));
}

// A fridge is learned at the most it draws with its compressor running, as its draw climbs for
// minutes after the compressor starts: it keeps the highest result. A result far below that is the
// compressor resting when it was switched, and set aside. One far above is most likely something else
// starting at the same moment: it only counts once a second agrees. Forgetting it starts it over.
void LoadSplit::learn_fridge_(Load &l, Odd &odd, float step) {
  if (l.start != NO_AMPS) {
    const float a = amps_of(l.start);
    if (step <= a)
      return;
    if (far(step, a)) {
      if (odd.start == NO_AMPS || far(step, amps_of(odd.start))) {
        odd.start = to_h(step);
        return;
      }
      step = (amps_of(odd.start) + step) / 2;
    }
  }
  odd.start = NO_AMPS;
  l.start = to_h(step);
  l.start_n = std::min(2, l.start_n + 1);
}

void LoadSplit::learn_start_(Load &l, Odd &odd, float step) {
  if (l.start != NO_AMPS && !far(step, amps_of(l.start))) {
    // The first two count the same, then newer ones a little more.
    const float part = l.start_n < 2 ? 0.5f : 0.25f;
    l.start = to_h(amps_of(l.start) + (step - amps_of(l.start)) * part);
    l.start_n = 2;
  } else if (l.start_n < 2) {
    l.start = to_h(step);
    l.start_n = 1;
  } else if (odd.start != NO_AMPS && !far(step, amps_of(odd.start))) {
    l.start = to_h((amps_of(odd.start) + step) / 2);
  } else {
    odd.start = to_h(step);
    return;
  }
  odd.start = NO_AMPS;
}

void LoadSplit::learn_settled_(Load &l, Odd &odd, float step) {
  if (l.start == NO_AMPS)
    return;  // nothing to check it against
  const float start = amps_of(l.start);
  const bool battery = l.choice == CHOICE_BATTERY;
  const bool agrees = l.settled != NO_AMPS && !far(step, amps_of(l.settled));
  // Far below the starting figure, the load may not have been drawing. Far above one that two
  // readings agree on, something else most likely stopped with it.
  const bool doubt = far(step, start) && (step < start || l.start_n >= 2);
  if (!agrees && (doubt || (l.settled_n >= 2 && !battery))) {
    if (odd.settled == NO_AMPS || far(step, amps_of(odd.settled))) {
      odd.settled = to_h(step);
      return;
    }
    step = (amps_of(odd.settled) + step) / 2;
    l.settled = to_h(step);
    l.settled_n = 2;
    if (battery) {
      l.drops[0] = l.drops[1] = l.settled;
      l.drops[2] = NO_AMPS;
    }
  } else if (battery) {
    for (uint8_t i = DROPS - 1; i > 0; i--)
      l.drops[i] = l.drops[i - 1];
    l.drops[0] = to_h(step);
    uint16_t v[DROPS];
    uint8_t n = 0;
    for (uint16_t d : l.drops)
      if (d != NO_AMPS)
        v[n++] = d;
    std::sort(v, v + n);
    l.settled = v[(n - 1) / 2];  // of two, the lower: one can read high if the battery was filling
    l.settled_n = std::min<uint8_t>(n, 2);
  } else if (agrees) {
    const float part = l.settled_n < 2 ? 0.5f : 0.25f;
    l.settled = to_h(amps_of(l.settled) + (step - amps_of(l.settled)) * part);
    l.settled_n = 2;
  } else {
    l.settled = to_h(step);
    l.settled_n = 1;
  }
  odd.settled = NO_AMPS;
}

// True if the owner measured this figure: then it stays. Results that disagree with it, and agree with
// each other, are counted, and after three the owner is asked which to keep.
bool LoadSplit::check_measured_(Load &l, Odd &odd, float step, bool settled) {
  // A water pump may have had a tap open, and it has no settled figure.
  if (l.choice == CHOICE_PUMP && (settled || (l.measured & MEASURED_START) != 0))
    return true;
  if ((l.measured & (settled ? MEASURED_SETTLED : MEASURED_START)) == 0)
    return false;
  if (!far(step, amps_of(settled ? l.settled : l.start))) {
    if (odd.differs_settled == settled)
      odd.differs_n = 0;
  } else if (odd.differs_n > 0 && odd.differs_settled == settled && !far(step, amps_of(odd.differs))) {
    odd.differs = to_h(amps_of(odd.differs) + (step - amps_of(odd.differs)) / (odd.differs_n + 1));
    if (odd.differs_n < 250)
      odd.differs_n++;
  } else if (odd.differs_n < 3) {
    odd.differs = to_h(step);
    odd.differs_n = 1;
    odd.differs_settled = settled;
  }
  return true;
}

// One change on its own: the readings after it against those before.
void LoadSplit::edge_(const Change &c) {
  const Output &o = this->outputs_[c.out];
  const unsigned module = o.idx / SLOT_OUTPUTS + 1, output = o.idx % SLOT_OUTPUTS + 1;
  const bool fridge = this->cycles_(c.out);
  if (!c.on && !c.aged && !fridge) {
    ESP_LOGD(TAG, "Module %u Output %u turned off: on for under 10 minutes, not learned", module, output);
    return;
  }
  Window after, late;
  const bool ha = this->after_(c, after);
  // A fridge's compressor starts by itself after power reaches it: a higher late reading is it.
  const bool hl = c.on && fridge && this->late_(c, late);
  if (hl && (!ha || late.mean > after.mean))
    after = late;
  if (!c.has_before || !(ha || hl)) {
    ESP_LOGD(TAG, "Module %u Output %u turned %s: no readings either side, not learned", module, output,
             c.on ? "on" : "off");
    return;
  }
  const float step = c.on ? after.mean - c.before.mean : c.before.mean - after.mean;
  if (!steady(c.before.sd, step) || !steady(after.sd, step)) {
    ESP_LOGD(TAG, "Module %u Output %u turned %s: the load jumps about too much, not learned", module, output,
             c.on ? "on" : "off");
    return;
  }
  this->learn_(c.out, step, !c.on && !fridge, c.on ? "turned on" : "turned off", c.before.mean, after.mean);
}

// An output on, then off, with nothing else changing between: the load while it was on, against the
// load before it went on and after it went off (either, if only one is steady).
bool LoadSplit::pulse_(const Change &on, const Change &off) {
  Window during, after;
  const bool hb = on.has_before && steady(on.before.sd, 0);
  const bool ha = this->after_(off, after) && steady(after.sd, 0);
  if (!(hb || ha) || !this->window_(on.ms + SETTLE_MS, off.ms - GAP_MS, 2, during))
    return false;
  const float base = hb && ha ? (on.before.mean + after.mean) / 2 : (hb ? on.before.mean : after.mean);
  if (!steady(during.sd, during.mean - base))
    return false;
  this->learn_(on.out, during.mean - base, false, "on and off", base, during.mean);
  return true;
}

void LoadSplit::loop() {
  std::lock_guard<std::recursive_mutex> lock(this->mu_);
  const uint32_t now = millis();
  if (this->ring_len_ > 0 && now - this->load_ms_ > RING_MS)
    this->ring_len_ = 0;
  if ((this->steps_ != nullptr || this->left_.on != 0) && now - this->system_ms_ >= 250) {
    if (this->system_off_()) {
      this->system_ms_ = now;
      this->system_seen_ = true;
    } else if (this->system_seen_ && now - this->system_ms_ >= SYSTEM_MS) {
      this->system_seen_ = false;
    }
  }
  if (this->steps_ != nullptr) {
    this->steps_->loop(now);
    this->steps_busy_ = this->steps_->busy();
    if (this->steps_->closed()) {
      delete this->steps_;  // NOLINT
      this->steps_ = nullptr;
    }
  }
  this->check_left_(now);
  this->watch_pumps_(now);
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
    // A fridge's switch-on on its own waits for its late readings too.
    const uint32_t wait = off == nullptr && c.on && this->cycles_(c.out) ? LATE_MS : AFTER_MS;
    if (now - last < wait + 500)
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
  // Often enough for a light to show up quickly, then with each tick.
  const uint32_t every = this->steps_busy_ || (this->hist_len_ > 0 && now - this->last_change_() < AVERAGE_MS + 2 * SETTLE_MS)
                             ? 1000
                             : TICK_MS;
  if (now - this->shown_ms_ >= every) {
    this->shown_ms_ = now;
    this->show_split_();
  }
}

// The baseline is the median of the readings since the last change settled, up to the last
// AVERAGE_MS, less what the outputs that are on draw. It is kept while an output that is on is a
// fridge or has its own battery (what they draw changes by itself), has no settled figure, or went on
// under 10 minutes ago, while a change is still to be learned from, and for the first minutes after
// start-up until every output in use has reported its state.
void LoadSplit::update_base_(uint32_t now) {
  static const uint32_t REPORT_MS = 5 * 60 * 1000;
  this->hold_ = 0xFF;
  this->hold_why_ = 0;
  if (!std::isnan(this->saved_base_) || this->steps_busy_)
    return;
  bool waiting = !this->pending_.empty();
  float on_amps = 0;
  for (const auto &o : this->outputs_) {
    if (!o.known && !o.sw->is_internal() && now < REPORT_MS)
      waiting = true;
    if (!o.on || this->carried_(o))
      continue;
    const Load &l = this->loads_->of[o.idx];
    // Of several, the one that holds it longest is named.
    const char why = o.cycles || l.choice == CHOICE_PUMP ? 'f' : l.choice == CHOICE_BATTERY ? 'b' : l.settled == NO_AMPS ? 's' : !o.aged ? 'n' : 0;
    static const char *const ORDER = "nsbf";
    if (why != 0 && (this->hold_why_ == 0 || strchr(ORDER, why) > strchr(ORDER, this->hold_why_))) {
      this->hold_ = o.idx;
      this->hold_why_ = why;
    }
    if (why == 0)
      on_amps += amps_of(l.settled);
  }
  if (waiting || this->hold_why_ != 0)
    return;
  uint32_t from = now - AVERAGE_MS;
  if (this->changed_lately_() && (int32_t) (this->last_change_() + SETTLE_MS - from) > 0)
    from = this->last_change_() + SETTLE_MS;
  float m;
  Window w;
  if ((int32_t) (now - from) < (int32_t) WINDOW_MS || !this->median_(from, now, 2, m) || !this->window_(from, now, 2, w))
    return;
  // Any baseline is better than none, but one is only replaced by a steady load.
  if (!std::isnan(this->base_) && !steady(w.sd, w.mean))
    return;
  m = std::max(0.0f, m - on_amps);
  if (std::isnan(this->base_) || std::fabs(m - this->base_) >= 0.05f) {
    ESP_LOGD(TAG, "Baseline load %.1f A", m);
  }
  this->base_ = m;
}

// The load to share out: the average of the last AVERAGE_MS, from SETTLE_MS after the last change.
float LoadSplit::averaged_() const {
  const uint32_t to = this->load_ms_;
  if (this->ring_len_ == 0 || millis() - to > RING_MS)
    return this->load_;
  uint32_t from = to - AVERAGE_MS;
  if (this->changed_lately_() && (int32_t) (this->last_change_() + SETTLE_MS - from) > 0)
    from = this->last_change_() + SETTLE_MS;
  const uint32_t first = this->sample_ms_(this->ring_[(this->ring_head_ + RING - this->ring_len_) % RING], millis());
  if ((int32_t) (first - from) > 0)
    from = first;
  Window w;
  return (int32_t) (to - from) >= (int32_t) WINDOW_MS && this->window_(from, to, 4, w) ? w.mean : this->load_;
}

// Is the load steady enough to learn from right now?
bool LoadSplit::steady_now_() const {
  Window w;
  const uint32_t now = millis();
  return this->window_(now - BEFORE_MS, now, 4, w) && steady(w.sd, 0);
}

// What an output that is on draws, or NAN if that isn't known.
float LoadSplit::figure_(const Output &o) const {
  const Load &l = this->loads_->of[o.idx];
  if (this->carried_(o))
    return NAN;
  uint16_t h = l.start;
  if (!o.cycles && l.settled != NO_AMPS && (l.start == NO_AMPS || l.choice == CHOICE_BATTERY || !o.seen_on))
    h = l.settled;
  if (h == NO_AMPS)
    return NAN;
  // Its figure has what comes on with it in it. With several that bring on the same output, that is
  // drawn once, so each has a part of it.
  float a = amps_of(h);
  for (uint64_t m = this->with_(o.idx); m != 0; m &= m - 1) {
    const uint8_t to = __builtin_ctzll(m);
    const uint16_t own = this->loads_->of[to].start;
    int n = 0;
    for (const auto &x : this->outputs_)
      n += x.on && (this->with_(x.idx) >> to & 1) != 0;
    if (n > 1 && own != NO_AMPS)
      a -= amps_of(own) * (n - 1) / n;
  }
  return std::max(0.0f, a);
}

// What a load whose own battery is filling may draw on top of that.
float LoadSplit::extra_(const Output &o) const {
  const Load &l = this->loads_->of[o.idx];
  if (!o.on || !o.charging || o.cycles || l.start == NO_AMPS || l.settled == NO_AMPS || l.start <= l.settled)
    return 0;
  return amps_of(l.start - l.settled);
}

// What a water pump draws with a tap open, on top of its standby figure.
float LoadSplit::pumping_(const Output &o) const {
  const Load &l = this->loads_->of[o.idx];
  if (!o.on || o.cycles || l.choice != CHOICE_PUMP || l.start == NO_AMPS || l.drops[0] == NO_AMPS || l.drops[0] <= l.start)
    return 0;
  return amps_of(l.drops[0] - l.start);
}

// Has a tap been opened or closed? Only the load can tell: it jumps by about what the pump adds, with
// no output changing.
void LoadSplit::watch_pumps_(uint32_t now) {
  if (this->pump_recent_ && now - this->pump_ms_ >= AVERAGE_MS)
    this->pump_recent_ = false;
  float adds = 0;
  for (const auto &o : this->outputs_)
    adds = std::max(adds, this->pumping_(o));
  if (adds <= 0 || now - this->load_ms_ > TICK_MS || this->steps_busy_) {
    this->pump_runs_ = this->pump_recent_ = false;
    return;
  }
  // Before and after, with a second between them. They reach far enough for a reading every 2 s.
  Window was, is;
  if (!this->window_(now - 4000, now, 2, is))
    return;
  const bool changed = this->changed_lately_() && now - this->last_change_() < 10500;
  const bool have = !changed && this->window_(now - 9000, now - 5000, 2, was);
  if (this->pump_runs_) {
    // Something else may have come on or gone off since, so a drop is seen from just before it too.
    const bool fell = have && was.mean - is.mean >= adds * 0.5f;
    if (fell || is.mean <= this->pump_before_ + adds * 0.3f || now - this->pump_ms_ >= (this->pump_doubt_ ? DOUBT_MS : PUMPING_MS)) {
      this->pump_runs_ = false;
      this->pump_recent_ = true;
      this->pump_ms_ = now;
    }
    return;
  }
  // Halfway through the jump, the readings are spread out.
  if (!have || is.sd > std::max(0.3f, adds * 0.25f))
    return;
  const float rise = is.mean - was.mean;
  if (rise < std::max(0.3f, adds * 0.6f) || rise > adds * 1.4f + 0.3f)
    return;
  // A fridge that rests can start too: what it may still draw says which of the two fits better.
  float room = 0, fixed = 0;
  for (const auto &o : this->outputs_) {
    const float a = o.on ? this->figure_(o) : NAN;
    if (!std::isnan(a))
      (o.cycles ? room : fixed) += a;
  }
  const float base = this->baseline_();
  room -= std::max(0.0f, was.mean - (std::isnan(base) ? 0.0f : base) - fixed);
  if (room > 0 && std::fabs(rise - room) < std::fabs(rise - adds))
    return;
  this->pump_doubt_ = room >= rise * 0.6f;
  this->pump_runs_ = true;
  this->pump_recent_ = false;
  this->pump_ms_ = now;
  this->pump_before_ = was.mean;
}

// The outputs that are on share the load above the baseline. Those that draw the same whenever
// they're on take what they draw first, scaled down together if they add up to more. A fridge takes
// what is left, up to the most it draws running, so it follows its compressor. While a tap is open, it
// keeps what it had before, and the water pump takes what came on top first. An own battery that is
// filling comes next. The rest is mixed.
LoadSplit::Split LoadSplit::split_() const {
  Split s{};
  s.total = this->averaged_();
  float cyc = 0, extra = 0, pump = 0, most = 0;
  for (const auto &o : this->outputs_) {
    const float a = o.on ? this->figure_(o) : NAN;
    if (std::isnan(a))
      continue;
    (o.cycles ? cyc : s.fixed) += a;
    extra += this->extra_(o);
    pump += this->pumping_(o);
    most = std::max(most, this->pumping_(o));
  }
  const float base = this->baseline_();
  const float above = std::max(0.0f, s.total - (std::isnan(base) ? 0.0f : base));
  s.scale = s.fixed > above && s.fixed > 0 ? above / s.fixed : 1.0f;
  const float rest = std::max(0.0f, above - s.fixed * s.scale);
  float fridge = std::min(cyc, rest), pumps = 0;
  if (pump > 0 && (this->pump_runs_ || this->pump_recent_)) {
    const float had = std::max(0.0f, this->pump_before_ - (std::isnan(base) ? 0.0f : base) - s.fixed * s.scale);
    fridge = std::min(fridge, had);
    pumps = std::min(this->one_pump_() ? most : pump, rest - fridge);
    fridge = std::min(cyc, rest - pumps);
  }
  s.cycling = cyc > 0 ? fridge / cyc : 0.0f;
  s.pumping = pump > 0 ? pumps / pump : 0.0f;
  const float left = std::max(0.0f, rest - fridge - pumps);
  s.extra = extra > 0 ? std::min(1.0f, left / extra) : 0.0f;
  s.mixed = std::max(0.0f, s.total - s.fixed * s.scale - fridge - pumps - extra * s.extra);
  return s;
}

float LoadSplit::share_(const Output &o, const Split &s) const {
  const float a = o.on ? this->figure_(o) : NAN;
  return std::isnan(a) ? NAN : a * (o.cycles ? s.cycling : s.scale) + this->extra_(o) * s.extra + this->pumping_(o) * s.pumping;
}

// What has changed for each output with time.
void LoadSplit::ages_(uint32_t now) {
  const float base = this->baseline_();
  const float above = this->averaged_() - (std::isnan(base) ? 0.0f : base);
  float fixed = 0;
  for (const auto &o : this->outputs_) {
    const float a = o.on && !o.cycles ? this->figure_(o) : NAN;
    if (!std::isnan(a))
      fixed += a;
  }
  for (auto &o : this->outputs_) {
    this->look_up_(o);
    if (!o.on)
      continue;
    // Full once nothing is drawn beyond the settled figures. A load can take a while to start, so not
    // in the first minute.
    if (o.charging && (now - o.on_ms >= CHARGING_MS || (now - o.on_ms >= 60000 && above <= fixed + 0.1f)))
      o.charging = false;
    if (!o.aged && now - o.on_ms >= AGED_MS) {
      o.aged = true;
      o.seen_on = false;
    }
  }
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

  if (now - this->load_ms_ < TICK_MS) {
    this->ages_(now);
    this->update_base_(now);
  }
  const Split s = this->split_();
  for (const auto &o : this->outputs_) {
    const float a = this->share_(o, s);
    if (!std::isnan(a))
      this->energy_.wh[o.idx] += a * volts * hours;
  }
  this->energy_.mixed_wh += s.mixed * volts * hours;
  this->energy_.load_wh += s.total * volts * hours;
  this->add_flows_(hours);

  // Load Power stays with the latest reading. Mixed is part of the split, so it is averaged.
  const float load_w = this->load_ * volts, mixed_w = s.mixed * volts;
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
    this->show_figures_();
  }
  if (now - this->last_save_ >= SAVE_MS) {
    this->last_save_ = now;
    this->save_energy_();
  }
}

// The finished split, for the page and the apps: "total=12.34;mixed=2.10;base=2.10;3.6=4.00;...",
// the amps of the whole load it was worked out from, of the mixed load, and of each output that is on
// and learned. They add up to the total. Then, when they apply: "hold=3.8s" (what keeps the baseline
// from being worked out, see hold_why_), "steady=1" (steady enough to learn from now), "test=1" (Step
// by step is switching things).
std::string LoadSplit::split_text_() const {
  std::string s;
  size_t on = 0;
  for (const auto &o : this->outputs_)
    on += o.on;
  s.reserve(80 + on * 11);
  char buf[40];
  if (!std::isnan(this->load_) && millis() - this->load_ms_ <= RING_MS) {
    const Split p = this->split_();
    snprintf(buf, sizeof(buf), "total=%.2f;mixed=%.2f;", p.total, p.mixed);
    s += buf;
    if (!std::isnan(this->baseline_())) {
      snprintf(buf, sizeof(buf), "base=%.2f;", this->baseline_());
      s += buf;
    }
    for (const auto &o : this->outputs_) {
      const float a = this->share_(o, p);
      if (std::isnan(a))
        continue;
      snprintf(buf, sizeof(buf), "%u.%u=%.2f;", o.idx / SLOT_OUTPUTS + 1, o.idx % SLOT_OUTPUTS + 1, a);
      s += buf;
    }
    if (this->hold_why_ != 0) {
      snprintf(buf, sizeof(buf), "hold=%u.%u%c;", this->hold_ / SLOT_OUTPUTS + 1, this->hold_ % SLOT_OUTPUTS + 1,
               this->hold_why_);
      s += buf;
    }
    if (this->steady_now_())
      s += "steady=1;";
  }
  if (this->steps_ != nullptr && this->steps_->measuring())
    s += "test=1;";
  return s;
}

void LoadSplit::show_split_() {
#ifdef USE_TEXT_SENSOR
  if (this->split_sensor_ == nullptr)
    return;
  const std::string s = this->split_text_();
  if (!this->split_sensor_->has_state() || s != this->split_sensor_->state)
    this->split_sensor_->publish_state(s);
#endif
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

// "Router, Cameras", "Roof fan 0.30 A, Heater" and "1=1.80, 6=4.00m, 8=4.60/2.60m": for each output its
// amps when it turns on, then once it has settled if that is known, with m for a measured figure. Sent
// only when they change. Home Assistant takes 255 bytes at most, so names that don't fit are counted.
void LoadSplit::show_figures_() {
  if (this->loads_ == nullptr)
    return;
  const float base = this->baseline_();
  const float shown = this->base_sensor_ != nullptr && this->base_sensor_->has_state() ? this->base_sensor_->state : NAN;
  if (this->base_sensor_ != nullptr && (std::isnan(base) != std::isnan(shown) || std::fabs(shown - base) >= 0.005f))
    this->base_sensor_->publish_state(base);
#ifdef USE_TEXT_SENSOR
  static constexpr size_t MOST = 255, MORE = 10;  // MORE: for ", 24 more"
  auto show = [](text_sensor::TextSensor *to, const std::string &s) {
    if (!to->has_state() || to->state != s)
      to->publish_state(s);
  };
  std::string s;
  char buf[48];
  for (const bool always : {true, false}) {
    auto *to = always ? this->always_sensor_ : this->others_sensor_;
    if (to == nullptr)
      continue;
    s.clear();
    unsigned left_out = 0;
    for (const auto &it : this->items_) {
      if (it.always != always)
        continue;
      if (it.amps == NO_AMPS || always)
        snprintf(buf, sizeof(buf), "%s%s", s.empty() ? "" : ", ", it.name);
      else
        snprintf(buf, sizeof(buf), "%s%s %.2f A", s.empty() ? "" : ", ", it.name, amps_of(it.amps));
      if (left_out != 0 || s.size() + strlen(buf) + MORE > MOST)
        left_out++;
      else
        s += buf;
    }
    if (left_out != 0) {
      snprintf(buf, sizeof(buf), ", %u more", left_out);
      s += buf;
    }
    show(to, s);
  }
  for (uint8_t m = 0; m < MAX_OUTPUTS / SLOT_OUTPUTS; m++) {
    auto *to = this->module_sensors_[m];
    if (to == nullptr || to->is_internal())
      continue;
    s.clear();
    for (const auto &o : this->outputs_) {
      const Load &l = this->loads_->of[o.idx];
      if (o.idx / SLOT_OUTPUTS != m || o.sw->is_internal() || (l.start == NO_AMPS && l.settled == NO_AMPS))
        continue;
      snprintf(buf, sizeof(buf), "%s%u=%.2f", s.empty() ? "" : ", ", o.idx % SLOT_OUTPUTS + 1,
               amps_of(l.start != NO_AMPS ? l.start : l.settled));
      s += buf;
      if (l.start != NO_AMPS && l.settled != NO_AMPS && !o.cycles) {
        snprintf(buf, sizeof(buf), "/%.2f", amps_of(l.settled));
        s += buf;
      } else if (l.choice == CHOICE_PUMP && l.start != NO_AMPS && l.drops[0] != NO_AMPS) {
        snprintf(buf, sizeof(buf), "-%.2f", amps_of(l.drops[0]));
        s += buf;
      }
      if (l.measured != 0)
        s += 'm';
    }
    show(to, s);
  }
#endif
}

void LoadSplit::save_energy_() {
  this->energy_.magic = ENERGY_MAGIC;
  this->energy_pref_.save(&this->energy_);
  this->flows_.magic = FLOWS_MAGIC;
  this->flows_pref_.save(&this->flows_);
  if (!std::isnan(this->base_)) {
    const Base b{BASE_MAGIC, this->base_};
    this->base_pref_.save(&b);
  }
}

void LoadSplit::on_shutdown() {
  std::lock_guard<std::recursive_mutex> lock(this->mu_);
  this->save_energy_();
  global_preferences->sync();
}

std::string LoadSplit::learned_text() const {
  std::string s;
  char buf[32];
  if (!std::isnan(this->baseline_())) {
    snprintf(buf, sizeof(buf), "base=%.2f;", this->baseline_());
    s += buf;
  }
  for (const auto &o : this->outputs_) {
    const Load &l = this->loads_->of[o.idx];
    const uint16_t h = !o.cycles && l.settled != NO_AMPS ? l.settled : l.start;
    if (h == NO_AMPS)
      continue;
    snprintf(buf, sizeof(buf), "%u.%u=%.2f/%u%s;", o.idx / SLOT_OUTPUTS + 1, o.idx % SLOT_OUTPUTS + 1, amps_of(h),
             std::max<unsigned>(l.count, 1), o.cycles ? "f" : "");
    s += buf;
  }
  return s;
}

void LoadSplit::forget(bool measured) {
  std::lock_guard<std::recursive_mutex> lock(this->mu_);
  if (this->steps_busy_ || this->loads_ == nullptr)
    return;
  for (uint8_t i = 0; i < MAX_OUTPUTS; i++) {
    const Load was = this->loads_->of[i];
    Load l{};
    l.choice = was.choice;
    l.feeds = was.feeds;
    if (!measured) {
      if (was.choice != CHOICE_BATTERY) {
        l.drops[1] = was.drops[1];
        l.drops[2] = was.drops[2];
      }
      l.measured = was.measured;
      if (was.measured & MEASURED_START) {
        l.start = was.start;
        l.start_n = 2;
        if (was.choice == CHOICE_PUMP)
          l.drops[0] = was.drops[0];
      }
      if (was.measured & MEASURED_SETTLED) {
        l.settled = was.settled;
        l.settled_n = 2;
      }
      l.count = was.measured ? 1 : 0;
    }
    this->loads_->of[i] = l;
    this->odd_[i] = Odd{};
  }
  this->save_loads_();
  this->pending_.clear();
  this->base_ = NAN;
  const Base none{0, 0};
  this->base_pref_.save(&none);
  if (measured)
    this->save_base_(NAN);
  ESP_LOGI(TAG, "Learned loads cleared%s", measured ? ", with the measured ones and the saved baseline" : "");
}

bool LoadSplit::rest_alone_() const { return this->rest_.magic == REST_ALONE || std::isnan(this->saved_base_); }

void LoadSplit::save_rest_(float amps, bool alone) {
  this->rest_ = std::isnan(amps) ? Rest{} : Rest{alone ? REST_ALONE : REST_MAGIC, amps, this->on_()};
  this->rest_pref_.save(&this->rest_);
}

uint64_t LoadSplit::on_() const {
  uint64_t m = 0;
  for (const auto &o : this->outputs_)
    if (o.on)
      m |= 1ULL << o.idx;
  return m;
}

// One output's figures, learned and measured. It is learned again as it is used.
void LoadSplit::forget_one_(uint8_t idx) {
  Load &l = this->loads_->of[idx];
  const Load was = l;
  l = Load{};
  l.choice = was.choice;
  l.feeds = was.feeds;
  this->odd_[idx] = Odd{};
  std::erase_if(this->pending_, [&](const Change &c) { return this->outputs_[c.out].idx == idx; });
  this->save_loads_();
}

void LoadSplit::save_loads_() { this->loads_pref_.save(this->loads_); }

// The owner's baseline, or NAN to go back to the one worked out here.
void LoadSplit::save_base_(float amps) {
  this->saved_base_ = amps;
  const Base b{std::isnan(amps) ? 0 : SAVED_BASE_MAGIC, std::isnan(amps) ? 0 : amps};
  this->saved_base_pref_.save(&b);
  if (std::isnan(amps))
    this->save_rest_(NAN);
}

void LoadSplit::load_items_() {
  auto in = std::make_unique<Items>();
  if (!this->items_pref_.load(in.get()) || in->magic != ITEMS_MAGIC)
    return;
  const uint8_t n = std::min<uint8_t>(in->count, ITEMS);
  this->items_.assign(in->of, in->of + n);
  for (auto &i : this->items_)
    i.name[sizeof(i.name) - 1] = 0;
}

void LoadSplit::save_items_() {
  auto out = std::make_unique<Items>();
  memset(static_cast<void *>(out.get()), 0, sizeof(Items));
  out->magic = ITEMS_MAGIC;
  out->count = this->items_.size();
  std::copy(this->items_.begin(), this->items_.end(), out->of);
  this->items_pref_.save(out.get());
}

std::string LoadSplit::clean_name(const std::string &name) {
  Item it{};
  size_t n = 0;
  for (size_t i = 0; i < name.size();) {
    const uint8_t c = name[i], next = i + 1 < name.size() ? name[i + 1] : 0;
    size_t len = c < 0x80 ? 1 : c < 0xC2 ? 0 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : c < 0xF5 ? 4 : 0;
    if (c < 0x20 || c == 0x7F || (c == 0xE0 && next < 0xA0) || (c == 0xED && next > 0x9F) ||
        (c == 0xF0 && next < 0x90) || (c == 0xF4 && next > 0x8F))
      len = 0;
    for (size_t k = 1; k < len; k++)
      if (i + k >= name.size() || ((uint8_t) name[i + k] & 0xC0) != 0x80)
        len = 0;
    if (len == 0) {  // a control character, or not UTF-8: Home Assistant would refuse it
      i++;
      continue;
    }
    if (n + len > sizeof(it.name) - 1)
      break;
    memcpy(it.name + n, &name[i], len);
    n += len;
    i += len;
  }
  while (n > 0 && it.name[n - 1] == ' ')
    it.name[--n] = 0;
  return it.name;
}

// Adds an item with no switch of its own, or updates the one with that name.
void LoadSplit::add_item_(const std::string &name, bool always, float amps) {
  const std::string clean = clean_name(name);
  if (clean.empty())
    return;
  Item it{};
  memcpy(it.name, clean.c_str(), clean.size());
  it.always = always;
  it.amps = std::isnan(amps) ? NO_AMPS : to_h(amps);
  for (auto &old : this->items_) {
    if (strcmp(old.name, it.name) == 0) {
      if (it.amps == NO_AMPS)
        it.amps = old.amps;
      else
        it.always |= old.always;  // measuring it doesn't change that
      old = it;
      return;
    }
  }
  if (this->items_.size() < ITEMS)
    this->items_.push_back(it);
}

// "3.8" as an output in use.
bool LoadSplit::out_of_(const std::string &key, uint8_t &idx) const {
  unsigned m = 0, o = 0;
  char end = 0;
  if (sscanf(key.c_str(), "%u.%u%c", &m, &o, &end) != 2 || m < 1 || m > SLOT_MODULES || o < 1 || o > SLOT_OUTPUTS)
    return false;
  idx = (m - 1) * SLOT_OUTPUTS + o - 1;
  for (const auto &x : this->outputs_)
    if (x.idx == idx)
      return !x.sw->is_internal();
  return false;
}

void LoadSplit::set_choice_(uint8_t idx, uint8_t choice) {
  Load &l = this->loads_->of[idx];
  if (l.choice == choice)
    return;
  Output *o = this->output_(idx);
  const bool was_fridge = o != nullptr && o->cycles;
  l.choice = choice;
  if (o != nullptr) {
    this->look_up_(*o);
    if (o->cycles != was_fridge) {
      // A fridge's figure is the most it draws, another load's is what it draws when it turns on.
      l.settled = NO_AMPS;
      l.settled_n = 0;
      l.measured = 0;
      l.start_n = std::min<uint8_t>(l.start_n, 1);
      this->odd_[idx] = Odd{};
    }
    o->charging = false;
  }
  for (auto &d : l.drops)
    d = NO_AMPS;
  if (choice == CHOICE_PUMP) {
    l.settled = NO_AMPS;
    l.settled_n = 0;
    l.measured &= ~MEASURED_SETTLED;
  }
}

void LoadSplit::set_pumps_(bool one) {
  uint8_t &f = this->loads_->of[0].feeds;
  f = (f & ~(PUMPS_ONE | PUMPS_EACH)) | (one ? PUMPS_ONE : PUMPS_EACH);
}

void LoadSplit::set_feeds_(uint8_t what, uint8_t idx) {
  for (uint8_t i = 0; i < MAX_OUTPUTS; i++)
    this->loads_->of[i].feeds = (this->loads_->of[i].feeds & ~what) | (i == idx ? what : 0);
  this->loads_->of[0].feeds |= what << FEEDS_KNOWN;
}

void LoadSplit::do_action(const std::string &act, const std::string &out, const std::string &val,
                          const std::string &text) {
  std::lock_guard<std::recursive_mutex> lock(this->mu_);
  if (this->loads_ == nullptr)
    return;
  this->refused_ = nullptr;
  uint8_t idx = 0;
  const bool has_out = this->out_of_(out, idx);
  if (act == "start") {
    if (this->steps_busy_) {
      this->refused_ = "running";
      return;
    }
    auto next = std::make_unique<LoadSteps>(this);
    this->refused_ = next->start(val);
    if (this->refused_ != nullptr)
      return;  // the last run's results stay
    delete this->steps_;  // NOLINT
    this->steps_ = next.release();
    this->steps_busy_ = true;
    this->pending_.clear();
  } else if (act == "use" || act == "keep") {
    if (!has_out || this->odd_[idx].differs_n < 3)
      return;
    Odd &odd = this->odd_[idx];
    if (act == "use") {
      Load &l = this->loads_->of[idx];
      (odd.differs_settled ? l.settled : l.start) = odd.differs;
      l.measured &= ~(odd.differs_settled ? MEASURED_SETTLED : MEASURED_START);
      (odd.differs_settled ? l.settled_n : l.start_n) = 2;
      this->save_loads_();
    }
    odd.differs_n = 0;
  } else if (act == "choice") {
    const char *k = val.size() == 1 ? strchr(CHOICE_KEYS, val[0]) : nullptr;
    if (!has_out || k == nullptr || this->steps_busy_)
      return;
    // What powers the unit or its Wi-Fi is never switched.
    const uint8_t feeds = this->loads_->of[idx].feeds & (FEEDS_POWER | FEEDS_WIFI);
    if (feeds != 0 && k - CHOICE_KEYS != CHOICE_KEEP) {
      this->refused_ = (feeds & FEEDS_POWER) != 0 ? "power" : "wifi";
      return;
    }
    this->set_choice_(idx, k - CHOICE_KEYS);
    this->save_loads_();
  } else if (act == "feeds") {  // out powers the unit or the Wi-Fi: "" for none of them
    const uint8_t what = val == "power" ? FEEDS_POWER : val == "wifi" ? FEEDS_WIFI : 0;
    if (what == 0 || this->steps_busy_ || (!has_out && !out.empty()))
      return;
    this->set_feeds_(what, has_out ? idx : 0xFF);
    if (has_out)
      this->set_choice_(idx, CHOICE_KEEP);
    this->save_loads_();
  } else if (act == "pumps") {  // the water pump switches run one pump, or each its own
    if (this->steps_busy_ || (val != "one" && val != "each"))
      return;
    this->set_pumps_(val == "one");
    this->save_loads_();
  } else if (act == "heating") {  // a heater, hot water, both or none, that the owner turns off by hand
    if (this->steps_busy_ || (val != "h" && val != "w" && val != "hw" && val != "none"))
      return;
    uint8_t &f = this->loads_->of[0].feeds;
    f &= ~(HAS_HEATER | HAS_HOT_WATER);
    if (val[0] == 'h')
      f |= HAS_HEATER;
    if (val == "w" || val == "hw")
      f |= HAS_HOT_WATER;
    this->save_loads_();
  } else if (act == "seen") {  // the owner knows what wasn't put back
    this->left_.off = this->left_.on = 0;
    this->left_pref_.save(&this->left_);
    this->show_split_();
  } else if (act == "forget") {
    if (this->steps_busy_)
      return;
    has_out ? this->forget_one_(idx) : this->forget(val == "all");
  } else if (act == "auto") {  // back to the baseline worked out here
    if (!this->steps_busy_)
      this->save_base_(NAN);
  } else if (act == "name" || act == "unname") {
    if (act == "name") {
      this->add_item_(text, val == "always", NAN);
    } else {
      for (size_t i = 0; i < this->items_.size(); i++) {
        if (text == this->items_[i].name) {
          this->items_.erase(this->items_.begin() + i);
          break;
        }
      }
    }
    this->save_items_();
  } else if (this->steps_ != nullptr) {
    this->steps_->action(act, val, text);
    this->steps_busy_ = this->steps_->busy();
  }
  this->show_figures_();
}

// A string for JSON.
void LoadSplit::put_text(std::string &j, const char *s) {
  j += '"';
  for (; *s; s++) {
    if (*s == '"' || *s == '\\')
      j += '\\';
    if ((uint8_t) *s >= 0x20)
      j += *s;
  }
  j += '"';
}

std::string LoadSplit::json(bool names, bool admin) {
  std::lock_guard<std::recursive_mutex> lock(this->mu_);
  std::string j;
  j.reserve(512 + this->outputs_.size() * 56 + this->items_.size() * 56 + (this->steps_ != nullptr ? 512 + this->steps_->results() * 40 : 0));
  char buf[96];
  j += "{\"loads\":{";
  bool first = true;
  uint64_t follow = 0;
  for (const auto &o : this->outputs_)
    follow |= this->with_(o.idx);
  for (const auto &o : this->outputs_) {
    const Load &l = this->loads_->of[o.idx];
    if (o.sw->is_internal())
      continue;
    snprintf(buf, sizeof(buf), "%s\"%u.%u\":{\"c\":\"%c\"", first ? "" : ",", o.idx / SLOT_OUTPUTS + 1,
             o.idx % SLOT_OUTPUTS + 1, CHOICE_KEYS[l.choice <= CHOICE_PUMP ? l.choice : 0]);
    first = false;
    j += buf;
    if (l.start != NO_AMPS) {
      snprintf(buf, sizeof(buf), ",\"a\":%.2f", amps_of(l.start));
      j += buf;
    }
    if (l.settled != NO_AMPS) {
      snprintf(buf, sizeof(buf), ",\"s\":%.2f", amps_of(l.settled));
      j += buf;
    }
    if (l.measured != 0) {
      snprintf(buf, sizeof(buf), ",\"m\":%u", l.measured);
      j += buf;
    }
    if (o.cycles)
      j += ",\"f\":1";
    if (l.choice == CHOICE_PUMP && l.drops[0] != NO_AMPS) {
      snprintf(buf, sizeof(buf), ",\"p\":%.2f", amps_of(l.drops[0]));
      j += buf;
    }
    if ((follow >> o.idx & 1) != 0)
      j += ",\"w\":1";  // turns on by itself with another
    const Odd &odd = this->odd_[o.idx];
    if (odd.differs_n >= 3) {
      snprintf(buf, sizeof(buf), ",\"now\":%.2f,\"was\":%.2f", amps_of(odd.differs),
               amps_of(odd.differs_settled ? l.settled : l.start));
      j += buf;
    }
    j += '}';
  }
  j += '}';
  if (!std::isnan(this->saved_base_)) {
    snprintf(buf, sizeof(buf), ",\"saved_base\":%.2f", this->saved_base_);
    j += buf;
  }
  if (this->loads_ != nullptr) {
    // What the owner said powers the unit and the Wi-Fi.
    for (uint8_t f : {FEEDS_POWER, FEEDS_WIFI}) {
      if (!this->fed_known_(f))
        continue;
      j += f == FEEDS_POWER ? ",\"power\":\"" : ",\"wifi\":\"";
      size_t len = j.size();
      for (uint8_t i = 0; i < MAX_OUTPUTS; i++) {
        if ((this->loads_->of[i].feeds & f) != 0) {
          snprintf(buf, sizeof(buf), "%u.%u", i / SLOT_OUTPUTS + 1, i % SLOT_OUTPUTS + 1);
          j += buf;
        }
      }
      j += j.size() == len ? "none\"" : "\"";
    }
    const uint8_t pumps = this->loads_->of[0].feeds;
    if ((pumps & (PUMPS_ONE | PUMPS_EACH)) != 0)
      j += (pumps & PUMPS_ONE) != 0 ? ",\"pump\":\"one\"" : ",\"pump\":\"each\"";
    if ((pumps & (HAS_HEATER | HAS_HOT_WATER)) != 0) {
      j += ",\"heating\":\"";
      if ((pumps & HAS_HEATER) != 0)
        j += 'h';
      if ((pumps & HAS_HOT_WATER) != 0)
        j += 'w';
      j += '"';
    }
  }
  // What Step by step couldn't put back.
  for (const bool to : {false, true}) {
    const uint64_t of = to ? this->left_.on : this->left_.off;
    if (!admin || of == 0 || this->steps_busy_)
      continue;
    j += to ? ",\"left_on\":[" : ",\"left_off\":[";
    for (uint64_t m = of; m != 0; m &= m - 1) {
      const unsigned i = __builtin_ctzll(m);
      snprintf(buf, sizeof(buf), "%s\"%u.%u\"", m == of ? "" : ",", i / SLOT_OUTPUTS + 1, i % SLOT_OUTPUTS + 1);
      j += buf;
    }
    j += ']';
  }
  if (this->refused_ != nullptr) {
    j += ",\"refused\":";
    put_text(j, this->refused_);
  }
  if (names) {
    j += ",\"items\":[";
    for (size_t i = 0; i < this->items_.size(); i++) {
      const Item &it = this->items_[i];
      j += i == 0 ? "{\"name\":" : ",{\"name\":";
      put_text(j, it.name);
      j += it.always ? ",\"always\":1" : "";
      if (it.amps != NO_AMPS) {
        snprintf(buf, sizeof(buf), ",\"a\":%.2f", amps_of(it.amps));
        j += buf;
      }
      j += '}';
    }
    j += ']';
  }
  if (this->steps_ != nullptr)
    this->steps_->json(j, names, admin);
  j += '}';
  return j;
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
