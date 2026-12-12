#pragma once
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "esphome/components/web_server_base/web_server_base.h"
#include <string>

namespace esphome::caravan_auth {

static const uint8_t SESSIONS = 8;
static const uint8_t CODES = 8;

// What the unit keeps across restarts. Only hashes: no password, code or session token is stored.
struct AuthStore {
  uint32_t magic;
  uint8_t salt[16];
  uint8_t pw[32];
  uint8_t has_pw;
  uint8_t codes_used;  // bit per code
  uint8_t codes_set;   // number of codes made (0 or CODES)
  uint8_t next_session;
  uint8_t codes[CODES][32];
  uint8_t sessions[SESSIONS][32];
} __attribute__((packed));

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

  /// Forget the password, backup codes and every sign-in: the page is open until a new
  /// password is set. For a long press of the unit's button.
  void reset();

 protected:
  int session_of_(AsyncWebServerRequest *req) const;  // index, or -1
  bool open_() const;
  void hash_pw_(const std::string &pw, uint8_t out[32]) const;
  void hash_code_(const std::string &code, uint8_t out[32]) const;
  std::string new_session_();
  void save_();
  void send_json_(AsyncWebServerRequest *req, int code, const std::string &json, const std::string &cookie = "");
  void login_(AsyncWebServerRequest *req);
  void login_page_(AsyncWebServerRequest *req);
  bool locked_(AsyncWebServerRequest *req);
  void failed_();
  bool same_origin_(AsyncWebServerRequest *req) const;

  web_server_base::WebServerBase *base_;
  std::string initial_;
  AuthStore store_{};
  ESPPreferenceObject pref_;
  uint8_t recovered_{0};  // bit per session signed in with a backup code
  uint8_t fails_{0};
  uint32_t lock_until_{0};
};

}  // namespace esphome::caravan_auth
