// Runs the load split and Step by step on a computer, against a made-up van and readings recorded
// from a real one. From the repository's root, with redarc_rbus.h standing empty in $T:
//   c++ -std=c++20 -Wall -Wextra -Werror -include tests/stub/hub.h -I tests/stub -I $T -o test
//     tests/load_split_test.cpp $T/load_split.cpp $T/load_steps.cpp && ./test tests/data/load_replay.txt
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <sstream>

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "load_split.h"

using namespace esphome;
using namespace esphome::redarc_rbus;

static int failed = 0;
#define CHECK(x) \
  do { \
    if (!(x)) { \
      printf("FAILED line %d: %s\n", __LINE__, #x); \
      failed++; \
    } \
  } while (0)
#define NEAR(a, b, by) \
  do { \
    const double va = (a), vb = (b); \
    if (!(std::fabs(va - vb) <= (by))) { \
      printf("FAILED line %d: %s is %.3f, not near %.3f\n", __LINE__, #a, va, vb); \
      failed++; \
    } \
  } while (0)

static uint8_t at(int m, int o) { return (m - 1) * SLOT_OUTPUTS + o - 1; }

struct LearnedV2 {
  uint32_t magic;
  float amps[48];
  uint16_t count[48];
};

// A van: what each output draws, the display link, and the modules' reports.
struct Van {
  RedarcRbus hub;
  RedarcRbusSwitch sw[48];
  sensor::Sensor volts, mixed;
  text_sensor::TextSensor split, always, others, module[4];
  sensor::Sensor always_amps;
  std::unique_ptr<LoadSplit> loads;
  bool on[48]{};
  float amps[48]{};
  bool stuck[48]{};  // its module ignores commands
  int lose[48]{};    // commands that never arrive
  int follows{-1};   // this output goes on and off by itself with any of "leads", when one of them changes
  uint32_t follow_ms{300}, every{500};  // how long after, and between readings
  bool led{false};
  uint32_t follow_at{0};
  std::set<int> leads;
  float open{0};     // what an open tap adds while a pump is on
  uint32_t lag[48]{};  // how long its module takes to act on one
  struct Late { uint32_t at; bool to, due; } late[48]{};
  uint32_t commanded[48]{};
  float base{2.1f}, noise{0.02f}, hand{0};
  std::mt19937 rng{7};
  std::map<int, int> sent;
  uint32_t ran{0};

  Van() {
    stub_flash.clear();
    stub_synced.clear();
    this->volts.state = 13.0f;
    this->hub.reported = [this](uint8_t m, uint8_t o) { return (int8_t) this->on[m * SLOT_OUTPUTS + o]; };
    for (int i = 0; i < 48; i++) {
      this->hub.outputs.push_back({&this->sw[i], (uint8_t) (i / SLOT_OUTPUTS), (uint8_t) (i % SLOT_OUTPUTS), nullptr});
      this->sw[i].hidden = true;
      this->sw[i].write = [this, i](bool to) {
        if (!this->hub.link)
          return false;
        this->sent[i]++;
        this->commanded[i] = stub_now;
        if (this->lose[i] > 0) {
          this->lose[i]--;
        } else if (!this->stuck[i]) {
          if (this->lag[i] != 0)
            this->late[i] = {stub_now + this->lag[i], to, true};
          else
            this->on[i] = to;
        }
        return true;
      };
    }
  }
  void use(int m, int o, float a, bool is_on, bool fridge = false) {
    const int i = at(m, o);
    this->sw[i].hidden = false;
    this->amps[i] = a;
    this->on[i] = is_on;
    if (fridge)
      this->hub.fridges.insert(i);
  }
  void boot() {
    this->loads.reset();
    for (auto &s : this->sw)
      s.reset();
    this->loads = std::make_unique<LoadSplit>();
    this->loads->set_hub(&this->hub);
    this->loads->set_voltage_sensor(&this->volts);
    this->loads->set_mixed_power_sensor(&this->mixed);
    this->loads->set_split_sensor(&this->split);
    this->loads->set_base_sensor(&this->always_amps);
    this->loads->set_always_sensor(&this->always);
    this->loads->set_others_sensor(&this->others);
    for (int m = 0; m < 4; m++)
      this->loads->set_module_sensor(m, &this->module[m]);
    this->loads->setup();
    this->report();
    this->led = std::any_of(this->leads.begin(), this->leads.end(), [this](int i) { return this->on[i]; });
  }
  // Every module says what its outputs are.
  void report() {
    for (int i = 0; i < 48; i++)
      if (!this->sw[i].hidden && (this->sw[i].fresh || this->sw[i].state != this->on[i]))
        this->sw[i].publish_state(this->on[i]);
  }
  float load() {
    float a = this->base + this->hand;
    for (int i = 0; i < 48; i++)
      if (this->on[i])
        a += this->amps[i];
    for (int i : this->leads)
      if (this->on[i]) {
        a += this->open;
        break;
      }
    std::normal_distribution<float> d(0, this->noise);
    return std::max(0.0f, a + d(this->rng));
  }
  void run(float seconds) {
    const int n = lround(seconds * 10);
    for (int k = 0; k < n; k++) {
      stub_now += 100;
      const uint32_t ran = this->ran += 100;
      for (int i = 0; i < 48; i++)
        if (this->late[i].due && (int32_t) (stub_now - this->late[i].at) >= 0) {
          this->late[i].due = false;
          this->on[i] = this->late[i].to;
        }
      if (this->follows >= 0) {
        bool any = false;
        for (int i : this->leads)
          any |= this->on[i];
        if (any != this->led) {
          this->led = any;
          this->follow_at = ran + this->follow_ms;
        }
        if (this->follow_at != 0 && ran >= this->follow_at) {
          this->follow_at = 0;
          if (this->on[this->follows] != any) {
            this->on[this->follows] = any;
            if (this->hub.link)
              this->sw[this->follows].publish_state(any);
          }
        }
      }
      if (this->hub.link && ran % this->every == 0)
        this->loads->on_raw(10000 + lround(this->load() * 10));
      if (this->hub.link && ran % 1000 == 0) {
        const int w = this->hub.watch_m * SLOT_OUTPUTS + this->hub.watch_o;
        if (this->hub.watch_m >= 0)
          this->hub.seen = this->on[w];
        // As the real one: for 10 s after a command, a report that says otherwise is ignored.
        for (int i = 0; i < 48; i++)
          if (!this->sw[i].hidden && this->sw[i].state != this->on[i] && stub_now - this->commanded[i] >= 10000)
            this->sw[i].publish_state(this->on[i]);
      }
      this->loads->loop();
    }
  }
  // Someone uses a switch.
  void tap(int m, int o, bool to) {
    const int i = at(m, o);
    this->on[i] = to;
    this->sw[i].publish_state(to);
  }
  void act(const char *a, const char *out = "", const char *val = "", const char *text = "") {
    this->loads->do_action(a, out, val, text);
  }
  std::string json() { return this->loads->json(true, true); }
  bool has(const char *s) { return this->json().find(s) != std::string::npos; }
  bool until(const char *s, float seconds) {
    for (float t = 0; t < seconds; t += 0.5f) {
      if (this->has(s))
        return true;
      this->run(0.5f);
    }
    printf("  waited for %s, got %s\n", s, this->json().c_str());
    return false;
  }
};

static float value(const std::string &s, const char *key) {
  const size_t i = (";" + s).find(std::string(";") + key + "=");
  return i == std::string::npos ? NAN : atof(s.c_str() + i + strlen(key) + 1);
}
static float learned(Van &v, const char *key) { return value(v.loads->learned_text(), key); }
// "a" (starting) or "s" (settled) of an output, from the page's JSON.
static float figure(Van &v, const char *key, const char *which) {
  const std::string j = v.json(), k = std::string("\"") + key + "\":{";
  const size_t i = j.find(k);
  if (i == std::string::npos)
    return NAN;
  const std::string part = j.substr(i, j.find('}', i) - i);
  const size_t f = part.find(std::string("\"") + which + "\":");
  return f == std::string::npos ? NAN : atof(part.c_str() + f + strlen(which) + 3);
}

// Starts again with only these measured, "own" for things without a switch. Everything else is as saved.
static void add(Van &v, const char *what) {
  const std::string j = v.json();
  auto word = [&](const char *key) {
    const size_t i = j.find(std::string("\"") + key + "\":\"");
    return i == std::string::npos ? std::string() : j.substr(i + strlen(key) + 4, j.find('"', i + strlen(key) + 4) - i - strlen(key) - 4);
  };
  std::string q;
  for (int i = 0; i < 48; i++) {
    char key[8];
    snprintf(key, sizeof(key), "%d.%d", i / 12 + 1, i % 12 + 1);
    const size_t at = j.find(std::string("\"") + key + "\":{\"c\":\"");
    if (at == std::string::npos)
      continue;
    const char c = j[at + strlen(key) + 9];
    const bool fridge = j.substr(at, j.find('}', at) - at).find("\"f\":1") != std::string::npos;
    q += std::string(key) + "=" + (c != 'n' ? c : fridge ? 'f' : 'm') + ";";
  }
  for (const char *k : {"power", "wifi", "pump"})
    if (!word(k).empty())
      q += std::string(k) + "=" + word(k) + ";";
  v.act("start", "", (q + "add=" + what).c_str());
}
// And on to the measuring: the owner has nothing else on, and the baseline is as it was, or is saved.
static void add_to(Van &v, const char *what) {
  add(v, what);
  CHECK(v.until("\"step\":\"hand_off\"", 90));
  v.act("next");
  CHECK(v.until("\"step\":\"base\"", 120) && v.until("\"ready\":1", 60));
  v.act(v.has("\"same\":1") ? "next" : "base");
  CHECK(!v.has("\"step\":\"base\""));
}

static void remember(float a, int m, int o) {
  static LearnedV2 l;
  if (stub_flash.count(fnv1_hash("redarc_load_learned2")) == 0)
    l = LearnedV2{};
  l.magic = 0x4C534C32;
  l.amps[at(m, o)] = a;
  l.count[at(m, o)] = 5;
  global_preferences->make_preference<LearnedV2>(fnv1_hash("redarc_load_learned2")).save(&l);
}
static void remember_base(float a) {
  struct {
    uint32_t magic;
    float amps;
  } b{0x4C534231, a};
  global_preferences->make_preference<int>(fnv1_hash("redarc_load_base")).save(&b);
}

static void all_back(Van &v);

// The recorded readings. 3.8 has its own battery, 3.6 is a fridge. The unit sees more readings than
// this has, so each one is held until the next.
static void replay(const char *path) {
  printf("Recorded readings\n");
  Van v;
  for (int o = 5; o <= 8; o++) {
    v.use(1, o, 0, false);
    remember(0.5f, 1, o);
  }
  v.use(2, 6, 0, false);
  v.use(2, 8, 0, false);
  v.use(3, 6, 0, false, true);
  v.use(3, 8, 0, false);
  remember(0.05f, 2, 6);
  remember(0.5f, 2, 8);
  remember(4.0f, 3, 6);
  remember_base(2.1f);
  v.boot();
  std::ifstream f(path);
  CHECK(f.good());
  std::string line;
  double load = -1;
  uint32_t next = stub_now;
  const uint32_t zero = stub_now;
  float high = 0, low = 99;
  while (std::getline(f, line)) {
    if (line[0] == '#')
      continue;
    std::istringstream is(line);
    double t;
    std::string kind;
    is >> t >> kind;
    const uint32_t when = zero + (uint32_t) lround(t * 1000);
    while ((int32_t) (when - next) > 0) {
      stub_now = next;
      if (load >= 0)
        v.loads->on_raw(10000 + (int) lround(load * 10));
      v.loads->loop();
      if (load >= 0) {
        const float b = value(v.split.state, "base");
        high = std::max(high, b);
        low = std::min(low, b);
      }
      next += 500;
    }
    stub_now = when;
    if (kind == "GAP") {
      load = -1;
    } else if (kind == "L") {
      is >> load;
    } else {
      std::string key, state;
      is >> key >> state;
      v.sw[at(key[0] - '0', atoi(key.c_str() + 2))].publish_state(state == "on");
    }
  }
  NEAR(figure(v, "3.8", "a"), 4.6, 0.3);
  NEAR(figure(v, "3.8", "s"), 2.6, 0.1);
  NEAR(learned(v, "3.8"), 2.6, 0.1);
  NEAR(learned(v, "3.6"), 4.0, 0.3);
  CHECK(low > 2.0 && high < 2.75);  // it was 5.6 with the fault
  NEAR(learned(v, "base"), 2.1, 0.06);
}

static void rules() {
  printf("Learning\n");
  Van v;
  v.use(1, 1, 2.0f, false);
  v.use(1, 2, 4.0f, false, true);
  remember(0.6f, 1, 1);
  v.boot();
  v.run(40);
  NEAR(learned(v, "base"), 2.1, 0.06);
  NEAR(learned(v, "1.1"), 0.6, 0.01);  // carried over
  v.tap(1, 1, true);
  v.run(4);
  CHECK(!std::isnan(value(v.split.state, "total")));
  v.run(16);
  NEAR(figure(v, "1.1", "a"), 2.0, 0.1);  // one clear reading replaces it
  CHECK(v.split.state.find("hold=1.1s") != std::string::npos);
  NEAR(learned(v, "base"), 2.1, 0.06);
  // On for a while it draws less. The drop is what it settles at.
  v.amps[at(1, 1)] = 1.4f;
  v.run(620);
  v.tap(1, 1, false);
  v.run(20);
  NEAR(figure(v, "1.1", "s"), 1.4, 0.1);
  NEAR(figure(v, "1.1", "a"), 2.0, 0.1);
  // It uses the starting figure at first, then the settled one, and the baseline moves again.
  v.amps[at(1, 1)] = 2.0f;
  v.tap(1, 1, true);
  v.run(60);
  NEAR(value(v.split.state, "1.1"), 2.0, 0.1);
  CHECK(v.split.state.find("hold=1.1n") != std::string::npos);
  v.amps[at(1, 1)] = 1.4f;
  v.run(620);
  NEAR(value(v.split.state, "1.1"), 1.4, 0.1);
  CHECK(v.split.state.find("hold=") == std::string::npos);
  // A drop far below the starting figure waits for a second.
  v.amps[at(1, 1)] = 0.1f;
  v.run(30);
  v.tap(1, 1, false);
  v.run(20);
  NEAR(figure(v, "1.1", "s"), 1.4, 0.1);
  for (int k = 0; k < 2; k++) {
    v.tap(1, 1, true);
    v.run(620);
    v.tap(1, 1, false);
    v.run(20);
  }
  NEAR(figure(v, "1.1", "s"), 0.1, 0.1);
  // A jumping load teaches nothing.
  v.act("forget");
  CHECK(std::isnan(learned(v, "base")));
  CHECK(std::isnan(learned(v, "1.1")));
  v.noise = 1.5f;
  v.amps[at(1, 1)] = 2.0f;
  v.run(30);
  v.tap(1, 1, true);
  v.run(20);
  v.tap(1, 1, false);
  v.run(20);
  CHECK(std::isnan(learned(v, "1.1")));
  CHECK(v.split.state.find("steady=1") == std::string::npos);
  // Without readings for a while there is no split, and the page works it out as before.
  v.hub.link = false;
  v.run(90);
  CHECK(v.split.state.empty());
}

// The parts add up to the total, with everything on and a load of its own battery filling.
static void parts() {
  printf("Split\n");
  Van v;
  v.use(1, 1, 1.0f, false);
  v.use(1, 2, 4.0f, false, true);
  v.use(1, 3, 2.6f, false);
  remember(1.0f, 1, 1);
  remember(4.0f, 1, 2);
  v.boot();
  v.run(40);
  v.act("choice", "1.3", "b");
  v.amps[at(1, 3)] = 4.6f;
  v.tap(1, 3, true);
  v.run(60);
  v.amps[at(1, 3)] = 2.6f;
  v.run(620);
  v.tap(1, 3, false);
  v.run(60);
  NEAR(figure(v, "1.3", "a"), 4.6, 0.1);
  NEAR(figure(v, "1.3", "s"), 2.6, 0.1);
  // Filling: the extra is its own, not mixed.
  v.amps[at(1, 3)] = 4.6f;
  v.tap(1, 3, true);
  v.run(1200);
  NEAR(value(v.split.state, "1.3"), 4.6, 0.15);
  NEAR(value(v.split.state, "mixed"), 2.1, 0.1);
  v.tap(1, 1, true);
  v.tap(1, 2, true);
  v.run(60);
  const std::string s = v.split.state;
  NEAR(value(s, "1.1") + value(s, "1.2") + value(s, "1.3") + value(s, "mixed"), value(s, "total"), 0.03);
  v.tap(1, 1, false);
  v.tap(1, 2, false);
  // Full. After that, extra draw is mixed.
  v.amps[at(1, 3)] = 2.6f;
  v.run(60);
  v.hand = 1.5f;
  v.run(60);
  NEAR(value(v.split.state, "1.3"), 2.6, 0.1);
  NEAR(value(v.split.state, "mixed"), 3.6, 0.15);
}

static const char *const CHOICES = "1.1=f;1.2=m;1.3=m;1.4=b;1.5=k;1.6=l;1.7=m;power=1.5;wifi=none";
static void fit(Van &v) {
  v.use(1, 1, 4.0f, true);  // a fridge with a name that doesn't say so
  v.use(1, 2, 1.2f, true);
  v.use(1, 3, 0.6f, false);
  v.use(1, 4, 2.6f, true);
  v.use(1, 5, 0.3f, true);
  v.use(1, 6, 9.0f, false);
  v.use(1, 7, 0.0f, false);  // draws nothing
  remember(0.3f, 1, 5);
  v.boot();
  v.run(60);
}

static void step_by_step() {
  printf("Step by step\n");
  Van v;
  fit(v);
  auto refused = [&](const char *choices, const char *why) {
    v.act("start", "", choices);
    if (!v.has((std::string("\"refused\":\"") + why + "\"").c_str()) || v.loads->steps_busy()) {
      printf("FAILED: %s should be refused for %s\n", choices, why);
      failed++;
    }
  };
  refused("1.1=f;1.2=m;power=none;wifi=none", "choices");
  refused("1.1=f;1.2=m;1.3=m;1.4=b;1.5=k;1.6=l;1.7=m;power=1.2;wifi=none", "power");
  refused("1.1=f;1.2=m;1.3=m;1.4=b;1.5=k;1.6=l;1.7=m;power=none", "wifi");
  v.hub.master = "off";
  refused(CHOICES, "master");
  v.hub.master = "on";
  v.hub.block = "storage_mode";
  refused(CHOICES, "storage_mode");
  v.hub.block = nullptr;
  v.hub.held = true;
  refused(CHOICES, "not_reported");
  v.hub.held = false;
  v.loads->set_start_block([]() { return "storage_profile"; });
  refused(CHOICES, "storage_profile");
  v.loads->set_start_block([]() -> const char * { return nullptr; });
  CHECK(v.sent.empty());
  CHECK(!v.hub.holding);

  v.act("start", "", CHOICES);
  CHECK(v.loads->steps_busy());
  CHECK(v.hub.holding);
  CHECK(v.until("\"step\":\"hand_off\"", 60));
  CHECK(!v.on[at(1, 1)] && !v.on[at(1, 2)] && v.on[at(1, 4)] && v.on[at(1, 5)] && !v.on[at(1, 6)]);
  CHECK(v.split.state.find("test=1;") != std::string::npos);
  CHECK(v.split.state.find("fridge=") == std::string::npos && !v.on[at(1, 1)]);
  // A heater with no switch goes off and cools down.
  v.hand = 1.35f;
  CHECK(v.until("\"ready\":1", 60));
  v.run(15);
  v.act("heater", "", "", "Heater");
  v.hand = 0;
  v.run(20);
  v.act("next");
  CHECK(v.has("{\"name\":\"Heater\",\"r\":\"o\",\"a\":1.3"));
  v.act("next");
  CHECK(v.until("\"step\":\"base\"", 120));
  NEAR(figure(v, "1.4", "s"), 2.6, 0.05);
  CHECK(!v.on[at(1, 4)]);
  CHECK(v.until("\"ready\":1", 60));
  v.act("base", "", "", "Router\nFan \"quiet\"\n");
  NEAR(learned(v, "base"), 2.1, 0.03);  // less the 0.3 A of the switch left on
  CHECK(v.has("\"base_saved\":1"));
  CHECK(v.has("{\"name\":\"Fan \\\"quiet\\\"\",\"always\":1}"));
  CHECK(v.until("\"step\":\"hand\"", 400));
  NEAR(figure(v, "1.2", "a"), 1.2, 0.05);
  NEAR(figure(v, "1.3", "a"), 0.6, 0.05);
  CHECK(v.has("{\"o\":\"1.7\",\"r\":\"s\""));
  CHECK(v.has("\"1.2\":{\"c\":\"m\",\"a\":1.") && v.has("\"m\":1"));
  // One without a switch.
  v.act("item", "", "goes", "Roof fan");
  CHECK(v.until("\"ready\":1", 60));
  v.hand = 0.4f;
  v.act("next");
  CHECK(v.until("\"step\":\"hand_back\"", 60));
  v.hand = 0;
  v.act("next");
  CHECK(v.until("\"step\":\"hand\"", 60));
  CHECK(v.has("{\"name\":\"Roof fan\",\"a\":0.4") || v.has("{\"name\":\"Roof fan\",\"a\":0.3"));
  v.act("next");
  CHECK(v.until("\"step\":\"done\"", 60));
  CHECK(v.on[at(1, 1)] && v.on[at(1, 2)] && !v.on[at(1, 3)] && v.on[at(1, 4)] && v.on[at(1, 5)] && !v.on[at(1, 6)]);
  CHECK(v.sent.count(at(1, 5)) == 0 && v.sent.count(at(1, 6)) == 0);
  CHECK(!v.hub.holding && !v.loads->steps_busy());
  // Names are left out for anyone who may not see them.
  CHECK(v.loads->json(false, false).find("Router") == std::string::npos);
  CHECK(v.loads->json(false, false).find("Roof fan") == std::string::npos);
  v.act("close");
  v.run(1);
  CHECK(!v.has("\"test\""));
  // Kept through a restart, and through learning again.
  v.boot();
  v.act("forget");
  NEAR(learned(v, "base"), 2.1, 0.03);
  NEAR(figure(v, "1.2", "a"), 1.2, 0.05);
  CHECK(v.has("Router"));
  CHECK(learned(v, "1.1") != learned(v, "1.1") || learned(v, "1.1") > 0);
  // Results that disagree don't change a measured figure. The owner is asked.
  v.amps[at(1, 2)] = 2.4f;
  for (int k = 0; k < 4; k++) {
    v.tap(1, 2, false);
    v.run(30);
    v.tap(1, 2, true);
    v.run(30);
  }
  NEAR(figure(v, "1.2", "a"), 1.2, 0.05);
  CHECK(v.has("\"now\":2.4") || v.has("\"now\":2.3"));
  v.act("use", "1.2");
  NEAR(figure(v, "1.2", "a"), 2.4, 0.1);
  CHECK(!v.has("\"now\":"));
  // Skipped, and put back.
  add_to(v, "1.3");
  CHECK(v.until("\"adds\":0.", 90));
  v.act("skip");
  CHECK(v.until("\"step\":\"done\"", 90));
  CHECK(v.has("\"r\":\"k\"") && !v.on[at(1, 3)]);
  // One item again. Everything goes off for it, and the baseline is as it was saved.
  v.run(30);
  v.amps[at(1, 3)] = 0.8f;
  const float was = figure(v, "1.2", "a");
  add(v, "1.3");
  CHECK(v.loads->steps_busy());
  CHECK(v.until("\"step\":\"hand_off\"", 60));
  CHECK(!v.on[at(1, 1)] && !v.on[at(1, 2)] && !v.on[at(1, 4)] && v.on[at(1, 5)]);
  v.act("next");
  CHECK(v.until("\"same\":1", 90) && v.has("\"adding\":1"));
  v.act("next");
  CHECK(v.until("\"step\":\"done\"", 200));
  NEAR(figure(v, "1.3", "a"), 0.8, 0.1);
  CHECK(figure(v, "1.2", "a") == was);
  all_back(v);
  // And forgotten on its own.
  v.act("forget", "1.3");
  CHECK(std::isnan(figure(v, "1.3", "a")) && figure(v, "1.2", "a") == was && v.has("\"1.3\":{\"c\":\"m\""));
  v.act("forget", "", "all");
  CHECK(std::isnan(figure(v, "1.3", "a")));
}

static void to_items(Van &v) {
  fit(v);
  v.act("start", "", CHOICES);
  CHECK(v.until("\"step\":\"hand_off\"", 60));
  v.act("next");
  CHECK(v.until("\"step\":\"base\"", 120));
  CHECK(v.until("\"ready\":1", 60));
  v.act("base");
  CHECK(v.until("\"stage\":\"running\"", 60));
}
static void all_back(Van &v) {
  CHECK(v.on[at(1, 1)] && v.on[at(1, 2)] && !v.on[at(1, 3)] && v.on[at(1, 4)] && v.on[at(1, 5)]);
  CHECK(!v.hub.holding && !v.loads->steps_busy());
}

static void ends() {
  printf("Stopping\n");
  {
    Van v;
    to_items(v);
    v.act("stop");
    CHECK(v.until("\"step\":\"done\"", 60));
    all_back(v);
  }
  {
    Van v;  // the time runs out while it waits for the owner
    fit(v);
    v.act("start", "", CHOICES);
    v.run(1795);
    CHECK(!v.on[at(1, 1)]);
    v.run(30);
    CHECK(v.has("\"why\":\"time\""));
    all_back(v);
  }
  {
    Van v;  // the link drops with an item on, and comes back
    to_items(v);
    v.tap(1, 3, false);
    v.hub.link = false;
    v.run(120);
    CHECK(v.has("\"waiting\":\"link\""));
    CHECK(v.hub.holding);
    v.hub.link = true;
    CHECK(v.until("\"step\":\"done\"", 60));
    all_back(v);
  }
  {
    Van v;  // it comes back much later: it all goes back on by itself
    to_items(v);
    v.hub.link = false;
    v.run(3000);
    v.hub.link = true;
    CHECK(v.until("\"step\":\"done\"", 60));
    all_back(v);
  }
  {
    Van v;  // the unit restarts
    to_items(v);
    const bool measuring = v.on[at(1, 2)];
    CHECK(measuring);
    v.boot();
    CHECK(v.loads->steps_busy() && v.hub.holding);
    v.run(60);
    CHECK(v.on[at(1, 1)]);
    CHECK(v.until("\"step\":\"done\"", 60));
    all_back(v);
    v.boot();
    CHECK(!v.loads->steps_busy());
  }
  {
    Van v;  // master power goes off: nothing is sent until it is back
    to_items(v);
    v.hub.master = "off";
    v.run(5);
    v.sent.clear();
    v.run(60);
    CHECK(v.sent.empty());
    CHECK(v.has("\"waiting\":\"master\""));
    v.hub.master = "on";
    CHECK(v.until("\"step\":\"done\"", 60));
    all_back(v);
  }
  {
    Van v;  // the fridge's module doesn't answer at first
    to_items(v);
    v.stuck[at(1, 1)] = true;
    v.act("stop");
    v.run(90);
    CHECK(!v.on[at(1, 1)] && v.loads->steps_busy());
    v.stuck[at(1, 1)] = false;
    CHECK(v.until("\"step\":\"done\"", 60));
    all_back(v);
  }
  {
    Van v;  // someone turns on another switch: it stays on, and the item is measured again
    to_items(v);
    v.run(10);
    v.tap(1, 6, true);
    v.run(90);
    CHECK(v.on[at(1, 6)]);
    CHECK(v.until("\"step\":\"hand\"", 400));
    NEAR(figure(v, "1.2", "a"), 1.2, 0.06);
    v.act("next");
    CHECK(v.until("\"step\":\"done\"", 60));
    CHECK(v.on[at(1, 6)]);
    all_back(v);
  }
}

// The link is a radio: commands get lost, arrive late, or meet a module that doesn't answer.
static void bad_link() {
  printf("Bad link\n");
  {
    Van v;  // one fridge never answers: the other and the rest go on, and the first is still tried
    fit(v);
    v.use(1, 8, 3.0f, true);
    v.boot();
    v.run(60);
    v.act("start", "", (std::string(CHOICES) + ";1.8=f").c_str());
    CHECK(v.until("\"step\":\"hand_off\"", 60));
    v.stuck[at(1, 1)] = true;
    v.act("stop");
    v.run(60);
    CHECK(!v.on[at(1, 1)] && v.on[at(1, 8)] && v.on[at(1, 2)] && v.on[at(1, 4)]);
    int missing = 0;
    for (int k = 0; k < 600; k++) {
      v.run(0.5f);
    }
    CHECK(missing == 0);
    v.stuck[at(1, 1)] = false;
    CHECK(v.until("\"step\":\"done\"", 60));
    all_back(v);
    CHECK(v.on[at(1, 8)]);
  }
  for (uint32_t lag : {500u, 2000u, 6000u, 9000u}) {
    Van v;  // the fridge's off is slow, and the first on is lost
    fit(v);
    v.lag[at(1, 1)] = lag;
    v.act("start", "", CHOICES);
    v.run(0.3f);
    CHECK(v.sent[at(1, 1)] == 1);
    v.lag[at(1, 1)] = 0;
    v.lose[at(1, 1)] = 1;
    v.act("stop");
    CHECK(v.until("\"step\":\"done\"", 120));
    all_back(v);
  }
  for (int o : {1, 2, 4}) {
    for (int lost = 1; lost <= 3; lost++) {
      Van v;  // the link dies while one of them is put back, and its commands are lost
      to_items(v);
      v.lose[at(1, o)] = lost;
      v.act("stop");
      for (int k = 0; k < 400 && v.lose[at(1, o)] == lost; k++)
        v.run(0.1f);
      v.hub.link = false;
      v.run(30);
      v.hub.link = true;
      CHECK(v.until("\"step\":\"done\"", 120));
      all_back(v);
    }
  }
  {
    Van v;  // stopped while the item is going off, and that is lost
    fit(v);
    v.act("choice", "1.3", "m");
    add(v, "1.3");
    CHECK(!v.loads->steps_busy());  // nobody has said what powers the unit
    CHECK(v.has("\"refused\":\"power\""));
    v.act("feeds", "1.5", "power");
    v.act("feeds", "", "wifi");
    add_to(v, "1.3");
    CHECK(v.until("\"stage\":\"running\"", 60));
    v.lose[at(1, 3)] = 2;
    CHECK(v.until("\"stage\":\"going_off\"", 60));
    v.act("stop");
    CHECK(v.until("\"step\":\"done\"", 60));
    CHECK(!v.on[at(1, 3)]);
  }
  {
    Van v;  // it doesn't go off for a while: the owner is told, and it goes off once it can
    to_items(v);
    CHECK(v.until("\"stage\":\"settling\"", 60));
    CHECK(v.until("\"item\":\"1.3\"", 60));
    CHECK(v.until("\"stage\":\"running\"", 60));
    v.stuck[at(1, 3)] = true;
    CHECK(v.until("\"why\":\"switch\"", 60));
    v.stuck[at(1, 3)] = false;
    CHECK(v.until("\"step\":\"done\"", 60));
    all_back(v);
    CHECK(v.has("{\"o\":\"1.3\",\"r\":\"x\"}"));
  }
  {
    Van v;  // it never does: the fridge goes on all the same
    to_items(v);
    v.stuck[at(1, 2)] = true;
    v.act("stop");
    CHECK(v.until("\"step\":\"done\"", 200));
    CHECK(v.on[at(1, 1)] && v.on[at(1, 4)]);
  }
}

static bool says(const Van &v, const char *what) { return v.split.state.find(what) != std::string::npos; }

// Whatever can't be put back is said until it is right, or someone has seen it.
static void left() {
  printf("Not put back\n");
  {
    Van v;  // its fuse trips each time it goes on
    to_items(v);
    v.act("stop");
    int on = 0;
    for (int k = 0; k < 900; k++) {
      v.run(0.1f);
      if (v.on[at(1, 4)] && ++on >= 30) {
        v.on[at(1, 4)] = false;
        on = 0;
      }
    }
    CHECK(v.has("{\"o\":\"1.4\",\"r\":\"r\"}"));
    CHECK(v.has("\"left_off\":[\"1.4\"]") && !says(v, "left_"));
    v.run(3700);  // the results have gone by now
    CHECK(!v.has("\"test\""));
    v.boot();
    v.run(30);
    CHECK(v.has("\"left_off\":[\"1.4\"]"));
    v.tap(1, 4, true);
    v.run(5);
    CHECK(!v.has("\"left_off"));
  }
  {
    Van v;  // the measured one won't go off, and a refused start keeps the results
    to_items(v);
    CHECK(v.until("\"item\":\"1.3\"", 90));
    CHECK(v.until("\"stage\":\"running\"", 60));
    v.run(3);
    v.stuck[at(1, 3)] = true;
    v.act("stop");
    CHECK(v.until("\"step\":\"done\"", 200));
    v.run(3);
    CHECK(v.has("\"left_on\":[\"1.3\"]"));
    v.act("start", "", "x=y");
    CHECK(v.has("\"refused\"") && v.has("{\"o\":\"1.3\",\"r\":\"x\"}"));
    v.act("seen");
    v.run(3);
    CHECK(!v.has("\"left_on"));
  }
  for (const char *why : {"storage_mode", "master"}) {
    for (float late : {0.0f, 3.0f}) {
      Van v;  // the system turns everything off, maybe before it says why
      to_items(v);
      v.run(14);
      auto set = [&](bool off) {
        if (*why == 's')
          v.hub.block = off ? why : nullptr;
        else
          v.hub.master = off ? "off" : "on";
      };
      if (late == 0)
        set(true);
      for (int o : {1, 2, 3, 4, 5})
        if (v.on[at(1, o)])
          v.tap(1, o, false);
      v.run(late);
      set(true);
      v.run(60);
      set(false);
      CHECK(v.until("\"step\":\"done\"", 120));
      CHECK(v.on[at(1, 1)] && v.on[at(1, 2)] && v.on[at(1, 4)]);
    }
  }
  {
    Van v;  // the link goes once it has begun to put things back, for hours
    to_items(v);
    v.act("stop");
    v.run(0.5f);
    v.hub.link = false;
    v.run(36000);
    v.hub.link = true;
    CHECK(v.until("\"step\":\"done\"", 60));
    all_back(v);
    // A new module can move the places, so what powers the unit is asked again.
    CHECK(v.has("\"power\""));
    v.hub.modules++;  // one more after them doesn't
    v.boot();
    CHECK(v.has("\"power\""));
    v.hub.layout++;
    v.boot();
    CHECK(!v.has("\"power\""));
  }
  {
    Van v;  // stuck on, and after
    to_items(v);
    CHECK(v.until("\"item\":\"1.3\"", 90));
    CHECK(v.until("\"stage\":\"running\"", 60));
    v.run(3);
    v.stuck[at(1, 3)] = true;
    v.hub.link = false;
    v.run(3000);
    v.hub.link = true;
    CHECK(v.until("\"step\":\"done\"", 200));
    CHECK(v.on[at(1, 1)] && v.on[at(1, 2)] && v.on[at(1, 4)]);
    v.run(12);
    CHECK(v.has("\"left_on\":[\"1.3\"]") && !v.has("\"left_off"));
    // Off only while master power is.
    v.hub.master = "off";
    v.tap(1, 3, false);
    v.run(30);
    v.hub.master = "on";
    v.run(5);
    v.tap(1, 3, true);
    v.run(30);
    CHECK(v.has("\"left_on\":[\"1.3\"]"));
    v.act("seen");
    CHECK(!v.has("\"left_on"));
  }
  for (float late : {0.0f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f}) {
    Van v;  // a module turns the measured one back on when master power returns
    to_items(v);
    CHECK(v.until("\"item\":\"1.3\"", 90));
    CHECK(v.until("\"stage\":\"running\"", 60));
    v.run(3);
    v.hub.master = "off";
    v.tap(1, 3, false);
    v.run(30);
    v.hub.master = "on";
    v.run(late);
    v.tap(1, 3, true);
    CHECK(v.until("\"step\":\"done\"", 200));
    CHECK(!v.on[at(1, 3)]);
  }
}

static void refusals() {
  printf("Refusing\n");
  Van v;
  fit(v);
  v.hub.reading = true;
  v.act("start", "", CHOICES);
  CHECK(v.has("\"refused\":\"not_reported\"") && v.sent.empty());
  v.hub.reading = false;
  stub_preferences.full = true;
  v.act("start", "", CHOICES);
  CHECK(v.has("\"refused\":\"flash\"") && v.sent.empty() && !v.hub.holding);
  stub_preferences.full = false;
  v.boot();
  CHECK(!v.loads->steps_busy());
  v.run(60);
  // What powers the unit stays on, however it is asked.
  CHECK(v.has("\"power\":\"1.5\",\"wifi\":\"none\""));
  v.act("choice", "1.5", "m");
  CHECK(v.has("\"refused\":\"power\"") && v.has("\"1.5\":{\"c\":\"k\""));
  add(v, "1.5");
  CHECK(!v.loads->steps_busy() && v.sent.empty());
  v.act("forget", "", "all");
  CHECK(v.has("\"power\":\"1.5\""));
  // A tap sent twice doesn't skip a step.
  v.act("start", "", CHOICES);
  CHECK(v.until("\"step\":\"hand_off\"", 60));
  v.act("next", "", "hand_off");
  CHECK(v.until("\"step\":\"base\"", 120));
  v.act("next", "", "hand_off");
  CHECK(v.has("\"step\":\"base\""));
  v.act("stop");
  CHECK(v.until("\"step\":\"done\"", 60));
  // Long names are cut on arrival.
  CHECK(LoadSplit::clean_name(std::string(800, 'x')).size() == 24);
}

// What Home Assistant gets.
static void figures() {
  printf("Figures\n");
  Van v;
  to_items(v);
  v.act("stop");
  CHECK(v.until("\"step\":\"done\"", 120));
  v.act("name", "", "always", "Router");
  v.act("name", "", "always", "Cameras");
  v.act("name", "", "", "Heater");
  v.run(70);
  CHECK(v.always.state.find("Router, Cameras") != std::string::npos);
  CHECK(v.others.state.find("Heater") != std::string::npos);
  CHECK(!std::isnan(v.always_amps.state));
  CHECK(!v.module[0].is_internal() && v.module[1].is_internal() && !v.module[1].has_state());
  CHECK(v.module[0].state.find("4=2.60m") != std::string::npos);
  printf("  %s | %s | %.2f | %s\n", v.always.state.c_str(), v.others.state.c_str(), v.always_amps.state,
         v.module[0].state.c_str());
  CHECK(LoadSplit::clean_name("Caf\xC3\xA9 \xFF\xED\xA0\x80\n\xF0\x9F\x9A\x90\xE2\x82") == "Caf\xC3\xA9 \xF0\x9F\x9A\x90");
  const int sent = v.always.sent;  // only when they change
  v.run(300);
  CHECK(v.always.sent == sent);
  // Home Assistant takes 255 bytes.
  for (int i = 0; i < 24; i++)
    v.act("name", "", "always", (std::to_string(10 + i) + " has a name of 24 bytes").c_str());
  v.run(70);
  CHECK(v.always.state.size() <= 255 && v.always.state.find(" more") != std::string::npos);
}

// What people and the system switch while it runs.
static void others_switch() {
  printf("Switched by others\n");
  auto items = [](Van &v, const char *item) {
    CHECK(v.until("\"step\":\"hand_off\"", 60));
    v.act("next");
    CHECK(v.until("\"step\":\"base\"", 120) && v.until("\"ready\":1", 60));
    v.act("base");
    CHECK(v.until((std::string("\"item\":\"") + item + "\"").c_str(), 200) && v.until("\"stage\":\"running\"", 60));
    v.run(5);
  };
  for (const bool again : {false, true}) {
    Van v;  // off a moment after another that Openarc turned off: that could be a link, so it goes back
            // on. Off later: off again when it stops there
    fit(v);
    v.act("start", "", CHOICES);
    v.run(again ? 20 : 0.5f);
    if (again) {
      v.tap(1, 2, true);
      v.run(15);
    }
    v.tap(1, 2, false);
    items(v, "1.2");
    v.act("stop");
    v.run(120);
    CHECK(!v.loads->steps_busy() && v.on[at(1, 2)] == !again && v.on[at(1, 4)] && !v.has("\"left_"));
  }
  for (const bool storage : {false, true}) {
    Van v;  // left while the system holds it all off
    fit(v);
    v.act("start", "", CHOICES);
    items(v, "1.3");
    storage ? (void) (v.hub.block = "storage_mode") : (void) (v.hub.master = "off");
    v.tap(1, 3, false);
    v.run(20);
    v.act("leave");
    v.run(12);
    v.hub.block = nullptr;
    v.hub.master = "on";
    v.tap(1, 3, true);
    v.run(40);
    CHECK(v.has("\"left_on\":[\"1.3\"]"));
    v.tap(1, 3, false);
    v.run(40);
    CHECK(!v.has("\"left_on"));
  }
  {
    Van v;  // off a little before the news of why
    fit(v);
    v.act("start", "", CHOICES);
    items(v, "1.3");
    v.stuck[at(1, 3)] = true;
    v.act("stop");
    CHECK(v.until("\"step\":\"done\"", 200));
    v.tap(1, 3, false);
    v.run(5);
    v.hub.master = "off";
    v.run(60);
    v.hub.master = "on";
    v.tap(1, 3, true);
    v.run(40);
    CHECK(v.has("\"left_on\":[\"1.3\"]"));
  }
  {
    Van v;  // keeps being switched
    fit(v);
    v.act("start", "", CHOICES);
    items(v, "1.3");
    v.act("stop");
    for (int i = 0; i < 60; i++) {
      v.run(10);
      v.tap(1, 2, !v.on[at(1, 2)]);
    }
    CHECK(!v.loads->steps_busy() && !v.hub.holding);
  }
  auto off = [](Van &v, bool *was) {
    for (int i = 0; i < 48; i++) {
      was[i] = v.on[i];
      if (v.on[i])
        v.tap(1 + i / 12, 1 + i % 12, false);
    }
  };
  auto back = [](Van &v, const bool *was) {
    v.hub.block = nullptr;
    v.hub.master = "on";
    for (int i = 0; i < 48; i++)
      if (was[i])
        v.tap(1 + i / 12, 1 + i % 12, true);
  };
  bool was[48];
  for (int late : {0, 1, 3}) {
    Van v;  // turned on by someone well before master power goes off, and its news a little later
    fit(v);
    v.act("start", "", CHOICES);
    items(v, "1.7");
    v.tap(1, 3, true);
    v.run(40);
    off(v, was);
    v.run(late);
    v.hub.master = "off";
    v.run(30);
    back(v, was);
    v.run(90);
    CHECK(!v.loads->steps_busy() && v.on[at(1, 3)] && v.on[at(1, 2)]);
  }
  for (const bool restart : {false, true}) {
    Van v;  // turned on by someone while it settles
    fit(v);
    v.act("start", "", CHOICES);
    items(v, "1.3");
    CHECK(v.until("\"stage\":\"settling\"", 60));
    v.run(11);
    v.tap(1, 3, true);
    v.run(2);
    restart ? v.boot() : v.act("stop");
    v.run(120);
    CHECK(!v.loads->steps_busy() && v.on[at(1, 3)]);
  }
  for (int down : {100, 400, 1200}) {
    Van v;  // Storage mode went on while the display was away, and its news comes last
    fit(v);
    v.act("choice", "1.3", "m");
    v.act("feeds", "1.5", "power");
    v.act("feeds", "", "wifi");
    add_to(v, "1.3");
    CHECK(v.until("\"stage\":\"running\"", 120));
    v.run(5);
    v.hub.link = false;
    v.run(down);
    for (int i = 0; i < 48; i++) {
      was[i] = v.on[i];
      v.on[i] = false;
    }
    v.hub.link = true;
    v.report();
    v.run(1);
    v.hub.block = "storage_mode";
    v.run(60);
    back(v, was);
    v.run(90);
    CHECK(!v.on[at(1, 3)] || v.has("\"left_on\":[\"1.3\"]"));
  }
  for (int late : {3, 12, 14}) {
    Van v;  // the system turns the one to measure off as it starts
    fit(v);
    v.act("choice", "1.2", "m");
    v.act("feeds", "1.5", "power");
    v.act("feeds", "", "wifi");
    add(v, "1.2");
    off(v, was);
    v.run(late);
    v.hub.master = "off";
    v.run(60);
    back(v, was);
    v.run(90);
    CHECK(!v.loads->steps_busy() && (v.on[at(1, 2)] || v.has("\"left_off\":[\"1.2\"]")));
  }
}

// As in a real van: three pumps, and an output with nothing on it that comes on with any of them.
static const char *const PUMPS = "1.1=f;2.1=k;2.2=l;2.3=p;2.4=p;2.5=m;pump=each;power=2.1;wifi=none";
static void pump_van(Van &v) {
  v.use(1, 1, 4.5f, true, true);
  v.use(2, 1, 0.0f, true);
  v.use(2, 2, 0.0f, false);
  v.use(2, 3, 0.55f, false);
  v.use(2, 4, 0.0f, false);  // draws nothing on standby
  v.use(2, 5, 0.55f, false);  // a pump the owner set to Measure
  v.follows = at(2, 2);
  v.leads = {at(2, 3), at(2, 4), at(2, 5)};
  remember(4.5f, 1, 1);
  remember(0.0f, 2, 1);
  v.boot();
  v.run(60);
}
static void to_pumps(Van &v) {
  pump_van(v);
  v.act("start", "", PUMPS);
  CHECK(v.until("\"step\":\"hand_off\"", 60));
  v.act("next");
  CHECK(v.until("\"step\":\"base\"", 120) && v.until("\"ready\":1", 60));
  v.act("base");
  CHECK(v.until("\"step\":\"pump_on\"", 400));
}
static void open_tap(Van &v, float amps) {
  CHECK(v.until("\"ready\":1", 60));
  v.open = amps;
  v.act("next", "", "pump_on");
  CHECK(v.has("\"step\":\"pump_run\""));
  CHECK(v.until("\"step\":\"pump_back\"", 60));
  v.open = 0;
  v.act("next", "", "pump_back");
}
static void pumps() {
  printf("Water pumps\n");
  {
    Van v;
    to_pumps(v);
    // Once each, as the output that follows is part of it.
    CHECK(v.sent[at(2, 3)] == 3 && v.sent[at(2, 4)] == 2 && v.sent[at(2, 5)] == 2);
    CHECK(v.sent.count(at(2, 2)) == 0);
    NEAR(figure(v, "2.3", "a"), 0.55, 0.05);
    NEAR(figure(v, "2.5", "a"), 0.55, 0.05);
    CHECK(v.has("{\"o\":\"2.3\",\"r\":\"o\",\"w\":\"2.2\"") && v.has("{\"o\":\"2.4\",\"r\":\"s\""));
    CHECK(v.has("\"2.2\":{\"c\":\"l\",\"w\":1}"));
    open_tap(v, 5.0f);
    CHECK(v.until("\"item\":\"2.4\"", 120) && v.until("\"step\":\"pump_on\"", 60));
    CHECK(!v.on[at(2, 3)]);
    NEAR(figure(v, "2.3", "p"), 5.55, 0.1);
    CHECK(std::isnan(figure(v, "2.4", "p")));  // nothing is copied to another pump
    v.act("skip");
    CHECK(v.until("\"step\":\"hand\"", 60));
    CHECK(v.has("{\"o\":\"2.3\",\"r\":\"o\",\"p\":1") && v.has("{\"o\":\"2.4\",\"r\":\"k\",\"p\":1}"));
    v.act("next");
    CHECK(v.until("\"step\":\"done\"", 90));
    CHECK(v.on[at(1, 1)] && !v.on[at(2, 2)] && !v.on[at(2, 3)] && !v.on[at(2, 4)] && !v.on[at(2, 5)]);
    v.act("close");
    v.run(70);
    CHECK(v.module[1].state.find("3=0.5") != std::string::npos && v.module[1].state.find("-5.5") != std::string::npos);
    // The fridge runs on. A tap opens and closes.
    auto part = [&](const char *k) { return value(v.split.state, k); };
    v.tap(2, 3, true);
    v.run(60);
    NEAR(part("2.3"), 0.55, 0.1);
    NEAR(part("1.1"), 4.5, 0.2);
    CHECK(std::isnan(part("2.2")));
    v.amps[at(1, 1)] = 0;  // its compressor rests
    v.run(60);
    NEAR(part("2.3"), 0.55, 0.1);
    NEAR(part("1.1"), 0, 0.15);
    v.open = 5.0f;
    v.run(50);
    NEAR(part("2.3"), 5.55, 0.3);
    NEAR(part("1.1"), 0, 0.2);
    v.open = 0;
    v.run(8);
    CHECK(part("1.1") < 0.5f);
    v.run(50);
    NEAR(part("2.3"), 0.55, 0.1);
    v.amps[at(1, 1)] = 4.5f;
    v.run(60);
    v.open = 5.0f;
    v.run(50);
    NEAR(part("2.3"), 5.55, 0.3);
    NEAR(part("1.1"), 4.5, 0.3);
    v.open = 0;
    v.run(60);
    NEAR(part("2.3"), 0.55, 0.1);
    NEAR(part("1.1"), 4.5, 0.2);
    // Something else that comes on isn't the pump, fridge or no fridge.
    v.tap(1, 1, false);
    v.run(60);
    v.hand = 1.0f;
    v.run(50);
    NEAR(part("2.3"), 0.55, 0.1);
    v.hand = 0;
    v.run(50);
    // A measured pump isn't learned again, and one set to Measure is, with its linked output.
    for (int k = 0; k < 4; k++) {
      v.open = 5.0f;
      v.tap(2, 3, false);
      v.run(40);
      v.tap(2, 3, true);
      v.run(40);
    }
    CHECK(!v.has("\"now\":"));
    NEAR(figure(v, "2.3", "a"), 0.55, 0.05);
    v.open = 0;
    v.tap(2, 3, false);
    v.run(40);
    v.act("forget");
    NEAR(figure(v, "2.3", "p"), 5.55, 0.1);
    v.boot();
    NEAR(figure(v, "2.3", "p"), 5.55, 0.1);
    // One pump again on its own.
    v.run(30);
    add_to(v, "2.4");
    CHECK(v.until("\"step\":\"pump_on\"", 120));
    open_tap(v, 3.0f);
    CHECK(v.until("\"step\":\"done\"", 120));
    NEAR(figure(v, "2.4", "p"), 3.0, 0.1);
    CHECK(!v.on[at(2, 4)]);
    v.act("close");
    v.act("forget", "", "all");
    CHECK(std::isnan(figure(v, "2.3", "p")) && !v.has("\"w\":1"));
  }
  {
    Van v;  // quick learn with linked outputs, in either order
    pump_van(v);
    v.act("start", "", PUMPS);
    CHECK(v.until("\"step\":\"hand_off\"", 60));
    v.act("next");
    CHECK(v.until("\"step\":\"base\"", 120) && v.until("\"ready\":1", 60));
    v.act("base");
    CHECK(v.until("\"step\":\"pump_on\"", 400));
    v.act("stop");
    CHECK(v.until("\"step\":\"done\"", 120));
    CHECK(!v.on[at(2, 3)] && !v.on[at(2, 2)] && v.on[at(1, 1)] && !v.has("\"left_"));
    v.act("close");
    v.act("forget", "", "all");
    CHECK(std::isnan(figure(v, "2.5", "a")));
  }
  {
    Van v;  // someone turns something on during it, and it stays on: that isn't a link
    fit(v);
    v.act("start", "", CHOICES);
    CHECK(v.until("\"step\":\"hand_off\"", 60));
    v.act("next");
    CHECK(v.until("\"step\":\"base\"", 120) && v.until("\"ready\":1", 60));
    v.act("base");
    CHECK(v.until("\"stage\":\"going_on\"", 60));
    v.tap(1, 6, true);
    CHECK(v.until("\"step\":\"hand\"", 600));
    NEAR(figure(v, "1.2", "a"), 1.2, 0.05);
    CHECK(!v.has("\"w\":") && v.on[at(1, 6)]);
  }
  {
    Van v;  // three switches that run one pump, as tank valves do
    pump_van(v);
    v.amps[at(2, 4)] = 0.4f;
    v.act("start", "", "1.1=f;2.1=k;2.2=l;2.3=p;2.4=p;2.5=p;power=2.1;wifi=none");
    CHECK(v.has("\"refused\":\"pump\"") && !v.loads->steps_busy());
    v.act("start", "", "1.1=f;2.1=k;2.2=l;2.3=p;2.4=p;2.5=p;pump=one;power=2.1;wifi=none");
    CHECK(v.has("\"pump\":\"one\"") && v.until("\"step\":\"hand_off\"", 60));
    v.act("next");
    CHECK(v.until("\"step\":\"base\"", 120) && v.until("\"ready\":1", 60));
    v.act("base");
    CHECK(v.until("\"step\":\"pump_on\"", 400) && v.has("\"item\":\"2.3\""));
    v.act("skip");  // that tank is empty
    CHECK(v.until("\"item\":\"2.4\"", 60) && v.until("\"step\":\"pump_on\"", 60));
    open_tap(v, 5.0f);
    CHECK(v.until("\"step\":\"hand\"", 60));
    NEAR(figure(v, "2.3", "p"), 5.55, 0.1);
    NEAR(figure(v, "2.4", "p"), 5.4, 0.1);
    NEAR(figure(v, "2.5", "p"), 5.55, 0.1);
    v.act("next");
    CHECK(v.until("\"step\":\"done\"", 90));
    v.act("close");
    v.tap(1, 1, false);
    v.tap(2, 3, true);
    v.run(20);
    v.tap(2, 4, true);
    v.run(60);
    v.open = 5.0f;
    v.run(50);
    auto part = [&](const char *k) { return value(v.split.state, k); };
    NEAR(part("2.3") + part("2.4"), 5.95, 0.3);
    v.hand = 4.0f;  // not the pump's, as it runs already
    v.run(50);
    NEAR(part("2.3") + part("2.4"), 5.95, 0.3);
    NEAR(value(v.split.state, "mixed"), 2.1 + 4.0, 0.6);
    v.hand = 0;
    v.open = 0;
    v.run(50);
    NEAR(part("2.3") + part("2.4"), 0.95, 0.15);
    v.tap(2, 3, false);  // the output that follows stays on
    v.run(50);
    CHECK(v.on[at(2, 2)] && std::isnan(part("2.2")));
    NEAR(part("2.4"), 0.4, 0.1);
    v.tap(2, 4, false);
    v.run(30);
    add_to(v, "2.5");  // one of them again gives all of them the new figure
    CHECK(v.until("\"step\":\"pump_on\"", 120));
    open_tap(v, 6.0f);
    CHECK(v.until("\"step\":\"done\"", 120));
    NEAR(figure(v, "2.3", "p"), 6.55, 0.1);
    NEAR(figure(v, "2.5", "p"), 6.55, 0.1);
  }
  {
    Van v;  // a pump turned off by hand while it waits for the tap
    to_pumps(v);
    v.tap(2, 3, false);
    CHECK(v.until("{\"o\":\"2.3\",\"r\":\"t\",\"p\":1}", 20));
    CHECK(v.until("\"item\":\"2.4\"", 120));
    // The unit restarts: the pump goes off, the fridge comes back.
    CHECK(v.until("\"step\":\"pump_on\"", 120));
    v.boot();
    v.run(90);
    CHECK(!v.on[at(2, 4)] && v.on[at(1, 1)] && !v.loads->steps_busy());
  }
  {
    Van v;  // both outputs reported together, the follower first
    to_pumps(v);
    v.act("stop");
    CHECK(v.until("\"step\":\"done\"", 120));
    v.act("close");
    v.run(60);
    v.act("choice", "2.5", "m");
    v.act("forget");
    const float was = figure(v, "2.5", "a");
    v.amps[at(2, 5)] = 1.55f;
    for (int k = 0; k < 4; k++) {
      v.tap(2, 2, k % 2 == 0);
      v.tap(2, 5, k % 2 == 0);
      v.run(40);
    }
    NEAR(was, 0.55, 0.05);
    CHECK(v.has("\"now\":1.5") || figure(v, "2.5", "a") == was);
  }
}

// Linked outputs, and the time the owner adds.
static const char *const THREE = "1.1=f;1.2=m;1.3=m;1.4=%c;power=none;wifi=none";
static void owner(Van &v, float seconds, const char *until = nullptr) {  // does what the page asks
  for (float t = 0; t < seconds && v.loads->steps_busy() && (until == nullptr || !v.has(until)); t += 1) {
    v.run(1);
    if (v.has("\"step\":\"hand_off\"") || v.has("\"step\":\"hand\""))
      v.act("next");
    else if (v.has("\"step\":\"base\"") && v.has("\"ready\":1"))
      v.act(v.has("\"base_block\"") ? "next" : "base");
  }
  if (until != nullptr)
    CHECK(v.has(until));
}
static void linked() {
  printf("Linked outputs\n");
  auto van = [](Van &v, char choice, bool lead_on, bool other_on) {
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 0.5f, lead_on);
    v.use(1, 3, 0.6f, other_on);
    v.use(1, 4, 1.5f, lead_on || other_on);
    v.follows = at(1, 4);
    v.leads = {at(1, 2), at(1, 3)};
    remember(4.0f, 1, 1);
    char c[64];
    snprintf(c, sizeof(c), THREE, choice);
    return std::string(c);
  };
  // However slow it is and whatever it is set to, it ends as it began, also when stopped halfway.
  for (const char c : {'m', 'l', 'k', 'b'})
    for (const uint32_t ms : {100u, 2000u, 4500u})
      for (const int how : {0, 1, 2, 3}) {
        Van v;
        const std::string what = van(v, c, how != 1, how == 2);
        v.follow_ms = ms;
        if (how == 1)
          v.on[at(1, 4)] = true;  // on by itself
        v.boot();
        v.run(60);
        v.act("start", "", what.c_str());
        CHECK(v.loads->steps_busy());
        if (how == 3) {
          owner(v, 900, "\"item\":\"1.3\"");
          v.run(20);
          v.act("stop");
        }
        owner(v, 1500);
        v.run(20);
        CHECK(!v.loads->steps_busy() && v.on[at(1, 1)] && v.on[at(1, 4)] && !v.has("\"left_"));
        CHECK(v.on[at(1, 2)] == (how != 1) && v.on[at(1, 3)] == (how == 2));
        if (c == 'b')
          CHECK(how == 3 || v.has("{\"o\":\"1.4\",\"r\":\"u\"}") || how == 1);
      }
  for (const uint32_t ms : {100u, 2000u, 4500u}) {
    Van v;  // on by itself before, and the unit restarts while the one it follows is being measured
    const std::string what = van(v, 'k', false, false);
    v.follow_ms = ms;
    v.on[at(1, 4)] = true;
    v.boot();
    v.run(60);
    v.act("start", "", what.c_str());
    owner(v, 900, "\"item\":\"1.3\"");
    v.run(10);
    v.boot();
    v.run(60);
    CHECK(!v.loads->steps_busy() && v.on[at(1, 1)] && v.on[at(1, 4)] && !v.on[at(1, 2)] && !v.on[at(1, 3)]);
  }
  {
    Van v;  // what it draws is counted once with both on, and a lead measured while another is on has it too
    const std::string what = van(v, 'm', false, false);
    v.boot();
    v.run(60);
    v.act("start", "", what.c_str());
    owner(v, 1500);
    v.act("close");
    NEAR(figure(v, "1.2", "a"), 2.0, 0.05);
    NEAR(figure(v, "1.3", "a"), 2.1, 0.05);
    NEAR(figure(v, "1.4", "a"), 1.5, 0.05);
    v.tap(1, 2, true);
    v.run(20);
    v.tap(1, 3, true);
    v.run(60);
    auto part = [&](const char *k) { return value(v.split.state, k); };
    NEAR(part("1.2") + part("1.3"), 2.6, 0.1);
    NEAR(part("1.1"), 4.0, 0.2);
    CHECK(std::isnan(part("1.4")));
    v.tap(1, 3, false);
    v.run(20);
    add(v, "1.3");
    owner(v, 400);
    v.act("close");
    NEAR(figure(v, "1.3", "a"), 2.1, 0.1);
    v.tap(1, 2, false);
    v.run(20);
    v.tap(1, 3, true);
    v.run(60);
    NEAR(part("1.3"), 2.1, 0.1);
    CHECK(std::isnan(part("1.4")));
    v.boot();
    v.run(60);
    CHECK(std::isnan(part("1.4")) && v.has("\"w\":1"));
  }
  for (const bool named : {false, true}) {
    Van v;  // a fridge that goes off with the one switch being measured, and a link lost for 40 minutes
    v.use(1, 1, 4.0f, true, named);
    v.use(1, 2, 0.5f, true);
    v.follows = at(1, 1);
    v.leads = {at(1, 2)};
    v.boot();
    v.run(60);
    if (!named)
      v.act("choice", "1.1", "f");
    v.act("choice", "1.2", "m");
    v.act("feeds", "", "power");
    v.act("feeds", "", "wifi");
    add(v, "1.2");
    CHECK(v.loads->steps_busy());
    v.run(12);
    CHECK(!v.on[at(1, 1)]);
    v.hub.link = false;
    v.run(2400);
    v.hub.link = true;
    v.run(90);
    CHECK(v.on[at(1, 1)]);
  }
  for (const bool restart : {false, true}) {
    Van v;  // a fridge goes off with the one switch being measured while nobody is looking
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 0.5f, false);
    v.follows = at(1, 1);
    v.leads = {at(1, 2)};
    v.boot();
    v.run(60);
    v.act("choice", "1.2", "m");
    v.act("feeds", "", "power");
    v.act("feeds", "", "wifi");
    add_to(v, "1.2");
    CHECK(v.until("\"stage\":\"running\"", 60));
    v.run(5);
    v.hub.link = false;
    v.on[at(1, 2)] = v.on[at(1, 1)] = v.led = false;  // with nothing said about it
    v.run(20);
    if (restart)
      v.boot();
    v.hub.link = true;
    v.run(120);
    CHECK(v.on[at(1, 1)] && !v.on[at(1, 2)] && !v.loads->steps_busy());
  }
  for (const int how : {0, 1, 2, 3}) {
    Van v;  // its own battery, and the owner switches it while turning other things off by hand
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 2.0f, how != 3);
    v.boot();
    v.run(60);
    v.act("start", "", "1.1=f;1.2=b;power=none;wifi=none");
    CHECK(v.until("\"step\":\"hand_off\"", 60));
    v.run(20);
    if (how == 1 || how == 2)
      v.tap(1, 2, false);
    v.run(20);
    if (how == 2 || how == 3)
      v.tap(1, 2, true);
    v.run(20);
    owner(v, 900);
    const std::string j = v.json();
    CHECK(v.has(how == 1 ? "{\"o\":\"1.2\",\"r\":\"t\"}" : "{\"o\":\"1.2\",\"r\":\"o\""));
    CHECK(!v.loads->steps_busy() && v.on[at(1, 1)] && v.on[at(1, 2)] == (how != 1));
  }
  for (const bool pump : {false, true}) {
    Van v;  // a light someone turns on within seconds of an item stays on, whatever ends it
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 0.5f, false);
    v.use(1, 3, 1.0f, false);
    v.use(1, 4, 0.5f, false);
    v.boot();
    v.run(60);
    v.act("start", "", "1.1=f;1.2=m;1.3=m;1.4=p;power=none;wifi=none");
    owner(v, 900, pump ? "\"step\":\"pump\"" : "\"item\":\"1.3\"");
    CHECK(v.until("\"stage\":\"going_on\"", 60));
    v.tap(1, 2, true);
    v.run(6);
    v.act(pump ? "skip" : "stop");
    owner(v, 600);
    CHECK(v.on[at(1, 2)] && v.on[at(1, 1)] && !v.on[at(1, 3)] && !v.on[at(1, 4)] && !v.loads->steps_busy());
  }
}
static void taps() {
  printf("Taps and fridges\n");
  for (const uint32_t every : {500u, 1000u, 1500u, 2000u}) {
    Van v;
    v.use(1, 1, 4.5f, true, true);
    v.use(1, 2, 0.5f, false);
    v.use(1, 3, 0.5f, false);
    v.leads = {at(1, 2)};
    remember(4.5f, 1, 1);
    v.boot();
    v.run(60);
    v.act("start", "", "1.1=f;1.2=p;1.3=m;power=none;wifi=none");
    owner(v, 900, "\"step\":\"pump_on\"");
    open_tap(v, 5.5f);
    owner(v, 300);
    v.act("close");
    v.every = every;
    auto part = [&](const char *k) { return value(v.split.state, k); };
    v.tap(1, 2, true);
    v.amps[at(1, 1)] = 0;
    v.run(90);
    NEAR(part("1.2"), 0.5, 0.15);
    v.amps[at(1, 1)] = 4.5f;  // the fridge starts: not a tap
    v.run(60);
    NEAR(part("1.1"), 4.5, 0.2);
    NEAR(part("1.2"), 0.5, 0.15);
    v.open = 5.5f;
    v.run(60);
    NEAR(part("1.2"), 6.0, 0.3);
    NEAR(part("1.1"), 4.5, 0.3);
    v.open = 0;
    v.run(60);
    NEAR(part("1.2"), 0.5, 0.15);
    v.amps[at(1, 1)] = 0;
    v.run(60);
    v.open = 5.5f;
    v.run(60);
    NEAR(part("1.2"), 6.0, 0.3);
    NEAR(part("1.1"), 0, 0.2);
    v.run(300);  // a tap that could be the fridge isn't believed for long
    CHECK(part("1.1") > 4.0f);
  }
}
static void more_time() {
  printf("More time\n");
  const std::string what = "1.1=f;1.2=m;power=none;wifi=none";
  auto van = [&](Van &v) {
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 0.5f, true);
    v.boot();
    v.run(60);
    v.act("start", "", what.c_str());
    CHECK(v.until("\"step\":\"hand_off\"", 60));
  };
  auto left = [](Van &v) {
    const std::string j = v.json();
    return atoi(j.c_str() + j.find("\"left\":") + 7);
  };
  for (const int how : {0, 1, 2, 3}) {
    Van v;
    van(v);
    v.act("more", "", "10");
    CHECK(left(v) <= 1800 && !v.has("\"ending\""));  // not before it is asked
    v.run(left(v) - 62);
    CHECK(!v.has("\"ending\""));
    v.run(5);
    CHECK(v.has("\"ending\":1") && !says(v, "ending"));
    if (how == 0) {  // no answer
      v.run(60);
      CHECK(v.has("\"why\":\"time\"") && v.on[at(1, 1)]);
      v.run(60);
      CHECK(!v.loads->steps_busy() && v.on[at(1, 2)]);
      continue;
    }
    v.act("more", "", "7");
    CHECK(left(v) <= 60);
    v.act("more", "", "5");
    v.act("more", "", "5");  // sent twice
    CHECK(left(v) > 300 && left(v) <= 360 && !v.has("\"ending\"") && !v.on[at(1, 1)]);
    v.run(left(v) - 30);
    CHECK(v.has("\"ending\":1"));
    v.act("more", "", "10");  // again
    CHECK(left(v) > 600 && left(v) <= 660);
    if (how == 1) {
      v.run(left(v) + 2);
      CHECK(v.has("\"why\":\"time\"") && v.on[at(1, 1)]);
      v.run(60);
      CHECK(!v.loads->steps_busy() && v.on[at(1, 2)]);
    } else if (how == 2) {
      v.run(500);
      v.boot();
      v.run(60);
      CHECK(v.on[at(1, 1)] && v.on[at(1, 2)] && !v.loads->steps_busy());
    } else {
      v.act("stop");
      v.run(60);
      CHECK(v.on[at(1, 1)] && v.on[at(1, 2)] && !v.loads->steps_busy());
      v.act("more", "", "5");
      CHECK(!v.loads->steps_busy());
    }
  }
  {
    Van v;  // something without a switch: the same start, and nothing saved is lost
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 0.5f, true);
    v.boot();
    v.run(60);
    v.act("start", "", what.c_str());
    owner(v, 900);
    v.act("close");
    const float was = figure(v, "1.2", "a");
    v.run(60);
    add_to(v, "own");
    CHECK(v.until("\"step\":\"hand\"", 60) && !v.on[at(1, 1)] && !v.on[at(1, 2)]);
    v.act("item", "", "", "Roof fan");
    CHECK(v.until("\"ready\":1", 60));
    v.hand = 1.2f;
    v.act("next", "", "hand_on");
    CHECK(v.until("\"step\":\"hand_back\"", 60));
    v.hand = 0;
    v.act("next", "", "hand_back");
    CHECK(v.until("\"step\":\"hand\"", 60) && v.has("\"r\":\"o\""));
    v.act("next");
    CHECK(v.until("\"step\":\"done\"", 60));
    v.act("close");
    CHECK(v.has("{\"name\":\"Roof fan\",\"a\":1.2") && v.on[at(1, 1)] && v.on[at(1, 2)]);
    CHECK(figure(v, "1.2", "a") == was && v.has("\"saved_base\""));
  }
  {
    Van v;  // a gas heater that draws next to nothing: said so, and not added
    v.use(1, 2, 1.0f, true);
    v.boot();
    v.run(60);
    v.act("start", "", "1.2=m;power=none;wifi=none");
    CHECK(v.until("\"step\":\"hand_off\"", 60));
    v.hand = 0.03f;
    v.run(20);
    v.act("heater", "", "", "Heater");
    v.hand = 0;
    v.run(20);
    v.act("next");
    CHECK(v.has("{\"name\":\"Heater\",\"r\":\"s\"") && !v.has("{\"name\":\"Heater\",\"a\""));
    // Tapped too soon, with it still on: measured again, the new result replaces the old one.
    v.hand = 3.0f;
    v.run(20);
    v.act("heater", "", "", "Heater");
    v.hand = 0;
    v.run(20);
    v.act("next");
    CHECK(v.has("{\"name\":\"Heater\",\"r\":\"o\",\"a\":") && !v.has("{\"name\":\"Heater\",\"r\":\"s\""));
  }
  {
    Van v;  // a heater and hot water: kept over a restart, next to what else the owner said
    v.use(1, 1, 4.0f, true, true);
    v.boot();
    v.run(60);
    v.act("pumps", "", "one");
    v.act("feeds", "", "power");
    CHECK(!v.has("\"heating\""));
    for (const char *what : {"h", "w", "hw", "bogus", "wh"}) {
      v.act("heating", "", what);
      const std::string want = std::string("\"heating\":\"") + (strlen(what) > 2 || what[1] == 'h' ? "hw" : what) + "\"";
      CHECK(v.has(want.c_str()));
    }
    v.boot();
    v.run(5);
    CHECK(v.has("\"heating\":\"hw\"") && v.has("\"pump\":\"one\"") && v.has("\"power\":\"none\""));
    v.act("heating", "", "none");
    CHECK(!v.has("\"heating\"") && v.has("\"pump\":\"one\""));
  }
  {
    Van v;  // the power goes the moment after each figure: none of them is lost
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 1.0f, false);
    v.use(1, 3, 0.5f, false);
    v.use(1, 4, 2.0f, true);
    v.boot();
    v.run(60);
    v.leads = {at(1, 3)};  // the tap runs on this one
    v.act("start", "", "1.1=f;1.2=m;1.3=p;1.4=b;pump=one;power=none;wifi=none");
    std::string kinds;
    auto results = [&] {
      const std::string j = v.json();
      size_t n = 0;
      for (size_t i = j.find("\"results\":["); i != std::string::npos && (i = j.find("\"r\":\"o\"", i)) != std::string::npos; i++)
        n++;
      return n;
    };
    size_t seen = 0;
    auto look = [&](const char *kind) {
      if (results() == seen)
        return;
      seen = results();
      kinds += kind;
      for (const char *key : {"redarc_load_learned3", "redarc_load_items"})
        CHECK(stub_synced[fnv1_hash(key)] == stub_flash[fnv1_hash(key)]);
    };
    bool heater = false, fan = false;
    for (int i = 0; i < 4000 && !v.has("\"step\":\"done\""); i++) {
      v.run(0.25f);
      if (v.has("\"step\":\"hand_off\"") && !heater) {
        v.hand = 1.5f;
        v.run(20);
        v.act("heater", "", "", "Heater");
        v.hand = 0;
        v.run(20);
        v.act("next");
        heater = true;
        look("h");
      } else if (v.has("\"step\":\"hand_off\"")) {
        v.act("next");
      } else if (v.has("\"step\":\"battery\"")) {
        look("b");
      } else if (v.has("\"step\":\"base\"") && v.has("\"ready\":1")) {
        v.act("base", "", "", "Router");
        for (const auto &kept : stub_flash)
          CHECK(stub_synced[kept.first] == kept.second);
        look("b");
      } else if (v.has("\"step\":\"items\"")) {
        look("i");
      } else if (v.has("\"step\":\"pump_on\"") && v.has("\"ready\":1")) {
        v.open = 3.5f;
        v.act("next", "", "pump_on");
      } else if (v.has("\"step\":\"pump_back\"") && v.has("\"ready\":1")) {
        v.open = 0;
        v.act("next", "", "pump_back");
      } else if (v.has("\"step\":\"hand\"") && !fan) {
        look("p");
        v.act("item", "", "", "Roof fan");
        fan = true;
      } else if (v.has("\"step\":\"hand_on\"") && v.has("\"ready\":1")) {
        v.hand = 0.8f;
        v.act("next");
      } else if (v.has("\"step\":\"hand_back\"")) {
        v.hand = 0;
        v.act("next");
      } else if (v.has("\"step\":\"hand\"")) {
        look("f");
        v.act("next");
      }
    }
    CHECK(kinds == "hbiipf");
  }
  {
    Van v;  // the item shown is the one about to be measured, never the last one that was switched
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 1.0f, false);
    v.use(1, 3, 1.0f, false);
    v.use(1, 4, 2.0f, true);
    v.use(1, 5, 1.5f, true);
    v.boot();
    v.run(60);
    v.act("start", "", "1.1=f;1.2=m;1.3=m;1.4=m;1.5=b;power=none;wifi=none");
    std::string seen;
    for (int i = 0; i < 900 && !v.has("\"step\":\"restore\""); i++) {
      v.run(1);
      const std::string j = v.json();
      const size_t t = j.find("\"test\":{"), item = j.find("\"item\":\"", t);
      for (const char *step : {"hand_off", "base", "hand"})
        if (v.has((std::string("\"step\":\"") + step + "\"").c_str())) {
          CHECK(item == std::string::npos);
          v.act("next");
        }
      const bool battery = v.has("\"step\":\"battery\""), items = v.has("\"step\":\"items\"");
      if (item == std::string::npos || (!battery && !items))
        continue;
      const std::string now = j.substr(item + 8, 3);
      CHECK(!battery || now == "1.5");
      if (items && (seen.empty() || seen.substr(seen.size() - 3) != now))
        seen += now;
      if (items && v.has("\"stage\":\"rest\""))  // never one that is done
        CHECK(!v.has((std::string("{\"o\":\"") + now + "\",").c_str()));
    }
    CHECK(seen == "1.21.31.4");
  }
  {
    Van v;  // on without saving the baseline: what the next run compares with is kept at once
    v.use(1, 2, 1.0f, false);
    v.boot();
    v.run(60);
    v.act("start", "", "1.2=m;power=none;wifi=none");
    CHECK(v.until("\"step\":\"hand_off\"", 60));
    v.act("next");
    CHECK(v.until("\"step\":\"base\"", 60) && v.until("\"ready\":1", 60));
    v.act("next");
    const auto key = fnv1_hash("redarc_load_rest");
    CHECK(stub_flash.count(key) == 1 && stub_synced[key] == stub_flash[key]);
  }
  {
    Van v;  // the same for two pumps with a tap each, then for what goes back on
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 0.5f, false);
    v.use(1, 3, 0.5f, false);
    v.use(1, 4, 2.0f, true);
    v.boot();
    v.run(60);
    v.act("start", "", "1.1=f;1.2=p;1.3=p;1.4=m;pump=each;power=none;wifi=none");
    std::string pumps, back;
    for (int i = 0; i < 4000 && !v.has("\"step\":\"done\""); i++) {
      v.run(0.25f);
      const std::string j = v.json();
      const size_t t = j.find("\"test\":{"), item = j.find("\"item\":\"", t);
      const std::string now = item == std::string::npos ? "" : j.substr(item + 8, 3);
      auto add_to = [&](std::string &to) {
        if (!now.empty() && (to.empty() || to.substr(to.size() - 3) != now))
          to += now;
      };
      if (v.has("\"step\":\"pump\"")) {
        add_to(pumps);
      } else if (v.has("\"step\":\"restore\"")) {
        add_to(back);
      } else if (v.has("\"step\":\"pump_on\"")) {
        CHECK(now == pumps.substr(pumps.size() - 3));
        v.act("skip");
      } else if (v.has("\"step\":\"hand_off\"") || v.has("\"step\":\"hand\"") || v.has("\"step\":\"base\"")) {
        v.act("next");
        if (v.has("\"step\":\"restore\""))  // nothing is sent yet, so nothing is named
          CHECK(v.json().find("\"item\":", v.json().find("\"test\":{")) == std::string::npos);
      }
    }
    CHECK(pumps == "1.21.3" && back == "1.11.4");
  }
  for (const char *what : {"h", "w", "h,w", "1.2,w,own"}) {
    Van v;  // a heater or hot water picked to add, on its own or with others: no step for other things unless asked
    v.use(1, 2, 1.0f, true);
    v.boot();
    v.run(60);
    v.act("start", "", "1.2=m;power=none;wifi=none");
    owner(v, 900);
    v.act("close");
    CHECK(!v.has("\"heating\""));
    const bool own = strstr(what, "own") != nullptr;
    v.hand = 1.3f;
    v.run(60);
    add(v, what);
    CHECK(v.until("\"step\":\"hand_off\"", 90) && v.has((std::string("\"add\":\"") + what + "\"").c_str()));
    CHECK(v.has(strcmp(what, "h") == 0 ? "\"heating\":\"h\"" : what[0] == 'h' ? "\"heating\":\"hw\"" : "\"heating\":\"w\""));
    v.run(20);
    v.act("heater", "", "", "Hot water");
    v.hand = 0;
    v.run(20);
    v.act("next");
    CHECK(v.has("{\"name\":\"Hot water\",\"r\":\"o\",\"a\":1.3"));
    v.act("next");
    CHECK(v.until("\"step\":\"base\"", 120) && v.until("\"same\":1", 90));
    v.act("next");
    CHECK(v.until(own ? "\"step\":\"hand\"" : "\"step\":\"done\"", 200));
    CHECK(v.has("{\"name\":\"Hot water\",\"a\":1.3") && v.has("{\"o\":\"1.2\",\"r\":\"o\"") == own);
    if (own) {
      v.act("next");
      CHECK(v.until("\"step\":\"done\"", 60));
    }
    CHECK(v.on[at(1, 2)]);
  }
  {
    Van v;  // one pump switch on its own, before the owner has said whether they share a pump
    v.use(1, 1, 0.5f, false);
    v.use(1, 2, 0.5f, false);
    v.boot();
    v.run(60);
    v.act("choice", "1.1", "p");
    v.act("choice", "1.2", "p");
    v.act("feeds", "", "power");
    v.act("feeds", "", "wifi");
    add(v, "1.1");
    CHECK(v.has("\"refused\":\"pump\"") && !v.loads->steps_busy());
    v.act("pumps", "", "one");
    add(v, "1.1");
    CHECK(v.loads->steps_busy());
  }
}

// Adding to what is measured starts like the first run, and nothing is measured until the baseline is
// as it was saved, or saved again.
static void confirming() {
  printf("Confirming the baseline\n");
  auto measured = [](Van &v, const char *also = "") {
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 0.5f, true);
    v.use(1, 3, 1.0f, false);
    v.use(1, 4, 2.0f, true);
    v.boot();
    v.run(60);
    v.act("start", "", (std::string("1.1=f;1.2=m;1.3=m;1.4=b;") + also + "power=none;wifi=none").c_str());
    owner(v, 900);
    v.act("close");
    v.run(60);
    NEAR(atof(v.json().c_str() + v.json().find("\"saved_base\":") + 13), 2.1, 0.05);
  };
  auto to_base = [](Van &v, const char *what) {
    add(v, what);
    CHECK(v.until("\"step\":\"hand_off\"", 90));
    CHECK(!v.on[at(1, 1)] && !v.on[at(1, 2)]);
    v.act("next");
    CHECK(v.until("\"step\":\"base\"", 120) && v.until("\"ready\":1", 60));
  };
  {
    Van v;  // something is still on. Turned off, it matches
    measured(v);
    v.hand = 1.5f;
    to_base(v, "1.3");
    CHECK(!v.has("\"same\"") && v.has("\"base\":3.6"));
    v.act("next");
    CHECK(v.has("\"step\":\"base\""));
    v.hand = 0;
    CHECK(v.until("\"same\":1", 90));
    v.act("next");
    CHECK(v.until("\"step\":\"done\"", 200));
    CHECK(v.has("{\"o\":\"1.3\",\"r\":\"o\"") && !v.has("{\"o\":\"1.2\",\"r\""));
    CHECK(v.on[at(1, 1)] && v.on[at(1, 2)] && !v.on[at(1, 3)] && v.on[at(1, 4)]);
  }
  for (const float more : {0.8f, -0.6f}) {
    Van v;  // something new that is always on, or one that is gone: saved again, and the figures stay
    measured(v);
    const float was = figure(v, "1.2", "a");
    v.base += more;
    to_base(v, "1.3");
    CHECK(!v.has("\"same\""));
    v.act("base", "", "", "Router");
    CHECK(v.until("\"step\":\"done\"", 200));
    NEAR(atof(v.json().c_str() + v.json().find("\"saved_base\":") + 13), 2.1 + more, 0.05);
    CHECK(figure(v, "1.2", "a") == was && v.on[at(1, 1)]);
  }
  {
    Van v;  // one with its own battery, picked: the drop as it goes off. Not picked, it just goes off
    measured(v);
    v.amps[at(1, 4)] = 2.5f;
    v.run(30);
    to_base(v, "1.4");
    NEAR(figure(v, "1.4", "s"), 2.5, 0.1);
    CHECK(v.has("\"same\":1"));
    v.act("next");
    CHECK(v.until("\"step\":\"done\"", 200) && v.on[at(1, 4)]);
    v.tap(1, 4, false);
    v.run(30);
    to_base(v, "1.4");
    CHECK(v.has("{\"o\":\"1.4\",\"r\":\"u\"}"));
    v.act("stop");
    CHECK(v.until("\"step\":\"done\"", 200) && !v.on[at(1, 4)]);
  }
  {
    Van v;  // a compressor somewhere: never steady, so nothing is measured
    measured(v);
    const float was = figure(v, "1.2", "a");
    to_base(v, "1.2,1.3");
    v.act("next");
    for (int k = 0; k < 400 && v.loads->steps_busy(); k++) {
      v.hand = k % 2 ? 4.0f : 0.0f;
      v.run(6);
    }
    CHECK(!v.loads->steps_busy() && v.has("{\"o\":\"1.3\",\"r\":\"u\"}"));
    CHECK(figure(v, "1.2", "a") == was && v.on[at(1, 1)] && v.on[at(1, 2)]);
  }
  auto again = [](Van &v, const char *start) {  // the whole run once more, as far as the baseline
    v.act("start", "", start);
    CHECK(v.until("\"step\":\"hand_off\"", 90));
    v.act("next");
    CHECK(v.until("\"step\":\"base\"", 120) && v.until("\"ready\":1", 60));
  };
  auto ended = [](Van &v) {
    v.act("stop");
    CHECK(v.until("\"step\":\"done\"", 200));
    v.act("close");
    v.run(30);
  };
  {
    Van v;  // the saved one is kept when a later one isn't saved, so it is still what has to match
    measured(v);
    v.hand = 3.0f;
    again(v, "1.1=f;1.2=m;1.3=m;1.4=b;power=none;wifi=none");
    CHECK(v.has("\"go\":1"));
    v.act("next");
    CHECK(v.has("\"step\":\"items\""));
    ended(v);
    to_base(v, "1.3");
    CHECK(!v.has("\"same\"") && !v.has("\"go\"") && v.has("\"base\":5.") && v.has("\"was\":2."));
    v.act("next");
    CHECK(v.has("\"step\":\"base\""));
  }
  const char *kept = "1.1=f;1.2=m;1.3=m;1.4=b;1.5=k;power=1.5;wifi=none";
  auto keeps = [&](Van &v) {  // one that stays on and has no figure: the baseline can't be saved
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 0.5f, true);
    v.use(1, 3, 1.0f, false);
    v.use(1, 4, 2.0f, true);
    v.use(1, 5, 0.7f, true);
    v.boot();
    v.run(60);
    again(v, kept);
    v.act("base");
    CHECK(v.has("\"base_block\":\"1.5\"") && v.has("\"go\":1"));
    v.act("next");
    owner(v, 900);
    v.act("close");
    v.run(30);
    CHECK(!v.has("\"saved_base\""));
  };
  {
    Van v;  // the same again is confirmed, and something new can be saved
    keeps(v);
    to_base(v, "1.3");
    CHECK(v.has("\"same\":1") && v.has("\"go\":1"));
    ended(v);
    v.base += 0.8f;
    to_base(v, "1.3");
    CHECK(!v.has("\"same\"") && !v.has("\"go\""));
    v.act("base", "", "", "Router");
    CHECK(v.until("\"step\":\"done\"", 200) && !v.has("\"saved_base\""));
    v.act("close");
    v.run(30);
    to_base(v, "1.3");
    CHECK(v.has("\"same\":1"));
  }
  {
    Van v;  // one without a figure is on that wasn't: turned off it matches
    v.use(1, 5, 0.7f, false);
    measured(v, "1.5=l;");
    v.hand = 3.0f;
    v.tap(1, 5, true);
    v.run(2);
    to_base(v, "1.3");
    CHECK(v.has("\"base_block\":\"1.5\"") && v.has("\"extra\":[\"1.5\"]") && !v.has("\"go\"") && !v.has("\"same\""));
    v.act("next");
    CHECK(v.has("\"step\":\"base\""));
    v.hand = 0;
    v.tap(1, 5, false);
    CHECK(v.until("\"same\":1", 90));
  }
  {
    Van v;  // one that was on and isn't, next to one that stays on without a figure: taken as it is now
    v.use(1, 6, 0.4f, true);
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 0.5f, true);
    v.use(1, 3, 1.0f, false);
    v.use(1, 4, 2.0f, true);
    v.use(1, 5, 0.7f, true);
    v.boot();
    v.run(60);
    again(v, "1.1=f;1.2=m;1.3=m;1.4=b;1.5=k;1.6=l;power=1.5;wifi=none");
    v.act("next");
    owner(v, 900);
    v.act("close");
    v.tap(1, 6, false);
    v.run(30);
    v.loads->do_action("forget", "1.6", "", "");
    to_base(v, "1.3");
    CHECK(v.has("\"gone\":[\"1.6\"]") && !v.has("\"extra\"") && !v.has("\"go\""));
    v.act("base");
    CHECK(v.until("\"step\":\"done\"", 200) && v.has("{\"o\":\"1.3\",\"r\":\"o\""));
    v.act("close");
    v.run(30);
    to_base(v, "1.3");
    CHECK(v.has("\"same\":1") && !v.has("\"gone\""));
  }
  {
    Van v;  // going on without saving, with something left on, doesn't replace what has to match
    measured(v, "");
    v.use(1, 5, 0.7f, true);
    v.boot();
    v.run(60);
    const char *all = "1.1=f;1.2=m;1.3=m;1.4=b;1.5=k;power=1.5;wifi=none";
    again(v, all);
    v.act("next");
    ended(v);
    add(v, "1.3");
    CHECK(v.until("\"step\":\"hand_off\"", 90));
    v.act("next");
    CHECK(v.until("\"ready\":1", 120) && v.has("\"extra\":[\"1.5\"]"));
    v.act("base");
    CHECK(v.until("\"step\":\"done\"", 200));
    v.act("close");
    v.run(30);
    v.hand = 3.0f;
    again(v, all);
    v.act("next");
    CHECK(v.has("\"step\":\"items\""));
    ended(v);
    to_base(v, "1.3");
    CHECK(!v.has("\"same\"") && !v.has("\"go\""));
  }
  {
    Van v;  // nor does it replace one that was saved as it was, with others on too
    keeps(v);
    v.base += 0.8f;
    to_base(v, "1.3");
    v.act("base");
    CHECK(v.until("\"step\":\"done\"", 200));
    v.act("close");
    v.run(5);
    v.use(1, 6, 0.4f, true);
    v.boot();
    v.hand = 3.0f;
    v.run(30);
    again(v, "1.1=f;1.2=m;1.3=m;1.4=b;1.5=k;1.6=l;power=1.5;wifi=none");
    v.act("next");
    ended(v);
    to_base(v, "1.3");
    CHECK(!v.has("\"same\"") && !v.has("\"go\"") && v.has("\"extra\":[\"1.6\"]"));
  }
  {
    Van v;  // one that was left alone and on is now measured: it isn't asked for
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 0.5f, true);
    v.use(1, 5, 0.7f, true);
    v.use(1, 6, 0.4f, true);
    v.boot();
    v.run(60);
    again(v, "1.1=f;1.2=m;1.5=k;1.6=l;power=1.5;wifi=none");
    v.act("next");
    owner(v, 900);
    v.act("close");
    v.run(30);
    v.act("choice", "1.6", "m");
    to_base(v, "1.6");
    CHECK(!v.has("\"gone\"") && !v.has("\"go\"") && !v.has("\"same\""));
    v.act("base");
    CHECK(v.until("\"step\":\"done\"", 200) && v.has("{\"o\":\"1.6\",\"r\":\"o\"") && v.on[at(1, 6)]);
  }
  {
    Van v;  // next to nothing is always on, so a drop takes it below zero: not the same
    v.base = 0.1f;
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 0.5f, true);
    v.use(1, 3, 1.0f, false);
    v.use(1, 5, 4.0f, true);
    v.boot();
    remember(4.0f, 1, 5);
    v.run(60);
    v.tap(1, 5, false);
    v.run(40);
    v.tap(1, 5, true);
    v.run(40);
    again(v, "1.1=f;1.2=m;1.3=m;1.5=k;power=1.5;wifi=none");
    v.act("base");
    CHECK(v.has("\"saved_base\":"));
    owner(v, 900);
    v.act("close");
    v.run(30);
    v.amps[at(1, 5)] = 1.0f;
    to_base(v, "1.3");
    CHECK(v.has("\"base\":-") && !v.has("\"same\"") && !v.has("\"go\""));
  }
  {
    Van v;  // what stands in the way of saving is said at once, and is gone once it's off
    v.use(1, 5, 0.7f, false);
    v.use(1, 1, 4.0f, true, true);
    v.use(1, 2, 0.5f, true);
    v.boot();
    v.run(60);
    v.tap(1, 5, true);
    v.run(2);
    again(v, "1.1=f;1.2=m;1.5=l;power=none;wifi=none");
    CHECK(v.has("\"base_block\":\"1.5\""));
    v.tap(1, 5, false);
    v.run(60);
    CHECK(!v.has("\"base_block\""));
    v.act("base");
    CHECK(v.has("\"saved_base\":"));
  }
  {
    Van v;  // what an admin sees and the others don't
    measured(v);
    to_base(v, "1.4");
    CHECK(v.has("\"r\":") && v.loads->json(true, false).find("\"r\":") == std::string::npos);
  }
  {
    Van v;  // nothing picked, or one that isn't measured
    measured(v);
    for (const char *what : {"", "1.1", "2.1", "1.3,x"}) {
      add(v, what);
      CHECK(v.has("\"refused\":\"choices\"") && !v.loads->steps_busy());
    }
  }
}

static void idle() {
  printf("Idle for weeks\n");
  Van v;
  v.use(1, 1, 1.0f, false);
  v.boot();
  v.run(60);
  v.tap(1, 1, true);
  v.run(60);
  stub_now += 25u * 24 * 3600 * 1000;
  v.noise = 0.5f;
  v.run(90);
  float low = 99, high = 0;
  for (int k = 0; k < 60; k++) {
    v.run(1);
    const float t = value(v.split.state, "total");
    low = std::min(low, t);
    high = std::max(high, t);
  }
  CHECK(high - low < 0.6f);
}

int main(int argc, char **argv) {
  if (argc < 2)
    return 2;
  stub_log = argc > 2;
  replay(argv[1]);
  rules();
  parts();
  step_by_step();
  ends();
  bad_link();
  left();
  refusals();
  others_switch();
  figures();
  pumps();
  linked();
  taps();
  more_time();
  confirming();
  idle();
  // So nothing is left over when the times wrap after 49 days.
  stub_now = 0xFFFFFFFF - 900000;
  printf("Across the wrap: ");
  rules();
  stub_now = 0xFFFFFFFF - 200000;
  printf("Across the wrap: ");
  step_by_step();
  printf(failed ? "%d checks failed\n" : "All passed\n", failed);
  return failed ? 1 : 0;
}
