// How a tilt is worded and when it counts as level or at the saved hitch height.
// c++ -std=c++20 -Wall -Wextra -Werror -o /tmp/t tests/level_sensor_test.cpp && /tmp/t
#include "../components/level_sensor/level_math.h"

#include <cstdio>

using namespace esphome::level_sensor;

static int fails = 0;
#define CHECK(x) \
  do { \
    if (!(x)) { \
      printf("line %d: %s\n", __LINE__, #x); \
      fails++; \
    } \
  } while (0)

int main() {
  // Savvy's app on the same readings: 0.669 and -0.600 degrees, 2100 and 4500 mm, 25 and 50 mm.
  CHECK(length_text(rise(0.669f, 2100), false) == "25 mm");
  CHECK(length_text(rise(-0.6f, 4500), false) == "45 mm");  // 47.1: theirs rounds up
  CHECK(length_text(1, false) == "5 mm");
  CHECK(length_text(25.4f, true) == "1 in");
  CHECK(length_text(-31.75f, true) == "1\u00bc in");
  CHECK(length_text(12.7f, true) == "\u00bd in");
  CHECK(length_text(0.5f, true) == "\u00bc in");
  CHECK(degrees_text(-0.66f) == "0.7\u00b0");

  Flat f;
  CHECK(!f.tell(0.25f));
  CHECK(f.tell(-0.2f));
  CHECK(f.tell(0.28f));  // stays level until 0.3
  CHECK(!f.tell(0.31f));

  // The hitch is 1 degree under the saved height: up. Over it: down.
  CHECK(std::fabs(hitch_to_go(-1, 0, 4500) - 78.5f) < 0.1f);
  CHECK(hitch_to_go(1, 0, 4500) < 0);
  CHECK(hitch_to_go(-1, 0, 0) > 0);
  Ready r;
  CHECK(!r.tell(1));      // a little low is not ready
  CHECK(r.tell(0));
  CHECK(r.tell(4));       // but doesn't flicker once it is
  CHECK(!r.tell(6));
  CHECK(!r.tell(4));
  CHECK(r.tell(-25));
  CHECK(!r.tell(-26));

  const uint8_t a[] = {0x3F, 0x2B, 0x43, 0x96};  // 0.669
  CHECK(std::fabs(tilt(a, 4) - 0.669f) < 0.001f);
  CHECK(std::isnan(tilt(a, 3)));
  const uint8_t n[] = {0x7F, 0xC0, 0, 0}, big[] = {0x44, 0, 0, 0};
  CHECK(std::isnan(tilt(n, 4)));
  CHECK(std::isnan(tilt(big, 4)));

  CHECK(!packed(0) && !packed(500));
  for (float d : {-90.0f, -1.25f, 0.0f, 0.66f, 90.0f})
    CHECK(packed(pack(d)) && std::fabs(unpack(pack(d)) - d) < 0.006f);

  Smooth s;
  s.add(1);
  CHECK(s.v == 1);
  for (int i = 0; i < 20; i++)
    s.add(2);
  CHECK(std::fabs(s.v - 2) < 0.01f);

  // A silent sensor is let go of sooner once it should be sending, and sooner still when asked again.
  CHECK(quiet_limit(true, false) == 8000);
  CHECK(quiet_limit(true, true) == 4000);
  CHECK(quiet_limit(false, false) == 20000);  // a weak signal can take this long to get ready
  CHECK(quiet_limit(false, true) == 10000);

  printf(fails ? "%d failed\n" : "Level sensor: all passed\n", fails);
  return fails != 0;
}
