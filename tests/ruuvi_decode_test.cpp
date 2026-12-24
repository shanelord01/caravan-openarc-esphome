// Checks the Ruuvi decoder against the examples Ruuvi publishes for data format 5.
// Run: c++ -std=c++17 -Wall -Wextra -o /tmp/ruuvi_test tests/ruuvi_decode_test.cpp && /tmp/ruuvi_test
#include "../components/ruuvi_temps/ruuvi_decode.h"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace esphome::ruuvi_temps;

static int fails = 0;
static void check(bool ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  fails += !ok;
}
static std::vector<uint8_t> hex(const char *s) {
  std::vector<uint8_t> v;
  for (unsigned b; *s && sscanf(s, "%2x", &b) == 1; s += 2) v.push_back((uint8_t) b);
  return v;
}
static bool near(float a, float b) { return std::fabs(a - b) < 0.0006f; }
static uint64_t mac(const char *s) { return parse_mac(s, strlen(s)); }

int main() {
  Reading r;
  auto v = hex("0512FC5394C37C0004FFFC040CAC364200CDCBB8334C884F");
  check(decode_format5(v.data(), v.size(), r) && near(r.temperature, 24.3f) && near(r.battery, 2.977f), "valid data");
  v = hex("057FFFFFFEFFFE7FFF7FFF7FFFFFDEFEFFFECBB8334C884F");
  check(decode_format5(v.data(), v.size(), r) && near(r.temperature, 163.835f) && near(r.battery, 3.646f), "maximum values");
  v = hex("058001000000008001800180010000000000CBB8334C884F");
  check(decode_format5(v.data(), v.size(), r) && near(r.temperature, -163.835f) && near(r.battery, 1.6f), "minimum values");
  v = hex("058000FFFFFFFF800080008000FFFFFFFFFFFFFFFFFFFFFF");
  check(decode_format5(v.data(), v.size(), r) && std::isnan(r.temperature) && std::isnan(r.battery), "invalid values");

  v = hex("05F1F05394C37C0004FFFC040CAC364200CDCBB8334C884F");   // 0xF1F0 = -3600
  check(decode_format5(v.data(), v.size(), r) && near(r.temperature, -18.0f), "a freezer at -18 C");
  check(!decode_format5(v.data(), v.size() - 1, r), "too short is refused");
  check(!decode_format5(v.data(), 0, r), "empty is refused");
  v[0] = 3;
  check(!decode_format5(v.data(), v.size(), r), "another format is refused");

  check(mac("CB:B8:33:4C:88:4F") == 0xCBB8334C884FULL, "address");
  check(mac("cb:b8:33:4c:88:4f") == 0xCBB8334C884FULL, "address in lower case");
  check(mac("") == 0 && mac("CB:B8:33:4C:88") == 0 && mac("CB:B8:33:4C:88:4G") == 0 && mac("CB-B8-33-4C-88-4F") == 0,
        "not an address");
  auto keep = [](const std::string &s) { return s.substr(0, setup_length(s.c_str(), s.size())); };
  const std::string at = "CB:B8:33:4C:88:4F ";
  check(keep("").empty() && keep(at + "fridge") == at + "fridge", "a setting with no name is kept");
  check(keep(at + "custom Drinks fridge") == at + "custom Drinks fridge", "13 letters are kept");
  check(keep(at + "custom Drinks fridges") == at + "custom Drinks fridge", "the 14th letter is cut");
  check(keep(at + "custom éééééééééééééé") == at + "custom ééééééééééééé", "letters of two bytes count once");
  printf("%s\n", fails ? "FAILED" : "all passed");
  return fails != 0;
}
