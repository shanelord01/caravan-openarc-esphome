// The battery time rules (components/battery_time/estimate.h), run on a computer:
//   c++ -std=c++20 -Wall -Wextra -Werror -o /tmp/battery_time_test tests/battery_time_test.cpp && /tmp/battery_time_test
#include "../components/battery_time/estimate.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace esphome::battery_time;

static int checks = 0;
#define CHECK(x) \
  do { \
    checks++; \
    if (!(x)) { \
      printf("line %d: %s\n", __LINE__, #x); \
      exit(1); \
    } \
  } while (0)

static Inputs lithium400(float soc = 80) { return {soc, 400, 20, false, false, NAN, false, NAN}; }

struct Van {
  Current current;
  Inputs in = lithium400();
  uint32_t t = 1000;
  Result r{UNKNOWN, NAN};

  // A reading every 5 seconds.
  Result run(float amps, uint32_t minutes) {
    for (uint32_t i = 0; i < minutes * 12; i++) {
      this->current.add(amps, this->t);
      this->r = estimate(this->current, this->in, this->t);
      this->t += 5000;
    }
    return this->r;
  }
  Result now() { return estimate(this->current, this->in, this->t); }
};
static bool about(float a, float b, float pct = 2) { return std::fabs(a - b) <= std::fabs(b) * pct / 100; }

int main() {
  {  // steady use: nothing for the first minute, then the charge above the cutoff over the current
    Van v;
    CHECK(v.run(-10, 1).status == WORKING);
    CHECK(v.run(-10, 1).status == LEFT);
    CHECK(about(v.run(-10, 60).minutes, 24 * 60));
  }
  {  // a fridge evens out on a small battery and never says "Working it out"
    for (float cap : {100.0f, 200.0f, 400.0f}) {
      Van v;
      v.in.capacity = cap;
      v.in.cutoff = 50;
      for (int i = 0; i < 6; i++) {
        v.run(-4.5, 10);
        v.run(-0.5, 10);
      }
      for (int i = 0; i < 6; i++) {
        CHECK(v.run(-4.5, 10).status >= LEFT && about(v.r.minutes, 0.3f * cap / 2.5f * 60, 20));
        CHECK(v.run(-0.5, 10).status >= LEFT && about(v.r.minutes, 0.3f * cap / 2.5f * 60, 20));
      }
    }
  }
  {  // a big load that stays on: working it out, then its own time
    Van v;
    v.run(-5, 60);
    CHECK(v.run(-60, 4).status == WORKING);
    v.run(-60, 7);
    CHECK(v.r.status == LEFT && v.r.minutes < 8 * 60);
    CHECK(about(v.run(-60, 60).minutes, 240));
  }
  {  // a kettle: the old time is back once it is off
    Van v;
    v.run(-5, 60);
    v.run(-100, 5);
    CHECK(v.r.status == WORKING);
    v.run(-5, 5);
    CHECK((v.r.status == DAYS || v.r.status == LEFT) && about(v.r.minutes, 48 * 60, 3));
  }
  {  // an air conditioner or cooktop going on and off counts in full
    const std::vector<std::vector<float>> loads = {
        {5, 30}, {5, 5, 30}, {5, 5, 5, 100}, {2, 10}, {5, 5, 30, 30}};
    for (const auto &p : loads) {
      Van v;
      float avg = 0;
      for (float a : p)
        avg += a / p.size();
      for (int i = 0; i < 24; i++)
        v.run(-p[i % p.size()], 5);
      for (int i = 0; i < 12; i++) {
        v.run(-p[i % p.size()], 5);
        CHECK(v.r.status == LEFT && about(v.r.minutes, 240 / avg * 60, 3));
      }
      for (int i = 0; i < 6; i++)  // and is forgotten once it stops
        v.run(-5, 5);
      CHECK(about(v.r.minutes, 48 * 60, 20));
    }
  }
  {  // the cutoff, and at it
    Van v;
    v.in.soc = 19;
    CHECK(v.run(-5, 30).status == BELOW);
    CHECK(v.run(-60, 3).status == BELOW);
    v.in.soc = 20;
    CHECK(v.now().status == BELOW);
    v.in.cutoff = v.in.soc = 0;
    CHECK(v.now().status == BELOW);
    v.in.cutoff = 20;
    v.in.soc = 21;
    v.run(-60, 60);
    CHECK(v.r.status == LEFT);
    v.in.soc = 15;
    v.in.charging = true;
    v.run(40, 20);
    CHECK(v.r.status == TO_FULL && about(v.r.minutes, 340.0f / 40 * 60));
  }
  {  // charging: only once it holds steady, then full
    Van v;
    v.in.charging = true;
    v.run(40, 9);
    CHECK(v.r.status == WORKING);
    v.run(40, 15);
    CHECK(v.r.status == TO_FULL && about(v.r.minutes, 120));
    v.run(75, 5);
    CHECK(v.r.status == WORKING);
    v.run(75, 20);
    CHECK(about(v.r.minutes, 64));
    v.in.soc = 99;
    CHECK(v.now().status == NEARLY_FULL);
    v.in.soc = 100;
    CHECK(v.now().status == FULL);
    CHECK(v.run(0, 30).status == FULL);
    v.in.charging = false;
    CHECK(v.run(-10, 60).status == LEFT);
  }
  {  // charge and use about even
    Van v;
    v.in.charging = true;
    CHECK(v.run(0.8, 30).status == STEADY);
    CHECK(v.run(-0.8, 60).status == STEADY);
  }
  {  // solar alone: only if it fills before the sun goes
    Van v;
    v.in.charging = v.in.solar_only = true;
    v.run(40, 30);  // 2 h to go
    CHECK(v.r.status == WORKING);  // the sun left isn't known
    v.in.soc = 20;  // 8 h
    CHECK(v.now().status == WORKING);
    v.in.soc = 80;
    v.in.sun_hours = 1;
    CHECK(v.now().status == SLOW);
    v.in.sun_hours = 3;
    CHECK(v.now().status == TO_FULL);
  }
  {  // lead-acid: no time to full until a charge has been timed
    Van v;
    v.in = {60, 100, 50, true, false, NAN, true, NAN};
    CHECK(v.run(20, 30).status == TIMING);
    v.in.top_up_hours = 4;
    CHECK(about(v.now().minutes, (1 + 4) * 60));
    v.in.soc = 90;
    CHECK(about(v.now().minutes, 2 * 60));
  }
  {  // nothing without a size, a cutoff or readings, or while calibrating
    Van v;
    v.run(-5, 10);
    v.in.capacity = NAN;
    CHECK(v.now().status == UNKNOWN);
    v.in = lithium400(125);
    CHECK(v.now().status == UNKNOWN);
    v.in = lithium400();
    v.in.cutoff = NAN;
    CHECK(v.now().status == UNKNOWN);
    v.in = lithium400();
    CHECK(v.now().status == DAYS || v.now().status == LEFT);
    v.t += 16 * 60 * 1000;
    v.current.roll(v.t);
    CHECK(v.now().status == UNKNOWN);
  }
  {  // "Connect when in use": 10 seconds of readings every 5 minutes are enough
    Van v;
    for (int i = 0; i < 12; i++) {
      for (int s = 0; s < 3; s++, v.t += 5000)
        v.current.add(-10, v.t);
      v.t += 285000;
      v.current.roll(v.t);
    }
    v.current.add(-10, v.t);
    CHECK(v.now().status == LEFT && about(v.now().minutes, 24 * 60));
  }
  {  // the clock running over, and a gap: nothing is counted across it
    Van v;
    v.t = 0xFFFFFFFF - 20 * 60 * 1000;
    CHECK(about(v.run(-10, 60).minutes, 24 * 60));
    v.t += 10 * 60 * 1000;
    v.run(-10, 2);
    CHECK(about(v.r.minutes, 24 * 60));
    v.t += 3 * 3600 * 1000;  // everything is too old now
    CHECK(v.run(-40, 2).status == LEFT);
    CHECK(about(v.r.minutes, 6 * 60));
  }
  {  // the sun left today, from the hours after this time yesterday. Now is 3 pm: yesterday's 4 pm
     // hour is 23 entries back.
    float wh[24] = {300, 350, 400, 380, 300, 200, 80, 10};
    wh[23] = 280;
    wh[22] = 150;
    wh[21] = 60;
    wh[20] = 8;
    CHECK(sun_hours(wh, 24) == 3);
    CHECK(std::isnan(sun_hours(wh, 20)));
    float none[24] = {};
    CHECK(std::isnan(sun_hours(none, 24)));
  }
  {  // timing the end of a lead-acid charge, ticked every 10 seconds
    struct Charge {
      TopUp u;
      uint32_t t = 0xFFFFFFFF - 3600000;  // across the clock running over
      float got = NAN;
      void go(float from, float to, float amps, bool charging, float hours) {
        const int n = (int) std::lround(hours * 360);
        for (int i = 0; i < n; i++, this->t += 10000) {
          const float h = this->u.tick(std::floor(from + (to - from) * (i + 1) / n + 0.001f), amps, charging, this->t);
          if (!std::isnan(h))
            this->got = h;
        }
      }
    };
    Charge joined;  // part way: not timed
    joined.go(85, 100, 10, true, 2);
    CHECK(std::isnan(joined.got));
    Charge c;
    c.go(70, 80, 10, true, 1);
    c.go(80, 90, 5, true, 2);
    c.go(90, 90, -100, true, 0.05f);  // a kettle
    c.go(90, 90, -3, false, 0.15f);  // a cloud
    c.go(90, 100, 5, true, 2);
    CHECK(about(c.got, 4.2f));
    c.got = NAN;
    c.go(100, 100, 1, true, 1);
    CHECK(std::isnan(c.got));
    Charge off;  // unplugged for longer than that
    off.go(70, 90, 10, true, 2);
    off.go(90, 90, -5, false, 0.5f);
    off.go(90, 100, 10, true, 2);
    CHECK(std::isnan(off.got));
    Charge away;  // no readings for three hours
    away.go(70, 75, 10, true, 1);
    away.t += 3 * 3600000;
    away.go(81, 100, 10, true, 1);
    CHECK(std::isnan(away.got));
    Charge jump;  // the monitor corrects itself
    jump.go(70, 79, 10, true, 1);
    jump.go(100, 100, 10, true, 1);
    CHECK(std::isnan(jump.got));
    Charge quick;
    quick.go(70, 79, 10, true, 1);
    quick.go(80, 100, 10, true, 0.3f);
    CHECK(std::isnan(quick.got));
  }
  {  // unplugging a small battery: nothing from before counts, however small the change
    for (float amps : {-1.5f, -3.0f, -5.0f}) {
      for (float soc : {90.0f, 100.0f}) {
        Van v;
        v.in = {soc, 100, 20, true, false, NAN, false, NAN};
        v.run(0, 60);
        v.in.charging = false;
        v.current.restart(v.t);
        CHECK(v.now().status == (soc == 100 ? FULL : WORKING));  // not blank
        CHECK(v.run(amps, 20).status == WORKING);
        for (int i = 0; i < 12; i++) {
          v.run(amps, 5);
          CHECK(v.r.status == (-(soc - 20) / amps > 48 ? DAYS : LEFT) && about(v.r.minutes, -(soc - 20) / amps * 60));
        }
      }
    }
  }
  {  // after sunset only the slots since count
    Van v;
    v.in = {80, 100, 20, false, false, NAN, false, NAN};
    v.run(0.5f, 60);
    v.run(-2, 30);
    CHECK(v.r.minutes > 60 * 60);
    v.current.keep(CYCLE);
    CHECK(about(v.now().minutes, 30 * 60));
    CHECK(about(v.run(-2, 60).minutes, 30 * 60));
  }
  {  // a fridge that starts or stops right after unplugging or sunset: 2.5 A on average, 24 h
    for (bool sunset : {false, true}) {
      for (float first : {-0.5f, -4.5f}) {
        for (int half : {7, 10, 15}) {
          Van v;
          v.in = {80, 100, 20, false, false, NAN, false, NAN};
          v.run(sunset ? 0.5f : 0, 60);
          if (!sunset)
            v.current.restart(v.t);
          for (int m = 0; m < 120; m++) {
            v.run(m / half % 2 ? -5 - first : first, 1);
            if (sunset && m == 30)
              v.current.keep(CYCLE);
            if (!sunset || m > 30)
              CHECK(v.r.status == WORKING || (v.r.status == LEFT && about(v.r.minutes, 24 * 60, 60)));
          }
          CHECK(v.r.status == LEFT && about(v.r.minutes, 24 * 60, 30));
        }
      }
    }
  }
  {  // a fridge on a modest charge: one time, not back and forth with "Working it out"
    for (float charge : {5.0f, 8.0f, 12.0f, 16.0f, 30.0f}) {
      Van v;
      v.in = {50, 200, 20, true, false, NAN, false, NAN};
      for (int m = 0; m < 360; m++) {
        v.run(charge - (m / 10 % 3 ? 0 : 4.5f), 1);
        if (m > 30)
          CHECK(v.r.status == TO_FULL && about(v.r.minutes, 100 / (charge - 1.5f) * 60, 30));
      }
    }
  }
  {  // charging stops by itself: no time to full beside "Using"
    for (float use : {0.5f, 1.0f, 2.0f}) {
      Van v;
      v.in = {70, 200, 20, true, true, 12, false, NAN};
      CHECK(v.run(5, 120).status == TO_FULL);
      v.in.charging = v.in.solar_only = false;
      v.run(-use, 2);
      for (int m = 0; m < 60; m++)
        CHECK(v.run(-use, 1).status != TO_FULL);
    }
  }
  {  // checks up to an hour apart still give a time after unplugging
    for (int every : {5, 12, 15, 30, 60}) {
      Van v;
      v.current.add(0, v.t);
      v.current.restart(v.t);
      for (int i = 0; i < 48; i++) {
        for (int s = 0; s < 3; s++, v.t += 5000)
          v.current.add(-10, v.t);
        for (int s = 0; s < every * 6; s++, v.t += 10000) {
          v.current.roll(v.t);
          if (s == 29 && i * every >= 30)  // that check's slot has closed
            CHECK(v.now().status == LEFT && about(v.now().minutes, 24 * 60));
        }
      }
    }
  }
  {  // the morning: no time left while the sun is charging it, then a time to full
    Van v;
    v.in = {60, 100, 20, false, false, NAN, false, NAN};
    v.run(-2, 120);
    CHECK(v.r.status == LEFT);
    v.in.charging = v.in.solar_only = true;
    v.in.sun_hours = 12;
    v.run(3.9f, 2);
    for (int i = 0; i < 90; i++) {
      v.run(3.9f, 1);
      CHECK(v.r.status == WORKING || v.r.status == TO_FULL);
    }
    CHECK(v.r.status == TO_FULL && about(v.r.minutes, 40 / 3.9f * 60));
  }
  {  // next to no current never gives a time to full
    Van v;
    v.in = lithium400(60);
    CHECK(v.run(0.1f, 60).status == DAYS);
    v.in.soc = 15;
    CHECK(v.now().status == BELOW);
    for (float amps : {0.1f, 0.0f, -0.1f}) {
      Van s;
      s.in = {60, 100, 20, true, false, NAN, false, NAN};
      s.run(5, 45);
      for (int i = 0; i < 60; i++) {
        s.run(amps, 1);
        CHECK(s.r.status == WORKING || s.r.status == STEADY || s.r.status == DAYS_TO_FULL ||
              (s.r.status == TO_FULL && s.r.minutes <= 48 * 60.1f));
      }
      CHECK(s.r.status == STEADY);
    }
    Van slow;
    slow.in = lithium400(60);
    slow.in.charging = true;
    CHECK(slow.run(1.7f, 60).status == DAYS_TO_FULL && std::isnan(slow.r.minutes));
  }
  CHECK(std::isnan(start_cutoff(-1)) && start_cutoff(1) == 50 && start_cutoff(4) == 20 && start_cutoff(5) == 20);
  printf("%d checks passed\n", checks);
}
