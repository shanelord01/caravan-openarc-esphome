#pragma once
// The rules for going back from a bad firmware update, with no hardware or ESPHome in them, so
// tests/update_guard_test.cpp can run them on a computer. See __init__.py for what they are for.

#include <cstdint>
#include <cstring>

namespace esphome::update_guard {

enum State : uint8_t {
  NONE = 0,        // nothing to watch
  INSTALLED = 1,   // written, about to restart into it
  TRIAL = 2,       // running, being watched
  GOOD = 3,        // the trial ended well, or this version is not on trial
  GOING_BACK = 4,  // restarting into the version before
  WENT_BACK = 5,   // the version before is running again
};

enum Why : uint8_t {
  WHY_NONE = 0,
  WHY_STARTUP = 1,      // stopped in its first minute: the bootloader went back
  WHY_INTERRUPTED = 2,  // the power was cut in its first minute: not the update's fault
  WHY_CRASHES = 3,
  WHY_WIFI = 4,
  WHY_DISPLAY = 5,
  WHY_REMOTE = 6,
  WHY_REFUSED = 7,  // not this board or version: never started
};

// What the version before could do, and what this one has done at least once.
enum Works : uint8_t { WIFI = 1, DISPLAY_LINK = 2, TAILSCALE = 4, TAILCAT = 8 };

static const uint32_t RECORD_MAGIC = 0x55474431;  // "UGD1"
static const uint32_t TRIAL_S = 24 * 3600;        // running time, not time switched off
static const uint8_t MAX_CRASHES = 3;
static const uint32_t WIFI_S = 15 * 60;      // the network in range, and no connection
static const uint32_t WIFI_SEEN_S = 5 * 60;  // how long a refused connection proves it is in range
static const uint32_t DISPLAY_S = 30 * 60;   // since the first failed connection
static const uint32_t DISPLAY_FAILS = 10;
static const uint32_t DISPLAY_TRYING_S = 10 * 60;  // no failure for this long: not being tried now
static const uint32_t REMOTE_S = 2 * 3600;   // online, and no remote access
static const uint8_t MAX_BACK_TRIES = 3;
static const uint32_t PUT_BACK_S = 10 * 60;  // the longest Step by step may take to put things back, each start
static const uint8_t PUT_BACK_STARTS = 5;    // and after crashing, how many more starts that may take

// Kept in flash. Once released, never change its size or order: a unit that goes back reads it
// with older firmware. Add a new record under a new key instead.
struct Record {
  uint32_t magic;
  uint8_t state;
  uint8_t why;
  uint8_t crashes;
  uint8_t back_tries;
  uint8_t had;        // Works of the version before, when the update was asked for
  uint8_t proven;     // Works of the version on trial
  uint8_t next_had;   // taken when an update is asked for, used once it is installed
  uint8_t by_itself;  // bit 0: this update was installed automatically, bit 1: the next one is
  uint32_t net;       // hash of the Wi-Fi name the update was installed over, 0 if not known
  uint32_t next_net;
  uint32_t slot;      // flash address of the version this record is about
  uint32_t trial_s;
  uint32_t when;      // Unix time it was installed or went back, 0 if not known yet
  char from[16];      // "" if not known (installed by firmware before 1.10)
  char to[16];
  char bad[16];       // the last version gone back from
  uint8_t before[16];  // start of the SHA-256 of the image in the other slot, as the trial began
  uint32_t wifi_s;    // seconds without Wi-Fi so far, kept across restarts
} __attribute__((packed));
static_assert(sizeof(Record) == 100, "the record's size must not change");

enum Reset : uint8_t { RESET_OTHER, RESET_CRASH, RESET_POWER };

// Step by step turns switches off, the fridge's too. An older version may not know how to put them back,
// so this one does it before it goes back.
enum Steps : uint8_t { NOT_RUNNING, MEASURING, PUTTING_BACK };

struct Boot {
  const char *version;  // of the running firmware
  uint32_t slot;        // flash address it runs from
  bool fresh;           // first start since it was written, or since it was chosen to go back to
  bool other_known;     // the list of which slot to start mentions the other slot
  uint8_t other[16];    // start of the SHA-256 of the image in the other slot, if fresh
  Reset reset;
  bool steps;  // Step by step has things to put back
};

enum Action : uint8_t { KEEP, SAVE, GO_BACK };

inline void copy_version(char (&dst)[16], const char *src) {
  strncpy(dst, src == nullptr ? "" : src, sizeof(dst) - 1);
  dst[sizeof(dst) - 1] = 0;
}

// "from" is what installed it: "" if that kept no record (before 1.10, or a file put on by hand).
inline void start_trial(Record &r, const Boot &b, bool recorded) {
  // Installed again after going back from it: the owner wants it, so leave it alone.
  const bool again = r.bad[0] != 0 && strncmp(r.bad, b.version, sizeof(r.bad)) == 0;
  r.state = again ? GOOD : TRIAL;
  r.why = WHY_NONE;
  r.crashes = r.back_tries = r.proven = 0;
  r.trial_s = r.when = 0;
  r.wifi_s = 0;
  r.slot = b.slot;
  copy_version(r.to, b.version);
  memcpy(r.before, b.other, sizeof(r.before));
  if (!recorded) {
    r.from[0] = 0;
    r.had = 0;
    r.net = 0;
    r.by_itself = 0;
  }
}

inline void went_back(Record &r, Why why) {
  r.state = WENT_BACK;
  r.why = why;
  r.when = 0;
  // A power cut says nothing about the version, and one that was refused never ran: the real one
  // may still come.
  if (why != WHY_INTERRUPTED && why != WHY_REFUSED && r.to[0] != 0) copy_version(r.bad, r.to);
}

// The unit is about to restart into the version before. "bad" is kept from here, not from the
// next start: firmware before 1.10 would not write it.
inline void leave(Record &r) {
  r.state = GOING_BACK;
  if (r.back_tries < 255) r.back_tries++;
  copy_version(r.bad, r.to);
}

// Once at each start, before anything that could crash.
inline Action on_boot(Record &r, const Boot &b) {
  if (r.magic != RECORD_MAGIC) {
    memset(&r, 0, sizeof(r));
    r.magic = RECORD_MAGIC;
  }
  const bool here = r.slot == b.slot;
  const bool same = strncmp(r.to, b.version, sizeof(r.to)) == 0;

  if (b.fresh) {
    if (r.state == GOING_BACK && !here) {  // the version before, started to go back to
      went_back(r, (Why) r.why);
      return SAVE;
    }
    // A new version. The record is about it only if the version that installed it kept one.
    start_trial(r, b, r.state == INSTALLED && here);
    return SAVE;
  }
  if (r.state == NONE || r.state == GOOD) return KEEP;
  // Not started for the first time, so the bootloader or USB chose it. A USB install empties the
  // list of which slot to start, and with it what is known of the other slot. So does a download that
  // failed part way, which changes nothing after going back.
  const bool still_back = r.state == WENT_BACK && !here && r.from[0] != 0 && strncmp(r.from, b.version, sizeof(r.from)) == 0;
  if ((!b.other_known && !still_back) || (here && !same && r.state != INSTALLED)) {
    r.state = NONE;
    return SAVE;
  }

  switch (r.state) {
    case INSTALLED:
      if (here) {  // a bootloader that can't go back by itself
        start_trial(r, b, true);
        return SAVE;
      }
      went_back(r, b.reset == RESET_POWER ? WHY_INTERRUPTED : WHY_STARTUP);
      return SAVE;
    case TRIAL:
      if (!here) {
        went_back(r, b.reset == RESET_POWER ? WHY_INTERRUPTED : WHY_STARTUP);
        return SAVE;
      }
      // Only waiting to go back: every start counts.
      if (b.reset != RESET_CRASH && r.crashes < MAX_CRASHES) return KEEP;
      if (r.crashes < 255) r.crashes++;
      if (r.crashes < MAX_CRASHES) return SAVE;
      // on_tick() goes back once things are put back. One more crash, and it doesn't wait.
      if (b.steps && (r.crashes == MAX_CRASHES || (b.reset != RESET_CRASH && r.crashes < MAX_CRASHES + PUT_BACK_STARTS)))
        return SAVE;
      r.why = WHY_CRASHES;
      return GO_BACK;
    default:  // GOING_BACK, WENT_BACK
      if (!here) {
        if (r.state == WENT_BACK) return KEEP;
        went_back(r, (Why) r.why);
        return SAVE;
      }
      // Still on the bad version, or on it again: the power was cut before the change, or the
      // version before stopped in its first minute.
      if (r.back_tries < MAX_BACK_TRIES) return GO_BACK;
      r.state = GOOD;
      return SAVE;
  }
}

struct Now {
  bool wifi;             // on a saved network
  uint32_t net_ago_s;    // since a network in range last refused it, UINT32_MAX if never
  uint32_t net;          // hash of that network's name
  bool display_paired;
  bool display_ok;       // has had live readings since start-up
  uint32_t display_fails;  // connections that ended before any reading, since start-up
  uint8_t remote_on;     // Works: switched on and set up
  uint8_t remote_ok;     // Works: connected
  bool internet;         // proven within the last half hour
  uint32_t wifi_net;     // hash of the network it is on
  Steps steps;
};

// Seconds each fault has lasted since start-up.
struct Clocks {
  uint32_t display{0}, remote{0};
  uint32_t fails{0}, fail_age{0};  // display_fails when it last went up, and how long ago
  uint32_t put_back{0};            // how long Step by step has been putting things back
};

// Every few seconds while on trial. SAVE when something worth keeping changed.
inline Action on_tick(Record &r, Clocks &c, const Now &n, uint32_t seconds) {
  if (r.state != TRIAL) return KEEP;
  r.trial_s += seconds;
  // A run ends by itself. Putting things back may not, as when the display is out of reach.
  c.put_back = n.steps == PUTTING_BACK ? c.put_back + seconds : 0;
  const bool wait = n.steps == MEASURING || (n.steps == PUTTING_BACK && c.put_back < PUT_BACK_S);
  if (r.crashes >= MAX_CRASHES) {  // on_boot() left it to this
    if (wait && n.steps == PUTTING_BACK) return KEEP;  // not for a new run
    r.why = WHY_CRASHES;
    return GO_BACK;
  }
  const uint8_t before = r.proven;
  if (n.wifi) r.proven |= WIFI;
  if (n.display_ok) r.proven |= DISPLAY_LINK;
  r.proven |= n.remote_ok & (TAILSCALE | TAILCAT);

  // Wi-Fi. Only the network the update came over counts, and only while it is in range.
  if (!(r.proven & WIFI) && n.net_ago_s < WIFI_SEEN_S && (r.net == 0 || r.net == n.net)) {
    const uint32_t minutes = r.wifi_s / 60;
    r.wifi_s += seconds;
    if (r.wifi_s >= WIFI_S && !wait) {
      r.why = WHY_WIFI;
      return GO_BACK;
    }
    // Kept each minute: switching the unit off and on is the first thing an owner tries.
    if (r.wifi_s / 60 != minutes) return SAVE;
  }
  // The display, if it worked before or that isn't known. A connection has to have started, so one
  // that is off or in use never counts.
  if (!(r.proven & DISPLAY_LINK) && (r.from[0] == 0 || (r.had & DISPLAY_LINK)) && n.display_paired &&
      n.display_fails > 0) {
    c.fail_age = n.display_fails != c.fails ? 0 : c.fail_age + seconds;
    c.fails = n.display_fails;
    if (c.fail_age < DISPLAY_TRYING_S) c.display += seconds;
    if (c.display >= DISPLAY_S && n.display_fails >= DISPLAY_FAILS && !wait) {
      r.why = WHY_DISPLAY;
      return GO_BACK;
    }
  }
  // Remote access that worked on this same network just before the update.
  const uint8_t lost = r.had & n.remote_on & ~r.proven & (TAILSCALE | TAILCAT);
  if (lost == 0) {
    c.remote = 0;
  } else if (n.wifi && n.internet && r.net != 0 && r.net == n.wifi_net) {
    c.remote += seconds;
    if (c.remote >= REMOTE_S && !wait) {
      r.why = WHY_REMOTE;
      return GO_BACK;
    }
  }
  // Not while a run holds off going back.
  if (r.trial_s >= TRIAL_S && !wait) {
    r.state = GOOD;
    return SAVE;
  }
  return r.proven != before ? SAVE : KEEP;
}

// "2026.12.3" as 20261203, 0 if it doesn't look like an ESPHome version.
inline uint32_t esphome_version(const char *s) {
  uint32_t part[3] = {0, 0, 0};
  int i = 0, digits = 0;
  for (; *s != 0; s++) {
    if (*s >= '0' && *s <= '9' && digits < 4) {
      part[i] = part[i] * 10 + (*s - '0');
      digits++;
    } else if (*s == '.' && digits > 0 && i < 2) {
      i++;
      digits = 0;
    } else {
      break;  // "b1", "-dev"
    }
  }
  if (i != 2 || digits == 0 || part[0] < 2020 || part[1] > 12 || part[2] > 99) return 0;
  return part[0] * 10000 + part[1] * 100 + part[2];
}

// ESPHome before 2026.12.1 (Openarc before 1.09) can't read the settings saved since. Raise this if
// a later ESPHome changes how settings are stored: older versions would erase them.
static const uint32_t OLDEST_ESPHOME = 20261201;

}  // namespace esphome::update_guard
