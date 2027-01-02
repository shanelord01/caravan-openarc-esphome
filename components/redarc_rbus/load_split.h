#pragma once

#include <cmath>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/preferences.h"
#include "esphome/components/sensor/sensor.h"
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif
#include "redarc_rbus.h"

namespace esphome {
namespace redarc_rbus {

// Splits the system's one load current between the IO module outputs.
//
// Each time an output turns on while the display is streaming, the step in the load current is its
// starting figure: the readings from 3 to 10 s after the change, against those before it, each up to
// the next or back to the last change of any output. An output turned on and off again within about
// 10 s, with nothing else changing in between, is read as one pulse: the load while it was on
// against the load before and after. When an output turns off after at least 10 minutes on, the drop
// is its settled figure, used once it has been on that long. A change is skipped when other outputs
// changed too close to it, when the readings around it are missing, or when they jump about.
//
// The newest starting figure is used as it is until two agree. After that, one that disagrees waits
// for a second to back it up. A settled figure is only taken once there is a starting figure to
// check it against, and one far from that waits for a second.
//
// A fridge or freezer (chosen by the owner, or by its RedVision name) is learned at the most it
// draws with its compressor running: a switch-on is also read up to 50 s later, as the compressor
// starts by itself, and the higher of the two counts. Its figure only goes up, as its draw climbs
// for minutes once the compressor runs. A result far over it counts once a second agrees, as their
// mean. A result far under it is the compressor resting, and set aside.
//
// A load with its own battery (chosen by the owner) draws more while that battery fills. Its
// settled figure is the middle one of its last switch-offs. The extra is credited to it, up to its
// starting figure, until the load first falls back to what it settles at, or for two hours.
//
// A water pump (chosen by the owner) has two figures, both measured in Step by step: what it draws on
// standby, and what it draws with a tap open. It takes its standby figure like any other load. The rest
// is credited to it, up to its pumping figure, when the load jumps by about that much with no output
// changing, until it drops back. A fridge that is on keeps what it was drawing before the jump.
// Several switches can run one pump, such as one for each tank. The owner says so. Its pumping figure
// is then measured once, and it counts once when more than one of them is on.
//
// Some outputs turn on and off by themselves with another, as the system was set up: one can go with
// any of several pumps. Step by step finds them. What such an output draws counts as the other's, and its changes aren't learned
// from.
//
// Figures measured in Step by step (load_steps.h) are never changed here. Results that disagree
// with one are kept, for the owner to choose.
//
// The baseline is the load no output accounts for: gear that is always on, and fans and the like not
// wired to an IO module output. Unless the owner has saved one, it is measured again whenever every
// output that is on has a settled figure and has been on for 10 minutes, and none is a fridge or has
// its own battery, and kept otherwise. The outputs that are on share the load above the baseline:
// the others take what they draw first, scaled down together if they add up to more, and a fridge
// takes what is left, up to the most it draws. The mixed load is the rest, never less than the
// baseline unless the whole load is.
//
// The load shared out is the average of the last 30 s, starting again 3 s after an output changes.
// Until there is enough of that, it is the latest reading.
//
// Energy for each output, the mixed load and the whole load is added up every 10 seconds, for
// the Home Assistant Energy dashboard, and saved every 10 minutes so a restart loses little. So is
// the energy into and out of the battery, and in from the car (DC-DC) and mains chargers.
class LoadSteps;

// What the owner chose for an output. Saved, so the numbers must not change.
enum LoadChoice : uint8_t { CHOICE_NONE, CHOICE_MEASURE, CHOICE_FRIDGE, CHOICE_BATTERY, CHOICE_KEEP, CHOICE_LEAVE, CHOICE_PUMP };
static constexpr char CHOICE_KEYS[] = "nmfbklp";  // for the page, in the same order

class LoadSplit : public Component, public RawListener {
 public:
  static constexpr uint8_t MAX_OUTPUTS = SLOT_MODULES * SLOT_OUTPUTS;

  void set_hub(RedarcRbus *hub) { this->hub_ = hub; }
  void set_voltage_sensor(sensor::Sensor *s) { this->voltage_ = s; }
  void set_load_power_sensor(sensor::Sensor *s) { this->load_power_ = s; }
  void set_load_energy_sensor(sensor::Sensor *s) { this->load_energy_ = s; }
  void set_mixed_power_sensor(sensor::Sensor *s) { this->mixed_power_ = s; }
#ifdef USE_TEXT_SENSOR
  void set_split_sensor(text_sensor::TextSensor *s) { this->split_sensor_ = s; }
#endif
  void set_mixed_energy_sensor(sensor::Sensor *s) { this->mixed_energy_ = s; }
  // Battery power (W, negative while discharging), and the energy in and out of the battery.
  void set_battery_power_source(sensor::Sensor *s) { this->battery_power_ = s; }
  void set_battery_charge_energy_sensor(sensor::Sensor *s) { this->flow_sensors_[CHARGE] = s; }
  void set_battery_discharge_energy_sensor(sensor::Sensor *s) { this->flow_sensors_[DISCHARGE] = s; }
  // Car (DC-DC) and mains charger inputs: their volts and amps, and the power and energy in.
  void set_car_sources(sensor::Sensor *v, sensor::Sensor *a) { this->in_v_[CAR] = v; this->in_a_[CAR] = a; }
  void set_mains_sources(sensor::Sensor *v, sensor::Sensor *a) { this->in_v_[MAINS] = v; this->in_a_[MAINS] = a; }
  void set_car_power_sensor(sensor::Sensor *s) { this->in_power_[CAR] = s; }
  void set_mains_power_sensor(sensor::Sensor *s) { this->in_power_[MAINS] = s; }
  void set_car_energy_sensor(sensor::Sensor *s) { this->flow_sensors_[CAR_IN] = s; }
  void set_mains_energy_sensor(sensor::Sensor *s) { this->flow_sensors_[MAINS_IN] = s; }

  void setup() override;
  void loop() override;
  void on_shutdown() override;
  void dump_config() override;
  // After the hub, which hides the outputs not in use at its own setup.
  float get_setup_priority() const override { return setup_priority::LATE; }

  // Each streamed load current reading (PGN 127616, averaged current).
  void on_raw(uint32_t raw) override;

  // What each output draws, for the page: "base=amps;" with the baseline in use, then
  // "module.output=amps/times;" for each output learned, with "f" after the times for a fridge.
  std::string learned_text() const;
  // Forget what was learned and the baseline worked out from it. The energy totals and the owner's
  // choices stay, and so do measured figures and a saved baseline unless "measured" is set.
  void forget(bool measured = false);

  // Step by step, and the owner's own entries. json() may be called from the web server's task;
  // do_action() and the rest only from the main loop. Item names are only in the answer when asked for.
  std::string json(bool names, bool admin);
  static void put_text(std::string &j, const char *s);
  // As an item's name is kept: no control characters, 24 bytes at most.
  static std::string clean_name(const std::string &name);
  void do_action(const std::string &act, const std::string &out, const std::string &val, const std::string &text);
  // For Home Assistant: the baseline in use, the named items, and each module's figures.
  void set_base_sensor(sensor::Sensor *s) { this->base_sensor_ = s; }
#ifdef USE_TEXT_SENSOR
  void set_always_sensor(text_sensor::TextSensor *s) { this->always_sensor_ = s; }
  void set_others_sensor(text_sensor::TextSensor *s) { this->others_sensor_ = s; }
  void set_module_sensor(uint8_t module, text_sensor::TextSensor *s) { this->module_sensors_[module] = s; }
#endif
  bool steps_busy() const { return this->steps_busy_; }
  bool steps_measuring() const;  // busy, and not yet putting things back
  // Why Step by step may not start, or nullptr: the Storage Profile, which the hub doesn't know of.
  void set_start_block(std::function<const char *()> &&f) { this->start_block_ = std::move(f); }

 protected:
  friend class LoadSteps;

  static constexpr uint16_t NO_AMPS = 0xFFFF;
  static constexpr uint8_t DROPS = 3;
  enum : uint8_t { MEASURED_START = 1, MEASURED_SETTLED = 2 };
  // What an output powers. On output 0 also, shifted by FEEDS_KNOWN, that the owner has said so.
  enum : uint8_t { FEEDS_POWER = 1, FEEDS_WIFI = 2, FEEDS_KNOWN = 2 };
  // On output 0 only, what the owner said: the water pump switches run one pump, or one each.
  enum : uint8_t { PUMPS_ONE = 0x40, PUMPS_EACH = 0x80 };
  // On output 0 too: the owner has a heater, and hot water, with a control of its own.
  enum : uint8_t { HAS_HEATER = 0x10, HAS_HOT_WATER = 0x20 };
  static constexpr uint32_t FOLLOW_MS = 5000;  // how long after the other one
  // Amps in hundredths, or NO_AMPS.
  struct Load {
    uint16_t start{NO_AMPS};    // when it turns on; for a fridge, the most it draws
    uint16_t settled{NO_AMPS};  // after 10 minutes
    uint16_t drops[DROPS]{NO_AMPS, NO_AMPS, NO_AMPS};  // own battery: its last switch-offs, newest first. Else see below
    uint8_t start_n{0};         // 1 = the newest reading as it is, 2 = two or more agree
    uint8_t settled_n{0};
    uint8_t count{0};           // readings used so far, for the page
    uint8_t choice{CHOICE_NONE};
    uint8_t measured{0};
    uint8_t feeds{0};           // powers this unit, or the Wi-Fi
  };
  // Without an own battery, drops[0] is a water pump's draw with a tap open, and the other two hold the
  // outputs that come on by themselves with this one, a byte each.
  static constexpr uint8_t LINKS = 4;
  static_assert(sizeof(Load) == 16, "saved in flash: the size must not change");
  struct Loads {
    uint32_t magic;
    Load of[MAX_OUTPUTS];
  };
  // A result set aside until a second agrees with it. Not saved.
  struct Odd {
    uint16_t start{NO_AMPS};
    uint16_t settled{NO_AMPS};
    uint16_t differs{NO_AMPS};  // results that disagree with a measured figure, and how many
    uint8_t differs_n{0};
    uint8_t differs_settled{0};
  };
  struct Output {
    RedarcRbusSwitch *sw;
    sensor::Sensor *energy;
    uint8_t idx;  // module * SLOT_OUTPUTS + output, both from 0
    bool on;
    bool known;
    bool cycles;     // a fridge or freezer: looked up again every tick
    bool aged;       // on for 10 minutes since on_ms
    bool seen_on;    // it was seen to turn on, less than 10 minutes ago
    bool charging;   // own battery: may still be filling
    uint32_t on_ms;  // since when it is known to have been on without a break
  };
  // Times in steps of 8 ms: they wrap after 8 minutes, so the ring is emptied after a minute without
  // readings.
  struct Sample {
    uint16_t at;
    uint16_t tenths;
  };
  struct Window {
    float mean{0};
    float sd{0};
    uint8_t n{0};
  };
  struct Change {
    uint8_t out;  // index into outputs_
    bool on;
    bool has_before;  // the steady load just before it, worked out when it happened
    bool aged;        // turned off after at least 10 minutes on
    uint32_t ms;
    Window before;
  };
  struct Past {
    uint8_t out;
    bool on;
    uint32_t ms;
  };
  struct Base {
    uint32_t magic;
    float amps;
  };
  // What Step by step couldn't put back, until the module reports it or someone has seen it.
  struct Left {
    uint32_t magic;
    uint32_t layout;  // the hub's layout_id() these places, and the owner's answers, belong to
    uint32_t modules; // of so many modules
    uint64_t off;     // still off
    uint64_t on;      // still on
  };
  struct LearnedV2 {
    uint32_t magic;
    float amps[MAX_OUTPUTS];
    uint16_t count[MAX_OUTPUTS];
  };
  enum { CHARGE, DISCHARGE, CAR_IN, MAINS_IN, FLOWS };
  enum { CAR, MAINS, INPUTS };
  struct Flows {
    uint32_t magic;
    double wh[FLOWS];
  };
  struct Energy {
    uint32_t magic;
    double wh[MAX_OUTPUTS];
    double load_wh;
    double mixed_wh;
  };
  // The load shared out: what each output that is on gets.
  struct Split {
    float total;
    float mixed;
    float fixed;     // the ordinary loads' figures, added up
    float scale;     // of the ordinary loads
    float cycling;   // of the fridges
    float extra;     // of the room up to the starting figure, for own batteries that are filling
    float pumping;   // of the room up to the pumping figure, for water pumps
  };
  // Named by the owner: gear with no switch of its own.
  static constexpr uint8_t ITEMS = 24;
  struct Item {
    char name[25];
    uint8_t always;  // always on, or comes and goes
    uint16_t amps;   // measured, or NO_AMPS
  };
  struct Items {
    uint32_t magic;
    uint8_t count;
    Item of[ITEMS];
  };

  void changed_(uint8_t out, bool on);
  bool neighbours_(const Change &c, uint32_t &prev, bool &has_prev, uint32_t &next, bool &has_next) const;
  bool before_(const Change &c, Window &w) const;
  bool after_(const Change &c, Window &w) const;
  bool late_(const Change &c, Window &w) const;
  bool cycles_(uint8_t out) const { return this->outputs_[out].cycles; }
  bool pulse_(const Change &on, const Change &off);
  void edge_(const Change &c);
  void learn_(uint8_t out, float step, bool settled, const char *how, float from, float to);
  void learn_start_(Load &l, Odd &odd, float step);
  void learn_fridge_(Load &l, Odd &odd, float step);
  void learn_settled_(Load &l, Odd &odd, float step);
  bool check_measured_(Load &l, Odd &odd, float step, bool settled);
  bool window_(uint32_t from, uint32_t to, uint8_t min_n, Window &w) const;
  bool median_(uint32_t from, uint32_t to, uint8_t min_n, float &median) const;
  float figure_(const Output &o) const;
  float extra_(const Output &o) const;
  float pumping_(const Output &o) const;
  bool carried_(const Output &o) const;
  bool drop_linked_(const Output &o, bool on, uint32_t now);
  void watch_pumps_(uint32_t now);
  float baseline_() const { return std::isnan(this->saved_base_) ? this->base_ : this->saved_base_; }
  Split split_() const;
  float share_(const Output &o, const Split &s) const;
  float averaged_() const;
  bool steady_now_() const;
  void ages_(uint32_t now);
  std::string split_text_() const;
  void show_split_();
  void forget_one_(uint8_t idx);
  void save_rest_(float amps, bool alone = false);
  bool rest_alone_() const;
  uint64_t on_() const;
  void save_loads_();
  void save_base_(float amps);
  bool out_of_(const std::string &key, uint8_t &idx) const;
  void set_choice_(uint8_t idx, uint8_t choice);
  void load_left_();
  void check_left_(uint32_t now);
  bool system_off_() const;  // Storage mode or master power turns outputs off by itself
  bool system_lately_() const;  // or did a moment ago
  void show_figures_();
  void set_pumps_(bool one);
  void set_feeds_(uint8_t what, uint8_t idx);  // idx 0xFF: none of the outputs
  // The outputs that come on and go off by themselves with this one.
  uint64_t with_(uint8_t idx) const;
  void set_with_(uint8_t idx, uint64_t with);
  bool one_pump_() const { return (this->loads_->of[0].feeds & PUMPS_ONE) != 0; }
  bool fed_known_(uint8_t what) const { return (this->loads_->of[0].feeds & (what << FEEDS_KNOWN)) != 0; }
  void add_item_(const std::string &name, bool always, float amps);
  void load_items_();
  void save_items_();
  Output *output_(uint8_t idx);
  void look_up_(Output &o);
  uint32_t sample_ms_(const Sample &s, uint32_t now) const;
  uint32_t last_change_() const { return this->hist_[(this->hist_head_ + HIST - 1) % HIST].ms; }
  // Did an output change in the last two minutes? Past that, comparing times could go wrong as they wrap.
  bool changed_lately_() const { return this->hist_len_ > 0 && millis() - this->last_change_() < 120000; }
  void update_base_(uint32_t now);
  void tick_(uint32_t now);
  void publish_energy_();
  void add_flows_(float hours);
  void save_energy_();

  RedarcRbus *hub_{nullptr};
  sensor::Sensor *voltage_{nullptr};
  sensor::Sensor *load_power_{nullptr};
  sensor::Sensor *load_energy_{nullptr};
  sensor::Sensor *mixed_power_{nullptr};
  sensor::Sensor *mixed_energy_{nullptr};
#ifdef USE_TEXT_SENSOR
  text_sensor::TextSensor *split_sensor_{nullptr};
#endif
  sensor::Sensor *battery_power_{nullptr};
  sensor::Sensor *in_v_[INPUTS]{};
  sensor::Sensor *in_a_[INPUTS]{};
  sensor::Sensor *in_power_[INPUTS]{};
  float last_in_w_[INPUTS]{NAN, NAN};
  sensor::Sensor *flow_sensors_[FLOWS]{};
  Flows flows_{};
  ESPPreferenceObject flows_pref_;

  std::vector<Output> outputs_;
  static constexpr uint8_t RING = 120;  // one reading every 0.5 s at most: 60 s
  Sample ring_[RING]{};
  uint8_t ring_head_{0};
  uint8_t ring_len_{0};
  float load_{NAN};
  uint32_t ring_ms_{0};  // when the last one was put in the ring
  uint32_t load_ms_{0};  // when the last reading came
  bool pump_runs_{false};    // a tap is open, as far as the load shows
  uint32_t pump_ms_{0};      // since when, or when it stopped
  float pump_before_{0};     // the load just before
  bool pump_doubt_{false};   // it could be a fridge starting too
  bool pump_recent_{false};  // it stopped so lately that the average still has it

  std::vector<Change> pending_;  // changes still to learn from, oldest first
  static constexpr uint8_t HIST = 32;
  Past hist_[HIST]{};  // the last changes of any output
  uint8_t hist_head_{0};
  uint8_t hist_len_{0};

  // In external memory where there is some.
  Loads *loads_{nullptr};
  Odd *odd_{nullptr};
  Energy energy_{};
  float base_{NAN};        // the baseline load worked out here, NAN until measured
  // The load with everything off, as it was the last time Step by step went on from there, and the
  // outputs that were still on then.
  struct Rest {
    uint32_t magic;
    float amps;
    uint64_t on;
  } rest_{};
  float saved_base_{NAN};  // and the one the owner saved, used instead
  uint8_t hold_{0xFF};     // the output that keeps the baseline from being worked out, by its idx
  char hold_why_{0};       // f: a fridge, b: own battery, n: on for under 10 minutes, s: no settled figure
  ESPPreferenceObject base_pref_;
  ESPPreferenceObject saved_base_pref_;
  ESPPreferenceObject rest_pref_;
  sensor::Sensor *base_sensor_{nullptr};
#ifdef USE_TEXT_SENSOR
  text_sensor::TextSensor *always_sensor_{nullptr};
  text_sensor::TextSensor *others_sensor_{nullptr};
  text_sensor::TextSensor *module_sensors_[MAX_OUTPUTS / SLOT_OUTPUTS]{};
#endif
  Left left_{};
  ESPPreferenceObject left_pref_;
  uint32_t left_ms_{0};
  uint64_t gone_{0};     // what of left_.on is off
  uint32_t gone_ms_{0};  // and when the last of it went off
  uint32_t system_ms_{0};  // when system_off_() was last seen
  bool system_seen_{false};
  ESPPreferenceObject loads_pref_;
  ESPPreferenceObject items_pref_;
  ESPPreferenceObject energy_pref_;
  uint32_t last_tick_{0};
  uint32_t last_publish_{0};
  uint32_t last_save_{0};
  float last_load_w_{NAN};
  float last_mixed_w_{NAN};
  uint32_t shown_ms_{0};
  std::vector<Item> items_;
  LoadSteps *steps_{nullptr};  // only while Step by step runs, or its results are on show
  bool steps_busy_{false};
  const char *refused_{nullptr};  // why the last start was refused
  std::function<const char *()> start_block_;
  std::recursive_mutex mu_;  // json() runs in the web server's task
};

}  // namespace redarc_rbus
}  // namespace esphome
