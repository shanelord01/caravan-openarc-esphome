#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "load_split.h"

namespace esphome {
namespace redarc_rbus {

// Step by step: turns the outputs off, saves what is always on as the baseline, then measures each
// item on its own and puts back what was on.
//
// A water pump is measured on standby with the rest, then once more while the owner has a tap open. An
// output that turns on and off by itself with the one being measured counts as part of it.
//
// It only switches outputs the owner chose Measure, Fridge, Has its own battery or Water pump for, one at a time,
// and takes a change as done once the module has reported it after the command was sent. A switch shows
// a change as soon as it is sent, so what is really on is asked of the modules' reports. What was on
// is saved in flash before anything is switched. However it ends, the item being measured goes off
// and what was on goes back on, fridge first, as soon as the display link and master power allow, also
// after a restart. It ends once the modules still report that 12 s after the last command. The link to
// the display is held until then, but not while the owner is asked about the rest.
//
// It exists only while it runs, and until its results are closed.
class LoadSteps {
 public:
  explicit LoadSteps(LoadSplit *split) : split_(split) {}

  // Did a run end without putting everything back?
  static bool unfinished();
  void resume();
  // "choices" is "module.output=letter;" for every output in use, with m (measure), f (fridge), b (own
  // battery), p (water pump), k (keep on) and l (leave alone), and "power=" and "wifi=" with the output each one gets
  // its power from, or "none". With "only", just that output is measured, and choices are as saved.
  // With "hand" as the choices, nothing is switched: the owner measures things that have no switch.
  // Returns why it can't start, or nullptr.
  const char *start(const std::string &choices, uint8_t only);
  void action(const std::string &act, const std::string &val, const std::string &text);
  void loop(uint32_t now);
  void changed(uint8_t idx, bool on);  // an output changed, by this or anything else
  bool busy() const { return this->step_ != DONE; }
  bool closed() const { return this->closed_; }
  // Is it switching things on and off, rather than putting them back?
  bool measuring() const { return this->step_ < RESTORE; }
  // Is its time nearly up? The owner can add more.
  bool ending() const { return this->measuring() && this->left_(millis()) <= MORE_MS; }
  // Is the owner asked whether to turn the rest back on?
  bool asking() const { return this->step_ == ASK; }
  void end_asking() { this->finish_(); }  // without an answer: what is still off is shown to people
  // The first fridge this turned off that its module doesn't report as on, or 0xFF.
  uint8_t fridge_off() const { return this->fridge_off_; }
  // The same, once it should have been back on: people are told.
  uint8_t fridge_stuck() const;
  void json(std::string &j, bool names) const;
  size_t results() const { return this->results_.size(); }

 protected:
  enum Step : uint8_t {
    OFF,       // turning outputs off
    HAND_OFF,  // the owner turns off what has no switch
    HEATER,    // a heater is going off and cooling down
    BATTERY,   // items with their own battery go off
    BASE,      // the baseline, saved by the owner
    ITEMS,     // each item on, then off
    PUMP,      // water pumps: each one on, once more
    PUMP_ON,   // the owner opens a tap
    PUMP_RUN,  // measuring
    PUMP_BACK, // the owner closes it
    PUMP_END,  // and the load settles
    HAND,      // the owner's items: waiting for one
    HAND_ON,   // the owner turns it on
    HAND_RUN,  // measuring
    HAND_BACK, // the owner turns it off
    HAND_END,  // and the load settles
    RESTORE,
    ASK,       // the fridge is back, and it has been long: ask about the rest
    DONE,
  };
  enum Stage : uint8_t { REST, GOING_ON, RUNNING, GOING_OFF, SETTLING };
  enum Sent : uint8_t { IDLE, WAITING, CONFIRMED, FAILED };
  struct Result {
    uint8_t idx;     // the output, or 0xFF for an item with no switch
    char code;       // o: measured, s: too small, u: unclear, x: didn't switch, t: someone used it, r: not back on,
                     // k: skipped
    uint16_t amps;
    std::string name;
    bool tap;       // a water pump with a tap open
    uint64_t with;  // the outputs that turned on by themselves with it
  };
  struct Record {
    uint32_t magic;
    uint32_t started;  // Unix time, 0 if the clock wasn't set
    uint64_t was_on;
    uint64_t fridges;
    uint64_t measured; // turned on by this to measure them, and off before
    uint64_t touched;  // switched by someone since, so left as they are
    uint64_t began;    // on at the start
    uint8_t item;      // the output being measured, 0xFF for none
    uint8_t spare;
    uint16_t extra;    // minutes the owner added
    uint32_t spare2;
  };
  static_assert(sizeof(Record) == 56, "saved in flash: no gaps");

  static constexpr uint32_t LIMIT_MS = 30 * 60 * 1000;  // the longest the fridge is left off, unless the owner adds to it
  static constexpr uint32_t MORE_MS = 60 * 1000;        // the owner is asked about that this long before the end

  static uint64_t bit_(uint8_t idx) { return 1ULL << idx; }
  LoadSplit::Load &load_(uint8_t idx) { return this->split_->loads_->of[idx]; }
  bool is_on_(uint8_t idx) const;         // as its switch shows it
  int8_t reported_(uint8_t idx) const;    // as its module last reported it, or -1
  bool sure_(uint8_t idx, bool on) const { return (this->unsure_ & bit_(idx)) == 0 && this->reported_(idx) == (on ? 1 : 0); }
  void go_(Step step);
  uint32_t limit_() const { return LIMIT_MS + this->record_.extra * 60000UL; }
  uint32_t left_(uint32_t now) const {
    const uint32_t gone = now - this->start_ms_;
    return gone < this->limit_() ? this->limit_() - gone : 0;
  }
  void restore_();
  void settle_(uint32_t now);
  bool check_();
  bool fridge_(uint8_t idx) const;
  void send_(uint8_t idx, bool on);
  Sent sent_();
  void stop_(const char *why);
  const char *trouble_(uint32_t now) const;
  bool level_(uint32_t ms, LoadSplit::Window &w) const;
  bool holds_still_(const LoadSplit::Window &w) const;
  bool agree_(float rise, float fall) const;
  void result_(uint8_t idx, char code, float amps, const std::string &name = "", bool tap = false);
  void measured_(float after);
  bool save_record_(bool now);
  void finish_(bool told = false);
  void look_();
  void tell_(uint8_t idx, char code);  // adds a result, once
  void note_left_on_();
  void drop_put_back_();
  void off_loop_();
  void battery_loop_(uint32_t now);
  void items_loop_(uint32_t now);
  void hand_loop_(uint32_t now);
  void pump_loop_(uint32_t now);
  void pumped_as_(float amps);
  void begin_item_(uint8_t idx);
  bool linked_(uint8_t idx, bool on);
  bool stayed_();
  uint64_t one_by_one_() const { return this->chosen_(CHOICE_MEASURE) | this->chosen_(CHOICE_PUMP); }
  void restore_loop_(uint32_t now);
  void save_baseline_(const std::string &names);
  uint64_t chosen_(uint8_t choice) const;
  float too_small_() const { return std::max(0.1f, 2 * this->noise_); }
  static ESPPreferenceObject pref_();

  LoadSplit *split_;
  Step step_{OFF};
  Stage stage_{REST};
  bool closed_{false};
  bool late_{false};      // restoring more than 30 minutes after the start
  bool timed_{false};     // late_ has been worked out since it last had to wait
  bool resumed_{false};
  bool go_on_{false};     // the owner said to put the rest back too
  bool disturbed_{false}; // another output changed during this measurement
  bool base_saved_{false};
  bool skip_{false};      // the owner skipped this item
  bool lost_{false};      // the display or the unit was away, so a change may have been missed
  bool hand_{false};      // only things without a switch: nothing is turned on or off
  uint8_t only_{0xFF};
  uint8_t item_{0xFF};
  uint8_t tries_{0};
  uint8_t base_block_{0xFF};  // an output that is on and not learned, so the baseline can't be saved
  const char *why_{nullptr};   // why it stopped early
  const char *wait_{nullptr};  // what putting things back waits for
  bool ready_{false};          // the load is steady: the owner can go on
  Record record_{};
  uint64_t expected_{0};  // the outputs that should be on, as far as this knows
  uint64_t touched_{0};   // switched by someone else
  uint64_t recent_{0};    // those just now, going off
  uint32_t recent_ms_{0};
  uint32_t change_ms_{0};  // when any output this deals with last changed
  uint8_t fridge_off_{0xFF};
  uint64_t done_{0};      // dealt with in this step
  uint64_t follow_{0};    // turned on by themselves with the item being measured
  uint64_t unfollow_{0};  // those that went off with it too
  uint64_t held_{0};      // linked to it, but on already
  uint64_t added_{0};     // to be put back, as they went off with another
  uint64_t pumped_{0};    // water pumps dealt with, with a tap open
  uint64_t unsure_{0};    // sent a change its module hasn't been seen to keep: a reversal isn't someone else's
  uint64_t off_{0};       // turned off by this
  uint64_t failed_{0};    // fridges that didn't go on this round
  uint64_t again_{0};     // sent once more after the last look, or given up on
  uint32_t start_ms_{0};
  uint32_t step_ms_{0};   // when the step or stage began
  uint32_t loop_ms_{0};
  uint32_t end_ms_{0};    // of the item's time on
  float before_{NAN};
  float running_{NAN};
  float noise_{0};        // how much the load moves by itself, with everything off
  std::string name_;
  bool always_{false};

  // The command under way.
  uint8_t cmd_{0xFF};
  bool cmd_on_{false};
  uint8_t cmd_tries_{0};
  uint32_t cmd_ms_{0};
  uint32_t sent_ms_{0};  // when anything was last sent
  uint32_t way_ms_[2]{};  // when something was last sent off, and on
  uint32_t retry_ms_{0};
  std::vector<Result> results_;
};

}  // namespace redarc_rbus
}  // namespace esphome
