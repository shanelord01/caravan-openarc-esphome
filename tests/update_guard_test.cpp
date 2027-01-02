// The rules for going back from a bad update (components/update_guard/trial.h), run on a computer:
//   c++ -std=c++20 -Wall -Wextra -Werror -o /tmp/update_guard_test tests/update_guard_test.cpp && /tmp/update_guard_test
#include "../components/update_guard/automatic.h"
#include "../components/update_guard/image_tag.h"
#include "../components/update_guard/trial.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

using namespace esphome::update_guard;

static int checks = 0;
#define CHECK(x) \
  do { \
    checks++; \
    if (!(x)) { \
      printf("line %d: %s\n", __LINE__, #x); \
      exit(1); \
    } \
  } while (0)

static const uint32_t A = 0x10000, B = 0x3D0000;
static Boot boot(const char *v, uint32_t slot, bool fresh = false, Reset r = RESET_OTHER) {
  return {v, slot, fresh, true, {}, r, false};
}
// A USB install: slot A, and nothing known of the other.
static Boot usb(const char *v, Reset r = RESET_POWER) { return {v, A, false, false, {}, r, false}; }

// 1.10.00 in slot A has just installed 1.10.01 in slot B.
static Record installed(uint8_t had = DISPLAY_LINK | TAILSCALE | TAILCAT) {
  Record r{};
  on_boot(r, boot("1.10.00", A));
  r.state = INSTALLED;
  r.slot = B;
  r.had = had;
  r.net = 7;
  copy_version(r.from, "1.10.00");
  copy_version(r.to, "1.10.01");
  return r;
}
static Record on_trial() {
  Record r = installed();
  CHECK(on_boot(r, boot("1.10.01", B, true)) == SAVE && r.state == TRIAL);
  return r;
}
static Now good() { return {true, 0, 7, true, true, 0, TAILSCALE | TAILCAT, TAILSCALE | TAILCAT, true, 7, NOT_RUNNING}; }
// Runs the trial for this long; the state of the last action.
static Action run(Record &r, const Now &n, uint32_t seconds, Clocks c = {}) {
  for (uint32_t t = 0; t < seconds; t += 10) {
    const Action a = on_tick(r, c, n, 10);
    if (a == GO_BACK) return a;
  }
  return KEEP;
}

int main() {
  {  // an ordinary start of firmware that was never updated
    Record r{};
    CHECK(on_boot(r, boot("1.10.00", A)) == KEEP && r.state == NONE);
    CHECK(run(r, {}, 90000) == KEEP && r.state == NONE);
  }
  {  // a good update ends well after a day of running, and stays
    Record r = on_trial();
    CHECK(run(r, good(), TRIAL_S) == KEEP && r.state == GOOD);
    for (int i = 0; i < 9; i++) CHECK(on_boot(r, boot("1.10.01", B, false, RESET_CRASH)) == KEEP);
    CHECK(r.state == GOOD);
  }
  {  // installed by 1.09, which keeps no record
    Record r{};
    CHECK(on_boot(r, boot("1.10.00", B, true)) == SAVE && r.state == TRIAL && r.from[0] == 0 && r.had == 0);
  }
  {  // stops in its first minute: the bootloader has gone back
    Record r = installed();
    CHECK(on_boot(r, boot("1.10.00", A, false, RESET_CRASH)) == SAVE && r.state == WENT_BACK && r.why == WHY_STARTUP);
    CHECK(strcmp(r.bad, "1.10.01") == 0);
    r = on_trial();
    CHECK(on_boot(r, boot("1.10.00", A, false, RESET_CRASH)) == SAVE && r.state == WENT_BACK && r.why == WHY_STARTUP);
  }
  {  // the power was cut in its first minute: not blamed, and can be installed again
    Record r = on_trial();
    CHECK(on_boot(r, boot("1.10.00", A, false, RESET_POWER)) == SAVE && r.why == WHY_INTERRUPTED && r.bad[0] == 0);
  }
  {  // crashes: three, and power cuts and planned restarts don't count
    Record r = on_trial();
    for (int i = 0; i < 20; i++) CHECK(on_boot(r, boot("1.10.01", B, false, i % 2 ? RESET_POWER : RESET_OTHER)) == KEEP);
    CHECK(on_boot(r, boot("1.10.01", B, false, RESET_CRASH)) == SAVE);
    CHECK(on_boot(r, boot("1.10.01", B, false, RESET_CRASH)) == SAVE);
    CHECK(on_boot(r, boot("1.10.01", B, false, RESET_CRASH)) == GO_BACK && r.why == WHY_CRASHES);
    leave(r);
    // The version before starts "fresh" too, and must not be put on trial itself.
    CHECK(on_boot(r, boot("1.10.00", A, true)) == SAVE && r.state == WENT_BACK && r.why == WHY_CRASHES);
    CHECK(on_boot(r, boot("1.10.00", A, false, RESET_CRASH)) == KEEP && r.state == WENT_BACK);
    // Installed again by the owner: runs without a trial, so it can't be taken away again.
    r.state = INSTALLED;
    r.slot = B;
    CHECK(on_boot(r, boot("1.10.01", B, true)) == SAVE && r.state == GOOD);
    for (int i = 0; i < 9; i++) CHECK(on_boot(r, boot("1.10.01", B, false, RESET_CRASH)) == KEEP);
    // The next version gets a trial as usual.
    r.state = INSTALLED;
    r.slot = A;
    CHECK(on_boot(r, boot("1.10.02", A, true)) == SAVE && r.state == TRIAL && r.crashes == 0);
  }
  {  // power keeps being cut as it goes back: it tries again, then settles
    Record r = on_trial();
    r.why = WHY_CRASHES;
    leave(r);
    CHECK(on_boot(r, boot("1.10.01", B, false, RESET_POWER)) == GO_BACK);
    leave(r);
    CHECK(on_boot(r, boot("1.10.01", B, false, RESET_POWER)) == GO_BACK);
    leave(r);
    CHECK(on_boot(r, boot("1.10.01", B, false, RESET_POWER)) == SAVE && r.state == GOOD);
  }
  {  // back on 1.09, which keeps no record, then updated to the same version and to a newer one
    Record r{};
    on_boot(r, boot("1.10.00", B, true));
    r.why = WHY_WIFI;
    leave(r);
    Record again = r, newer = r;
    CHECK(on_boot(newer, boot("1.10.01", B, true)) == SAVE && newer.state == TRIAL);
    CHECK(on_boot(again, boot("1.10.00", B, true)) == SAVE && again.state == GOOD);
  }
  {  // USB install during a trial: not taken for going back
    Record r = on_trial();
    CHECK(on_boot(r, usb("1.11.00")) == SAVE && r.state == NONE);
    CHECK(on_boot(r, usb("1.11.00", RESET_CRASH)) == KEEP);
    // Into the slot on trial, the same version or another; and after going back from it.
    for (const char *v : {"1.10.00", "1.11.00"}) {
      for (int gone = 0; gone < 2; gone++) {
        r = Record{};
        on_boot(r, boot("1.10.00", A, true));
        r.crashes = 2;
        if (gone) leave(r);
        CHECK(on_boot(r, usb(v, RESET_CRASH)) == SAVE && r.state == NONE);
      }
    }
  }
  {  // the version before stops in its first minute too: tried three times, then stays
    Record r = on_trial();
    r.why = WHY_WIFI;
    for (int i = 0; i < 3; i++) {
      leave(r);
      CHECK(on_boot(r, boot("1.10.00", A, true)) == SAVE && r.state == WENT_BACK && r.why == WHY_WIFI);
      CHECK(on_boot(r, boot("1.10.01", B, false, RESET_POWER)) == (i < 2 ? GO_BACK : SAVE));
    }
    CHECK(r.state == GOOD);
  }
  {  // a file put on by hand from firmware that keeps no record, into the other slot
    Record r = installed();
    CHECK(on_boot(r, boot("1.10.02", A, true)) == SAVE && r.state == TRIAL && r.from[0] == 0 && r.had == 0);
  }
  {  // what is in the other slot is noted as the trial begins, and not lost by going back
    Record r = installed();
    Boot b = boot("1.10.01", B, true);
    b.other[3] = 9;
    on_boot(r, b);
    leave(r);
    on_boot(r, boot("1.10.00", A, true));
    CHECK(r.before[3] == 9);
  }
  // Wi-Fi
  {
    Now n{};  // router off
    n.net_ago_s = UINT32_MAX;
    n.net = 7;
    Record r = on_trial();
    CHECK(run(r, n, 80000) == KEEP && r.state == TRIAL);
    n.net_ago_s = 0;  // in range, can't join
    r.trial_s = 0;
    CHECK(run(r, n, WIFI_S - 10) == KEEP);
    CHECK(on_boot(r, boot("1.10.01", B, false, RESET_POWER)) == KEEP);  // off and on again
    CHECK(run(r, n, 10) == GO_BACK && r.why == WHY_WIFI);
    r = on_trial();
    n.net = 8;  // another saved network, not the one the update came over
    CHECK(run(r, n, 80000) == KEEP);
    r.net = 0;  // not known: any saved network counts
    r.trial_s = 0;
    CHECK(run(r, n, 80000) == GO_BACK);
    r = on_trial();  // joined once, then the password changed on the router
    CHECK(run(r, good(), 20) == KEEP);
    n.net = 7;
    CHECK(run(r, n, 80000) == KEEP);
  }
  // Display
  {
    Now n = good();
    n.display_ok = false;  // off, silent or with the phone app: no connection ever starts
    Record r = on_trial();
    CHECK(run(r, n, 80000) == KEEP);
    // Fails every "every" seconds, "most" times in all.
    auto failing = [](Record &r, Now n, uint32_t every, uint32_t most, uint32_t seconds) {
      Clocks c;
      for (uint32_t t = 10; t <= seconds; t += 10) {
        n.display_fails = std::min(1 + t / every, most);
        if (on_tick(r, c, n, 10) == GO_BACK) return t;
      }
      return 0u;
    };
    r = on_trial();
    CHECK(failing(r, n, 60, 9, 80000) == 0);
    r = on_trial();
    const uint32_t went = failing(r, n, 60, 1000, 80000);
    CHECK(went >= DISPLAY_S && went <= DISPLAY_S + 20 && r.why == WHY_DISPLAY);
    r = on_trial();  // hung for a while, then switched off
    CHECK(failing(r, n, 25, 11, 80000) == 0);
    r = on_trial();  // tried only now and then
    CHECK(failing(r, n, 3600, 1000, 80000) > 0 && r.why == WHY_DISPLAY);
    n.display_fails = 10;  // none since
    r = on_trial();
    r.had = 0;  // didn't work before either
    CHECK(failing(r, n, 60, 1000, 80000) == 0);
    r.from[0] = 0;  // not known
    r.trial_s = 0;
    CHECK(failing(r, n, 60, 1000, 80000) > 0);
    n.display_paired = false;
    r = on_trial();
    CHECK(failing(r, n, 60, 1000, 80000) == 0);
    n.display_paired = n.display_ok = true;
    r = on_trial();
    CHECK(run(r, n, 80000) == KEEP);
  }
  // Remote access
  {
    Now n = good();
    n.remote_ok = TAILSCALE;  // Openarc Remote doesn't come back
    Record r = on_trial();
    CHECK(run(r, n, REMOTE_S - 10) == KEEP);
    r = on_trial();
    CHECK(run(r, n, REMOTE_S) == GO_BACK && r.why == WHY_REMOTE);
    n.internet = false;
    r = on_trial();
    CHECK(run(r, n, 80000) == KEEP);
    n.internet = true;
    n.wifi_net = 9;  // moved to a park whose Wi-Fi blocks it
    r = on_trial();
    CHECK(run(r, n, 80000) == KEEP);
    n.wifi_net = 7;
    n.remote_on = TAILSCALE;  // switched off by the owner
    r = on_trial();
    CHECK(run(r, n, 80000) == KEEP);
    n.remote_on = TAILSCALE | TAILCAT;
    r = on_trial();
    r.had = TAILSCALE;  // didn't work before either
    CHECK(run(r, n, 80000) == KEEP);
  }
  // Step by step has switches off: they go back on first.
  {
    Boot crash = boot("1.10.01", B, false, RESET_CRASH);
    crash.steps = true;
    auto crashed = [&]() {
      Record r = on_trial();
      CHECK(on_boot(r, crash) == SAVE && on_boot(r, crash) == SAVE);
      CHECK(on_boot(r, crash) == SAVE && r.state == TRIAL && r.crashes == MAX_CRASHES);
      return r;
    };
    Now n = good();
    n.steps = PUTTING_BACK;
    Record r = crashed();  // put back, so it goes back
    Clocks c;
    for (int i = 0; i < 5; i++) CHECK(on_tick(r, c, n, 10) == KEEP && r.state == TRIAL);
    n.steps = NOT_RUNNING;
    CHECK(on_tick(r, c, n, 10) == GO_BACK && r.why == WHY_CRASHES);
    n.steps = PUTTING_BACK;
    r = crashed();  // can't be: it goes back anyway
    CHECK(run(r, n, PUT_BACK_S - 10) == KEEP);
    CHECK(run(r, n, PUT_BACK_S) == GO_BACK && r.why == WHY_CRASHES);
    r = crashed();  // crashes again: no more waiting
    CHECK(on_boot(r, crash) == GO_BACK && r.why == WHY_CRASHES);
    r = crashed();  // the power is cut meanwhile: it still goes back
    Boot cut = boot("1.10.01", B, false, RESET_POWER);
    cut.steps = true;
    Record again = r;
    CHECK(on_boot(r, cut) == SAVE && r.state == TRIAL);
    CHECK(run(r, n, PUT_BACK_S - 10) == KEEP);
    n.steps = NOT_RUNNING;
    CHECK(run(r, n, 10) == GO_BACK && r.why == WHY_CRASHES);
    for (int i = 1; i < PUT_BACK_STARTS; i++) CHECK(on_boot(again, cut) == SAVE && again.state == TRIAL);
    r = again;
    CHECK(on_boot(r, cut) == GO_BACK && r.why == WHY_CRASHES);  // but not for ever
    CHECK(on_boot(again, crash) == GO_BACK);
    r = crashed();  // put back just before the power was cut
    cut.steps = false;
    CHECK(on_boot(r, cut) == GO_BACK && r.why == WHY_CRASHES);
    n.steps = MEASURING;  // a new run doesn't hold it off
    r = crashed();
    CHECK(run(r, n, 10) == GO_BACK);
    n.steps = NOT_RUNNING;
    r = crashed();  // also when its day ends meanwhile
    r.trial_s = TRIAL_S;
    CHECK(run(r, n, 10) == GO_BACK);
    // The third crash came without a run, or an earlier one did.
    r = on_trial();
    CHECK(on_boot(r, crash) == SAVE && on_boot(r, crash) == SAVE);
    CHECK(run(r, n, 600) == KEEP && r.state == TRIAL);
    CHECK(on_boot(r, boot("1.10.01", B, false, RESET_CRASH)) == GO_BACK);

    // Remote access is missing: the run ends first, however long the owner makes it.
    n = good();
    n.remote_ok = TAILSCALE;
    n.steps = MEASURING;
    r = on_trial();
    c = {};
    auto tick = [&](uint32_t seconds) {
      for (uint32_t t = 0; t < seconds; t += 10)
        if (on_tick(r, c, n, 10) == GO_BACK) return true;
      return false;
    };
    CHECK(!tick(2 * REMOTE_S));
    n.steps = PUTTING_BACK;
    CHECK(!tick(PUT_BACK_S - 10) && tick(10) && r.why == WHY_REMOTE);
    r = on_trial();
    c = {};
    n.steps = MEASURING;
    CHECK(!tick(2 * REMOTE_S));
    n.steps = NOT_RUNNING;
    CHECK(tick(10));
    r = on_trial();  // it comes back during the run: nothing to go back for
    c = {};
    n.steps = MEASURING;
    CHECK(!tick(2 * REMOTE_S));
    n.remote_ok = TAILSCALE | TAILCAT;
    CHECK(!tick(10));
    n.steps = NOT_RUNNING;
    CHECK(!tick(3600) && r.state == TRIAL);
    r = on_trial();  // the day ends during the run: still goes back after it
    r.trial_s = TRIAL_S - REMOTE_S - 600;
    c = {};
    n.remote_ok = TAILSCALE;
    n.steps = MEASURING;
    CHECK(!tick(REMOTE_S + 1200) && r.state == TRIAL);
    n.steps = NOT_RUNNING;
    CHECK(tick(10) && r.why == WHY_REMOTE);
    r = on_trial();  // with nothing wrong, the day ends after the run
    r.trial_s = TRIAL_S;
    n = good();
    n.steps = MEASURING;
    CHECK(run(r, n, 600) == KEEP && r.state == TRIAL);
    n.steps = NOT_RUNNING;
    CHECK(run(r, n, 10) == KEEP && r.state == GOOD);
    n.remote_ok = TAILSCALE;  // each run gets its own 10 minutes
    r = on_trial();
    c = {};
    for (int i = 0; i < 2; i++) {
      n.steps = MEASURING;
      CHECK(!tick(REMOTE_S));
      n.steps = PUTTING_BACK;
      CHECK(!tick(PUT_BACK_S - 10));
    }
    // Wi-Fi and display too.
    n = good();
    n.wifi = false;
    n.steps = MEASURING;
    r = on_trial();
    c = {};
    CHECK(!tick(2 * WIFI_S));
    n.steps = NOT_RUNNING;
    CHECK(tick(10) && r.why == WHY_WIFI);
    n = good();
    n.display_ok = false;
    n.steps = PUTTING_BACK;
    r = on_trial();
    c = {};
    for (uint32_t i = 0; i < DISPLAY_S + 10; i += 10) {
      n.display_fails++;
      c.put_back = 0;
      CHECK(!tick(10));
    }
    n.steps = NOT_RUNNING;
    CHECK(tick(10) && r.why == WHY_DISPLAY);
  }
  CHECK(esphome_version("2026.12.3") == 20261203 && esphome_version("2026.12.3") >= OLDEST_ESPHOME);
  CHECK(esphome_version("2026.12.1") >= OLDEST_ESPHOME && esphome_version("2026.11.3") < OLDEST_ESPHOME);
  CHECK(esphome_version("2027.1.0") >= OLDEST_ESPHOME && esphome_version("2027.1.0b2") >= OLDEST_ESPHOME);
  CHECK(esphome_version("2026.12.0") < OLDEST_ESPHOME);
  CHECK(esphome_version("") == 0 && esphome_version("1.09.12") == 0 && esphome_version("v6.1") == 0 &&
        esphome_version("99999999.1.1") == 0);

  {  // what a download may be
    const ImageTag t{IMAGE_TAG_MAGIC, "atoms3r", "1.10.02"};
    CHECK(tag_matches(t, "atoms3r", "1.10.02") && !tag_matches(t, "atoms3-lite", "1.10.02"));
    CHECK(!tag_matches(t, "atoms3r", "1.99.00") && !tag_matches(t, "atoms3", "1.10.02"));
    CHECK(!tag_matches({0, "atoms3r", "1.10.02"}, "atoms3r", "1.10.02"));
  }
  {  // gone back, then a download that failed part way empties what is known of the other slot
    Record r = installed();
    went_back(r, WHY_WIFI);
    Boot b = boot("1.10.00", A);
    b.other_known = false;
    CHECK(on_boot(r, b) == KEEP && r.state == WENT_BACK);
    b.version = "1.10.04";  // another version over USB
    CHECK(on_boot(r, b) == SAVE && r.state == NONE);
    r = installed();
    went_back(r, WHY_REFUSED);
    CHECK(on_boot(r, boot("1.10.00", A)) == KEEP && r.state == WENT_BACK && r.bad[0] == 0);
  }

  // Installing automatically.
  CHECK(release_number("1.10.02") == 11002 && release_number("1.09.12") < release_number("1.10.00"));
  CHECK(release_number("2.00.00") > release_number("1.99.99"));
  CHECK(release_number("dev") == 0 && release_number("") == 0 && release_number("1.10") == 0 &&
        release_number("1.10.") == 0 && release_number("1.10.001") == 0 && release_number("1.10.02b") == 0 &&
        release_number("1.10.0.1") == 0);
  {
    const uint32_t DAY = 86400, T = 1800000000;
    Offer o{};
    o.seen = 99;  // leftover flash
    CHECK(note_offer(o, "", T) && o.version[0] == 0 && o.seen == 0);
    CHECK(!note_offer(o, "", T));
    CHECK(note_offer(o, "1.10.02", 0) && o.seen == 0);  // the clock isn't set
    const Night night{true, T + 3 * DAY, true, 2, "1.10.01", "", false, AUTO_QUIET_S, 60, UINT32_MAX};
    CHECK(next_step(o, night) == WAIT);
    CHECK(note_offer(o, "1.10.02", T) && o.seen == T);
    CHECK(!note_offer(o, "1.10.02", T + DAY) && o.seen == T);
    CHECK(next_step(o, night) == INSTALL);
    auto with = [&](auto change) {
      Night n = night;
      change(n);
      return next_step(o, n);
    };
    CHECK(with([](Night &n) { n.on = false; }) == WAIT);
    CHECK(with([](Night &n) { n.unix_time--; }) == WAIT);
    CHECK(with([](Night &n) { n.unix_time = 0; }) == WAIT);
    CHECK(with([](Night &n) { n.zone = false; }) == WAIT);
    CHECK(with([](Night &n) { n.hour = 1; }) == WAIT);
    CHECK(with([](Night &n) { n.hour = 4; }) == INSTALL);
    CHECK(with([](Night &n) { n.hour = 5; }) == WAIT);
    CHECK(with([](Night &n) { n.trial = true; }) == WAIT);
    CHECK(with([](Night &n) { n.quiet_s--; }) == WAIT);
    CHECK(with([](Night &n) { n.bad = "1.10.02"; }) == WAIT);
    CHECK(with([](Night &n) { n.bad = "1.10.00"; }) == INSTALL);
    CHECK(with([](Night &n) { n.running = "1.10.02"; }) == WAIT);
    CHECK(with([](Night &n) { n.running = "1.10.03"; }) == WAIT);  // never an older one
    CHECK(with([](Night &n) { n.running = "dev"; }) == WAIT);
    CHECK(with([](Night &n) { n.checked_s = 3600; }) == CHECK_FIRST);
    CHECK(with([](Night &n) { n.checked_s = UINT32_MAX; }) == CHECK_FIRST);
    CHECK(with([](Night &n) { n.checked_s = 3600, n.asked_s = 30; }) == WAIT);
    // One try a night, three nights.
    o.tries = 1;
    o.tried = T + 3 * DAY;
    CHECK(next_step(o, night) == WAIT);
    CHECK(with([&](Night &n) { n.unix_time += DAY; }) == INSTALL);
    o.tries = 3;
    CHECK(with([&](Night &n) { n.unix_time += 9 * DAY; }) == WAIT);
    // The next release waits its own three days and gets its own tries.
    CHECK(note_offer(o, "1.10.03", T + 5 * DAY) && o.seen == T + 5 * DAY && o.tries == 0 && o.tried == 0);
    CHECK(with([&](Night &n) { n.unix_time = T + 7 * DAY; }) == WAIT);
    CHECK(with([&](Night &n) { n.unix_time = T + 8 * DAY; }) == INSTALL);
    // Pulled, then offered again.
    CHECK(note_offer(o, "", T + 6 * DAY) && next_step(o, night) == WAIT);
    CHECK(note_offer(o, "1.10.03", T + 9 * DAY) && o.seen == T + 9 * DAY);
    // A clock that was ahead.
    CHECK(note_offer(o, "1.10.03", T) && o.seen == T);
  }
  {  // who installed it is kept with the update it belongs to
    Record r = installed();
    r.by_itself = 1;
    on_boot(r, boot("1.10.01", B, true));
    CHECK(r.state == TRIAL && r.by_itself == 1);
    r.state = GOOD;
    on_boot(r, boot("1.10.05", A, true));
    CHECK(r.state == TRIAL && r.by_itself == 0);
  }
  printf("%d checks passed\n", checks);
}
