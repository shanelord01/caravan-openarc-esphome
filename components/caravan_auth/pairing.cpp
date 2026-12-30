// Phone pairing for Openarc Remote: the Pair a phone card on the page, the enrolment endpoints the
// app calls on the van Wi-Fi, the paired phones list, and family access for a paired phone's
// tunnel. The link, check code and endpoint shapes follow the contract at the top of
// openarc-remote's ios/OpenarcCore/Sources/OpenarcCore/Pairing.swift.
#include "caravan_auth.h"
#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/components/sha256/sha256.h"
#include <esp_http_server.h>
#include <cstring>
#include <ctime>
#include <lwip/sockets.h>
#ifdef USE_CARAVAN_PAIRING
#include "esphome/components/network/util.h"
#include <qrcodegen.h>  // wjtje/qr-code-generator-library (Nayuki, MIT), as ESPHome qr_code uses
#endif

namespace esphome::caravan_auth {

static const char *const TAG = "caravan_auth";
static const uint32_t PHONES_MAGIC = 0xCA2A9001;
static const uint32_t PHONES_KEY = 0x5CA4A0A1;
static const uint32_t CODE_MS = 5 * 60 * 1000;     // a one-time code lasts 5 minutes
static const uint32_t REQUEST_MS = 5 * 60 * 1000;  // a request waits this long for the admin
static const uint32_t ANSWER_MS = 5 * 60 * 1000;   // the answer stays readable this long after
static const uint32_t MASTER_MAGIC = 0xCA2A9002;
static const uint32_t MASTER_KEY = 0x5CA4A0A2;
static const uint32_t TOKEN_MS = 15 * 1000;  // a phone has this long to hand its master token back
static const size_t BODY_MAX = 1024;
enum PairStatus : uint8_t { PAIR_FREE = 0, PAIR_PENDING, PAIR_APPROVED, PAIR_REJECTED };

static std::string json_esc(const std::string &s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    if ((uint8_t) c >= 0x20) o += c;
  }
  return o + "\"";
}

static uint32_t unix_now() {
  time_t t = ::time(nullptr);
  return t > 1700000000 ? (uint32_t) t : 0;  // 0 until the clock is set
}

// Copies a phone or unit name: printable characters only, cut on a whole UTF-8 character.
static void copy_name(char *dst, size_t cap, const std::string &src) {
  size_t n = 0;
  for (size_t i = 0; i < src.size() && n + 1 < cap;) {
    uint8_t c = src[i];
    size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (len == 0 || i + len > src.size()) { i++; continue; }  // not UTF-8: drop the byte
    if (len == 1 && c < 0x20) { i++; continue; }
    if (n + len + 1 > cap) break;
    memcpy(dst + n, src.data() + i, len);
    n += len;
    i += len;
  }
  dst[n] = 0;
}

static bool no_key(const uint8_t *k) {
  return std::all_of(k, k + 32, [](uint8_t b) { return b == 0; });
}

static std::string b64url(const uint8_t *d, size_t n) {
  static const char A[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string o;
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = d[i] << 16 | (i + 1 < n ? d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
    o += A[v >> 18 & 63];
    o += A[v >> 12 & 63];
    if (i + 1 < n) o += A[v >> 6 & 63];
    if (i + 2 < n) o += A[v & 63];
  }
  return o;
}

static std::string hex_upper(const uint8_t *d, size_t n) {
  static const char H[] = "0123456789ABCDEF";
  std::string o;
  for (size_t i = 0; i < n; i++) {
    o += H[d[i] >> 4];
    o += H[d[i] & 15];
  }
  return o;
}

static bool parse_key(const std::string &s, uint8_t out[32]) {
  if (s.size() != 72 || s.compare(0, 8, "nodekey:") != 0) return false;
  for (int i = 0; i < 32; i++) {
    auto nib = [](char c) -> int {
      if (c >= '0' && c <= '9') return c - '0';
      if (c >= 'a' && c <= 'f') return c - 'a' + 10;
      if (c >= 'A' && c <= 'F') return c - 'A' + 10;
      return -1;
    };
    int hi = nib(s[8 + 2 * i]), lo = nib(s[9 + 2 * i]);
    if (hi < 0 || lo < 0) return false;
    out[i] = hi << 4 | lo;
  }
  return !std::all_of(out, out + 32, [](uint8_t b) { return b == 0; });
}

// The check code both sides show: the first 60 bits of SHA-256 of the raw key and the one-time
// code, "XXXX-XXXX-XXXX". Too long to make another key that gives the same one.
static void check_code_long(const uint8_t key[32], const std::string &code, char out[15]) {
  static const char TEXT[] = "openarc-pair-2";
  static const char DIGITS[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
  sha256::SHA256 h;
  h.init();
  h.add((const uint8_t *) TEXT, sizeof(TEXT));  // with its closing zero byte
  h.add(key, 32);
  h.add((const uint8_t *) code.data(), code.size());
  h.calculate();
  uint8_t d[32];
  h.get_bytes(d);
  uint64_t v = 0;
  for (int i = 0; i < 8; i++) v = v << 8 | d[i];
  for (int i = 0; i < 12; i++, v <<= 5) {
    if (i == 4 || i == 8) *out++ = '-';
    *out++ = DIGITS[v >> 59];
  }
  *out = 0;
}

// The one for apps from before the long code: SHA-256 of the raw key, first 3 bytes, "XXX-XXX".
static void check_code(const uint8_t key[32], char out[8]) {
  sha256::SHA256 h;
  h.init();
  h.add(key, 32);
  h.calculate();
  uint8_t d[32];
  h.get_bytes(d);
  std::string x = hex_upper(d, 3);
  snprintf(out, 8, "%s-%s", x.substr(0, 3).c_str(), x.substr(3).c_str());
}

// Reads a flat JSON object of strings and numbers. Values that are not strings are kept as their
// text. False if it isn't such an object.
static bool parse_flat_json(const std::string &s, std::vector<std::pair<std::string, std::string>> &out) {
  size_t i = 0, n = s.size();
  auto ws = [&]() { while (i < n && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) i++; };
  auto str = [&](std::string &o) -> bool {
    if (i >= n || s[i] != '"') return false;
    i++;
    while (i < n && s[i] != '"') {
      char c = s[i++];
      if ((uint8_t) c < 0x20) return false;
      if (c != '\\') { o += c; continue; }
      if (i >= n) return false;
      char e = s[i++];
      switch (e) {
        case '"': case '\\': case '/': o += e; break;
        case 'b': case 'f': case 'n': case 'r': case 't': o += ' '; break;
        case 'u': {
          if (i + 4 > n) return false;
          uint32_t cp = 0;
          for (int k = 0; k < 4; k++) {
            char h = s[i++];
            cp <<= 4;
            if (h >= '0' && h <= '9') cp |= h - '0';
            else if (h >= 'a' && h <= 'f') cp |= h - 'a' + 10;
            else if (h >= 'A' && h <= 'F') cp |= h - 'A' + 10;
            else return false;
          }
          if (cp >= 0xD800 && cp <= 0xDFFF) { o += '?'; break; }  // surrogate halves: not worth it in a name
          if (cp < 0x80) o += (char) cp;
          else if (cp < 0x800) { o += (char) (0xC0 | cp >> 6); o += (char) (0x80 | (cp & 63)); }
          else { o += (char) (0xE0 | cp >> 12); o += (char) (0x80 | (cp >> 6 & 63)); o += (char) (0x80 | (cp & 63)); }
          break;
        }
        default: return false;
      }
      if (o.size() > 256) return false;
    }
    if (i >= n) return false;
    i++;
    return true;
  };
  ws();
  if (i >= n || s[i] != '{') return false;
  i++;
  ws();
  if (i < n && s[i] == '}') return true;
  while (i < n) {
    std::string k, v;
    ws();
    if (!str(k)) return false;
    ws();
    if (i >= n || s[i] != ':') return false;
    i++;
    ws();
    if (i < n && s[i] == '"') {
      if (!str(v)) return false;
    } else {
      while (i < n && s[i] != ',' && s[i] != '}' && s[i] != ' ' && s[i] != '\n' && s[i] != '\r' && s[i] != '\t') {
        if (s[i] == '{' || s[i] == '[' || s[i] == '"') return false;  // nested values aren't expected
        v += s[i++];
      }
      if (v.empty()) return false;
    }
    out.emplace_back(k, v);
    if (out.size() > 16) return false;
    ws();
    if (i < n && s[i] == ',') { i++; continue; }
    if (i < n && s[i] == '}') { i++; ws(); return i == n; }
    return false;
  }
  return false;
}

// A phone name from the app: trimmed, 1 to 64 characters. Empty if it isn't.
static std::string phone_name(const std::string &in) {
  size_t a = 0, b = in.size();
  while (a < b && (in[a] == ' ' || in[a] == '\t' || in[a] == '\n' || in[a] == '\r')) a++;
  while (b > a && (in[b - 1] == ' ' || in[b - 1] == '\t' || in[b - 1] == '\n' || in[b - 1] == '\r')) b--;
  std::string s = in.substr(a, b - a);
  size_t chars = 0;
  for (char c : s) chars += ((uint8_t) c & 0xC0) != 0x80;
  return chars >= 1 && chars <= 64 ? s : std::string();
}

static const std::string *field(const std::vector<std::pair<std::string, std::string>> &f, const char *k) {
  for (auto &p : f)
    if (p.first == k) return &p.second;
  return nullptr;
}

void CaravanAuth::handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
  if (index == 0) {
    this->body_.clear();
    this->body_over_ = total > BODY_MAX;
  }
  if (this->body_over_) return;
  if (this->body_.size() + len > BODY_MAX) { this->body_over_ = true; return; }
  this->body_.append((const char *) data, len);
}

// The node key of the paired phone this request came from over Tailcat. The tunnel can't be
// spoofed from the LAN: the reply to a forged source address goes into the tunnel, so the TCP
// connection never opens.
bool CaravanAuth::tunnel_key_(AsyncWebServerRequest *req, uint8_t key[32]) const {
#if defined(USE_CARAVAN_PAIRING) && LWIP_IPV6
  if (this->ts_ == nullptr) return false;
  httpd_req_t *r = *req;
  int fd = httpd_req_to_sockfd(r);
  struct sockaddr_storage a {};
  socklen_t l = sizeof(a);
  if (fd < 0 || lwip_getpeername(fd, (struct sockaddr *) &a, &l) != 0 || a.ss_family != AF_INET6) return false;
  const uint8_t *ip = ((struct sockaddr_in6 *) &a)->sin6_addr.un.u8_addr;
  static const uint8_t PREFIX[6] = {0xfd, 0x7a, 0x11, 0x5c, 0xa1, 0xe0};  // fd7a:115c:a1e0::/48
  if (memcmp(ip, PREFIX, 6) != 0) return false;
  return this->ts_->tailcat_client_for_addr(ip, key);
#else
  return false;
#endif
}

void CaravanAuth::tunnel_seen_(const uint8_t key[32]) {
  uint32_t now = unix_now();
  if (now == 0) return;
  for (auto &p : this->phones_.phones) {
    if (memcmp(p.key, key, 32) != 0) continue;
    if (now - p.seen >= 60) {  // the page polls: a minute is close enough
      p.seen = now;
      this->seen_dirty_ = true;
    }
    return;
  }
}

void CaravanAuth::setup_pairing_() {
  this->phones_pref_ = global_preferences->make_preference<PhoneStore>(PHONES_KEY, true);
  if (!this->phones_pref_.load(&this->phones_) || this->phones_.magic != PHONES_MAGIC) {
    memset(&this->phones_, 0, sizeof(this->phones_));
    this->phones_.magic = PHONES_MAGIC;
  }
  for (auto &p : this->phones_.phones) p.name[PHONE_NAME - 1] = 0;
  this->master_phones_pref_ = global_preferences->make_preference<MasterStore>(MASTER_KEY, true);
  if (!this->master_phones_pref_.load(&this->master_phones_) || this->master_phones_.magic != MASTER_MAGIC) {
    memset(&this->master_phones_, 0, sizeof(this->master_phones_));
    this->master_phones_.magic = MASTER_MAGIC;
  }
  // A phone removed, or removed and paired again, by firmware that doesn't know this list loses its
  // place here too.
  bool stale = false;
  for (int i = 0; i < PHONES; i++) {
    uint8_t *k = this->master_phones_.keys[i];
    if (no_key(k)) continue;
    const int slot = this->phone_slot_(k);
    if (slot >= 0 && this->phones_.phones[slot].added == this->master_phones_.added[i]) continue;
    memset(k, 0, 32);
    stale = true;
  }
  if (stale) this->save_phones_();
  this->push_allow_();
  // Last seen times change on every visit; they reach flash at most every 30 minutes.
  this->set_interval("phones_seen", 30 * 60 * 1000, [this]() {
    bool dirty;
    {
      std::lock_guard<std::mutex> lock(this->mu_);
      dirty = this->seen_dirty_;
      this->seen_dirty_ = false;
    }
    if (dirty) this->save_phones_();
  });
}

void CaravanAuth::save_phones_() {
  this->defer("save_phones", [this]() {
    PhoneStore copy;
    MasterStore master;
    {
      std::lock_guard<std::mutex> lock(this->mu_);
      copy = this->phones_;
      master = this->master_phones_;
    }
    this->phones_pref_.save(&copy);
    this->master_phones_pref_.save(&master);
    global_preferences->sync();
  });
}

// Hands the paired phones' keys to Tailcat, on the main loop. A removed phone's tunnel closes.
void CaravanAuth::push_allow_() {
#ifdef USE_CARAVAN_PAIRING
  this->defer("push_allow", [this]() {
    if (this->ts_ == nullptr) return;
    std::vector<std::array<uint8_t, 32>> keys;
    {
      std::lock_guard<std::mutex> lock(this->mu_);
      for (auto &p : this->phones_.phones) {
        if (std::all_of(p.key, p.key + 32, [](uint8_t b) { return b == 0; })) continue;
        std::array<uint8_t, 32> k;
        memcpy(k.data(), p.key, 32);
        keys.push_back(k);
      }
    }
    this->ts_->set_tailcat_extra_allow(keys);
  });
#endif
}

// The unit's button reset (mu_ held): forget every phone and give the unit a new Tailcat address,
// so the old one is worthless.
void CaravanAuth::reset_pairing_() { this->clear_phones_(); }

void CaravanAuth::clear_phones_() {
  memset(this->phones_.phones, 0, sizeof(this->phones_.phones));
  memset(this->master_phones_.keys, 0, sizeof(this->master_phones_.keys));
  memset(&this->ask_, 0, sizeof(this->ask_));
  memset(this->requests_, 0, sizeof(this->requests_));
  memset(this->code_, 0, sizeof(this->code_));
  this->seen_dirty_ = false;
  this->save_phones_();
  this->push_allow_();
#ifdef USE_CARAVAN_PAIRING
  this->defer("tailcat_forget", [this]() {
    if (this->ts_ != nullptr) this->ts_->request_tailcat_forget_identity();
  });
#endif
  ESP_LOGW(TAG, "Paired phones cleared; remote access gets a new address");
}

int CaravanAuth::phone_slot_(const uint8_t key[32]) const {
  for (int i = 0; i < PHONES; i++)
    if (!no_key(key) && memcmp(this->phones_.phones[i].key, key, 32) == 0) return i;
  return -1;
}

int CaravanAuth::master_slot_(const uint8_t key[32]) const {
  for (int i = 0; i < PHONES; i++)
    if (!no_key(key) && memcmp(this->master_phones_.keys[i], key, 32) == 0) return i;
  return -1;
}

void CaravanAuth::set_master_phone_(const uint8_t key[32], bool allow) {
  int i = this->master_slot_(key);
  if (allow && i < 0) {
    const int slot = this->phone_slot_(key);
    for (int n = 0; slot >= 0 && n < PHONES; n++) {
      if (!no_key(this->master_phones_.keys[n])) continue;
      memcpy(this->master_phones_.keys[n], key, 32);
      this->master_phones_.added[n] = this->phones_.phones[slot].added;
      return;
    }
  }
  if (allow) return;
  if (i >= 0) memset(this->master_phones_.keys[i], 0, 32);
  if (memcmp(this->ask_.key, key, 32) == 0) memset(&this->ask_, 0, sizeof(this->ask_));
}

// Master power for a paired phone the admin has allowed (mu_ held), through Tailcat from anywhere:
// POST /app/v1/master/set. App 1.0.1 only knows the older way, which works on the van Wi-Fi: it asks
// with POST /app/v1/master, gets a one-time token and hands that back over the van Wi-Fi.
// key: the tunnel's phone, null outside it.
void CaravanAuth::app_master_(AsyncWebServerRequest *req, const std::string &url, const uint8_t *key) {
  const bool post = req->method() == HTTP_POST, get = req->method() == HTTP_GET;
  const uint32_t now = millis();
  auto refuse = [&](int code, const char *reason, const char *words) {
    this->send_json_(req, code, std::string("{\"error\":\"") + words + "\",\"reason\":\"" + reason + "\"}");
  };
  // What must hold when a phone asks, and again when it hands a token back.
  auto blocked = [&](const uint8_t *k) -> bool {
    const char *why = this->master_block_ ? this->master_block_() : "not_connected";
    if (this->phone_slot_(k) < 0 || this->master_slot_(k) < 0) {
      refuse(403, "not_allowed", "The unit's admin hasn't allowed master power on this phone.");
    } else if (why != nullptr) {
      refuse(409, why, strcmp(why, "storage_mode") == 0 ? "The system is in Storage mode."
                       : strcmp(why, "no_master") == 0  ? "The system has not reported a Master Switch."
                                                        : "Not connected to the display.");
    } else if (this->change_.status == CHANGE_PENDING) {
      refuse(409, "busy", "Master power is already changing.");
    } else {
      return false;
    }
    return true;
  };
  if (this->ask_.token[0] && now - this->ask_.made >= TOKEN_MS) memset(&this->ask_, 0, sizeof(this->ask_));

  if (url == "/app/v1/master/confirm" && post) {
    char origin[8];
    if (req->get_header_to("Origin", origin) != 0) {  // the app sends none
      this->send_json_(req, 400, "{\"error\":\"Request from a website refused.\"}");
      return;
    }
    if (this->locked_(req)) return;
    const std::string token = req->arg("token");
    const bool open = this->ask_.token[0] != 0;
    const bool right = open && token.size() == strlen(this->ask_.token) &&
                       constant_time_equals((const uint8_t *) token.data(), (const uint8_t *) this->ask_.token, token.size());
    const MasterAsk ask = this->ask_;
    if (right) memset(&this->ask_, 0, sizeof(this->ask_));  // used up, whatever comes next
    if (!this->van_wifi_(req)) { refuse(403, "not_wifi", "Master power only works on the same Wi-Fi as the unit."); return; }
    if (!right) {
      if (open) this->failed_(req);  // a wrong token while one is open counts as a wrong try
      refuse(410, "token", "That took too long or was already used. Try again.");
      return;
    }
    if (blocked(ask.key)) return;
    ESP_LOGI(TAG, "Master power %s, from %s", ask.on ? "on" : "off", this->phones_.phones[this->phone_slot_(ask.key)].name);
    this->start_master_(ask.on, ask.id);
    this->send_json_(req, 202, std::string("{\"id\":\"") + ask.id + "\"}");
    return;
  }

  const bool set = url == "/app/v1/master/set" && post;
  if (!set && (url != "/app/v1/master" || !(post || get))) { this->send_json_(req, 404, "{\"error\":\"Unknown request.\"}"); return; }
  if (key == nullptr || this->phone_slot_(key) < 0) {
    refuse(403, "not_tunnel", "Only a paired phone can ask this, through Tailcat.");
    return;
  }
  this->tunnel_seen_(key);
  if (get) {
    static const char *const STATUS[] = {"", "pending", "done", "unconfirmed"};
    std::string j = std::string("{\"v\":1,\"allowed\":") + (this->master_slot_(key) >= 0 ? "true" : "false") + ",\"state\":\"" +
                    (this->master_state_ ? this->master_state_() : "unknown") + "\",\"anywhere\":true,\"ticket\":\"" + this->master_ticket_() + "\",\"change\":";
    if (this->change_.status == CHANGE_NONE) {
      j += "null}";
    } else {
      j += std::string("{\"id\":\"") + this->change_.id + "\",\"do\":\"" + (this->change_.on ? "on" : "off") +
           "\",\"status\":\"" + STATUS[this->change_.status] + "\"}}";
    }
    this->send_json_(req, 200, j);
    return;
  }
  const std::string act = req->arg("do");
  if (act != "on" && act != "off") { this->send_json_(req, 400, "{\"error\":\"Unknown request.\"}"); return; }
  if (set) {
    char origin[8];
    if (req->get_header_to("Origin", origin) != 0) {  // the app sends none
      this->send_json_(req, 400, "{\"error\":\"Request from a website refused.\"}");
      return;
    }
    // The app makes the id, so it can look for its change when the answer is lost.
    const std::string id = req->arg("id");
    if (id.size() != 16 || id.find_first_not_of("0123456789abcdef") != std::string::npos) {
      this->send_json_(req, 400, "{\"error\":\"Unknown request.\"}");
      return;
    }
    // The same request again, after a lost answer: already accepted, so never sent twice.
    const bool again = this->change_.status != CHANGE_NONE && id == this->change_.id &&
                       this->change_.on == (act == "on") && this->master_slot_(key) >= 0;
    if (!again) {
      if (blocked(key)) return;
      if (!this->ticket_ok_(req->arg("ticket"))) {
        refuse(409, "stale", "That took too long, or master power changed. Try again.");
        return;
      }
      ESP_LOGI(TAG, "Master power %s, from %s", act.c_str(), this->phones_.phones[this->phone_slot_(key)].name);
      this->start_master_(act == "on", id.c_str());
    }
    this->send_json_(req, 202, "{\"id\":\"" + id + "\"}");
    return;
  }
  if (blocked(key)) return;
  uint32_t ip = 0, mask = 0;
  if (!this->van_net_(ip, mask)) { refuse(409, "no_wifi", "The unit isn't on Wi-Fi."); return; }
  const uint8_t *b = (const uint8_t *) &ip;
  char at[16];
  snprintf(at, sizeof(at), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
  uint8_t raw[16];
  memset(&this->ask_, 0, sizeof(this->ask_));
  memcpy(this->ask_.key, key, 32);
  random_bytes(raw, 8);
  format_hex_to(this->ask_.id, sizeof(this->ask_.id), raw, 8);
  random_bytes(raw, sizeof(raw));
  strncpy(this->ask_.token, b64url(raw, sizeof(raw)).c_str(), sizeof(this->ask_.token) - 1);  // 22 characters
  this->ask_.on = act == "on";
  this->ask_.made = now;
  this->send_json_(req, 200, std::string("{\"id\":\"") + this->ask_.id + "\",\"token\":\"" + this->ask_.token +
                                 "\",\"at\":\"" + at + "\",\"expires_in\":" + to_string(TOKEN_MS / 1000) + "}");
}

void CaravanAuth::app_(AsyncWebServerRequest *req, const std::string &url, bool tunnel) {
#ifndef USE_CARAVAN_PAIRING
  this->send_json_(req, 404, "{\"error\":\"Not in this firmware.\"}");
#else
  bool post = req->method() == HTTP_POST;
  if (req->method() != HTTP_GET && !this->host_ok_(req)) {
    this->body_.clear();
    this->send_json_(req, 403, "{\"error\":\"Open this page by the unit's address or openarc.local.\"}");
    return;
  }
  if (url == "/app/v1/info" && !post) {
    char mac[MAC_ADDRESS_BUFFER_SIZE];
    get_mac_address_into_buffer(mac);
    uint8_t key[32];
    std::string fp;
    if (this->ts_ != nullptr && this->ts_->tailcat_server_key(key)) {
      sha256::SHA256 h;
      h.init();
      h.add(key, 32);
      h.calculate();
      uint8_t d[32];
      h.get_bytes(d);
      fp = hex_upper(d, 8);
    }
#ifdef ESPHOME_PROJECT_VERSION
    const char *fw = ESPHOME_PROJECT_VERSION;
#else
    const char *fw = ESPHOME_VERSION;
#endif
    this->send_json_(req, 200, std::string("{\"unit\":") + json_esc(mac) + ",\"name\":" +
                                   json_esc(App.get_friendly_name().c_str()) + ",\"firmware\":" + json_esc(fw) +
                                   ",\"api\":1,\"key\":" + json_esc(fp) + "}");
    return;
  }

  std::lock_guard<std::mutex> lock(this->mu_);
  uint32_t now = millis();
  for (auto &r : this->requests_) {
    if (r.id[0] == 0) continue;
    if (r.status == PAIR_PENDING && now - r.created >= REQUEST_MS) { r.status = PAIR_REJECTED; r.decided = stamp(now); r.created = 0; }
    if (r.status != PAIR_PENDING && r.decided != 0 && now - r.decided >= ANSWER_MS) memset(&r, 0, sizeof(r));
  }

  if (this->code_[0] && now - this->code_made_ >= CODE_MS) memset(this->code_, 0, sizeof(this->code_));
  if (!(url == "/app/v1/pair" && post)) { this->body_.clear(); this->body_over_ = false; }

  if (this->master_action_ && url.compare(0, 14, "/app/v1/master") == 0) {
    uint8_t key[32];
    this->app_master_(req, url, tunnel && this->tunnel_key_(req, key) ? key : nullptr);
    return;
  }

  if (url == "/app/v1/pair" && post) {
    // Pairing happens on the van Wi-Fi only: over the tunnel a phone is already paired.
    if (tunnel) { this->body_.clear(); this->send_json_(req, 403, "{\"error\":\"Pair on the same Wi-Fi as the unit.\"}"); return; }
    if (this->locked_(req)) { this->body_.clear(); return; }
    std::vector<std::pair<std::string, std::string>> f;
    uint8_t key[32];
    const std::string *v, *code, *pk, *name;
    if (this->body_over_ || !parse_flat_json(this->body_, f) || (v = field(f, "v")) == nullptr || *v != "1" ||
        (code = field(f, "code")) == nullptr || (pk = field(f, "public_key")) == nullptr ||
        (name = field(f, "name")) == nullptr || !parse_key(*pk, key) || phone_name(*name).empty()) {
      this->body_.clear();
      this->send_json_(req, 400, "{\"error\":\"Malformed request.\"}");
      return;
    }
    this->body_.clear();
    bool live = this->code_[0] != 0 && now - this->code_made_ < CODE_MS;
    if (!live || code->size() != strlen(this->code_) ||
        !constant_time_equals((const uint8_t *) code->data(), (const uint8_t *) this->code_, code->size())) {
      if (live) this->failed_(req);  // a wrong code while one is open counts as a wrong try
      this->send_json_(req, 410, "{\"error\":\"The code has expired or was already used.\"}");
      return;
    }
    this->passed_(req, false);
    PairRequest *slot = nullptr;
    for (auto &r : this->requests_)
      if (slot == nullptr && r.id[0] == 0) slot = &r;
    for (auto &r : this->requests_)  // full: the oldest answer read for at least a minute makes room
      if (r.status != PAIR_PENDING && r.decided != 0 && now - r.decided >= 60000 &&
          (slot == nullptr || now - r.decided > now - slot->decided))
        slot = &r;
    if (slot == nullptr) {
      this->send_json_(req, 429, "{\"error\":\"Too many phones are waiting. Try again in a few minutes.\",\"wait\":60}");
      return;
    }
    memset(this->code_, 0, sizeof(this->code_));  // spent: the next try with it gets 410
    memset(slot, 0, sizeof(*slot));
    uint8_t raw[8];
    random_bytes(raw, sizeof(raw));
    format_hex_to(slot->id, sizeof(slot->id), raw, sizeof(raw));
    memcpy(slot->key, key, 32);
    copy_name(slot->name, PHONE_NAME, phone_name(*name));
    if (slot->name[0] == 0) strcpy(slot->name, "Phone");
    const std::string *k = field(f, "k");
    slot->long_check = k != nullptr && *k == "2";
    if (slot->long_check) {
      check_code_long(key, *code, slot->check);
    } else {
      check_code(key, slot->check);
    }
    slot->created = now;
    slot->status = PAIR_PENDING;
    ESP_LOGI(TAG, "Phone asks to pair: %s (%s)", slot->name, slot->check);
    this->send_json_(req, 202, std::string("{\"request\":\"") + slot->id + "\",\"check\":\"" + slot->check +
                                   "\"" + (slot->long_check ? ",\"k\":2" : "") + ",\"expires_in\":" +
                                   to_string(REQUEST_MS / 1000) + "}");
    return;
  }

  if (url.compare(0, 13, "/app/v1/pair/") == 0 && !post) {
    std::string id = url.substr(13);
    for (auto &r : this->requests_) {
      if (r.id[0] == 0 || id.size() != 16 || id != r.id) continue;
      const char *st = r.status == PAIR_PENDING ? "pending" : r.status == PAIR_APPROVED ? "approved"
                       : r.created == 0 ? "expired" : "rejected";
      this->send_json_(req, 200, std::string("{\"status\":\"") + st + "\"}");
      return;
    }
    this->send_json_(req, 404, "{\"error\":\"Unknown request.\"}");
    return;
  }
  this->send_json_(req, 404, "{\"error\":\"Unknown request.\"}");
#endif
}

// The admin's side, under /auth/ (mu_ held, admin already checked). False if the URL isn't one.
bool CaravanAuth::pair_admin_(AsyncWebServerRequest *req, const std::string &url) {
  if (url.compare(0, 11, "/auth/pair_") != 0 && url != "/auth/phone_remove" && url != "/auth/phone_master")
    return false;
#ifndef USE_CARAVAN_PAIRING
  this->send_json_(req, 400, "{\"error\":\"This firmware has no remote access.\"}");
  return true;
#else
  uint32_t now = millis();
  for (auto &r : this->requests_) {
    if (r.id[0] == 0) continue;
    if (r.status == PAIR_PENDING && now - r.created >= REQUEST_MS) { r.status = PAIR_REJECTED; r.decided = stamp(now); r.created = 0; }
    if (r.status != PAIR_PENDING && r.decided != 0 && now - r.decided >= ANSWER_MS) memset(&r, 0, sizeof(r));
  }
  if (this->code_[0] && now - this->code_made_ >= CODE_MS) memset(this->code_, 0, sizeof(this->code_));

  if (url == "/auth/pair_start") {
    std::string addr;
    if (this->ts_ == nullptr || !this->ts_->tailcat_address(addr)) {
      this->send_json_(req, 400, "{\"error\":\"Remote access isn't ready yet. Try again in a minute.\"}");
      return true;
    }
    std::string lan;
    for (auto &ip : network::get_ip_addresses()) {
      if (!ip.is_set() || !ip.is_ip4()) continue;
      char b[network::IP_ADDRESS_BUFFER_SIZE];
      lan = ip.str_to(b);
      break;
    }
    if (lan.empty() || lan == "0.0.0.0") {
      this->send_json_(req, 400, "{\"error\":\"The unit isn't on Wi-Fi.\"}");
      return true;
    }
    uint8_t raw[16];
    random_bytes(raw, sizeof(raw));
    std::string code = b64url(raw, sizeof(raw));  // 22 characters, 128 bits
    strncpy(this->code_, code.c_str(), sizeof(this->code_) - 1);
    this->code_made_ = now;
    char nm[65];
    copy_name(nm, sizeof(nm), App.get_friendly_name().c_str());
    if (nm[0] == 0) strcpy(nm, "Openarc");
    std::string payload = std::string("{\"v\":1,\"k\":2,\"a\":") + json_esc(addr) + ",\"c\":" + json_esc(code) +
                          ",\"n\":" + json_esc(nm) + ",\"l\":" + json_esc(lan) + "}";
    std::string link = "openarc-remote://pair#" + b64url((const uint8_t *) payload.data(), payload.size());
    // The QR code goes to the page as rows of hex, one bit per module; the page draws it.
    std::string rows;
    int size = 0;
    {
      std::vector<uint8_t> qr(qrcodegen_BUFFER_LEN_MAX), tmp(qrcodegen_BUFFER_LEN_MAX);
      if (qrcodegen_encodeText(link.c_str(), tmp.data(), qr.data(), qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN,
                               qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true)) {
        size = qrcodegen_getSize(qr.data());
        for (int y = 0; y < size; y++) {
          rows += y ? ",\"" : "\"";
          for (int x = 0; x < size; x += 4) {
            int v = 0;
            for (int k = 0; k < 4; k++) v = v << 1 | (x + k < size && qrcodegen_getModule(qr.data(), x + k, y));
            rows += "0123456789abcdef"[v];
          }
          rows += "\"";
        }
      }
    }
    ESP_LOGI(TAG, "Pair a phone: one-time code made (5 minutes)");
    this->send_json_(req, 200, std::string("{\"link\":") + json_esc(link) + ",\"expires_in\":" +
                                   to_string(CODE_MS / 1000) + ",\"name\":" + json_esc(nm) +
                                   ",\"qr\":{\"size\":" + to_string(size) + ",\"rows\":[" + rows + "]}}");
    return true;
  }
  if (url == "/auth/pair_stop") {
    memset(this->code_, 0, sizeof(this->code_));
    this->send_json_(req, 200, "{\"ok\":true}");
    return true;
  }
  if (url == "/auth/pair_state") {
    std::string j = std::string("{\"code\":") + (this->code_[0] ? "true" : "false") + ",\"expires_in\":" +
                    to_string(this->code_[0] ? (CODE_MS - (now - this->code_made_) + 999) / 1000 : 0) + ",\"pending\":[";
    bool first = true;
    for (auto &r : this->requests_) {
      if (r.id[0] == 0 || r.status != PAIR_PENDING) continue;
      j += std::string(first ? "" : ",") + "{\"id\":\"" + r.id + "\",\"name\":" + json_esc(r.name) + ",\"check\":\"" +
           r.check + "\"" + (r.long_check ? ",\"k\":2" : "") + "}";
      first = false;
    }
    j += "],\"phones\":[";
    first = true;
    for (int i = 0; i < PHONES; i++) {
      Phone &p = this->phones_.phones[i];
      if (std::all_of(p.key, p.key + 32, [](uint8_t b) { return b == 0; })) continue;
      char ck[8];
      check_code(p.key, ck);
      j += std::string(first ? "" : ",") + "{\"id\":" + to_string(i) + ",\"name\":" + json_esc(p.name) +
           ",\"check\":\"" + ck + "\",\"added\":" + to_string(p.added) + ",\"seen\":" + to_string(p.seen) +
           (this->master_action_ ? std::string(",\"master\":") + (this->master_slot_(p.key) >= 0 ? "true" : "false") : "") + "}";
      first = false;
    }
    this->send_json_(req, 200, j + "],\"max\":" + to_string(PHONES) + "}");
    return true;
  }
  if (url == "/auth/pair_approve" || url == "/auth/pair_reject") {
    std::string id = req->arg("id");
    PairRequest *r = nullptr;
    for (auto &x : this->requests_)
      if (x.id[0] && x.status == PAIR_PENDING && id.size() == 16 && id == x.id) r = &x;
    if (r == nullptr) {
      this->send_json_(req, 400, "{\"error\":\"That request has gone. Ask the phone to try again.\"}");
      return true;
    }
    if (url == "/auth/pair_reject") {
      r->status = PAIR_REJECTED;
      r->decided = stamp(now);
      ESP_LOGI(TAG, "Pairing turned down: %s", r->name);
      this->send_json_(req, 200, "{\"ok\":true}");
      return true;
    }
    // The same phone again replaces its old entry; otherwise a free slot.
    int slot = this->phone_slot_(r->key);
    for (int i = 0; i < PHONES && slot < 0; i++)
      if (std::all_of(this->phones_.phones[i].key, this->phones_.phones[i].key + 32, [](uint8_t b) { return b == 0; }))
        slot = i;
    if (slot < 0) {
      this->send_json_(req, 400, "{\"error\":\"8 phones are paired already. Remove one first.\"}");
      return true;
    }
    Phone &p = this->phones_.phones[slot];
    memset(&p, 0, sizeof(p));
    memcpy(p.key, r->key, 32);
    memcpy(p.name, r->name, PHONE_NAME);
    p.added = unix_now();
    this->set_master_phone_(r->key, false);  // master power needs the admin's OK again
    r->status = PAIR_APPROVED;
    r->decided = stamp(now);
    this->save_phones_();
    this->push_allow_();
    ESP_LOGI(TAG, "Phone paired: %s", p.name);
    this->send_json_(req, 200, "{\"ok\":true}");
    return true;
  }
  if (url == "/auth/pair_reset") {  // Reset remote access: every phone pairs again
    this->clear_phones_();
    this->send_json_(req, 200, "{\"ok\":true}");
    return true;
  }
  if (url == "/auth/phone_remove" || url == "/auth/phone_master") {
    std::string a = req->arg("id");
    int i = a.empty() ? -1 : atoi(a.c_str());
    if (i < 0 || i >= PHONES ||
        std::all_of(this->phones_.phones[i].key, this->phones_.phones[i].key + 32, [](uint8_t b) { return b == 0; })) {
      this->send_json_(req, 400, "{\"error\":\"No such phone.\"}");
      return true;
    }
    if (url == "/auth/phone_master") {  // may this phone switch master power?
      const std::string act = req->arg("do");
      if (!this->master_action_ || !this->store_.has_pw || (act != "on" && act != "off")) {
        this->send_json_(req, 400, "{\"error\":\"Unknown request.\"}");
        return true;
      }
      this->set_master_phone_(this->phones_.phones[i].key, act == "on");
      ESP_LOGI(TAG, "Master power %s for phone: %s", act == "on" ? "allowed" : "not allowed", this->phones_.phones[i].name);
      this->save_phones_();
      this->send_json_(req, 200, "{\"ok\":true}");
      return true;
    }
    this->set_master_phone_(this->phones_.phones[i].key, false);
    ESP_LOGI(TAG, "Phone removed: %s", this->phones_.phones[i].name);
    memset(&this->phones_.phones[i], 0, sizeof(Phone));
    this->save_phones_();
    this->push_allow_();
    this->send_json_(req, 200, "{\"ok\":true}");
    return true;
  }
  this->send_json_(req, 400, "{\"error\":\"Unknown request.\"}");
  return true;
#endif
}

}  // namespace esphome::caravan_auth
