#pragma once
// How long the battery lasts and when it is full, with no hardware or ESPHome in it, so
// tests/battery_time_test.cpp can run it on a computer.
//
// The current into or out of the battery is kept as twelve 5 minute averages. The estimate uses the
// slots since use last changed for good:
//  - no big change in the hour: all of them, so a fridge starting and stopping evens out
//  - one big change: the slots since, once there are two ("Working it out" until then)
//  - up and back again: the slots either side, without what came between
//  - three or more, still going: something big is going on and off, so all of it is averaged

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace esphome::battery_time {

static const uint8_t SLOTS = 12;
static const uint32_t SLOT_MS = 5 * 60 * 1000;
static const uint32_t OPEN_MS = 60 * 1000;    // of readings before the slot being filled counts
static const uint32_t GAP_MS = 75 * 1000;     // a steady reading comes once a minute: longer than this is a gap
static const uint32_t STALE_MS = 15 * 60 * 1000;
static const float FAR_AMPS = 6.0f;           // more than a fridge compressor draws

static const uint8_t CYCLE = 5;  // slots that take in a fridge both on and off
static const uint8_t QUIET = 5;  // slots without a change: what was going on and off is over

enum Status : uint8_t { UNKNOWN, FULL, NEARLY_FULL, TO_FULL, SLOW, STEADY, WORKING, LEFT, DAYS, BELOW, TIMING, DAYS_TO_FULL };

struct Inputs {
  float soc;       // %, over 100 while the monitor calibrates
  float capacity;  // Ah
  float cutoff;    // %
  bool charging;   // a charger is putting something in
  bool solar_only;
  float sun_hours;  // useful sun left today, NAN if not known
  bool lead_acid;
  float top_up_hours;  // lead-acid: what the last 20% took on an earlier charge, NAN if never timed
};

struct Result {
  Status status;
  float minutes;  // for LEFT, DAYS and TO_FULL, else NAN
};

class Current {
 public:
  // Each reading, in amps, positive into the battery.
  void add(float amps, uint32_t now) {
    if (std::isnan(amps))
      return;
    this->roll(now);
    if (this->has_last_ && !this->before_ && now - this->last_ms_ <= GAP_MS) {
      // The reading before this one held until now.
      const bool earlier = (int32_t) (this->last_ms_ - this->start_) < 0;
      const uint32_t dt = now - (earlier ? this->start_ : this->last_ms_);
      this->sum_ += (double) this->last_ * dt;
      this->ms_ += dt;
    }
    this->latest_sum_ += amps;
    this->latest_n_++;
    this->last_ = amps;
    this->last_ms_ = now;
    this->has_last_ = true;
    this->before_ = false;
  }

  // Closes slots as their time passes. A slot with no readings stays empty.
  void roll(uint32_t now) {
    if (!this->started_) {
      this->started_ = true;
      this->start_ = now;
      return;
    }
    // With checks far apart there may never be enough slots, so the wait ends by time as well.
    if (this->restarted_ && now - this->restart_ms_ >= CYCLE * SLOT_MS)
      this->restarted_ = false;
    uint32_t passed = (now - this->start_) / SLOT_MS;
    if (passed == 0)
      return;
    const float v = this->open_(1);
    this->push_(v);
    for (uint32_t i = 1; i < std::min<uint32_t>(passed, SLOTS + 1); i++)
      this->push_(NAN);
    this->start_ += passed * SLOT_MS;
    this->sum_ = this->latest_sum_ = 0;
    this->ms_ = this->latest_n_ = 0;
  }

  // Mains or the car was plugged in or unplugged: what came before says nothing about now.
  void restart(uint32_t now) {
    const float last = this->last_;
    const uint32_t last_ms = this->last_ms_;
    const bool has_last = this->has_last_;
    *this = Current();
    this->last_ = last;  // still the latest, but it doesn't count towards the new slots
    this->last_ms_ = last_ms;
    this->has_last_ = has_last;
    this->before_ = this->restarted_ = true;
    this->restart_ms_ = now;
    this->roll(now);
  }
  // Forgets all but the last n full slots.
  void keep(uint8_t n) {
    for (uint8_t i = 0; i + n < SLOTS; i++)
      this->closed_[(this->head_ + i) % SLOTS] = NAN;
  }
  bool restarted() const { return this->restarted_; }

  bool stale(uint32_t now) const { return !this->has_last_ || now - this->last_ms_ > STALE_MS; }
  float last() const { return this->last_; }

  // Oldest first, the slot being filled last. Returns how many.
  uint8_t slots(float *out) const {
    uint8_t n = 0;
    const float open = this->open_(OPEN_MS);
    for (uint8_t i = std::isnan(open) ? 0 : 1; i < SLOTS; i++) {
      const float v = this->closed_[(this->head_ + i) % SLOTS];
      if (!std::isnan(v))
        out[n++] = v;
    }
    if (!std::isnan(open))
      out[n++] = open;
    return n;
  }

 protected:
  void push_(float v) {
    this->closed_[this->head_] = v;
    this->head_ = (this->head_ + 1) % SLOTS;
  }
  // The slot being filled, once it has this much. A check that only listens for a few seconds has
  // little time in it, so once the slot closes its plain average will do.
  float open_(uint32_t need) const {
    if (this->ms_ >= need)
      return (float) (this->sum_ / this->ms_);
    return need == 1 && this->latest_n_ > 0 ? (float) (this->latest_sum_ / this->latest_n_) : NAN;
  }

  float closed_[SLOTS]{NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN};
  uint8_t head_{0};  // the oldest
  bool started_{false};
  bool has_last_{false};
  bool restarted_{false};  // until a fridge cycle has passed
  uint32_t restart_ms_{0};
  bool before_{false};  // the last reading is from before a restart
  uint32_t start_{0};
  uint32_t last_ms_{0};
  uint32_t ms_{0};
  uint32_t latest_n_{0};
  float last_{NAN};
  double sum_{0};
  double latest_sum_{0};
};

inline float mean(const float *v, uint8_t from, uint8_t to) {
  float s = 0;
  for (uint8_t i = from; i < to; i++)
    s += v[i];
  return s / (to - from);
}

// Too big a difference for a fridge, or between charging and using.
inline bool far(float a, float b, float capacity) {
  const float d = std::fabs(a - b);
  if (d <= std::max(FAR_AMPS, 0.015f * capacity))
    return false;
  const float x = std::fabs(a), y = std::fabs(b);
  return a * b < 0 || std::max(x, y) > 1.75f * std::max(0.5f, std::min(x, y));
}

// The current to count on. False while use has only just changed.
inline bool typical(const float *v, uint8_t n, float capacity, float &amps) {
  uint8_t at[SLOTS], k = 0;
  for (uint8_t i = 1; i < n; i++) {
    // A change part way through a slot shows as two smaller steps, so look two back as well.
    const bool stepped = i >= 2 && (k == 0 || at[k - 1] < i - 1) && far(v[i], v[i - 2], capacity);
    if (far(v[i], v[i - 1], capacity) || stepped)
      at[k++] = i;
  }
  amps = mean(v, 0, n);
  if (k == 0)
    return true;
  if (k == 2) {
    const float before = mean(v, 0, at[0]), after = mean(v, at[1], n);
    if (!far(before, after, capacity)) {
      amps = (before * at[0] + after * (n - at[1])) / (at[0] + n - at[1]);
      return true;
    }
  }
  if (k >= 3 && n - at[k - 1] < QUIET) {
    // Once it has gone on for most of the hour, the whole hour. Before that, since it began.
    if (at[0] > 4)
      amps = mean(v, at[0], n);
    return true;
  }
  const uint8_t from = at[k - 1];
  amps = mean(v, from, n);
  return n - from >= 2;
}

// Charging has only just overtaken use, as in the morning: the slots before it say nothing about now.
// Going back and forth is a load coming and going, which averages out.
inline bool turned(const float *v, uint8_t n, float near) {
  uint8_t i = n;
  while (i > 0 && v[i - 1] > near)
    i--;
  if (i == n)
    return false;
  while (i > 0) {
    if (v[--i] > near)
      return false;
  }
  return true;
}

inline Result estimate(const Current &current, const Inputs &in, uint32_t now) {
  float v[SLOTS], amps;
  const uint8_t n = current.slots(v);
  if (!(in.soc >= 0 && in.soc <= 100) || !(in.capacity > 0) || std::isnan(in.cutoff) || current.stale(now))
    return {UNKNOWN, NAN};
  const bool below = in.soc <= in.cutoff;
  const float near = 0.00375f * in.capacity;
  if (n == 0 || (n == 1 && current.restarted()))
    return {in.soc >= 99.5f && current.last() > -near ? FULL : WORKING, NAN};
  const bool settled = typical(v, n, in.capacity, amps);
  if (in.soc >= 99.5f && amps > -near)
    return {FULL, NAN};
  if (below && amps < 0 && current.last() < 0)
    return {BELOW, NAN};
  if (!settled)
    return {WORKING, NAN};
  if (in.soc >= 98.5f && in.charging && amps > -near)
    return {NEARLY_FULL, NAN};
  if (in.charging && amps < near && current.last() > near && turned(v, n, near))
    return {WORKING, NAN};
  if (in.charging && std::fabs(amps) < near)
    return {STEADY, NAN};
  if (amps <= 0) {
    if (below)
      return {BELOW, NAN};
    if (current.restarted() && n < CYCLE)
      return {WORKING, NAN};
    const float hours = (in.soc - in.cutoff) / 100 * in.capacity / std::max(-amps, 0.01f);
    return {hours > 48 ? DAYS : LEFT, std::min(hours, 999.0f) * 60};
  }
  // Charging: only while the current holds steady, as a time worked out from a passing cloud or a
  // charger still ramping up can be hours out.
  if (n < 3)
    return {WORKING, NAN};
  const auto swing = [&](uint8_t m) {
    const auto ends = std::minmax_element(v + n - m, v + n);
    return *ends.second - *ends.first;
  };
  // A swing no bigger than a fridge is averaged over its whole cycle, unless it is the morning's.
  uint8_t m = std::min<uint8_t>(n, CYCLE + 1);
  const bool morning = *std::min_element(v + n - m, v + n) <= near && turned(v, n, near);
  if (!in.charging || n < CYCLE || morning || swing(m) > FAR_AMPS) {
    m = 3;
    if (swing(m) > 0.25f * *std::max_element(v + n - m, v + n))
      return {WORKING, NAN};
  }
  amps = mean(v, n - m, n);
  if (amps < near) {
    if (in.charging)
      return {std::fabs(amps) < near ? STEADY : WORKING, NAN};
    // Nothing charging and next to nothing used.
    return below ? Result{BELOW, NAN} : amps > -near ? Result{DAYS, 999 * 60} : Result{WORKING, NAN};
  }
  const float ah = in.capacity / 100;
  float hours = (100 - in.soc) * ah / amps;
  if (in.lead_acid) {
    // The charger holds back over the last part, so it takes as long as it did before.
    if (std::isnan(in.top_up_hours))
      return {TIMING, NAN};
    hours = in.soc >= 80 ? in.top_up_hours * (100 - in.soc) / 20 : (80 - in.soc) * ah / amps + in.top_up_hours;
  }
  if (hours > 48)
    return {DAYS_TO_FULL, NAN};
  if (in.solar_only && std::isnan(in.sun_hours))
    return {hours > 14 ? SLOW : WORKING, NAN};  // no day has more sun than that
  if (in.solar_only && hours > in.sun_hours)
    return {SLOW, NAN};
  return {TO_FULL, hours * 60};
}

// Useful sun left today, from the display's solar by the hour (Wh, newest first): how long after
// this time yesterday the panels still made a tenth of their best hour. NAN without a day of it.
inline float sun_hours(const float *wh, uint8_t n) {
  if (n < 24)
    return NAN;
  float best = 0;
  for (uint8_t i = 0; i < 24; i++)
    best = std::max(best, wh[i]);
  if (best <= 0)
    return NAN;
  uint8_t last = 0;
  for (uint8_t h = 1; h <= 14; h++) {  // h hours from now is 24 - h hours ago
    if (wh[24 - h] >= 0.1f * best)
      last = h;
  }
  return last;
}

// Times the last 20% of a lead-acid charge. Call it every few seconds while there are readings; gives
// the hours when one ends, else NAN.
class TopUp {
 public:
  float tick(float soc, float amps, bool charging, uint32_t now) {
    const bool missed = now - this->last_ > GAP_MS;  // no readings for a while: anything may have happened
    this->last_ = now;
    if (missed || !(soc <= 100))
      this->armed_ = this->on_ = false;
    if (!(soc <= 100))
      return NAN;
    if (soc < 80) {
      this->armed_ = true;
      this->on_ = false;
      return NAN;
    }
    if (this->armed_) {
      // Seen passing 80%, not joined part way or jumped there by a monitor that corrected itself.
      this->armed_ = false;
      this->on_ = soc <= 83;
      this->from_ = this->good_ = now;
    }
    if (charging && amps > 0) {
      this->good_ = now;
    } else if (now - this->good_ > PAUSE_MS) {
      this->on_ = false;
    }
    if (!this->on_ || soc < 100)
      return NAN;
    this->on_ = false;
    const float hours = (now - this->from_) / 3600000.0f;
    return hours < 0.5f ? NAN : hours;  // no lead-acid battery takes the last 20% that fast
  }

 protected:
  static constexpr uint32_t PAUSE_MS = 15 * 60 * 1000;  // a kettle or a cloud doesn't end the charge
  bool armed_{false};
  bool on_{false};
  uint32_t from_{0};
  uint32_t good_{0};
  uint32_t last_{0};
};

// Where the time left counts to until the owner picks: battery types in the RedVision's order,
// Gel, AGM, Lead acid, Calcium, Lithium, Heated lithium.
inline bool lithium(int type) { return type == 4 || type == 5; }
inline float start_cutoff(int type) { return type < 0 ? NAN : lithium(type) ? 20 : 50; }

}  // namespace esphome::battery_time
