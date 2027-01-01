#pragma once

#include <atomic>
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "esphome/components/web_server_base/web_server_base.h"
#ifdef USE_TEXT
#include "esphome/components/text/text.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif
#include <functional>
#include <string>
#include <mutex>
#include <vector>
#ifdef USE_CARAVAN_PAIRING
#include "esphome/components/tailscale/tailscale.h"
#endif

namespace esphome::caravan_auth {

// A time to keep where 0 means never. Never later than the time given: a time even 1 ms ahead
// would read as 49 days ago.
inline uint32_t stamp(uint32_t ms) { return ms != 0 ? ms : 1; }

static const uint8_t SESSIONS = 12;
static const uint8_t CODES = 8;
static const uint8_t NAME_LEN = 24;
static const uint32_t SETUP_WINDOW_MS = 30 * 60 * 1000;  // an unowned unit can be set up this long
static const uint8_t TRY_SLOTS = 8;  // devices whose wrong passwords are counted separately
static const uint8_t UNIT_TRY_BURST = 20;          // wrong tries the whole unit allows in a row
static const uint32_t UNIT_TRY_REFILL_MS = 60000;  // then one more each minute
static const uint8_t PHONES = 8;     // paired phones (Openarc Remote)
static const uint8_t PHONE_NAME = 96;  // bytes: 64 characters, cut on a whole character if longer
static const uint8_t PAIR_REQUESTS = 4;  // phones waiting for the admin's answer

// What a request may do. Each level includes the ones below it.
enum Level : uint8_t {
  LEVEL_NONE = 0,     // nothing but the sign-in page
  LEVEL_VIEW = 1,     // see the page
  LEVEL_CONTROL = 2,  // also switch outputs, connect now, theme and light or dark
  LEVEL_ADMIN = 3,    // everything
};
// Who a signed-in device is.
enum Role : uint8_t { ROLE_EMPTY = 0, ROLE_USER = 1, ROLE_KIOSK = 2, ROLE_ADMIN = 3 };
// What someone who has not signed in gets, while no access password is set.
enum Guest : uint8_t { GUEST_CONTROL = 0, GUEST_VIEW = 1, GUEST_OFF = 2 };

struct Session {
  uint8_t hash[32];
  uint8_t role;
  char name[NAME_LEN];  // kiosks only
} __attribute__((packed));

// What the unit keeps across restarts. Only hashes: no password, code or session token is stored.
struct AuthStore {
  uint32_t magic;
  uint8_t salt[16];
  uint8_t pw[32];  // admin password
  uint8_t has_pw;
  uint8_t access[32];  // access password, optional
  uint8_t has_access;
  uint8_t guest;
  uint8_t codes_used;  // bit per code
  uint8_t codes_set;   // number of codes made (0 or CODES)
  uint8_t next_session;
  uint8_t codes[CODES][32];
  Session sessions[SESSIONS];
} __attribute__((packed));

// A phone paired with Openarc Remote: its Tailcat node key goes on the allow list.
struct Phone {
  uint8_t key[32];
  char name[PHONE_NAME];
  uint32_t added;  // Unix time, 0 if the clock wasn't set
  uint32_t seen;   // last request over the tunnel, Unix time
} __attribute__((packed));

struct PhoneStore {
  uint32_t magic;
  Phone phones[PHONES];
} __attribute__((packed));

// The phones that may switch master power, by key. Kept apart from PhoneStore so older firmware
// still reads that.
struct MasterStore {
  uint32_t magic;
  uint8_t keys[PHONES][32];
  uint32_t added[PHONES];  // that phone's Phone::added, so pairing it again starts over
} __attribute__((packed));

// Open connections to the page's web server; -1 before it starts (caravan_auth.cpp).
int web_connections();
// Whether anyone has the page or Openarc Remote open: both keep a live update stream (/events)
// while they are in front. Main loop only.
bool page_in_use();
// Goes up each time someone opens the page or Openarc Remote, or changes something. A page that is
// left open, or keeps reconnecting, counts once. Main loop only, at least every few minutes.
uint32_t page_uses();

// Whether this entity is for the admin only (admin_only in the config). source: as web_server passes it.
bool admin_only(const void *source);
// What the live update stream on this socket may carry: everything the admin sees, or the VPN detailed
// log only.
bool stream_sees_admin(int fd);
bool stream_sees_vpn_log(int fd);

class CaravanAuth : public AsyncWebHandler, public Component {
 public:
  explicit CaravanAuth(web_server_base::WebServerBase *base) : base_(base) {}
  void set_initial_password(const std::string &p) { this->initial_ = p; }
  void setup() override;
  void dump_config() override;
  // Before web_server (WIFI - 1), so this handler sees every request first.
  float get_setup_priority() const override { return setup_priority::WIFI - 0.5f; }

  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;
  void handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) override;
  /// Only the admin can read this one, on /events or by its own address. Called before setup.
#ifdef USE_TEXT
  void add_admin_only(text::Text *e) { this->add_admin_only_(e, e); }
#endif
#ifdef USE_TEXT_SENSOR
  void add_admin_only(text_sensor::TextSensor *e) { this->add_admin_only_(e, e); }
#endif
  /// Which switches and brightness numbers can't be turned on now. Asked from the web server's task.
  void set_lock_check(std::function<bool(EntityBase *)> &&f) { this->lock_check_ = std::move(f); }
  /// Turns master power on or off. Called from the main loop, once for each accepted request.
  void set_master_action(std::function<void(bool)> &&f) { this->master_action_ = std::move(f); }
  /// Home Assistant's switch for master power. Home Assistant has its own way in, so over the web
  /// this switch is read only: the page and the app have checks of their own.
  void set_master_switch(EntityBase *e) { this->master_switch_ = e; }
  /// Switches master power for Home Assistant. Main loop only. False: refused, nothing was sent.
  bool master_from_home(bool on);
  /// block: why master power can't be switched now, or null. state: "on", "off", "partly" or
  /// "unknown". Both are asked from the web server's task. confirmed: every module the last change
  /// went to reports it, asked from the main loop.
  void set_master_status(std::function<const char *()> &&block, std::function<const char *()> &&state,
                         std::function<bool()> &&confirmed) {
    this->master_block_ = std::move(block);
    this->master_state_ = std::move(state);
    this->master_confirmed_ = std::move(confirmed);
  }
  /// The load split: its state for the page, asked from the web server's task, with the owner's item
  /// names or without and what only an admin sees, and its actions, called from the main loop.
  void set_loads(std::function<std::string(bool, bool)> &&json,
                 std::function<void(const std::string &, const std::string &, const std::string &, const std::string &)> &&act) {
    this->loads_json_ = std::move(json);
    this->loads_act_ = std::move(act);
  }
  /// The level sensor: its state (open, wake, admin), and a change, which answers null or why not. Both are
  /// asked from the web server's task.
  void set_level(std::function<std::string(bool, bool, bool)> &&json,
                 std::function<const char *(const std::string &, const std::string &)> &&act) {
    this->level_json_ = std::move(json);
    this->level_act_ = std::move(act);
  }
#ifdef USE_CARAVAN_PAIRING
  void set_tailscale(tailscale::TailscaleComponent *ts) { this->ts_ = ts; }
#endif

 protected:
  mutable bool not_found_set_{false};  // web server task only
  uint32_t httpd_low_{0};  // least free web server stack seen, bytes

 public:

  /// Forget both passwords, the backup codes and every sign-in, kiosks included: the page is
  /// open until a new admin password is set. For a long press of the unit's button.
  void reset();

 protected:
  void add_admin_only_(EntityBase *e, const void *source);
  std::vector<EntityBase *> admin_only_{};
  void note_view_(AsyncWebServerRequest *req, int s, bool admin, bool phone) const;
  void check_views_();
  int session_of_(AsyncWebServerRequest *req) const;  // index, or -1
  // remote: the request came over Tailscale (see tailnet_peer_()).
  Level level_of_(int s, bool remote) const;
  bool tailnet_peer_(AsyncWebServerRequest *req) const;
  bool setup_open_() const { return this->setup_open_flag_.load(); }  // an unowned unit takes its admin password only for a while
  void setup_closed_page_(AsyncWebServerRequest *req);
  bool hotspot_() const;  // the Wi-Fi setup hotspot is up
  bool van_wifi_(AsyncWebServerRequest *req) const;
  EntityBase *locked_target_(AsyncWebServerRequest *req) const;
  void send_locked_(AsyncWebServerRequest *req);
  bool master_allowed_(int s, Level lv) const;
  std::function<bool(EntityBase *)> lock_check_{};
  bool van_net_(uint32_t &ip, uint32_t &mask) const;  // the unit's van Wi-Fi address, network byte order
  std::function<void(bool)> master_action_{};
  EntityBase *master_switch_{nullptr};
  bool master_switch_hit_(AsyncWebServerRequest *req) const;
  std::function<const char *()> master_block_{};
  std::function<const char *()> master_state_{};
  std::function<bool()> master_confirmed_{};
  // The last change of master power that was accepted, from the page or a phone (mu_ held).
  enum ChangeStatus : uint8_t { CHANGE_NONE = 0, CHANGE_PENDING, CHANGE_DONE, CHANGE_UNCONFIRMED };
  struct MasterChange {
    char id[17];
    bool on;
    ChangeStatus status;
  };
  MasterChange change_{};
  void start_master_(bool on, const char *id);
  std::function<std::string(bool, bool)> loads_json_{};
  std::function<void(const std::string &, const std::string &, const std::string &, const std::string &)> loads_act_{};
  void loads_(AsyncWebServerRequest *req, bool stop, bool tunnel, const uint8_t *key);
  std::function<std::string(bool, bool, bool)> level_json_{};
  std::function<const char *(const std::string &, const std::string &)> level_act_{};
  void level_req_(AsyncWebServerRequest *req, bool tunnel, const uint8_t *key);
  // Goes out with the state and comes back with a change of master power, so a request held up on a
  // slow link can't switch it later: good for 15 seconds, and until master power changes or another
  // change is accepted.
  std::string master_ticket_();
  bool ticket_ok_(const std::string &ticket);
  uint32_t boot_id_{0};
  bool host_ok_(AsyncWebServerRequest *req) const;
  Level needed_(AsyncWebServerRequest *req) const;
  bool admin_fresh_(int s) const;
  bool check_admin_pw_(AsyncWebServerRequest *req, int s, const char *field);
  void hash_pw_(const std::string &pw, uint8_t out[32]) const;
  void hash_code_(const std::string &code, uint8_t out[32]) const;
  std::string new_session_(Role role, const std::string &name = "");
  std::string cookie_(const std::string &tok, bool keep) const;
  void clear_sessions_(bool keep_kiosks);
  void save_();
  void send_json_(AsyncWebServerRequest *req, int code, const std::string &json, const std::string &cookie = "");
  void state_(AsyncWebServerRequest *req, int s, Level lv);
  void login_(AsyncWebServerRequest *req);
  void login_page_(AsyncWebServerRequest *req);
  struct Tries {
    uint8_t addr[16];  // the device's whole address (IPv4 in the first four bytes)
    uint8_t fails;
    bool known;        // signed in as admin from this address since the unit started
    uint32_t lock_until;
    uint32_t last;
  };
  Tries *tries_(AsyncWebServerRequest *req);
  bool locked_(AsyncWebServerRequest *req);
  void failed_(AsyncWebServerRequest *req);
  void passed_(AsyncWebServerRequest *req, bool admin);
  bool admin_session_(AsyncWebServerRequest *req) const;
  bool same_origin_(AsyncWebServerRequest *req) const;

  // Phone pairing (pairing.cpp). Requests from a paired phone's tunnel get family access.
  bool tunnel_key_(AsyncWebServerRequest *req, uint8_t key[32]) const;  // takes no lock
  void tunnel_seen_(const uint8_t key[32]);
  void app_(AsyncWebServerRequest *req, const std::string &url, bool tunnel);
  // Kept out of app_()'s own stack frame: the web server's task has 8 KB.
  __attribute__((noinline)) void app_master_(AsyncWebServerRequest *req, const std::string &url, const uint8_t *key);
  int phone_slot_(const uint8_t key[32]) const;  // index of a paired phone, or -1
  int master_slot_(const uint8_t key[32]) const;  // index in master_phones_, or -1
  void set_master_phone_(const uint8_t key[32], bool allow);
  // App 1.0.1 only: a phone's request to switch master power, waiting to be handed back over the
  // van Wi-Fi.
  struct MasterAsk {
    uint8_t key[32];
    char id[17];
    char token[23];  // empty when none is open
    bool on;
    uint32_t made;  // millis
  };
  MasterAsk ask_{};
  MasterStore master_phones_{};
  ESPPreferenceObject master_phones_pref_;
  bool pair_admin_(AsyncWebServerRequest *req, const std::string &url);
  void clear_phones_();
  void setup_pairing_();
  void reset_pairing_();
  void save_phones_();
  void push_allow_();
  std::string body_;          // a JSON request body, gathered by handleBody (web server task only)
  bool body_over_{false};
  PhoneStore phones_{};
  ESPPreferenceObject phones_pref_;
  bool seen_dirty_{false};
  struct PairRequest {
    char id[17];  // 16 hex digits, empty when the slot is free
    uint8_t key[32];
    char name[PHONE_NAME];
    char check[16];  // "XXXX-XXXX-XXXX", or "XXX-XXX" for an app that only knows the short one
    bool long_check;
    uint32_t created;  // millis
    uint32_t decided;  // millis of approve or reject, 0 while pending
    uint8_t status;    // PairStatus
  };
  PairRequest requests_[PAIR_REQUESTS]{};
  char code_[24]{};  // the one-time code on the Pair a phone page, empty when none
  uint32_t code_made_{0};
#ifdef USE_CARAVAN_PAIRING
  tailscale::TailscaleComponent *ts_{nullptr};
#endif

  web_server_base::WebServerBase *base_;
  std::string initial_;
  AuthStore store_{};
  ESPPreferenceObject pref_;
  uint16_t recovered_{0};             // bit per session signed in with a backup code
  uint32_t admin_seen_[SESSIONS]{};   // millis of each admin session's last admin sign-in or change
  Tries tries_list_[TRY_SLOTS]{};
  // The setup window, opened at start-up and by a button reset, closed by a timeout (so it
  // can't reopen when millis() wraps). Read on the web server's task.
  std::atomic<bool> setup_open_flag_{true};
  void open_setup_window_();
  // Wrong tries for the whole unit, whatever address they come from: a burst of UNIT_TRY_BURST,
  // then one more every UNIT_TRY_REFILL_MS. Many addresses can't buy more guesses than this.
  uint8_t unit_tries_{UNIT_TRY_BURST};
  uint32_t unit_tries_at_{0};
  bool unit_tries_left_(uint32_t now, uint32_t *wait_ms);
  // Requests arrive on the web server's task, the button reset and flash writes run on the main
  // loop: the store and the counters are only touched while holding this.
  mutable std::mutex mu_;
};

}  // namespace esphome::caravan_auth
