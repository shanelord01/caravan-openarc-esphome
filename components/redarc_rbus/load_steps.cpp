#include "load_steps.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome {
namespace redarc_rbus {

static const char *const TAG = "load_steps";
static const uint32_t RECORD_MAGIC = 0x4C535331;  // "LSS1"

static const uint32_t KEEP_MS = 60 * 60 * 1000;   // how long the results stay
static const uint32_t REPORT_MIN_MS = 1000;       // a report sooner than this may be from before the change
static const uint32_t REPORT_MS = 4000;           // for a module to report a change, before it is sent again
static const uint8_t SENDS = 4;
static const uint32_t SURE_MS = 12000;            // what a module reports this long after the last command holds
static const uint32_t SAME_MS = 15000;            // between a system's own change and the news of why
static const uint32_t CHANGING_MS = 300000;  // after the last command
static const uint32_t RETRY_MS = 5000;            // between rounds of trying to turn the fridge on
static const uint32_t LOOK_MS = 10000;            // the load before and after an item
static const uint32_t RUN_MS = 30000;             // an item on, and the baseline
static const uint32_t REACH_MS = 10000;           // for a load to reach what it draws
static const uint32_t SETTLE_MS = 3000;
static const uint32_t PATIENCE_MS = 30000;        // longest wait for the load to hold still around an item
static const uint32_t BATTERY_WAIT_MS = 60000;    // and before an own battery goes off
static const uint32_t SILENT_MS = 10000;          // no readings for this long: the link has gone
static const uint8_t TRIES = 3;                   // measurements of one item

static const char *const STEPS[] = {"off",      "hand_off", "heater",  "battery", "base", "items",
                                    "pump",    "pump_on",  "pump_run", "pump_back", "pump_end", "hand",
                                    "hand_on", "hand_run", "hand_back", "hand_end", "restore", "done"};

static uint8_t lowest(uint64_t of) { return of == 0 ? 0xFF : (uint8_t) __builtin_ctzll(of); }

ESPPreferenceObject LoadSteps::pref_() {
  return global_preferences->make_preference<Record>(fnv1_hash("redarc_load_steps"), true);
}

bool LoadSteps::unfinished() {
  Record r{};
  return pref_().load(&r) && r.magic == RECORD_MAGIC;
}

// Saved before anything is switched, so what was on is known after a restart.
bool LoadSteps::save_record_(bool now) {
  const bool saved = pref_().save(&this->record_);
  return (!now || global_preferences->sync()) && saved;
}

void LoadSteps::resume() {
  if (!pref_().load(&this->record_) || this->record_.magic != RECORD_MAGIC)
    return;
  ESP_LOGW(TAG, "The unit stopped during Step by step: putting back what was on");
  this->resumed_ = true;
  this->start_ms_ = this->step_ms_ = millis();
  this->split_->steps_busy_ = true;
  this->split_->hub_->keep_layout(true);
  this->off_ = this->record_.was_on;
  this->touched_ = this->record_.touched;
  // The rest is as it was at the start.
  this->expected_ = this->record_.began & ~(this->record_.was_on | this->record_.measured | this->record_.touched);
  // A command may still have been on its way.
  this->unsure_ = this->record_.was_on | this->record_.measured;
  if (this->record_.item != 0xFF)
    this->unsure_ |= bit_(this->record_.item);
  this->sent_ms_ = this->change_ms_ = millis();
  this->why_ = "restart";
  this->restore_();
}

const char *LoadSteps::start(const std::string &choices) {
  LoadSplit *sp = this->split_;
  RedarcRbus *hub = sp->hub_;
  if (sp->start_block_)
    if (const char *why = sp->start_block_())
      return why;
  if (hub == nullptr || !hub->ready())
    return "link";
  if (hub->reading_names())
    return "not_reported";
  if (const char *why = this->trouble_(millis()))
    return why;
  uint8_t choice[LoadSplit::MAX_OUTPUTS]{};
  uint8_t found = 0;
  std::string power, wifi, pump, add;
  size_t at = 0;
  while (at < choices.size()) {
    size_t end = choices.find(';', at);
    if (end == std::string::npos)
      end = choices.size();
    const std::string part = choices.substr(at, end - at);
    at = end + 1;
    const size_t eq = part.find('=');
    if (eq == std::string::npos)
      continue;
    const std::string key = part.substr(0, eq), val = part.substr(eq + 1);
    uint8_t idx;
    if (key == "power") {
      power = val;
    } else if (key == "wifi") {
      wifi = val;
    } else if (key == "pump" && (val == "one" || val == "each")) {
      pump = val;
    } else if (key == "add") {
      this->adding_ = true;
      add = val;
    } else if (sp->out_of_(key, idx) && val.size() == 1 && strchr(CHOICE_KEYS + 1, val[0]) != nullptr) {
      choice[idx] = strchr(CHOICE_KEYS, val[0]) - CHOICE_KEYS;
      found++;
    } else {
      return "choices";
    }
  }
  for (const auto &o : sp->outputs_) {
    if (o.sw->is_internal())
      continue;
    if (!hub->output_reported(o.idx / SLOT_OUTPUTS, o.idx % SLOT_OUTPUTS))
      return "not_reported";
    if (choice[o.idx] == CHOICE_NONE)
      return "choices";
  }
  if (found == 0)
    return "choices";
  if (this->adding_) {
    this->own_ = false;
    this->heat_ = 0;
    this->picked_ = 0;
    for (size_t from = 0; from < add.size();) {
      const size_t end = std::min(add.find(',', from), add.size());
      const std::string key = add.substr(from, end - from);
      from = end + 1;
      uint8_t idx;
      if (key == "own") {
        this->own_ = true;
      } else if (key == "h") {
        this->heat_ |= LoadSplit::HAS_HEATER;
      } else if (key == "w") {
        this->heat_ |= LoadSplit::HAS_HOT_WATER;
      } else if (sp->out_of_(key, idx) &&
                 (choice[idx] == CHOICE_MEASURE || choice[idx] == CHOICE_BATTERY || choice[idx] == CHOICE_PUMP)) {
        this->picked_ |= bit_(idx);
      } else {
        return "choices";
      }
    }
    if (this->picked_ == 0 && !this->own_ && this->heat_ == 0)
      return "choices";
  }
  // Turning off what powers the unit would leave everything off, and the Wi-Fi carries Stop.
  for (const std::string *s : {&power, &wifi}) {
    uint8_t idx;
    if (s->empty())
      return s == &power ? "power" : "wifi";
    if (*s != "none" && (!sp->out_of_(*s, idx) || choice[idx] != CHOICE_KEEP))
      return s == &power ? "power" : "wifi";
  }
  // Several water pump switches: do they run one pump?
  if (pump.empty() && std::count(std::begin(choice), std::end(choice), CHOICE_PUMP) > 1)
    return "pump";
  if (!pump.empty())
    sp->set_pumps_(pump == "one");
  for (const auto &o : sp->outputs_)
    if (!o.sw->is_internal())
      sp->set_choice_(o.idx, choice[o.idx]);
  for (const std::string *s : {&power, &wifi}) {
    uint8_t idx = 0xFF;
    if (*s != "none")
      sp->out_of_(*s, idx);
    sp->set_feeds_(s == &power ? LoadSplit::FEEDS_POWER : LoadSplit::FEEDS_WIFI, idx);
  }
  sp->loads_->of[0].feeds |= this->heat_;  // picked, so the owner has one: a full run asks too
  sp->save_loads_();
  this->start_ms_ = millis();
  uint64_t on = 0;
  for (const auto &o : sp->outputs_)
    if (!o.sw->is_internal() && o.sw->state)
      on |= bit_(o.idx);
  this->expected_ = on;
  const uint64_t ours = this->chosen_(CHOICE_FRIDGE) | this->chosen_(CHOICE_MEASURE) |
                        this->chosen_(CHOICE_PUMP) | this->chosen_(CHOICE_BATTERY);
  this->record_ = Record{};
  this->record_.magic = RECORD_MAGIC;
  this->record_.was_on = on & ours;
  this->record_.fridges = this->chosen_(CHOICE_FRIDGE) & ours;
  this->record_.began = on;
  this->record_.item = 0xFF;
  // Without this nothing could be put back after a restart.
  if (!this->save_record_(true)) {
    this->record_.magic = 0;
    this->save_record_(true);
    return "flash";
  }
  hub->hold_link(true);
  hub->keep_layout(true);
  ESP_LOGI(TAG, "Step by step started");
  this->go_(OFF);
  return nullptr;
}

uint64_t LoadSteps::chosen_(uint8_t choice) const {
  uint64_t m = 0;
  for (const auto &o : this->split_->outputs_)
    if (!o.sw->is_internal() && this->split_->loads_->of[o.idx].choice == choice)
      m |= bit_(o.idx);
  return m;
}

bool LoadSteps::is_on_(uint8_t idx) const {
  const auto *o = this->split_->output_(idx);
  return o != nullptr && o->sw->state;
}

int8_t LoadSteps::reported_(uint8_t idx) const {
  return this->split_->hub_->output_state(idx / SLOT_OUTPUTS, idx % SLOT_OUTPUTS);
}

void LoadSteps::restore_() {
  if (this->resumed_ && (this->record_.was_on | this->record_.measured) == 0 && this->record_.item == 0xFF) {
    this->finish_();  // it switched nothing, so there is nothing to wait for
    return;
  }
  this->cmd_ = 0xFF;
  this->retry_ms_ = 0;
  this->failed_ = this->again_ = 0;
  this->split_->hub_->hold_link(true);
  this->go_(RESTORE);
}

void LoadSteps::go_(Step step) {
  this->step_ = step;
  this->stage_ = REST;
  this->step_ms_ = millis();
  this->done_ = 0;
  this->tries_ = 0;
  this->ready_ = false;
  this->before_ = this->running_ = NAN;
}

// Sends a change to one output, and watches for its module to report it.
void LoadSteps::send_(uint8_t idx, bool on) {
  auto *o = this->split_->output_(idx);
  if (o == nullptr)
    return;
  if (idx != this->cmd_ || on != this->cmd_on_)
    this->cmd_tries_ = 0;
  this->cmd_ = idx;
  this->cmd_on_ = on;
  this->cmd_ms_ = this->sent_ms_ = this->way_ms_[on] = millis();
  this->unsure_ |= bit_(idx);
  if (!on)
    this->off_ |= bit_(idx);
  this->cmd_tries_++;
  this->expected_ = on ? this->expected_ | bit_(idx) : this->expected_ & ~bit_(idx);
  this->split_->hub_->watch_output(idx / SLOT_OUTPUTS, idx % SLOT_OUTPUTS);
  on ? o->sw->turn_on() : o->sw->turn_off();
}

LoadSteps::Sent LoadSteps::sent_() {
  if (this->cmd_ == 0xFF)
    return IDLE;
  const uint32_t now = millis();
  if (now - this->cmd_ms_ < REPORT_MIN_MS)
    return WAITING;
  if (this->split_->hub_->watched() == (this->cmd_on_ ? 1 : 0)) {
    this->cmd_ = 0xFF;
    this->cmd_tries_ = 0;
    return CONFIRMED;
  }
  if (now - this->cmd_ms_ < REPORT_MS)
    return WAITING;
  if (this->cmd_tries_ < SENDS) {
    this->send_(this->cmd_, this->cmd_on_);
    return WAITING;
  }
  const uint8_t idx = this->cmd_;
  ESP_LOGW(TAG, "Module %u Output %u didn't turn %s", idx / SLOT_OUTPUTS + 1, idx % SLOT_OUTPUTS + 1,
           this->cmd_on_ ? "on" : "off");
  this->cmd_ = 0xFF;
  this->cmd_tries_ = 0;
  return FAILED;
}

void LoadSteps::changed(uint8_t idx, bool on) {
  if (((this->record_.was_on | this->record_.measured) & bit_(idx)) != 0)
    this->change_ms_ = millis();
  if (((this->expected_ >> idx) & 1) == (on ? 1 : 0))
    return;
  this->expected_ ^= bit_(idx);
  if (idx == this->cmd_)
    return;  // its module says it hasn't changed yet: sent again by sent_()
  if (this->linked_(idx, on))
    return;
  this->disturbed_ = true;
  if ((this->unsure_ & bit_(idx)) != 0 || this->split_->system_lately_())
    return;
  const bool before = (this->touched_ & bit_(idx)) != 0;
  this->touched_ |= bit_(idx);
  if (on || before)
    return;
  const uint32_t now = millis();
  if (now - this->recent_ms_ >= SAME_MS)
    this->recent_ = 0;
  this->recent_ |= bit_(idx);
  this->recent_ms_ = now;
}

// Did this output change by itself because one just sent the same way did? Something may have been sent the
// other way since.
bool LoadSteps::linked_(uint8_t idx, bool on) {
  if (this->way_ms_[on] == 0 || millis() - this->way_ms_[on] > LoadSplit::FOLLOW_MS)
    return false;
  if (on) {
    if (this->step_ != ITEMS && this->step_ != PUMP && this->step_ != PUMP_ON)
      return false;
    this->follow_ |= bit_(idx);
    return true;
  }
  if ((this->follow_ & bit_(idx)) != 0) {  // it came on with it, so it goes off with it
    this->unfollow_ |= bit_(idx);
    return true;
  }
  this->disturbed_ = true;
  if (((this->record_.began | this->record_.was_on | this->touched_) & bit_(idx)) == 0 || this->split_->system_lately_())
    return false;
  // It was on before, so it goes back on.
  if ((this->record_.was_on & bit_(idx)) == 0)
    this->added_ |= bit_(idx);
  this->record_.was_on |= bit_(idx);
  this->off_ |= bit_(idx);
  if (this->fridge_(idx))
    this->record_.fridges |= bit_(idx);
  this->record_.touched &= ~bit_(idx);
  this->touched_ &= ~bit_(idx);
  this->change_ms_ = millis();
  this->save_record_(true);
  return true;
}

bool LoadSteps::fridge_(uint8_t idx) const {
  const auto *o = this->split_->output_(idx);
  return this->split_->loads_->of[idx].choice == CHOICE_FRIDGE || (o != nullptr && o->cycles);
}

// What came on with an item and didn't go off with it: someone turned it on, so it stays on.
bool LoadSteps::stayed_() {
  const uint64_t stayed = this->follow_ & ~this->unfollow_;
  this->touched_ |= stayed;
  this->follow_ &= ~stayed;
  return stayed != 0;
}

// The changes sent have held, once their modules still report them a while after the last one.
void LoadSteps::settle_(uint32_t now) {
  if (this->unsure_ == 0 || now - this->sent_ms_ < SURE_MS || this->split_->system_lately_())
    return;
  for (uint64_t m = this->unsure_; m != 0; m &= m - 1) {
    const uint8_t idx = lowest(m);
    if (this->reported_(idx) == (int8_t) ((this->expected_ >> idx) & 1))
      this->unsure_ &= ~bit_(idx);
  }
}

// Why it can't go on, or nullptr.
const char *LoadSteps::trouble_(uint32_t now) const {
  const LoadSplit *sp = this->split_;
  RedarcRbus *hub = sp->hub_;
  if (!hub->ready())
    return "link";
  if (std::isnan(sp->load_) || now - sp->load_ms_ > SILENT_MS)
    return "no_load";
  const char *block = hub->master_block();
  if (block != nullptr && strcmp(block, "storage_mode") == 0)
    return "storage_mode";
  const char *master = hub->master_state();
  if (master != nullptr && (strcmp(master, "off") == 0 || strcmp(master, "partly") == 0))
    return "master";
  if (hub->outputs_held())
    return "not_reported";
  return nullptr;
}

void LoadSteps::stop_(const char *why) {
  ESP_LOGI(TAG, "Stopped (%s): putting back what was on", why);
  this->why_ = why;
  this->restore_();
}

// The load over the last "ms", if nothing has been switched in that time.
bool LoadSteps::level_(uint32_t ms, LoadSplit::Window &w) const {
  const uint32_t now = millis();
  if (now - this->step_ms_ < ms + SETTLE_MS)
    return false;
  if (this->split_->hist_len_ > 0 && now - this->split_->last_change_() < ms + SETTLE_MS)
    return false;
  return this->split_->window_(now - ms, now, 4, w);
}

// Steady, by this system's own readings: they come in steps of 0.1 A, and with everything off they
// move by noise_.
bool LoadSteps::holds_still_(const LoadSplit::Window &w) const {
  return w.sd <= std::max({0.15f, 2 * this->noise_, w.mean * 0.03f});
}

bool LoadSteps::agree_(float rise, float fall) const {
  return std::fabs(rise - fall) <= std::max({0.15f, 3 * this->noise_, std::max(rise, fall) * 0.15f});
}

void LoadSteps::result_(uint8_t idx, char code, float amps, const std::string &name, bool tap) {
  if (this->results_.size() < 80)
    this->results_.push_back({idx, code, std::isnan(amps) ? LoadSplit::NO_AMPS : (uint16_t) lroundf(std::max(0.0f, std::min(amps, 600.0f)) * 100), name, tap, 0});
  if (!std::isnan(amps))
    global_preferences->sync();  // a power cut from here on doesn't lose the figure
}

void LoadSteps::loop(uint32_t now) {
  if (now - this->loop_ms_ < 250)
    return;
  this->loop_ms_ = now;
  if (this->step_ == DONE) {
    if (now - this->step_ms_ > KEEP_MS)
      this->closed_ = true;
    return;
  }
  this->settle_(now);
  // The outputs can go off before the display says why: that wasn't a person.
  if (this->recent_ != 0 && now - this->recent_ms_ < SAME_MS && this->split_->system_off_()) {
    this->touched_ &= ~this->recent_;
    this->recent_ = 0;
  }
  // Saved once it is known to be a person's, and once for each output.
  const uint64_t waiting = now - this->recent_ms_ < SAME_MS ? this->recent_ & ~this->record_.touched : 0;
  if (this->record_.touched != (this->touched_ & ~waiting)) {
    this->record_.touched = this->touched_ & ~waiting;
    this->save_record_(true);
  }
  if (this->step_ < RESTORE) {
    const char *why = this->left_(now) == 0 ? "time" : this->trouble_(now);
    if (why != nullptr)
      this->stop_(why);
  }
  switch (this->step_) {
    case OFF: this->off_loop_(); break;
    case BATTERY: this->battery_loop_(now); break;
    case ITEMS: this->items_loop_(now); break;
    case RESTORE: this->restore_loop_(now); break;
    case BASE: {
      LoadSplit::Window w;
      this->ready_ = this->level_(RUN_MS, w) && this->holds_still_(w);
      this->base_ = this->was_ = NAN;
      this->same_ = false;
      this->baseline_(w);  // for what stands in the way, if anything does
      if (this->adding_ && this->ready_)
        this->compare_(w);
      break;
    }
    case PUMP:
    case PUMP_ON:
    case PUMP_RUN:
    case PUMP_BACK:
    case PUMP_END: this->pump_loop_(now); break;
    case HAND_OFF:
    case HEATER:
    case HAND_ON:
    case HAND_RUN:
    case HAND_BACK:
    case HAND_END: this->hand_loop_(now); break;
    default: break;
  }
}

// One at a time, each confirmed: the fridges first.
void LoadSteps::off_loop_() {
  const Sent s = this->sent_();
  if (s == WAITING)
    return;
  if (s != IDLE) {
    if (s == FAILED)
      this->result_(this->item_, 'x', NAN);
    this->done_ |= bit_(this->item_);
  }
  uint64_t todo = this->record_.was_on & ~(this->chosen_(CHOICE_BATTERY) & this->picked_) & ~this->done_ & ~this->touched_;
  for (uint64_t m = todo; m != 0; m &= m - 1)
    if (!this->is_on_(lowest(m)))
      todo &= ~bit_(lowest(m));
  if (todo == 0) {
    this->go_(HAND_OFF);
    return;
  }
  const uint64_t fridges = todo & this->record_.fridges;
  this->item_ = lowest(fridges != 0 ? fridges : todo);
  this->send_(this->item_, false);
}

// Items with their own battery: the drop as each goes off is what it settles at.
void LoadSteps::battery_loop_(uint32_t now) {
  const Sent s = this->sent_();
  if (s == WAITING)
    return;
  LoadSplit::Window w;
  if (this->stage_ == GOING_OFF) {
    if (s == FAILED) {
      this->result_(this->item_, 'x', NAN);
      this->done_ |= bit_(this->item_);
      this->stage_ = REST;
    } else {
      this->stage_ = SETTLING;
    }
    this->step_ms_ = now;
    return;
  }
  if (this->stage_ == SETTLING) {
    const bool ok = this->level_(LOOK_MS, w) && this->holds_still_(w);
    if (!ok && now - this->step_ms_ < PATIENCE_MS)
      return;
    const float drop = this->before_ - w.mean;
    if (!ok || std::isnan(this->before_) || this->disturbed_ || drop < this->too_small_()) {
      this->result_(this->item_, ok && !this->disturbed_ && !std::isnan(this->before_) ? 's' : 'u', NAN);
    } else {
      LoadSplit::Load &l = this->load_(this->item_);
      l.settled = (uint16_t) lroundf(drop * 100);
      l.settled_n = 2;
      l.measured |= LoadSplit::MEASURED_SETTLED;
      l.count = std::max<uint8_t>(l.count, 1);
      for (auto &d : l.drops)
        d = LoadSplit::NO_AMPS;
      this->split_->odd_[this->item_] = LoadSplit::Odd{};
      this->split_->save_loads_();
      this->result_(this->item_, 'o', drop);
    }
    this->done_ |= bit_(this->item_);
    this->stage_ = REST;
    this->step_ms_ = now;
    return;
  }
  const uint64_t todo = this->battery_todo_();
  if (todo == 0) {
    if (this->adding_)  // picked, but it was off, so there was no drop to measure
      for (uint64_t m = this->chosen_(CHOICE_BATTERY) & this->picked_ & ~this->record_.was_on; m != 0; m &= m - 1)
        this->result_(lowest(m), 'u', NAN);
    this->go_(BASE);
    return;
  }
  const bool ok = this->level_(LOOK_MS, w) && this->holds_still_(w);
  if (!ok && now - this->step_ms_ < BATTERY_WAIT_MS)
    return;
  this->before_ = ok ? w.mean : NAN;
  this->disturbed_ = false;
  this->item_ = lowest(todo);
  if (!this->is_on_(this->item_)) {  // it went off with another, so there is no drop to see
    this->result_(this->item_, 'u', NAN);
    this->done_ |= bit_(this->item_);
    return;
  }
  this->stage_ = GOING_OFF;
  this->send_(this->item_, false);
}

void LoadSteps::items_loop_(uint32_t now) {
  const Sent s = this->sent_();
  if (s == WAITING)
    return;
  LoadSplit::Window w;
  switch (this->stage_) {
    case REST: {
      const uint8_t idx = lowest(this->one_by_one_() & ~this->done_);
      if (idx == 0xFF) {
        this->go_(PUMP);
        return;
      }
      if (this->is_on_(idx)) {  // someone turned it on, or it wouldn't go off
        this->result_(idx, (this->touched_ & bit_(idx)) != 0 ? 't' : 'x', NAN);
        this->done_ |= bit_(idx);
        return;
      }
      if ((this->recent_ & bit_(idx)) != 0 && now - this->recent_ms_ < SAME_MS)
        return;  // someone turned it off, or the system did
      if (!(this->level_(LOOK_MS, w) && this->holds_still_(w))) {
        if (now - this->step_ms_ < PATIENCE_MS)
          return;
        // Something else keeps changing the load: a figure would be a guess.
        this->step_ms_ = now;
        if (!this->restless_ && ++this->tries_ < TRIES)
          return;
        this->restless_ = true;
        this->result_(idx, 'u', NAN);
        this->done_ |= bit_(idx);
        this->tries_ = 0;
        return;
      }
      this->restless_ = false;
      this->before_ = w.mean;
      this->running_ = NAN;
      this->begin_item_(idx);
      return;
    }
    case GOING_ON:
      if (s == FAILED) {
        this->stage_ = GOING_OFF;
        this->tries_ = TRIES;
        this->send_(this->item_, false);
      } else {
        this->stage_ = RUNNING;
      }
      this->step_ms_ = now;
      return;
    case RUNNING:
      if (now - this->step_ms_ < RUN_MS && !this->skip_)
        return;
      if (this->split_->window_(this->step_ms_ + REACH_MS, now, 4, w))
        this->running_ = w.mean;
      if (!this->is_on_(this->item_)) {  // someone turned it off
        this->record_.item = 0xFF;
        this->save_record_(false);
        this->result_(this->item_, 't', NAN);
        this->done_ |= bit_(this->item_);
        this->stage_ = REST;
        this->tries_ = 0;
        this->step_ms_ = now;
        return;
      }
      this->stage_ = GOING_OFF;
      this->send_(this->item_, false);
      return;
    case GOING_OFF:
      if (s == FAILED) {
        this->result_(this->item_, 'x', NAN);
        this->stop_("switch");  // it is still on: turned off again before anything goes back
        return;
      }
      this->stage_ = SETTLING;
      this->step_ms_ = now;
      return;
    case SETTLING: {
      const bool have = this->level_(LOOK_MS, w);
      const bool still = have && this->holds_still_(w);
      const bool back = still && std::fabs(w.mean - this->before_) <= std::max(0.15f, 3 * this->noise_);
      if (!back && now - this->step_ms_ < PATIENCE_MS)
        return;
      this->record_.item = 0xFF;
      this->save_record_(false);
      this->measured_(still ? w.mean : NAN);
      return;
    }
  }
}

// Turns an item on to measure it, and notes that it has to go off again.
void LoadSteps::begin_item_(uint8_t idx) {
  this->stayed_();
  this->disturbed_ = this->skip_ = false;
  this->follow_ = this->unfollow_ = this->held_ = 0;
  for (uint64_t m = this->split_->with_(idx); m != 0; m &= m - 1)
    if (this->is_on_(lowest(m)))
      this->held_ |= bit_(lowest(m));
  this->item_ = this->record_.item = idx;
  if ((this->touched_ & bit_(idx)) != 0) {  // someone turned it off: it goes back off
    this->record_.was_on &= ~bit_(idx);
    this->touched_ &= ~bit_(idx);
    this->recent_ &= ~bit_(idx);
    this->record_.touched &= ~bit_(idx);
  }
  if ((this->record_.was_on & bit_(idx)) == 0)
    this->record_.measured |= bit_(idx);
  this->save_record_(true);
  this->stage_ = GOING_ON;
  this->send_(idx, true);
}

// Each water pump once more: Openarc turns it on, and the owner opens and closes a tap.
void LoadSteps::pump_loop_(uint32_t now) {
  const Sent s = this->sent_();
  if (s == WAITING)
    return;
  LoadSplit::Window w;
  const bool have = this->level_(LOOK_MS, w), still = have && this->holds_still_(w);
  if (this->step_ != PUMP && !this->is_on_(this->item_)) {  // someone turned it off
    this->record_.item = 0xFF;
    this->save_record_(false);
    this->result_(this->item_, 't', NAN, "", true);
    this->pumped_ |= bit_(this->item_);
    this->go_(PUMP);
    return;
  }
  switch (this->step_) {
    case PUMP: {
      if (this->stage_ == GOING_ON) {
        if (s == FAILED) {
          this->result_(this->item_, 'x', NAN, "", true);
          this->pumped_ |= bit_(this->item_);
          this->stage_ = GOING_OFF;
          this->send_(this->item_, false);
          return;
        }
        this->go_(PUMP_ON);
        return;
      }
      if (this->stage_ == GOING_OFF) {
        if (s == FAILED) {
          this->result_(this->item_, 'x', NAN, "", true);
          this->stop_("switch");
          return;
        }
        this->record_.item = 0xFF;
        this->save_record_(false);
        this->go_(PUMP);
        return;
      }
      const uint8_t idx = lowest(this->pump_todo_());
      if (idx == 0xFF) {
        this->own_ ? this->go_(HAND) : this->restore_();
        return;
      }
      if (this->is_on_(idx)) {
        this->result_(idx, 't', NAN, "", true);
        this->pumped_ |= bit_(idx);
        return;
      }
      if (still || now - this->step_ms_ >= PATIENCE_MS)
        this->begin_item_(idx);
      return;
    }
    case PUMP_ON:
      // On standby, and long enough for it to have filled the pipes.
      if (std::isnan(this->before_) && (still || (have && now - this->step_ms_ >= PATIENCE_MS))) {
        this->before_ = w.mean;
        this->disturbed_ = false;
      }
      this->ready_ = !std::isnan(this->before_);
      return;
    case PUMP_RUN:
      if (now - this->step_ms_ < RUN_MS)
        return;
      if (this->split_->window_(this->step_ms_ + REACH_MS, now, 4, w))
        this->running_ = w.mean;
      this->step_ = PUMP_BACK;
      this->ready_ = true;
      return;
    case PUMP_END: {
      const bool back = still && std::fabs(w.mean - this->before_) <= std::max(0.15f, 3 * this->noise_);
      if (!back && now - this->step_ms_ < PATIENCE_MS)
        return;
      const float rise = this->running_ - this->before_, fall = have ? this->running_ - w.mean : NAN;
      if (std::isfinite(rise) && std::isfinite(fall) && !this->disturbed_ && this->agree_(rise, fall)) {
        this->pumped_as_(std::max(0.0f, (rise + fall) / 2));
      } else {
        this->result_(this->item_, 'u', NAN, "", true);
      }
      this->pumped_ |= bit_(this->item_);
      this->go_(PUMP);
      this->stage_ = GOING_OFF;
      this->send_(this->item_, false);
      return;
    }
    default:
      return;
  }
}

// What an open tap adds to a pump's standby figure. If the switches run one pump, it is the same for all.
void LoadSteps::pumped_as_(float amps) {
  if (amps < this->too_small_()) {
    this->result_(this->item_, 's', amps, "", true);
    return;
  }
  uint64_t all = bit_(this->item_);
  if (this->split_->one_pump_()) {
    all |= this->chosen_(CHOICE_PUMP);
    for (const auto &r : this->results_)
      if (!r.tap && r.idx != 0xFF && r.code != 'o' && r.code != 's')  // no standby figure from this run
        all &= ~bit_(r.idx);
  }
  for (uint64_t m = all; m != 0; m &= m - 1) {
    LoadSplit::Load &l = this->load_(lowest(m));
    if (l.start != LoadSplit::NO_AMPS)
      l.drops[0] = (uint16_t) lroundf(l.start + amps * 100);
  }
  this->pumped_ |= all;
  this->split_->save_loads_();
  this->result_(this->item_, 'o', this->load_(this->item_).drops[0] * 0.01f, "", true);
}

// An item is off again: did its rise and its fall agree?
void LoadSteps::measured_(float after) {
  if (this->stayed_())
    this->disturbed_ = true;  // not with this item after all
  const float rise = this->running_ - this->before_, fall = this->running_ - after;
  // What would have come on with it, had another output not kept it on. Only its own figure can tell.
  float held = 0;
  for (uint64_t m = this->held_; m != 0; m &= m - 1) {
    const uint16_t own = this->load_(lowest(m)).start;
    held += own == LoadSplit::NO_AMPS ? NAN : own * 0.01f;
  }
  const bool valid = std::isfinite(rise) && std::isfinite(fall) && std::isfinite(held) && !this->disturbed_ &&
                     this->agree_(rise, fall);
  this->stage_ = REST;
  this->step_ms_ = millis();
  if (this->skip_) {
    this->skip_ = false;
    this->result_(this->item_, 'k', NAN);
  } else if (!valid) {
    if (++this->tries_ < TRIES)
      return;  // the same item again
    this->result_(this->item_, this->tries_ > TRIES ? 'x' : 'u', NAN);
  } else {
    const float amps = std::max(0.0f, (rise + fall) / 2) + held;
    LoadSplit::Load &l = this->load_(this->item_);
    // What goes on and off with it counts as part of it, unless that one has this as a part already.
    uint64_t with = this->held_;
    for (uint64_t m = this->follow_; m != 0; m &= m - 1)
      if ((this->split_->with_(lowest(m)) & bit_(this->item_)) == 0)
        with |= bit_(lowest(m));
    this->split_->set_with_(this->item_, with);
    const bool pump = l.choice == CHOICE_PUMP;
    if (amps < this->too_small_() && !pump) {
      // Too small to stand out, so not a measured figure. Better than none, though.
      if (l.start == LoadSplit::NO_AMPS) {
        l.start = (uint16_t) lroundf(amps * 100);
        l.start_n = l.count = 1;
      }
      this->split_->save_loads_();
      this->result_(this->item_, 's', amps);
    } else {
      l.start = (uint16_t) lroundf(amps * 100);
      l.start_n = 2;
      l.count = std::max<uint8_t>(l.count, 1);
      l.measured |= LoadSplit::MEASURED_START;
      this->split_->odd_[this->item_] = LoadSplit::Odd{};
      this->split_->save_loads_();
      this->result_(this->item_, pump && amps < this->too_small_() ? 's' : 'o', amps);
    }
    this->results_.back().with = this->follow_;
  }
  this->tries_ = 0;
  this->done_ |= bit_(this->item_);
}

// The items the owner turns on and off by hand.
void LoadSteps::hand_loop_(uint32_t now) {
  LoadSplit::Window w;
  const bool have = this->level_(LOOK_MS, w);
  const bool still = have && this->holds_still_(w);
  switch (this->step_) {
    case HAND_OFF:
    case HEATER:
      this->ready_ = still;
      break;
    case HAND_ON:
      if (std::isnan(this->before_) && (still || (have && now - this->step_ms_ >= PATIENCE_MS))) {
        this->before_ = w.mean;
      }
      this->ready_ = !std::isnan(this->before_);
      break;
    case HAND_RUN:
      if (now - this->step_ms_ < RUN_MS)
        break;
      if (this->split_->window_(this->step_ms_ + REACH_MS, now, 4, w))
        this->running_ = w.mean;
      this->step_ = HAND_BACK;
      this->ready_ = true;
      break;
    case HAND_END: {
      const bool back = still && std::fabs(w.mean - this->before_) <= std::max(0.15f, 3 * this->noise_);
      if (!back && now - this->step_ms_ < PATIENCE_MS)
        break;
      const float rise = this->running_ - this->before_, fall = have ? this->running_ - w.mean : NAN;
      char code = 'u';
      float amps = NAN;
      if (std::isfinite(rise) && std::isfinite(fall) && !this->disturbed_ && this->agree_(rise, fall)) {
        amps = std::max(0.0f, (rise + fall) / 2);
        code = amps < this->too_small_() ? 's' : 'o';
      }
      if (code == 'o') {
        this->split_->add_item_(this->name_, this->always_, amps);
        this->split_->save_items_();
      }
      this->result_(0xFF, code, amps, this->name_);
      this->go_(HAND);
      break;
    }
    default:
      break;
  }
}

// What is left of this load without the outputs that are on, or NAN when one of them has no figure. Below
// zero when their figures add up to more than the load.
float LoadSteps::baseline_(const LoadSplit::Window &w) {
  this->base_block_ = 0xFF;
  float switched = 0;
  for (const auto &o : this->split_->outputs_) {
    if (!o.on || (this->split_->carried_(o) && !o.cycles))
      continue;
    const float a = o.cycles ? NAN : this->split_->figure_(o);
    if (std::isnan(a) && (this->base_block_ == 0xFF || o.cycles))
      this->base_block_ = o.idx;  // a fridge before the others: nothing goes on with one on
    switched += a;
  }
  return w.mean - switched;
}

// Is what is left now what it was the last time? With the same outputs still on, the two loads say so by
// themselves. Otherwise their own figures are taken off first.
void LoadSteps::compare_(const LoadSplit::Window &w) {
  const LoadSplit *sp = this->split_;
  const float base = this->baseline_(w);
  if (sp->rest_.magic != 0 && sp->rest_.on == sp->on_() && !this->fridge_on_()) {
    this->base_block_ = 0xFF;
    this->was_ = sp->rest_alone_() ? sp->rest_.amps : sp->saved_base_;
    this->base_ = this->was_ + w.mean - sp->rest_.amps;
  } else if (!std::isnan(sp->saved_base_)) {
    this->was_ = sp->saved_base_;
    this->base_ = base;
  } else {
    return;
  }
  this->same_ = std::fabs(this->base_ - this->was_) <= std::max(0.15f, w.mean * 0.03f);
}

bool LoadSteps::fridge_on_() const {
  return std::any_of(this->split_->outputs_.begin(), this->split_->outputs_.end(),
                     [](const LoadSplit::Output &o) { return o.on && o.cycles; });
}

// May it go on to the items without saving? Never with a fridge on, as its compressor comes and goes. And
// when adding, only from the baseline of the last time, where there is one.
bool LoadSteps::can_go_() const {
  if (this->fridge_on_())
    return false;
  if (!this->adding_)
    return true;
  return this->ready_ && (this->same_ || (this->split_->rest_.magic == 0 && std::isnan(this->split_->saved_base_)));
}

// The names are one to a line.
void LoadSteps::save_baseline_(const std::string &names) {
  LoadSplit::Window w;
  if (!this->level_(RUN_MS, w) || !this->holds_still_(w) || this->fridge_on_())
    return;
  float base = this->baseline_(w);
  bool alone = false;
  if (std::isnan(base) && this->adding_) {
    // One that is on has no figure. Was it on the last time too, what changed since then is known. If not,
    // the owner takes the load as it is now.
    this->compare_(w);
    alone = std::isnan(this->base_) || this->split_->rest_alone_();
    base = alone ? w.mean : this->base_;
  }
  if (std::isnan(base))
    return;
  base = std::max(0.0f, base);
  this->noise_ = w.sd;
  if (!alone)
    this->split_->save_base_(base);
  this->split_->save_rest_(w.mean, alone);
  auto &items = this->split_->items_;
  items.erase(std::remove_if(items.begin(), items.end(), [](const LoadSplit::Item &i) { return i.always != 0; }),
              items.end());
  size_t at = 0;
  while (at < names.size()) {
    size_t end = names.find('\n', at);
    if (end == std::string::npos)
      end = names.size();
    this->split_->add_item_(names.substr(at, end - at), true, NAN);
    at = end + 1;
  }
  this->split_->save_items_();
  global_preferences->sync();
  this->base_saved_ = true;
  ESP_LOGI(TAG, "Baseline saved: %.2f A", base);
  this->go_(ITEMS);
}

void LoadSteps::action(const std::string &act, const std::string &val, const std::string &text) {
  LoadSplit::Window w;
  if (act == "close") {
    if (this->step_ == DONE)
      this->closed_ = true;
  } else if (act == "more") {
    // Only when asked, so a tap sent twice doesn't add twice.
    const int minutes = val == "5" ? 5 : val == "10" ? 10 : 0;
    if (minutes != 0 && this->ending() && this->record_.extra < 60000) {
      this->record_.extra += minutes;
      this->save_record_(true);
    }
  } else if (act == "stop") {
    if (this->step_ < RESTORE)
      this->stop_("stop");
  } else if (act == "leave") {
    if (this->step_ == RESTORE)
      this->finish_(true);
  } else if (act == "heater") {
    if (this->step_ == HAND_OFF && !LoadSplit::clean_name(text).empty() && this->level_(LOOK_MS, w)) {
      this->go_(HEATER);
      this->name_ = LoadSplit::clean_name(text);
      // Measured again, the new result replaces the old one.
      std::erase_if(this->results_, [this](const Result &r) { return r.idx == 0xFF && r.name == this->name_; });
      this->before_ = w.mean;
    }
  } else if (act == "base") {
    if (this->step_ == BASE)
      this->save_baseline_(text);
  } else if (act == "item") {
    if (this->step_ == HAND && !LoadSplit::clean_name(text).empty()) {
      this->go_(HAND_ON);
      this->name_ = LoadSplit::clean_name(text);
      this->always_ = val == "always";
      this->disturbed_ = false;
    }
  } else if (act == "skip") {
    if (this->step_ >= HAND_ON && this->step_ <= HAND_END)
      this->go_(HAND);
    else if (this->step_ == HEATER)
      this->go_(HAND_OFF);
    else if (this->step_ >= PUMP_ON && this->step_ <= PUMP_END) {
      this->result_(this->item_, 'k', NAN, "", true);
      this->pumped_ |= bit_(this->item_);
      this->go_(PUMP);
      this->stage_ = GOING_OFF;
      this->send_(this->item_, false);
    } else if (this->step_ == ITEMS && (this->stage_ == GOING_ON || this->stage_ == RUNNING))
      this->skip_ = true;
  } else if (act == "next") {
    // The step it was tapped in, so a tap sent twice doesn't skip one.
    if (!val.empty() && val != STEPS[this->step_])
      return;
    switch (this->step_) {
      case HAND_OFF:
        // What the owner switched meanwhile: on, it is measured and goes back on. Off, it can't be.
        for (uint64_t m = this->chosen_(CHOICE_BATTERY) & this->picked_ & this->touched_; m != 0; m &= m - 1) {
          const uint8_t idx = lowest(m);
          if (this->is_on_(idx)) {
            this->record_.was_on |= bit_(idx);
            this->touched_ &= ~bit_(idx);
          } else if ((this->record_.was_on & bit_(idx)) != 0) {
            this->result_(idx, 't', NAN);
          }
        }
        this->save_record_(true);
        this->go_(BATTERY);
        break;
      case HEATER: {
        const float drop = this->level_(LOOK_MS, w) ? this->before_ - w.mean : NAN;
        const bool clear = std::isfinite(drop) && this->holds_still_(w) && drop > -this->too_small_();
        const char code = !clear ? 'u' : drop < this->too_small_() ? 's' : 'o';  // gas ones can draw next to nothing
        if (code == 'o') {
          this->split_->add_item_(this->name_, false, drop);
          this->split_->save_items_();
        }
        this->result_(0xFF, code, clear ? drop : NAN, this->name_);
        this->go_(HAND_OFF);
        break;
      }
      case BASE:  // on without saving it
        if (!this->can_go_())
          break;
        // Kept for the next time to compare with, unless there is something already: only Save replaces that.
        if (this->ready_ && !this->same_ && std::isnan(this->split_->saved_base_) &&
            this->split_->rest_.magic == 0 && this->level_(RUN_MS, w)) {
          this->split_->save_rest_(w.mean, true);
          global_preferences->sync();
        }
        this->base_block_ = 0xFF;
        if (this->level_(LOOK_MS, w))
          this->noise_ = std::min(w.sd, 1.0f);
        this->go_(ITEMS);
        break;
      case HAND: this->restore_(); break;
      case PUMP_ON:
      case HAND_ON:
        if (this->ready_) {
          this->step_ = this->step_ == PUMP_ON ? PUMP_RUN : HAND_RUN;
          this->step_ms_ = millis();
          this->ready_ = false;
        }
        break;
      case PUMP_BACK:
      case HAND_BACK:
        this->step_ = this->step_ == PUMP_BACK ? PUMP_END : HAND_END;
        this->step_ms_ = millis();
        this->ready_ = false;
        break;
      default: break;
    }
  }
}

// Puts back what was on: the item being measured goes off first, then the fridge goes on, then the rest.
void LoadSteps::restore_loop_(uint32_t now) {
  RedarcRbus *hub = this->split_->hub_;
  const char *block = hub->master_block(), *master = hub->master_state();
  const bool waited = this->wait_ != nullptr;
  this->wait_ = nullptr;
  if (!hub->ready())
    this->wait_ = "link";
  else if (block != nullptr && strcmp(block, "storage_mode") == 0)
    this->wait_ = "storage_mode";
  else if (master != nullptr && (strcmp(master, "off") == 0 || strcmp(master, "partly") == 0))
    this->wait_ = "master";
  else if (hub->outputs_held())
    this->wait_ = "not_reported";
  if (this->wait_ != nullptr) {
    this->cmd_ = 0xFF;
    return;
  }
  this->lost_ |= waited || this->resumed_;
  if (waited) {
    // Anything may have changed meanwhile.
    this->done_ = this->again_ = this->failed_ = 0;
    this->sent_ms_ = now;  // the news of what changed meanwhile is still coming
  }
  const Sent s = this->sent_();
  if (s == WAITING)
    return;
  if (this->record_.item != 0xFF) {
    const uint8_t idx = this->record_.item;
    if (s == CONFIRMED || ((this->record_.was_on | this->touched_) & bit_(idx)) != 0 || (s == IDLE && this->sure_(idx, false))) {
      this->record_.item = 0xFF;
      this->save_record_(true);
    } else if (s == IDLE) {
      if (this->retry_ms_ == 0 || now - this->retry_ms_ >= RETRY_MS)
        this->send_(idx, false);
      return;
    } else {
      this->retry_ms_ = now;
      // It won't go off. The fridge doesn't wait for it.
      if (++this->tries_ >= TRIES) {
        this->tell_(idx, 'x');
        this->again_ |= bit_(idx);
        this->record_.item = 0xFF;
        this->save_record_(true);
      }
      return;
    }
  } else if (s == CONFIRMED) {
    this->done_ |= bit_(this->item_);
  } else if (s == FAILED) {
    if ((this->record_.fridges & bit_(this->item_)) != 0) {
      this->failed_ |= bit_(this->item_);  // again and again, after the others: it must not stay off
      this->retry_ms_ = now;
    } else {
      this->tell_(this->item_, 'r');
      this->done_ |= bit_(this->item_);
      this->again_ |= bit_(this->item_);
    }
  }
  if (this->failed_ != 0 && now - this->retry_ms_ >= RETRY_MS)
    this->failed_ = 0;
  const uint64_t fridges = this->record_.was_on & this->record_.fridges & ~this->done_;
  uint64_t rest = this->record_.was_on & ~this->record_.fridges & ~this->done_ & ~this->touched_;
  for (uint64_t m = rest; m != 0; m &= m - 1)
    if (this->sure_(lowest(m), true))
      rest &= ~bit_(lowest(m));
  const uint64_t todo = (fridges & ~this->failed_) != 0 ? fridges & ~this->failed_ : rest;
  if (todo != 0) {
    // What went off with another may come back on with it.
    const uint64_t first = todo & ~this->added_;
    if (first == 0 && now - this->sent_ms_ < LoadSplit::FOLLOW_MS)
      return;
    this->item_ = lowest(first != 0 ? first : todo);
    this->send_(this->item_, true);
    return;
  }
  // The news that the system turned something off, or is back, can come after the change itself. What
  // keeps changing isn't waited for.
  if (fridges != 0 || now - this->sent_ms_ < SURE_MS ||
      (now - this->change_ms_ < SAME_MS && now - this->sent_ms_ < CHANGING_MS) ||
      this->split_->system_lately_() || !this->check_())
    return;
  this->finish_();
}

// The last look, a while after the last command: is it all as it was? What isn't is sent again, a
// fridge until its module says it is on, anything else once.
bool LoadSteps::check_() {
  bool good = true;
  this->stayed_();
  // A fridge may have gone off with something this switched while nobody saw it. It goes back on.
  for (uint64_t m = this->lost_ ? this->record_.began & ~this->record_.was_on : 0; m != 0; m &= m - 1) {
    const uint8_t idx = lowest(m);
    if (!this->fridge_(idx) || this->reported_(idx) != 0)
      continue;
    this->record_.was_on |= bit_(idx);
    this->record_.fridges |= bit_(idx);
    this->off_ |= bit_(idx);
    this->touched_ &= ~bit_(idx);
    this->done_ &= ~bit_(idx);
    this->save_record_(true);
    good = false;
  }
  for (uint64_t m = this->record_.was_on & this->done_; m != 0; m &= m - 1) {
    const uint8_t idx = lowest(m);
    const bool fridge = (this->record_.fridges & bit_(idx)) != 0;
    if (fridge ? this->reported_(idx) == 1 : this->reported_(idx) != 0 || (this->touched_ & bit_(idx)) != 0)
      continue;
    if (!fridge && (this->again_ & bit_(idx)) != 0) {
      this->tell_(idx, 'r');
      continue;
    }
    this->again_ |= bit_(idx);
    this->done_ &= ~bit_(idx);
    good = false;
  }
  const uint64_t left_on = this->record_.measured & ~this->record_.was_on & ~this->touched_;
  for (uint64_t m = left_on; m != 0; m &= m - 1) {
    const uint8_t idx = lowest(m);
    if (this->reported_(idx) != 1)
      continue;
    if ((this->again_ & bit_(idx)) != 0) {
      this->tell_(idx, 'x');
      continue;
    }
    this->again_ |= bit_(idx);
    this->unsure_ |= bit_(idx);
    this->record_.item = idx;
    this->retry_ms_ = 0;
    this->tries_ = 0;
    this->save_record_(true);
    return false;
  }
  return good;
}

void LoadSteps::tell_(uint8_t idx, char code) {
  if (std::none_of(this->results_.begin(), this->results_.end(),
                   [&](const Result &r) { return r.idx == idx && r.code == code; }))
    this->result_(idx, code, NAN);
}

// What it measured and couldn't turn off again, for people to see. While the system holds outputs off,
// also what may come back on with the rest.
void LoadSteps::note_left_on_() {
  LoadSplit::Left &left = this->split_->left_;
  const uint64_t was = left.on;
  for (uint64_t m = this->record_.measured & ~this->record_.was_on & ~this->touched_; m != 0; m &= m - 1)
    if (this->reported_(lowest(m)) != 0 || (this->split_->system_lately_() &&
                                            ((this->unsure_ & bit_(lowest(m))) != 0 || lowest(m) == this->record_.item)))
      left.on |= bit_(lowest(m));
  if (left.on != was)
    this->split_->left_pref_.save(&left);
}

// What did go back on after all, on a later try.
void LoadSteps::drop_put_back_() {
  this->results_.erase(std::remove_if(this->results_.begin(), this->results_.end(),
                                      [this](const Result &r) { return r.code == 'r' && this->reported_(r.idx) == 1; }),
                       this->results_.end());
}

// With "told", the owner chose to leave off what is off.
void LoadSteps::finish_(bool told) {
  this->note_left_on_();
  if (!told) {
    LoadSplit::Left &left = this->split_->left_;
    const uint64_t was = left.off;
    for (uint64_t m = this->record_.was_on & ~this->touched_; m != 0; m &= m - 1)
      if (this->reported_(lowest(m)) != 1)
        left.off |= bit_(lowest(m));
    if (left.off != was)
      this->split_->left_pref_.save(&left);
  }
  this->drop_put_back_();
  this->cmd_ = 0xFF;
  this->record_.magic = 0;
  this->save_record_(true);
  this->split_->hub_->hold_link(false);
  this->split_->hub_->keep_layout(false);
  ESP_LOGI(TAG, "Step by step finished");
  this->go_(DONE);
}

uint64_t LoadSteps::battery_todo_() const {
  return this->record_.was_on & this->chosen_(CHOICE_BATTERY) & this->picked_ & ~this->done_ & ~this->touched_;
}

uint64_t LoadSteps::pump_todo_() const {
  uint64_t todo = this->chosen_(CHOICE_PUMP) & this->picked_ & ~this->pumped_;
  // Without a standby figure there is nothing to add to.
  for (const auto &r : this->results_)
    if (!r.tap && r.idx != 0xFF && r.code != 'o' && r.code != 's')
      todo &= ~bit_(r.idx);
  return todo;
}

// Before an output is switched, item_ is still the one before it: the next one is what the step is about.
uint8_t LoadSteps::shown_() const {
  switch (this->step_) {
    case BATTERY:
      return this->stage_ == REST ? lowest(this->battery_todo_()) : this->item_;
    case ITEMS:
      return this->stage_ == REST ? lowest(this->one_by_one_() & ~this->done_) : this->item_;
    case PUMP:
      return this->stage_ == REST ? lowest(this->pump_todo_()) : this->item_;
    case HAND_OFF:
    case HEATER:
    case BASE:
    case HAND:
    case HAND_ON:
    case HAND_RUN:
    case HAND_BACK:
    case HAND_END:
    case DONE:
      return 0xFF;
    case RESTORE:  // the one being put back, if any
      return this->record_.item != 0xFF ? this->record_.item : this->cmd_;
    default:
      return this->item_;
  }
}

// Adds ,"test":{...} for the page.
void LoadSteps::json(std::string &j, bool names, bool admin) const {
  static const char *const STAGES[] = {"rest", "going_on", "running", "going_off", "settling"};
  char buf[96];
  const uint32_t now = millis();
  snprintf(buf, sizeof(buf), ",\"test\":{\"step\":\"%s\",\"stage\":\"%s\",\"left\":%u,\"for\":%u", STEPS[this->step_],
           STAGES[this->stage_], (unsigned) (this->left_(now) / 1000),
           (unsigned) ((now - this->step_ms_) / 1000));
  j += buf;
  auto key = [&](const char *name, uint8_t idx) {
    snprintf(buf, sizeof(buf), ",\"%s\":\"%u.%u\"", name, idx / SLOT_OUTPUTS + 1, idx % SLOT_OUTPUTS + 1);
    j += buf;
  };
  auto word = [&](const char *name, const char *v) {
    snprintf(buf, sizeof(buf), ",\"%s\":\"%s\"", name, v);
    j += buf;
  };
  if (const uint8_t shown = this->shown_(); shown != 0xFF)
    key("item", shown);
  if (this->adding_) {
    // What was picked: "h" a heater, "w" hot water, "own" other things without a switch.
    j += ",\"adding\":1,\"add\":\"";
    bool more = false;
    for (uint64_t m = this->picked_; m != 0; m &= m - 1) {
      const unsigned i = __builtin_ctzll(m);
      snprintf(buf, sizeof(buf), "%s%u.%u", more ? "," : "", i / SLOT_OUTPUTS + 1, i % SLOT_OUTPUTS + 1);
      j += buf;
      more = true;
    }
    for (const auto &[picked, name] : {std::pair<bool, const char *>{(this->heat_ & LoadSplit::HAS_HEATER) != 0, "h"},
                                       {(this->heat_ & LoadSplit::HAS_HOT_WATER) != 0, "w"},
                                       {this->own_, "own"}}) {
      if (!picked)
        continue;
      if (more)
        j += ',';
      j += name;
      more = true;
    }
    j += '"';
  }
  if (this->why_ != nullptr)
    word("why", this->why_);
  if (this->wait_ != nullptr && this->step_ == RESTORE)
    word("waiting", this->wait_);
  if (this->base_block_ != 0xFF)
    key("base_block", this->base_block_);
  if (this->ready_)
    j += ",\"ready\":1";
  if (this->step_ == BASE && this->can_go_())
    j += ",\"go\":1";
  if (this->base_saved_)
    j += ",\"base_saved\":1";
  // What is always on now, next to what was saved.
  if (this->step_ == BASE && !std::isnan(this->base_)) {
    snprintf(buf, sizeof(buf), ",\"base\":%.2f,\"was\":%.2f%s", this->base_, this->was_, this->same_ ? ",\"same\":1" : "");
    j += buf;
  }
  // With nothing to compare: the outputs that are on now and weren't then, and those that were.
  if (this->step_ == BASE && this->adding_ && this->ready_ && std::isnan(this->base_) && this->split_->rest_.magic != 0) {
    // Without those that are switched off for the run.
    const uint64_t off = this->chosen_(CHOICE_FRIDGE) | this->chosen_(CHOICE_MEASURE) | this->chosen_(CHOICE_PUMP) |
                         this->chosen_(CHOICE_BATTERY);
    const uint64_t on_now = this->split_->on_(), then = this->split_->rest_.on;
    for (const bool gone : {false, true}) {
      const uint64_t of = gone ? then & ~on_now & ~off : on_now & ~then;
      if (of == 0)
        continue;
      j += gone ? ",\"gone\":[" : ",\"extra\":[";
      for (uint64_t m = of; m != 0; m &= m - 1) {
        const unsigned i = __builtin_ctzll(m);
        snprintf(buf, sizeof(buf), "%s\"%u.%u\"", m == of ? "" : ",", i / SLOT_OUTPUTS + 1, i % SLOT_OUTPUTS + 1);
        j += buf;
      }
      j += ']';
    }
  }
  if (this->ending())
    j += ",\"ending\":1";
  // What the item under test adds to the load so far.
  const bool on = (this->step_ == ITEMS && this->stage_ == RUNNING) || this->step_ == HAND_RUN || this->step_ == HAND_BACK ||
                  this->step_ == PUMP_RUN || this->step_ == PUMP_BACK;
  if (on && !std::isnan(this->before_) && !std::isnan(this->split_->load_)) {
    const float a = std::isnan(this->running_) ? this->split_->load_ : this->running_;
    snprintf(buf, sizeof(buf), ",\"adds\":%.2f", std::max(0.0f, a - this->before_));
    j += buf;
  }
  if (names && !this->name_.empty() && (this->step_ == HEATER || (this->step_ > HAND && this->step_ <= HAND_END))) {
    j += ",\"name\":";
    LoadSplit::put_text(j, this->name_.c_str());
  }
  if (this->step_ == ITEMS) {
    const uint64_t all = this->one_by_one_();
    snprintf(buf, sizeof(buf), ",\"n\":%u,\"of\":%u", (unsigned) __builtin_popcountll(this->done_ & all),
             (unsigned) __builtin_popcountll(all));
    j += buf;
  }
  if (!std::isnan(this->split_->load_)) {
    snprintf(buf, sizeof(buf), ",\"load\":%.2f", this->split_->averaged_());
    j += buf;
  }
  j += ",\"results\":[";
  bool first = true;
  for (const auto &r : this->results_) {
    if (!admin)
      break;
    j += first ? "{" : ",{";
    first = false;
    if (r.idx != 0xFF) {
      snprintf(buf, sizeof(buf), "\"o\":\"%u.%u\"", r.idx / SLOT_OUTPUTS + 1, r.idx % SLOT_OUTPUTS + 1);
      j += buf;
    } else {
      j += "\"name\":";
      LoadSplit::put_text(j, r.name.c_str());
    }
    snprintf(buf, sizeof(buf), ",\"r\":\"%c\"", r.code);
    j += buf;
    if (r.tap)
      j += ",\"p\":1";
    if (r.with != 0)
      key("w", lowest(r.with));
    if (r.amps != LoadSplit::NO_AMPS) {
      snprintf(buf, sizeof(buf), ",\"a\":%.2f", r.amps * 0.01f);
      j += buf;
    }
    j += '}';
  }
  j += "]}";
}

}  // namespace redarc_rbus
}  // namespace esphome
