// Runs the load split and Step by step on a computer, against a made-up van and readings recorded
// from a real one. From the repository's root, with redarc_rbus.h standing empty in $T:
//   c++ -std=c++20 -Wall -Wextra -Werror -include tests/stub/hub.h -I tests/stub -I $T -o test \
//     tests/load_split_test.cpp $T/load_split.cpp $T/load_steps.cpp && ./test tests/data/load_replay.txt
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <random>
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
  uint32_t lag[48]{};  // how long its module takes to act on one
  struct Late { uint32_t at; bool to, due; } late[48]{};
  uint32_t commanded[48]{};
  float base{2.1f}, noise{0.02f}, hand{0};
  std::mt19937 rng{7};
  std::map<int, int> sent;
  uint32_t ran{0};

  Van() {
    stub_flash.clear();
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
      if (this->hub.link && ran % 500 == 0)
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
  std::string json() { return this->loads->json(true); }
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
  CHECK(v.split.state.find("fridge=") == std::string::npos && v.has("\"fridge_off\":1"));
  // A heater with no switch goes off and cools down.
  v.hand = 1.35f;
  CHECK(v.until("\"ready\":1", 60));
  v.run(15);
  v.act("heater", "", "", "Diesel heater");
  v.hand = 0;
  v.run(20);
  v.act("next");
  CHECK(v.has("{\"name\":\"Diesel heater\",\"r\":\"o\",\"a\":1.3"));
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
  CHECK(v.loads->json(false).find("Router") == std::string::npos);
  CHECK(v.loads->json(false).find("Roof fan") == std::string::npos);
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
  v.act("start", "1.3");
  CHECK(v.until("\"adds\":0.", 90));
  v.act("skip");
  CHECK(v.until("\"step\":\"done\"", 90));
  CHECK(v.has("\"r\":\"k\"") && !v.on[at(1, 3)]);
  // One item again on its own, with the rest left as it is.
  v.sent.clear();
  v.run(30);
  v.act("start", "1.3");
  CHECK(v.loads->steps_busy());
  v.amps[at(1, 3)] = 0.8f;
  CHECK(v.until("\"step\":\"done\"", 200));
  NEAR(figure(v, "1.3", "a"), 0.8, 0.1);
  CHECK(v.sent.size() == 1);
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
    CHECK(v.split.state.find("fridge=1.1;") != std::string::npos);
    v.hub.link = true;
    CHECK(v.until("\"step\":\"done\"", 60));
    all_back(v);
  }
  {
    Van v;  // it comes back too late: the fridge goes on, then it asks
    to_items(v);
    v.hub.link = false;
    v.run(3000);
    v.hub.link = true;
    CHECK(v.until("\"step\":\"ask\"", 60));
    CHECK(v.on[at(1, 1)] && !v.on[at(1, 4)]);
    v.run(600);
    CHECK(!v.on[at(1, 4)]);
    v.act("rest");
    CHECK(v.until("\"step\":\"done\"", 60));
    all_back(v);
  }
  {
    Van v;  // the unit restarts. The clock isn't known to be right, so it asks as well.
    to_items(v);
    const bool measuring = v.on[at(1, 2)];
    CHECK(measuring);
    v.boot();
    CHECK(v.loads->steps_busy() && v.hub.holding);
    v.run(60);
    CHECK(v.on[at(1, 1)]);
    v.act("rest");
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
    CHECK(v.split.state.find("fridge=1.1;") != std::string::npos);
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
      missing += v.split.state.find("fridge=1.1;") == std::string::npos;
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
    v.act("start", "1.3");
    CHECK(!v.loads->steps_busy());  // nobody has said what powers the unit
    CHECK(v.has("\"refused\":\"power\""));
    v.act("feeds", "1.5", "power");
    v.act("feeds", "", "wifi");
    v.act("start", "1.3");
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

static void asks() {
  printf("Asking\n");
  Van v;
  to_items(v);
  CHECK(v.hub.kept);
  v.hub.link = false;
  v.run(3000);
  v.hub.link = true;
  CHECK(v.until("\"step\":\"ask\"", 60));
  v.run(2);
  CHECK(v.split.state.find("ask=1;") != std::string::npos && v.split.state.find("test=1") == std::string::npos);
  CHECK(!v.hub.holding && v.hub.kept);
  // The fridge is the owner's again: a restart doesn't turn it back on.
  v.tap(1, 1, false);
  v.sent.clear();
  v.boot();
  CHECK(v.until("\"step\":\"ask\"", 60));
  CHECK(v.sent.empty() && !v.on[at(1, 1)]);
  v.act("rest");
  CHECK(v.hub.holding);
  CHECK(v.until("\"step\":\"done\"", 60));
  CHECK(v.on[at(1, 2)] && v.on[at(1, 4)] && !v.on[at(1, 1)] && !v.hub.kept);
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
    CHECK(says(v, "left_off=1.4;"));
    v.run(3700);  // the results have gone by now
    CHECK(!v.has("\"test\""));
    v.boot();
    v.run(30);
    CHECK(says(v, "left_off=1.4;"));
    v.tap(1, 4, true);
    v.run(5);
    CHECK(!says(v, "left_off"));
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
    CHECK(says(v, "left_on=1.3;"));
    v.act("start", "", "x=y");
    CHECK(v.has("\"refused\"") && v.has("{\"o\":\"1.3\",\"r\":\"x\"}"));
    v.act("seen");
    v.run(3);
    CHECK(!says(v, "left_on"));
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
    CHECK(v.until("\"step\":\"ask\"", 60));
    CHECK(v.on[at(1, 1)] && !v.on[at(1, 4)]);
    // Turned on by hand: nothing left to ask.
    v.tap(1, 2, true);
    v.tap(1, 4, true);
    v.run(5);
    CHECK(!v.loads->steps_busy() && !says(v, "left_"));
  }
  {
    Van v;  // asked for a day: it stays as it is, and is said
    to_items(v);
    v.hub.link = false;
    v.run(3000);
    v.hub.link = true;
    CHECK(v.until("\"step\":\"ask\"", 60));
    v.run(24 * 3600 + 60);
    CHECK(!v.loads->steps_busy() && says(v, "left_off=1.4;"));
  }
  {
    Van v;  // packing up while it asks
    to_items(v);
    v.hub.link = false;
    v.run(3000);
    v.hub.link = true;
    CHECK(v.until("\"step\":\"ask\"", 60));
    v.loads->end_asking();
    v.run(3);
    CHECK(!v.loads->steps_busy() && says(v, "left_off=1.4;"));
    // A new module can move the places, so what powers the unit is asked again.
    CHECK(v.has("\"power\""));
    v.hub.modules++;  // one more after them doesn't
    v.boot();
    CHECK(v.has("\"power\""));
    v.hub.layout++;
    v.boot();
    CHECK(!v.has("\"power\""));
  }
  auto ask = [](Van &v) {
    v.hub.link = false;
    v.run(3000);
    v.hub.link = true;
    CHECK(v.until("\"step\":\"ask\"", 90));
  };
  {
    Van v;  // turned on by someone while it asks: a restart leaves it alone
    to_items(v);
    CHECK(v.until("\"item\":\"1.3\"", 90));
    CHECK(v.until("\"stage\":\"running\"", 60));
    v.run(3);
    ask(v);
    CHECK(!v.on[at(1, 3)]);
    v.tap(1, 3, true);
    v.run(5);
    v.boot();
    CHECK(v.until("\"step\":\"ask\"", 90));
    v.run(30);
    CHECK(v.on[at(1, 3)] && !says(v, "left_on"));
  }
  for (const char *end : {"leave", "profile"}) {
    Van v;  // stuck on while it asks, and after
    to_items(v);
    CHECK(v.until("\"item\":\"1.3\"", 90));
    CHECK(v.until("\"stage\":\"running\"", 60));
    v.run(3);
    v.stuck[at(1, 3)] = true;
    ask(v);
    v.run(3);
    CHECK(says(v, "ask=1;left_on=1.3;"));
    *end == 'l' ? v.act("leave") : v.loads->end_asking();
    v.run(12);
    CHECK(!v.loads->steps_busy() && says(v, "left_on=1.3;") && says(v, "left_off") == (*end == 'p'));
    // Off only while master power is.
    v.hub.master = "off";
    v.tap(1, 3, false);
    v.run(30);
    v.hub.master = "on";
    v.run(5);
    v.tap(1, 3, true);
    v.run(30);
    CHECK(says(v, "left_on=1.3;"));
    v.act("seen");
    CHECK(!says(v, "left_on"));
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
  v.act("start", "1.5");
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
    Van v;  // off before its turn: off again when it stops there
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
    CHECK(!v.loads->steps_busy() && !v.on[at(1, 2)] && v.on[at(1, 4)] && !says(v, "left_"));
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
    CHECK(says(v, "left_on=1.3;"));
    v.tap(1, 3, false);
    v.run(40);
    CHECK(!says(v, "left_on"));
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
    CHECK(says(v, "left_on=1.3;"));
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
  {
    Van v;  // switched while it asks: left alone after a restart
    fit(v);
    v.act("start", "", CHOICES);
    items(v, "1.3");
    v.stuck[at(1, 3)] = true;
    v.hub.link = false;
    v.run(2400);
    v.hub.link = true;
    v.report();
    CHECK(v.until("\"step\":\"ask\"", 200));
    v.stuck[at(1, 3)] = false;
    v.tap(1, 3, false);
    v.run(60);
    v.tap(1, 3, true);
    v.run(60);
    v.boot();
    v.run(120);
    CHECK(v.on[at(1, 3)]);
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
    v.act("start", "1.3");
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
    CHECK(!v.on[at(1, 3)] || says(v, "left_on=1.3;"));
  }
  for (int late : {3, 12, 14}) {
    Van v;  // the system turns the one to measure off as it starts
    fit(v);
    v.act("choice", "1.2", "m");
    v.act("feeds", "1.5", "power");
    v.act("feeds", "", "wifi");
    v.act("start", "1.2");
    off(v, was);
    v.run(late);
    v.hub.master = "off";
    v.run(60);
    back(v, was);
    v.run(90);
    CHECK(!v.loads->steps_busy() && (v.on[at(1, 2)] || says(v, "left_off=1.2;")));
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
  asks();
  left();
  refusals();
  others_switch();
  figures();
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
