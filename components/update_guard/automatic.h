#pragma once
// When "Install updates automatically" may install one, with no hardware or ESPHome in it, so
// tests/update_guard_test.cpp can run it on a computer.

#include <cstdint>
#include <cstring>

namespace esphome::update_guard {

static const uint32_t AUTO_MAGIC = 0x55474132;      // "UGA2"
static const uint32_t AUTO_AGE_S = 3 * 24 * 3600;   // after the unit first saw it, so a bad one can be pulled
static const uint8_t AUTO_FROM_HOUR = 2;            // local time
static const uint8_t AUTO_TO_HOUR = 5;
static const uint32_t AUTO_QUIET_S = 15 * 60;       // since the page was opened or anything was changed
static const uint32_t AUTO_CHECKED_S = 5 * 60;      // how fresh the update check has to be
static const uint32_t AUTO_ASK_S = 10 * 60;         // between update checks while waiting for an answer
static const uint32_t AUTO_AGAIN_S = 12 * 3600;     // one try a night
static const uint8_t AUTO_TRIES = 3;                // nights, then it is left to the button

// Kept in flash, apart from the record of the last update.
struct Offer {
  uint32_t magic;
  char version[16];  // the update on offer, "" for none
  uint32_t seen;     // Unix time it was first seen, 0 if the clock wasn't set yet
  uint32_t tried;    // Unix time of the last try
  uint8_t tries;
  uint8_t spare[3];
} __attribute__((packed));
static_assert(sizeof(Offer) == 32, "the offer's size must not change");

// "1.10.02" as 11002: three numbers, the last two under 100. 0 for anything else, such as "dev".
inline uint32_t release_number(const char *s) {
  uint32_t part[3] = {0, 0, 0};
  int i = 0, digits = 0;
  for (; *s != 0; s++) {
    if (*s >= '0' && *s <= '9' && digits < 2) {
      part[i] = part[i] * 10 + (*s - '0');
      digits++;
    } else if (*s == '.' && digits > 0 && i < 2) {
      i++;
      digits = 0;
    } else {
      return 0;
    }
  }
  return i == 2 && digits > 0 ? part[0] * 10000 + part[1] * 100 + part[2] : 0;
}

// After each update check that got an answer: "latest" is the version on offer, "" if the unit has
// it. True if the offer changed and must be saved. A different version starts its wait again.
inline bool note_offer(Offer &o, const char *latest, uint32_t unix_time) {
  bool changed = false;
  if (o.magic != AUTO_MAGIC) {
    memset(&o, 0, sizeof(o));
    o.magic = AUTO_MAGIC;
    changed = true;
  }
  if (strncmp(o.version, latest, sizeof(o.version) - 1) != 0) {
    memset(o.version, 0, sizeof(o.version));
    strncpy(o.version, latest, sizeof(o.version) - 1);
    o.seen = o.tried = 0;
    o.tries = 0;
    changed = true;
  }
  // The clock was not set yet, or was wrong then.
  if (o.version[0] != 0 && unix_time != 0 && (o.seen == 0 || o.seen > unix_time)) {
    o.seen = unix_time;
    changed = true;
  }
  if (unix_time != 0 && o.tried > unix_time) {
    o.tried = unix_time;
    changed = true;
  }
  return changed;
}

struct Night {
  bool on;              // the setting
  uint32_t unix_time;   // 0 if the clock isn't set
  bool zone;            // the unit knows its timezone
  uint8_t hour;         // local
  const char *running;  // this version
  const char *bad;      // the last version gone back from
  bool trial;           // the last update is still being watched
  uint32_t quiet_s;     // since the page was opened or anything was changed, or since start-up
  uint32_t checked_s;   // since the update check last got an answer, UINT32_MAX if never
  uint32_t asked_s;     // since this last asked for a check, UINT32_MAX if never
};

enum Step : uint8_t { WAIT, CHECK_FIRST, INSTALL };

// Every few seconds. Only a newer release is ever installed, and never one gone back from.
inline Step next_step(const Offer &o, const Night &n) {
  if (!n.on || n.trial || !n.zone || n.unix_time == 0 || o.magic != AUTO_MAGIC || o.version[0] == 0 || o.seen == 0)
    return WAIT;
  if (n.hour < AUTO_FROM_HOUR || n.hour >= AUTO_TO_HOUR || n.quiet_s < AUTO_QUIET_S) return WAIT;
  const uint32_t running = release_number(n.running);
  if (running == 0 || release_number(o.version) <= running) return WAIT;
  if (strncmp(o.version, n.bad, sizeof(o.version)) == 0) return WAIT;
  if (n.unix_time < o.seen || n.unix_time - o.seen < AUTO_AGE_S) return WAIT;
  if (o.tries >= AUTO_TRIES || (o.tries > 0 && n.unix_time - o.tried < AUTO_AGAIN_S)) return WAIT;
  // It may have been pulled since the last check.
  if (n.checked_s > AUTO_CHECKED_S) return n.asked_s > AUTO_ASK_S ? CHECK_FIRST : WAIT;
  return INSTALL;
}

}  // namespace esphome::update_guard
