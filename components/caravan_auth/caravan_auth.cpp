#include "caravan_auth.h"
#include "esphome/core/application.h"
#ifdef USE_CONTROLLER_REGISTRY
#include "esphome/core/controller_registry.h"
#endif
#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/components/sha256/sha256.h"
#include <esp_http_server.h>
#include <esp_netif.h>
#include <algorithm>
#include <atomic>
#include <cinttypes>
#include <cstring>
#include <iterator>
#include <lwip/sockets.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "esphome/components/web_server_base/origin.h"
#ifdef USE_CRASH_REPORT
#include "esphome/components/crash_report/crash_report.h"
#endif
#ifdef USE_CAPTIVE_PORTAL
#include "esphome/components/captive_portal/captive_portal.h"
#endif

// httpd_start is wrapped at link time to change ESPHome's web server settings:
// - More stack. The web server's task sends page traffic itself. Over the VPN that send runs the
//   whole path on its stack (lwIP core locking): TCP/IP, WireGuard encryption, UDP/IP and the
//   Wi-Fi driver. ESPHome gives the task 4512 bytes, which overflowed.
// - TCP keep-alive, so a phone that went away without closing (out of range, app killed) is
//   dropped within about 20 s instead of holding one of the few connections.
static const size_t HTTPD_STACK = 8192;
static httpd_handle_t s_httpd = nullptr;
extern "C" esp_err_t __real_httpd_start(httpd_handle_t *handle, const httpd_config_t *config);
extern "C" esp_err_t __wrap_httpd_start(httpd_handle_t *handle, const httpd_config_t *config) {
  httpd_config_t c = *config;
  if (c.stack_size < HTTPD_STACK) c.stack_size = HTTPD_STACK;
  c.keep_alive_enable = true;
  c.keep_alive_idle = 5;
  c.keep_alive_interval = 5;
  c.keep_alive_count = 3;
  esp_err_t err = __real_httpd_start(handle, &c);
  if (err == ESP_OK && c.server_port == 80) s_httpd = *handle;   // the page's server, not one on another port
  return err;
}
// Forgets the page's server when it stops, so the connection count never reads a freed server.
extern "C" esp_err_t __real_httpd_stop(httpd_handle_t handle);
extern "C" esp_err_t __wrap_httpd_stop(httpd_handle_t handle) {
  if (handle != nullptr && handle == s_httpd) s_httpd = nullptr;
  return __real_httpd_stop(handle);
}

namespace esphome::caravan_auth {
// Open connections to the page's web server, for the "Web Connections" sensor. -1 before it starts.
int web_connections() {
  if (s_httpd == nullptr) return -1;
  int fds[CONFIG_LWIP_MAX_SOCKETS];
  size_t n = CONFIG_LWIP_MAX_SOCKETS;
  if (httpd_get_client_list(s_httpd, &n, fds) != ESP_OK) return -1;
  return (int) n;
}

// Live update streams, by socket and by who is at the other end: a socket number is used again
// after it closes, so the number alone could be someone else's connection.
struct Stream {
  int fd;
  uint16_t port;
  uint8_t addr[16];
};
static Stream s_streams[CONFIG_LWIP_MAX_SOCKETS];
static size_t s_stream_count = 0;
// Not the sign-in lock: that one is held while a password is checked, which would hold up the main loop.
static std::mutex s_streams_mu;

static bool stream_peer(int fd, Stream *out) {
  struct sockaddr_storage a {};
  socklen_t l = sizeof(a);
  if (fd < 0 || lwip_getpeername(fd, (struct sockaddr *) &a, &l) != 0) return false;
  *out = {};
  out->fd = fd;
#if LWIP_IPV6
  if (a.ss_family == AF_INET6) {
    auto *a6 = (struct sockaddr_in6 *) &a;
    memcpy(out->addr, &a6->sin6_addr, 16);
    out->port = a6->sin6_port;
    return true;
  }
#endif
  auto *a4 = (struct sockaddr_in *) &a;
  memcpy(out->addr, &a4->sin_addr, 4);
  out->port = a4->sin_port;
  return true;
}

static std::atomic<uint32_t> s_uses{0};
// Who had a stream open lately, so a tablet that keeps reconnecting doesn't count as someone
// opening the page each time. Loading the page itself always counts.
struct Visitor {
  uint8_t addr[16];
  uint32_t ms;
  bool used;
};
static const uint32_t VISIT_MS = 5 * 60 * 1000;
static Visitor s_visitors[8];

// With s_streams_mu held. True for someone who had no stream open in the last few minutes.
static bool visit(const uint8_t *addr) {
  const uint32_t now = millis();
  Visitor *slot = &s_visitors[0];
  for (auto &v : s_visitors) {
    if (v.used && memcmp(v.addr, addr, sizeof(v.addr)) == 0) {
      const bool back = now - v.ms > VISIT_MS;
      v.ms = now;
      return back;
    }
    if (!v.used || (slot->used && now - v.ms > now - slot->ms)) slot = &v;
  }
  memcpy(slot->addr, addr, sizeof(slot->addr));
  slot->ms = now;
  slot->used = true;
  return true;
}

// Web server task: a request that is allowed through opens a live update stream.
static void note_stream(int fd) {
  Stream n;
  if (!stream_peer(fd, &n)) return;
  std::lock_guard<std::mutex> lock(s_streams_mu);
  if (visit(n.addr)) s_uses++;
  for (size_t i = 0; i < s_stream_count; i++) {
    if (s_streams[i].fd == fd) {
      s_streams[i] = n;
      return;
    }
  }
  if (s_stream_count < CONFIG_LWIP_MAX_SOCKETS) s_streams[s_stream_count++] = n;
}

// What each live update stream may carry, by socket. Set for every request for /events, before the
// stream starts, so a socket number used again never keeps what the last one could see.
enum Sees : uint8_t { SEES_READINGS = 0, SEES_VPN_LOG, SEES_ALL };
struct View {
  uint8_t session[8];  // start of the admin session's hash, zero on a unit with no admin password yet
  Sees sees;
};
static View s_views[CONFIG_LWIP_MAX_SOCKETS];
static std::mutex s_views_mu;
static std::vector<const void *> s_admin_only;  // set before setup, never changed

static Sees sees(int fd) {
  const int i = fd - LWIP_SOCKET_OFFSET;
  if (i < 0 || i >= CONFIG_LWIP_MAX_SOCKETS) return SEES_READINGS;
  std::lock_guard<std::mutex> lock(s_views_mu);
  return s_views[i].sees;
}
bool stream_sees_admin(int fd) { return sees(fd) == SEES_ALL; }
bool stream_sees_vpn_log(int fd) { return sees(fd) != SEES_READINGS; }
bool admin_only(const void *source) {
  for (auto *e : s_admin_only)
    if (e == source) return true;
  return false;
}

// Another website open in a guest's browser can request /events too. The page's own request is
// from this address, and asks for an event stream, which an image, script or link elsewhere does not.
static bool wants_stream(AsyncWebServerRequest *req) {
  char accept[64];
  size_t n = req->get_header_to("Accept", accept);
  if (n == 0) return true;  // apps need not send it
  if (n == SIZE_MAX) return false;
  return strstr(accept, "text/event-stream") != nullptr;
}

bool page_in_use() {
  std::lock_guard<std::mutex> lock(s_streams_mu);
  if (s_stream_count == 0) return false;
  int fds[CONFIG_LWIP_MAX_SOCKETS];
  size_t n = CONFIG_LWIP_MAX_SOCKETS;
  if (s_httpd == nullptr || httpd_get_client_list(s_httpd, &n, fds) != ESP_OK) n = 0;
  size_t kept = 0;
  for (size_t i = 0; i < s_stream_count; i++) {
    const Stream &s = s_streams[i];
    Stream now;
    bool open = false;
    for (size_t j = 0; j < n && !open; j++) open = fds[j] == s.fd;
    if (open && stream_peer(s.fd, &now) && now.port == s.port && memcmp(now.addr, s.addr, 16) == 0)
      s_streams[kept++] = s;
  }
  s_stream_count = kept;
  return kept > 0;
}

uint32_t page_uses() {
  if (page_in_use()) {  // whoever still has it open hasn't left
    std::lock_guard<std::mutex> lock(s_streams_mu);
    for (size_t i = 0; i < s_stream_count; i++) visit(s_streams[i].addr);
  }
  return s_uses;
}
}  // namespace esphome::caravan_auth

namespace esphome::caravan_auth {

static const char *const TAG = "caravan_auth";
static const uint32_t MAGIC = 0xCA2A0002;
static const uint32_t PREF_KEY = 0x5CA4A072;
static const uint32_t MAGIC_V1 = 0xCA2A0001;
static const uint32_t PREF_KEY_V1 = 0x5CA4A071;
static const int PW_ROUNDS = 2048;
static const char *const COOKIE = "cvs";
static const char CODE_CHARS[] = "23456789abcdefghjkmnpqrstuvwxyz";  // no 0/o, 1/l/i
static const uint32_t TICKET_MS = 15 * 1000;                     // a change of master power must arrive this soon
static const uint32_t ADMIN_IDLE_MS = 15 * 60 * 1000;            // admin sign-in lapses after this
static const char *const GUEST_NAMES[] = {"control", "view", "off"};

// The store before access levels (v1.03): one password, eight sessions. Read once to carry the
// password, the backup codes and the sign-ins over; those sign-ins become ordinary users.
struct AuthStoreV1 {
  uint32_t magic;
  uint8_t salt[16];
  uint8_t pw[32];
  uint8_t has_pw;
  uint8_t codes_used;
  uint8_t codes_set;
  uint8_t next_session;
  uint8_t codes[8][32];
  uint8_t sessions[8][32];
} __attribute__((packed));

static std::string clean_code(const std::string &in) {
  std::string out;
  for (char c : in) {
    if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')) out += c;
  }
  return out;
}
static std::string json_str(const std::string &s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    if ((uint8_t) c >= 0x20) o += c;
  }
  return o + "\"";
}
static bool is_zero(const uint8_t *p, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (p[i]) return false;
  return true;
}

void CaravanAuth::add_admin_only_(EntityBase *e, const void *source) {
  this->admin_only_.push_back(e);
  s_admin_only.push_back(source);
}

// mu_ held. phone: a paired phone over Tailcat. It gets the VPN detailed log, which the app shows to
// help when it can't connect.
void CaravanAuth::note_view_(AsyncWebServerRequest *req, int s, bool admin, bool phone) const {
  const int i = httpd_req_to_sockfd(*req) - LWIP_SOCKET_OFFSET;
  if (i < 0 || i >= CONFIG_LWIP_MAX_SOCKETS) return;
  View v{};
  v.sees = admin ? SEES_ALL : phone ? SEES_VPN_LOG : SEES_READINGS;
  if (admin && s >= 0) memcpy(v.session, this->store_.sessions[s].hash, sizeof(v.session));
  std::lock_guard<std::mutex> lock(s_views_mu);
  s_views[i] = v;
}

// An open stream stops carrying what only the admin sees once that admin signs out or is signed
// out. It carries on past the 15 minutes an admin can make changes for, so an open log keeps going.
void CaravanAuth::check_views_() {
  std::unique_lock<std::mutex> lock(this->mu_, std::try_to_lock);  // held while a password is checked
  if (!lock.owns_lock()) return;
  std::lock_guard<std::mutex> views(s_views_mu);
  for (auto &v : s_views) {
    if (v.sees != SEES_ALL) continue;
    bool ok = false;
    if (!this->store_.has_pw) {
      ok = this->setup_open_();
    } else {
      static const uint8_t NOBODY[sizeof(v.session)] = {};
      for (auto &x : this->store_.sessions)
        ok = ok || (x.role == ROLE_ADMIN && memcmp(v.session, NOBODY, sizeof(NOBODY)) != 0 &&
                    memcmp(x.hash, v.session, sizeof(v.session)) == 0);
    }
    if (!ok) v.sees = SEES_READINGS;
  }
}

void CaravanAuth::setup() {
  this->open_setup_window_();
  this->pref_ = global_preferences->make_preference<AuthStore>(PREF_KEY, true);
  if (!this->pref_.load(&this->store_) || this->store_.magic != MAGIC) {
    memset(&this->store_, 0, sizeof(this->store_));
    this->store_.magic = MAGIC;
    AuthStoreV1 old{};
    auto old_pref = global_preferences->make_preference<AuthStoreV1>(PREF_KEY_V1, true);
    if (old_pref.load(&old) && old.magic == MAGIC_V1) {
      memcpy(this->store_.salt, old.salt, 16);
      memcpy(this->store_.pw, old.pw, 32);
      this->store_.has_pw = old.has_pw;
      this->store_.codes_used = old.codes_used;
      this->store_.codes_set = old.codes_set;
      memcpy(this->store_.codes, old.codes, sizeof(old.codes));
      for (int i = 0; i < 8; i++) {
        if (is_zero(old.sessions[i], 32)) continue;
        memcpy(this->store_.sessions[i].hash, old.sessions[i], 32);
        this->store_.sessions[i].role = ROLE_USER;
      }
      this->store_.next_session = 8 % SESSIONS;
      ESP_LOGI(TAG, "Sign-in carried over: the old page password is now the admin password");
    } else {
      random_bytes(this->store_.salt, sizeof(this->store_.salt));
      if (!this->initial_.empty()) {
        this->hash_pw_(this->initial_, this->store_.pw);
        this->store_.has_pw = 1;
      }
    }
    this->save_();
  }
  this->setup_pairing_();
  this->base_->add_handler_without_auth(this);
  this->set_interval("views", 2000, [this]() { this->check_views_(); });
  // Log the web server task's least free stack each time it falls, to show the margin.
  this->set_interval("httpd_stack", 60000, [this]() {
    TaskHandle_t t = xTaskGetHandle("httpd");
    if (t == nullptr) return;
    uint32_t left = uxTaskGetStackHighWaterMark(t);  // bytes on ESP-IDF
    if (this->httpd_low_ == 0 || left < this->httpd_low_) {
      this->httpd_low_ = left;
      ESP_LOGI(TAG, "Web server stack: %u of %u bytes never used", (unsigned) left, (unsigned) HTTPD_STACK);
    }
  });
}

void CaravanAuth::dump_config() {
  int kiosks = 0;
  for (auto &x : this->store_.sessions) kiosks += x.role == ROLE_KIOSK;
  ESP_LOGCONFIG(TAG, "Caravan sign-in: admin password %s, access password %s, guests %s, kiosks %d, backup codes left %u",
                this->store_.has_pw ? "set" : "NOT set", this->store_.has_access ? "set" : "not set",
                GUEST_NAMES[this->store_.guest % 3], kiosks,
                this->store_.codes_set ? __builtin_popcount((~this->store_.codes_used) & 0xFF) : 0);
}

// Requests arrive on the web server's task; flash writes belong on the main loop.
void CaravanAuth::save_() {
  this->defer("save", [this]() {
    AuthStore copy;
    {
      std::lock_guard<std::mutex> lock(this->mu_);
      copy = this->store_;
    }
    this->pref_.save(&copy);
    global_preferences->sync();
  });
}

void CaravanAuth::reset() {
  std::lock_guard<std::mutex> lock(this->mu_);
  uint32_t m = this->store_.magic;
  uint8_t salt[16];
  memcpy(salt, this->store_.salt, 16);
  memset(&this->store_, 0, sizeof(this->store_));
  this->store_.magic = m;
  memcpy(this->store_.salt, salt, 16);
  this->recovered_ = 0;
  memset(this->admin_seen_, 0, sizeof(this->admin_seen_));
  this->save_();
  memset(this->tries_list_, 0, sizeof(this->tries_list_));
  this->unit_tries_ = UNIT_TRY_BURST;
  this->reset_pairing_();
  this->open_setup_window_();
  ESP_LOGW(TAG, "Passwords, backup codes, kiosks and sign-ins cleared: the page is open for 30 minutes, until a new admin password is set");
}

void CaravanAuth::hash_pw_(const std::string &pw, uint8_t out[32]) const {
  sha256::SHA256 h;
  h.init();
  h.add(this->store_.salt, sizeof(this->store_.salt));
  h.add((const uint8_t *) pw.data(), pw.size());
  h.calculate();
  h.get_bytes(out);
  for (int i = 1; i < PW_ROUNDS; i++) {  // slow down guessing from a copied flash dump
    h.init();
    h.add(out, 32);
    h.add(this->store_.salt, sizeof(this->store_.salt));
    h.calculate();
    h.get_bytes(out);
    if ((i & 255) == 0) yield();
  }
}

void CaravanAuth::hash_code_(const std::string &code, uint8_t out[32]) const {
  sha256::SHA256 h;
  h.init();
  h.add(this->store_.salt, sizeof(this->store_.salt));
  h.add((const uint8_t *) "code:", 5);
  h.add((const uint8_t *) code.data(), code.size());
  h.calculate();
  h.get_bytes(out);
}

int CaravanAuth::session_of_(AsyncWebServerRequest *req) const {
  char buf[512];
  size_t n = req->get_header_to("Cookie", buf);
  if (n == 0 || n == SIZE_MAX) return -1;
  std::string c(buf, n);
  size_t p = 0;
  std::string tok;
  while (p < c.size()) {
    while (p < c.size() && (c[p] == ' ' || c[p] == ';')) p++;
    size_t e = c.find(';', p);
    if (e == std::string::npos) e = c.size();
    if (c.compare(p, 4, "cvs=") == 0) tok = c.substr(p + 4, e - p - 4);
    p = e;
  }
  if (tok.size() != 32) return -1;
  sha256::SHA256 h;
  h.init();
  h.add((const uint8_t *) tok.data(), tok.size());
  h.calculate();
  for (int i = 0; i < SESSIONS; i++)
    if (this->store_.sessions[i].role != ROLE_EMPTY && h.equals_bytes(this->store_.sessions[i].hash))
      return i;
  return -1;
}

// Takes a free slot if there is one, else the oldest ordinary sign-in. Kiosks are only replaced
// when every slot is a kiosk.
std::string CaravanAuth::new_session_(Role role, const std::string &name) {
  int slot = -1;
  for (int k = 0; k < SESSIONS && slot < 0; k++) {
    int i = (this->store_.next_session + k) % SESSIONS;
    if (this->store_.sessions[i].role == ROLE_EMPTY) slot = i;
  }
  // All taken: the oldest sign-in makes way, but a family sign-in doesn't push out an admin's
  // while a family one can go, so the access password can't keep signing the owner out. With
  // only admin and kiosk sign-ins left, the oldest admin one still makes way.
  for (int k = 0; k < SESSIONS && slot < 0 && role != ROLE_ADMIN; k++) {
    int i = (this->store_.next_session + k) % SESSIONS;
    if (this->store_.sessions[i].role != ROLE_KIOSK && this->store_.sessions[i].role != ROLE_ADMIN) slot = i;
  }
  for (int k = 0; k < SESSIONS && slot < 0; k++) {
    int i = (this->store_.next_session + k) % SESSIONS;
    if (this->store_.sessions[i].role != ROLE_KIOSK) slot = i;
  }
  if (slot < 0) slot = this->store_.next_session % SESSIONS;
  uint8_t raw[16];
  random_bytes(raw, sizeof(raw));
  char tok[33];
  format_hex_to(tok, sizeof(tok), raw, sizeof(raw));
  sha256::SHA256 h;
  h.init();
  h.add((const uint8_t *) tok, 32);
  h.calculate();
  Session &x = this->store_.sessions[slot];
  memset(&x, 0, sizeof(x));
  h.get_bytes(x.hash);
  x.role = role;
  strncpy(x.name, name.c_str(), NAME_LEN - 1);
  this->recovered_ &= ~(1 << slot);
  this->admin_seen_[slot] = role == ROLE_ADMIN ? stamp(millis()) : 0;
  this->store_.next_session = (slot + 1) % SESSIONS;
  return std::string(tok, 32);
}

std::string CaravanAuth::cookie_(const std::string &tok, bool keep) const {
  return std::string(COOKIE) + "=" + tok + "; Path=/; HttpOnly; SameSite=Strict" + (keep ? "; Max-Age=31536000" : "");
}

void CaravanAuth::clear_sessions_(bool keep_kiosks) {
  for (int i = 0; i < SESSIONS; i++) {
    if (keep_kiosks && this->store_.sessions[i].role == ROLE_KIOSK) continue;
    memset(&this->store_.sessions[i], 0, sizeof(Session));
    this->recovered_ &= ~(1 << i);
    this->admin_seen_[i] = 0;
  }
}

bool CaravanAuth::admin_fresh_(int s) const {
  if (s < 0 || this->store_.sessions[s].role != ROLE_ADMIN || this->admin_seen_[s] == 0) return false;
  return millis() - this->admin_seen_[s] < ADMIN_IDLE_MS;
}

Level CaravanAuth::level_of_(int s, bool remote) const {
  // A new unit, or one reset with its button: open on the van Wi-Fi or the hotspot, for the
  // first 30 minutes, until the setup wizard sets the admin password. Never over Tailscale.
  if (!this->store_.has_pw) return !remote && this->setup_open_() ? LEVEL_ADMIN : LEVEL_NONE;
  if (s >= 0) return this->admin_fresh_(s) ? LEVEL_ADMIN : LEVEL_CONTROL;
  // Anyone in range can join the open setup hotspot, which comes back whenever the van Wi-Fi is
  // out of reach, and Tailscale doesn't apply the tailnet's access rules on the unit, so any
  // device on the tailnet can reach it: in both, only signed-in devices get anything.
  if (this->store_.has_access || this->hotspot_() || remote) return LEVEL_NONE;
  switch (this->store_.guest) {
    case GUEST_CONTROL: return LEVEL_CONTROL;
    case GUEST_VIEW: return LEVEL_VIEW;
    default: return LEVEL_NONE;
  }
}

void CaravanAuth::open_setup_window_() {
  this->setup_open_flag_.store(true);
  this->set_timeout("setup_window", SETUP_WINDOW_MS, [this]() { this->setup_open_flag_.store(false); });
}

// A request that came over Tailscale: from a tailnet address, 100.64.0.0/10 or
// fd7a:115c:a1e0::/48. A van network that happens to use 100.64.0.0/10 only means signing in.
bool CaravanAuth::tailnet_peer_(AsyncWebServerRequest *req) const {
  httpd_req_t *r = *req;
  int fd = httpd_req_to_sockfd(r);
  struct sockaddr_storage a {};
  socklen_t l = sizeof(a);
  if (fd < 0 || lwip_getpeername(fd, (struct sockaddr *) &a, &l) != 0) return false;
  const uint8_t *v4 = nullptr;
  if (a.ss_family == AF_INET) v4 = (const uint8_t *) &((struct sockaddr_in *) &a)->sin_addr.s_addr;
#if LWIP_IPV6
  if (a.ss_family == AF_INET6) {
    const uint8_t *ip = ((struct sockaddr_in6 *) &a)->sin6_addr.un.u8_addr;
    static const uint8_t TS6[6] = {0xfd, 0x7a, 0x11, 0x5c, 0xa1, 0xe0};
    if (memcmp(ip, TS6, 6) == 0) return true;
    static const uint8_t MAPPED[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff};
    if (memcmp(ip, MAPPED, 12) == 0) v4 = ip + 12;
  }
#endif
  return v4 != nullptr && v4[0] == 100 && (v4[1] & 0xC0) == 64;
}

// A request from a device on the van Wi-Fi itself: its address is on the network the unit has
// joined. Not the unit's own Tailscale or Tailcat, the hotspot, or a port forwarded from the
// internet. Something on the van network that passes on others' requests (a Tailscale subnet router,
// a proxy) looks local, so an admin's sign-in, or a paired phone the admin has allowed, is needed as well.
bool CaravanAuth::van_wifi_(AsyncWebServerRequest *req) const {
  if (this->hotspot_() || this->tailnet_peer_(req)) return false;
  int fd = httpd_req_to_sockfd(*req);
  struct sockaddr_storage a {};
  socklen_t l = sizeof(a);
  if (fd < 0 || lwip_getpeername(fd, (struct sockaddr *) &a, &l) != 0) return false;
  uint32_t ip = 0;  // network byte order
  if (a.ss_family == AF_INET) ip = ((struct sockaddr_in *) &a)->sin_addr.s_addr;
#if LWIP_IPV6
  if (a.ss_family == AF_INET6) {
    const uint8_t *six = ((struct sockaddr_in6 *) &a)->sin6_addr.un.u8_addr;
    static const uint8_t MAPPED[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff};
    if (memcmp(six, MAPPED, 12) != 0) return false;
    memcpy(&ip, six + 12, 4);
  }
#endif
  uint32_t own, mask;
  return ip != 0 && this->van_net_(own, mask) && (ip & mask) == (own & mask);
}

bool CaravanAuth::van_net_(uint32_t &ip, uint32_t &mask) const {
  if (this->hotspot_()) return false;
  esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  esp_netif_ip_info_t net{};
  if (sta == nullptr || !esp_netif_is_netif_up(sta) || esp_netif_get_ip_info(sta, &net) != ESP_OK) return false;
  ip = net.ip.addr;
  mask = net.netmask.addr;
  return ip != 0 && mask != 0;
}

// Sends an accepted change of master power, once, and follows what the van reports for 10 seconds.
void CaravanAuth::start_master_(bool on, const char *id) {
  this->change_ = {};
#ifdef USE_CARAVAN_PAIRING
  memset(&this->ask_, 0, sizeof(this->ask_));  // a token from before this change is no good any more
#endif
  strncpy(this->change_.id, id, sizeof(this->change_.id) - 1);
  this->change_.on = on;
  this->change_.status = CHANGE_PENDING;
  const std::string mine(id);
  this->defer("master", [this, on, mine]() {
    this->master_action_(on);
    const uint32_t sent = millis();
    this->set_interval("master_watch", 250, [this, mine, sent]() {
      const bool done = this->master_confirmed_ && this->master_confirmed_();
      if (!done && millis() - sent < 10000) return;
      {
        std::lock_guard<std::mutex> lock(this->mu_);
        if (mine == this->change_.id) this->change_.status = done ? CHANGE_DONE : CHANGE_UNCONFIRMED;
      }
      this->cancel_interval("master_watch");
    });
  });
}

bool CaravanAuth::master_from_home(bool on) {
  if (!this->master_action_) return false;
  std::lock_guard<std::mutex> lock(this->mu_);
  // A change still under way doesn't hold this one up: the last one wins.
  if (const char *why = this->master_block_ ? this->master_block_() : nullptr) {
    ESP_LOGW(TAG, "Master power not changed for Home Assistant: %s", why);
    return false;
  }
  uint8_t raw[8];
  random_bytes(raw, sizeof(raw));
  char id[17];
  format_hex_to(id, sizeof(id), raw, sizeof(raw));
  ESP_LOGI(TAG, "Master power %s, from Home Assistant", on ? "on" : "off");
  this->start_master_(on, id);
  return true;
}

// A change of Home Assistant's master power switch through the web server, in any form of address.
bool CaravanAuth::master_switch_hit_(AsyncWebServerRequest *req) const {
  if (this->master_switch_ == nullptr || req->method() == HTTP_GET) return false;
  char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
  StringRef u = req->url_to(url_buf);
  std::string url(u.c_str(), u.size());
  if (url.compare(0, 8, "/switch/") != 0) return false;
  for (size_t a = 8; a <= url.size();) {
    size_t b = url.find('/', a);
    if (b == std::string::npos) b = url.size();
    if (this->master_switch_->name_equals(StringRef(url.c_str() + a, b - a))) return true;
    a = b + 1;
  }
  return false;
}

std::string CaravanAuth::master_ticket_() {
  if (this->boot_id_ == 0) this->boot_id_ = random_uint32() | 1;  // tickets end with a restart
  char t[48];
  snprintf(t, sizeof(t), "%08" PRIx32 "-%08" PRIx32 "-%s-%.8s", this->boot_id_, (uint32_t) millis(),
           this->change_.status == CHANGE_NONE ? "0" : this->change_.id,
           this->master_state_ ? this->master_state_() : "unknown");
  return t;
}

bool CaravanAuth::ticket_ok_(const std::string &ticket) {
  const std::string now = this->master_ticket_();
  if (ticket.size() != now.size() || ticket.compare(0, 9, now, 0, 9) != 0 || ticket.compare(17, std::string::npos, now, 17, std::string::npos) != 0)
    return false;
  return millis() - (uint32_t) strtoul(ticket.substr(9, 8).c_str(), nullptr, 16) < TICKET_MS;
}

// Master power: a signed-in admin, from anywhere the page opens. Never the open page of a unit with
// no password.
bool CaravanAuth::master_allowed_(int s, Level lv) const {
  return this->master_action_ && lv == LEVEL_ADMIN && this->store_.has_pw && s >= 0 && this->admin_fresh_(s);
}

bool CaravanAuth::hotspot_() const {
#ifdef USE_CAPTIVE_PORTAL
  return captive_portal::global_captive_portal != nullptr && captive_portal::global_captive_portal->is_active();
#else
  return false;
#endif
}

// The names this page is opened by: an address, a name with no dots, a local network name or the
// Tailscale name. A website that points its own name at the unit (DNS rebinding) is refused.
bool CaravanAuth::host_ok_(AsyncWebServerRequest *req) const {
  if (this->hotspot_()) return true;  // phones ask for any name there, and the hotspot has no internet
  char host[web_server_base::MAX_ORIGIN_LENGTH + 1];
  size_t n = req->get_header_to("Host", host);
  if (n == 0) return true;
  if (n == SIZE_MAX) return false;
  std::string h(host, n);
  for (auto &c : h) c = tolower((unsigned char) c);
  if (!h.empty() && h[0] == '[') return true;  // IPv6 address
  size_t colon = h.rfind(':');
  if (colon != std::string::npos) h.resize(colon);
  if (!h.empty() && h.back() == '.') h.pop_back();
  if (h.empty()) return false;
  bool digits = true;
  for (char c : h) digits = digits && ((c >= '0' && c <= '9') || c == '.');
  if (digits || h.find('.') == std::string::npos) return true;
  static const char *const OK[] = {".local", ".lan", ".home", ".home.arpa", ".internal", ".ts.net",
                                   ".localdomain", ".fritz.box", ".router"};
  for (auto *e : OK) {
    size_t l = strlen(e);
    if (h.size() > l && h.compare(h.size() - l, l, e) == 0) return true;
  }
  return false;
}

// What a request needs. Reading is VIEW, or ADMIN for what only the admin sees. Changing something is
// ADMIN, except switching an output (a switch with no entity category), setting a light's brightness
// (a number with none), the air conditioner (a climate with none), "Check Now", and the page's theme
// and light or dark.
Level CaravanAuth::needed_(AsyncWebServerRequest *req) const {
  char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
  StringRef u = req->url_to(url_buf);
  if (req->method() == HTTP_GET) {
    if (u == "/wifisave") return LEVEL_ADMIN;  // the hotspot's Wi-Fi change
    const char *a = u.size() > 1 ? (const char *) memchr(u.c_str() + 1, '/', u.size() - 1) : nullptr;
    if (a == nullptr) return LEVEL_VIEW;
    a++;
    const size_t left = u.c_str() + u.size() - a;
    const char *z = (const char *) memchr(a, '/', left);
    const StringRef id(a, z != nullptr ? z - a : left);
    for (auto *e : this->admin_only_)
      if (e->name_equals(id)) return LEVEL_ADMIN;
    return LEVEL_VIEW;
  }
  if (req->method() != HTTP_POST) return LEVEL_ADMIN;
  const char *p = u.c_str(), *end = p + u.size();
  if (u.size() < 2 || *p != '/') return LEVEL_ADMIN;
  const char *d = p + 1, *d_end = (const char *) memchr(d, '/', end - d);
  if (!d_end) return LEVEL_ADMIN;
  const char *id = d_end + 1, *id_end = (const char *) memchr(id, '/', end - id);
  if (!id_end || memchr(id_end + 1, '/', end - id_end - 1)) return LEVEL_ADMIN;  // /domain/entity/action only
  std::string dom(d, d_end - d);
  StringRef name(id, id_end - id);
#ifdef USE_SWITCH
  if (dom == "switch") {
    for (auto *sw : App.get_switches())
      if (!sw->is_internal() && sw->name_equals(name))
        return sw->get_entity_category() == ENTITY_CATEGORY_NONE ? LEVEL_CONTROL : LEVEL_ADMIN;
    return LEVEL_ADMIN;
  }
#endif
#ifdef USE_NUMBER
  if (dom == "number") {  // the brightness of a dimmable light, like switching it
    for (auto *n : App.get_numbers())
      if (!n->is_internal() && n->name_equals(name))
        return n->get_entity_category() == ENTITY_CATEGORY_NONE ? LEVEL_CONTROL : LEVEL_ADMIN;
    return LEVEL_ADMIN;
  }
#endif
#ifdef USE_CLIMATE
  if (dom == "climate") {  // the air conditioner, like switching a light
    for (auto *c : App.get_climates())
      if (!c->is_internal() && c->name_equals(name))
        return c->get_entity_category() == ENTITY_CATEGORY_NONE ? LEVEL_CONTROL : LEVEL_ADMIN;
    return LEVEL_ADMIN;
  }
#endif
  if (dom == "button" && name == "Check Now") return LEVEL_CONTROL;
  if (dom == "select" && (name == "Page Theme" || name == "Page Mode")) return LEVEL_CONTROL;
  return LEVEL_ADMIN;
}

// The switch or brightness a request would turn on while the Master Switch holds it off, or null.
EntityBase *CaravanAuth::locked_target_(AsyncWebServerRequest *req) const {
  if (!this->lock_check_ || req->method() != HTTP_POST) return nullptr;
  char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
  StringRef u = req->url_to(url_buf);
  std::string url(u.c_str(), u.size());
  size_t a = url.find('/', 1), b = a == std::string::npos ? a : url.find('/', a + 1);
  if (b == std::string::npos) return nullptr;
  const std::string dom = url.substr(1, a - 1), act = url.substr(b + 1);
  StringRef name(url.c_str() + a + 1, b - a - 1);
#ifdef USE_SWITCH
  if (dom == "switch" && (act == "turn_on" || act == "toggle")) {
    for (auto *sw : App.get_switches())
      if (!sw->is_internal() && sw->name_equals(name))
        return (act == "turn_on" || !sw->state) && this->lock_check_(sw) ? sw : nullptr;
  }
#endif
#ifdef USE_NUMBER
  if (dom == "number" && act == "set") {
    for (auto *n : App.get_numbers())
      if (!n->is_internal() && n->name_equals(name)) return this->lock_check_(n) ? n : nullptr;
  }
#endif
  return nullptr;
}

// 423 Locked, not 401 or 403: the app reads those as a sign-in problem. Then the real state goes
// out again on /events, for a page or app that already shows the switch as on.
void CaravanAuth::send_locked_(AsyncWebServerRequest *req) {
  EntityBase *e = this->locked_target_(req);
  this->send_json_(req, 423, "{\"error\":\"Locked by Master Switch. To unlock, press the power button on the display twice.\",\"locked\":true}");
#ifdef USE_CONTROLLER_REGISTRY
  if (e == nullptr) return;
  this->defer([e]() {
#ifdef USE_SWITCH
    for (auto *sw : App.get_switches())
      if (sw == e && sw->has_state()) ControllerRegistry::notify_switch_update(sw);
#endif
#ifdef USE_NUMBER
    for (auto *n : App.get_numbers())
      if (n == e && n->has_state()) ControllerRegistry::notify_number_update(n);
#endif
  });
#endif
}

bool CaravanAuth::canHandle(AsyncWebServerRequest *request) const {
  // An address nothing answers, such as an icon a browser looks for, gets a 404. Without this the
  // connection closes with no answer. Set here, on the web server's own task and before it is read:
  // every request nothing else took has come through here.
  if (!this->not_found_set_) {
    this->base_->get_server()->onNotFound([](AsyncWebServerRequest *req) { req->send(404); });
    this->not_found_set_ = true;
  }
  char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
  StringRef url = request->url_to(url_buf);
  if (strncmp(url.c_str(), "/auth/", 6) == 0 || strncmp(url.c_str(), "/app/v1/", 8) == 0) return true;
  uint8_t key[32];
  bool tunnel = this->tunnel_key_(request, key);
  const bool stream = request->method() == HTTP_GET && strcmp(url.c_str(), "/events") == 0 &&
                      wants_stream(request) && this->same_origin_(request);
  const bool page = request->method() == HTTP_GET &&
                    (strcmp(url.c_str(), "/") == 0 || strcmp(url.c_str(), "/index.html") == 0);
  const bool events = strcmp(url.c_str(), "/events") == 0;  // whatever it says it accepts
  if (this->master_switch_hit_(request)) return true;
  // Another website's change is refused here, not left to the web server's own Origin check.
  if (request->method() != HTTP_GET && !this->same_origin_(request)) return true;
  std::lock_guard<std::mutex> lock(this->mu_);
  // Tunnel requests too: a browser on a phone whose tunnel is a system VPN could be rebound.
  // Reads by a device that isn't signed in too (a rebound website never has the unit's cookie),
  // so it can't read what a guest may see. Signed-in devices may read by any name, but not over
  // the tunnel, where the address alone decides.
  if (!this->host_ok_(request) && (request->method() != HTTP_GET || tunnel || this->session_of_(request) < 0))
    return true;
  if (tunnel) {  // a paired phone over Tailcat: family access, whatever cookie it sends
    const_cast<CaravanAuth *>(this)->tunnel_seen_(key);
    if (this->needed_(request) > LEVEL_CONTROL || this->locked_target_(request) != nullptr) return true;
    if (events) this->note_view_(request, -1, false, true);
    if (stream) note_stream(httpd_req_to_sockfd(*request));
    if (request->method() == HTTP_POST || page) s_uses++;
    return false;
  }
  // A new unit with no admin password yet: the hotspot's own page answers, so its Wi-Fi can be set.
  if (!this->store_.has_pw && request->method() == HTTP_GET && this->hotspot_() && this->setup_open_() &&
      !this->tailnet_peer_(request)) {
    if (events) this->note_view_(request, -1, true, false);
    return false;
  }
  int s = this->session_of_(request);
  Level need = this->needed_(request);
  const Level lv = this->level_of_(s, this->tailnet_peer_(request));
  if (lv >= need) {
    // An admin change keeps the admin sign-in alive for another 15 minutes.
    if (need == LEVEL_ADMIN && request->method() != HTTP_GET && this->admin_fresh_(s)) const_cast<CaravanAuth *>(this)->admin_seen_[s] = stamp(millis());
    if (this->locked_target_(request) != nullptr) return true;
    if (events) this->note_view_(request, s, lv == LEVEL_ADMIN, false);
    if (stream) note_stream(httpd_req_to_sockfd(*request));
    if (request->method() == HTTP_POST || page) s_uses++;
    return false;  // allowed: let the normal page answer
  }
  return true;
}

void CaravanAuth::send_json_(AsyncWebServerRequest *req, int code, const std::string &json, const std::string &cookie) {
  httpd_req_t *r = *req;
  const char *st = code == 200 ? "200 OK" : code == 202 ? "202 Accepted" : code == 401 ? "401 Unauthorized"
                 : code == 403 ? "403 Forbidden" : code == 404 ? "404 Not Found" : code == 410 ? "410 Gone"
                 : code == 409 ? "409 Conflict" : code == 423 ? "423 Locked" : code == 429 ? "429 Too Many Requests" : "400 Bad Request";
  httpd_resp_set_status(r, st);
  httpd_resp_set_type(r, "application/json");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  if (!cookie.empty()) httpd_resp_set_hdr(r, "Set-Cookie", cookie.c_str());
  httpd_resp_send(r, json.data(), json.size());
}

// Wrong passwords are counted per device (by its address), so one guest guessing can't lock the
// owner out. Eight devices are tracked; a new one takes the slot idle longest. A budget for the
// whole unit (unit_tries_left_) stops a guesser who rotates through many addresses. A device that
// is signed in as admin, or has signed in as admin since the unit started, is not held up by that budget,
// so a guesser can't keep the owner out; its own per-device count still applies. A new address
// never takes the slot of such a device while another slot will do.
// The device's whole address. IPv6 addresses are kept whole, so no one can pick an address that
// shares a counter with someone else's.
static void peer_addr(AsyncWebServerRequest *req, uint8_t out[16]) {
  memset(out, 0, 16);
  httpd_req_t *r = *req;
  int fd = httpd_req_to_sockfd(r);
  struct sockaddr_storage a {};
  socklen_t l = sizeof(a);
  if (fd < 0 || lwip_getpeername(fd, (struct sockaddr *) &a, &l) != 0) return;
  if (a.ss_family == AF_INET) {
    memcpy(out, &((struct sockaddr_in *) &a)->sin_addr.s_addr, 4);
    return;
  }
#if LWIP_IPV6
  if (a.ss_family == AF_INET6) memcpy(out, ((struct sockaddr_in6 *) &a)->sin6_addr.un.u8_addr, 16);
#endif
}
// A lock that has run out is cleared, so it can't read as locked again 24.8 days later.
static bool lock_live(uint32_t &until, uint32_t now) {
  if (until == 0) return false;
  if ((int32_t) (until - now) > 0) return true;
  until = 0;
  return false;
}
CaravanAuth::Tries *CaravanAuth::tries_(AsyncWebServerRequest *req) {
  uint8_t addr[16];
  peer_addr(req, addr);
  uint32_t now = millis();
  for (auto &t : this->tries_list_) lock_live(t.lock_until, now);
  for (auto &t : this->tries_list_)
    if (t.last != 0 && memcmp(t.addr, addr, 16) == 0) return &t;
  Tries *pick = nullptr;
  for (auto &t : this->tries_list_) {
    if (t.last == 0) { pick = &t; break; }
    if (!t.known && t.lock_until == 0 && (pick == nullptr || now - t.last > now - pick->last)) pick = &t;
  }
  if (pick == nullptr) {
    // Every other slot locked: the new device takes the locked slot that unlocks first, with a
    // fresh count, so a guesser holding every slot can't hand their lock to the owner. The unit
    // budget still limits a guesser who rotates addresses.
    for (auto &t : this->tries_list_)
      if (!t.known && (pick == nullptr || (int32_t) (t.lock_until - pick->lock_until) < 0)) pick = &t;
    if (pick == nullptr) {  // only known devices' slots left: the one idle longest makes way
      pick = &this->tries_list_[0];
      for (auto &t : this->tries_list_)
        if (now - t.last > now - pick->last) pick = &t;
    }
  }
  *pick = Tries{};
  memcpy(pick->addr, addr, 16);
  pick->last = stamp(now);
  return pick;
}
bool CaravanAuth::unit_tries_left_(uint32_t now, uint32_t *wait_ms) {
  if (this->unit_tries_ >= UNIT_TRY_BURST) {
    this->unit_tries_at_ = now;
  } else {
    uint32_t n = (now - this->unit_tries_at_) / UNIT_TRY_REFILL_MS;
    if (n >= (uint32_t) (UNIT_TRY_BURST - this->unit_tries_)) {
      this->unit_tries_ = UNIT_TRY_BURST;
      this->unit_tries_at_ = now;
    } else {
      this->unit_tries_ += n;
      this->unit_tries_at_ += n * UNIT_TRY_REFILL_MS;
    }
  }
  if (wait_ms != nullptr) *wait_ms = UNIT_TRY_REFILL_MS - (now - this->unit_tries_at_);
  return this->unit_tries_ > 0;
}
bool CaravanAuth::locked_(AsyncWebServerRequest *req) {
  Tries *t = this->tries_(req);
  uint32_t now = millis(), wait = 0;
  if (t->lock_until != 0) {
    wait = t->lock_until - now;  // lock_live() in tries_() cleared it if it has run out
  } else if (!t->known && !this->admin_session_(req) && !this->unit_tries_left_(now, &wait)) {
    ESP_LOGW(TAG, "Sign-in paused: too many wrong tries on this unit");
  } else {
    return false;
  }
  this->send_json_(req, 429, "{\"error\":\"Too many tries.\",\"wait\":" + to_string((wait + 999) / 1000) + "}");
  return true;
}
void CaravanAuth::failed_(AsyncWebServerRequest *req) {
  Tries *t = this->tries_(req);
  uint32_t now = millis();
  t->last = stamp(now);
  if (t->fails < 250) t->fails++;
  if (t->fails >= 5) {  // 30 s, doubling to 15 min
    uint32_t s = 30u << std::min<uint8_t>(t->fails - 5, 5);
    t->lock_until = (now + std::min<uint32_t>(s, 900) * 1000) | 1;
  }
  this->unit_tries_left_(now, nullptr);
  if (this->unit_tries_ > 0) this->unit_tries_--;
  ESP_LOGW(TAG, "Sign-in failed (%u in a row from this device, %u left for the unit)", t->fails,
           (unsigned) this->unit_tries_);
}
bool CaravanAuth::admin_session_(AsyncWebServerRequest *req) const {
  int s = this->session_of_(req);
  return s >= 0 && this->store_.sessions[s].role == ROLE_ADMIN;
}
void CaravanAuth::passed_(AsyncWebServerRequest *req, bool admin) {
  // Any correct sign-in clears this device's count (the unit budget still limits guessing).
  Tries *t = this->tries_(req);
  t->fails = 0;
  t->lock_until = 0;
  t->known = admin;  // a family sign-in from this address ends its admin trust
}

// The admin password (or a session signed in with a backup code) for changes that replace a
// password or the codes. Sends the error itself when it fails.
bool CaravanAuth::check_admin_pw_(AsyncWebServerRequest *req, int s, const char *field) {
  if (!this->store_.has_pw || (s >= 0 && (this->recovered_ & (1 << s)))) return true;
  if (this->locked_(req)) return false;
  uint8_t h[32];
  this->hash_pw_(req->arg(field), h);
  if (constant_time_equals(h, this->store_.pw, 32)) return true;
  this->failed_(req);
  this->send_json_(req, 403, "{\"error\":\"Admin password is wrong.\"}");
  return false;
}

void CaravanAuth::login_(AsyncWebServerRequest *req) {
  if (this->locked_(req)) return;
  int cur = this->session_of_(req);
  if (cur >= 0 && this->store_.sessions[cur].role == ROLE_KIOSK) {  // signing in would orphan the kiosk
    this->send_json_(req, 403, "{\"error\":\"This device is a kiosk. An admin can remove it from the kiosk list first.\"}");
    return;
  }
  bool keep = req->arg("keep") != "0";
  Role role = ROLE_EMPTY;
  bool recovered = false;
  std::string pw = req->arg("password"), code = clean_code(req->arg("code"));
  if (!pw.empty()) {
    uint8_t h[32];
    this->hash_pw_(pw, h);
    if (this->store_.has_pw && constant_time_equals(h, this->store_.pw, 32)) role = ROLE_ADMIN;
    else if (this->store_.has_access && constant_time_equals(h, this->store_.access, 32)) role = ROLE_USER;
  } else if (code.size() == 10 && this->store_.codes_set) {
    uint8_t h[32];
    this->hash_code_(code, h);
    for (int i = 0; i < CODES; i++) {
      if (!(this->store_.codes_used & (1 << i)) && constant_time_equals(h, this->store_.codes[i], 32)) {
        this->store_.codes_used |= 1 << i;
        role = ROLE_ADMIN;
        recovered = true;
        ESP_LOGW(TAG, "Signed in with backup code %d", i + 1);
        break;
      }
    }
  }
  if (role == ROLE_EMPTY) {
    this->failed_(req);
    if (!this->locked_(req))
      this->send_json_(req, 401, pw.empty() ? "{\"error\":\"That code did not work. Each code works once.\"}"
                                            : "{\"error\":\"Wrong password.\"}");
    return;
  }
  this->passed_(req, role == ROLE_ADMIN);
  int s = this->session_of_(req);  // signing in again on this device replaces its old sign-in
  if (s >= 0 && this->store_.sessions[s].role != ROLE_KIOSK) memset(&this->store_.sessions[s], 0, sizeof(Session));
  std::string tok = this->new_session_(role);
  uint8_t idx = (this->store_.next_session + SESSIONS - 1) % SESSIONS;
  if (recovered) this->recovered_ |= 1 << idx;
  this->save_();
  ESP_LOGI(TAG, "Signed in as %s", role == ROLE_ADMIN ? "admin" : "user");
  this->send_json_(req, 200, std::string("{\"ok\":true,\"admin\":") + (role == ROLE_ADMIN ? "true" : "false") +
                                 (recovered ? ",\"recovered\":true}" : "}"),
                   this->cookie_(tok, keep));
}

bool CaravanAuth::same_origin_(AsyncWebServerRequest *req) const {
  char origin[web_server_base::MAX_ORIGIN_LENGTH + 1];
  size_t origin_len = req->get_header_to("Origin", origin);
  if (origin_len == 0) return true;  // not a cross-site browser request
  if (origin_len == SIZE_MAX) return false;
  char host[web_server_base::MAX_ORIGIN_LENGTH + 1];
  size_t host_len = req->get_header_to("Host", host);
  if (host_len == SIZE_MAX) host_len = 0;
  return web_server_base::is_origin_allowed(origin, origin_len, host, host_len, nullptr);
}

void CaravanAuth::state_(AsyncWebServerRequest *req, int s, Level lv) {
  int left = this->store_.codes_set ? __builtin_popcount((~this->store_.codes_used) & 0xFF) : 0;
  uint8_t role = s >= 0 ? this->store_.sessions[s].role : ROLE_EMPTY;
  static const char *const ROLES[] = {"guest", "user", "kiosk", "admin"};
  std::string j = std::string("{\"set\":") + (this->store_.has_pw ? "true" : "false") +
                  ",\"access\":" + (this->store_.has_access ? "true" : "false") +
                  ",\"guest\":\"" + GUEST_NAMES[this->store_.guest % 3] + "\"" +
                  ",\"signed_in\":" + (s >= 0 ? "true" : "false") + ",\"role\":\"" + ROLES[role % 4] + "\"" +
                  ",\"level\":" + to_string((int) lv) + ",\"admin\":" + (lv == LEVEL_ADMIN ? "true" : "false") +
                  ",\"codes\":" + to_string(left) +
                  ",\"recovered\":" + (s >= 0 && (this->recovered_ & (1 << s)) ? "true" : "false");
  if (role == ROLE_KIOSK) j += ",\"name\":" + json_str(this->store_.sessions[s].name);
  if (lv == LEVEL_ADMIN) {
    j += ",\"kiosks\":[";
    bool first = true;
    for (int i = 0; i < SESSIONS; i++) {
      if (this->store_.sessions[i].role != ROLE_KIOSK) continue;
      j += std::string(first ? "" : ",") + "{\"id\":" + to_string(i) + ",\"name\":" + json_str(this->store_.sessions[i].name) +
           (i == s ? ",\"this\":true}" : "}");
      first = false;
    }
    j += "]";
    if (this->master_action_) j += std::string(",\"master\":") + (this->master_allowed_(s, lv) ? "true" : "false") + ",\"ticket\":\"" + this->master_ticket_() + "\"";
  }
#ifdef ESPHOME_PROJECT_VERSION
  if (lv != LEVEL_NONE) j += ",\"firmware\":" + json_str(ESPHOME_PROJECT_VERSION);  // an open page reloads itself when this changes
#endif
  this->send_json_(req, 200, j + "}");
}

// Loads: GET /auth/loads for anyone who may see the page, with the owner's item names for the family and
// paired phones but not for guests. POST /auth/loads is for the admin, and starting Step by step also
// needs a device on the van's own Wi-Fi: nobody switches a van from away. POST /auth/loads/stop is for
// anyone who may use the switches: it stops the switching and puts back what was on.
void CaravanAuth::loads_(AsyncWebServerRequest *req, bool stop, bool tunnel, const uint8_t *key) {
  const bool post = req->method() == HTTP_POST;
  std::string act, error;
  int code = 200;
  bool names = false, admin = false, sign_in = false;  // sign_in: an admin could do it
  {
    // Let go before asking the load split, which has a lock of its own.
    std::lock_guard<std::mutex> lock(this->mu_);
    const int s = tunnel ? -1 : this->session_of_(req);
    const Level lv = tunnel ? LEVEL_CONTROL : this->level_of_(s, this->tailnet_peer_(req));
    if (tunnel) this->tunnel_seen_(key);
    admin = lv == LEVEL_ADMIN;
    names = tunnel || s >= 0 || admin;
    act = post ? req->arg("do") : "";
    if (!this->host_ok_(req) && (post || tunnel || s < 0)) {
      code = 403;
      error = "Open this page by the unit's address or openarc.local.";
    } else if (req->method() != HTTP_GET && !this->same_origin_(req)) {
      code = 403;
      error = "Request from another website refused.";
    } else if (lv == LEVEL_NONE) {
      code = 401;
      error = "Sign in first.";
    } else if (!post) {
      if (stop || req->method() != HTTP_GET) {
        code = 400;
        error = "Unknown request.";
      }
    } else if (stop) {
      if (lv < LEVEL_CONTROL) {
        code = 403;
        error = "View only. Sign in to switch things.";
      } else if (act != "stop") {
        code = 400;
        error = "Unknown request.";
      }
    } else {
      static const char *const ACTS[] = {"start", "next", "heater", "base", "item",   "skip", "leave", "close",
                                         "use",   "keep", "choice", "forget", "auto", "name", "unname", "feeds",
                                         "pumps", "more", "heating", "seen"};
      if (lv != LEVEL_ADMIN) {
        code = 403;
        sign_in = !tunnel;
        error = "Sign in as admin to change this.";
      } else if (std::none_of(std::begin(ACTS), std::end(ACTS), [&act](const char *a) { return act == a; }) ||
                 req->arg("val").size() > 700 || req->arg("text").size() > 800 || req->arg("out").size() > 8) {
        code = 400;
        error = "Unknown request.";
      } else if (act == "start" && (!this->store_.has_pw || !this->van_wifi_(req))) {
        code = 403;
        error = "Start this from the same Wi-Fi as the unit.";
      }
      // Each tap keeps the admin sign-in alive for another 15 minutes.
      if (code == 200 && s >= 0 && this->admin_fresh_(s)) this->admin_seen_[s] = stamp(millis());
    }
  }
  if (code != 200) {
    this->send_json_(req, code, "{\"error\":" + json_str(error) + (sign_in ? ",\"admin\":true}" : "}"));
    return;
  }
  if (!post) {
    this->send_json_(req, 200, this->loads_json_(names, admin));
    return;
  }
  ESP_LOGI(TAG, "Loads: %s", act.c_str());
  const std::string out = req->arg("out"), val = req->arg("val"), text = req->arg("text");
  this->defer([this, act, out, val, text]() { this->loads_act_(act, out, val, text); });
  this->send_json_(req, 200, "{\"ok\":true}");
}

// The level sensor: GET /auth/level for anyone who may see the page. open=1 while a Level screen is
// showing, which is what makes the unit read the sensor. wake=1 to try again or carry on. POST /auth/level:
// anyone who may use the switches saves or clears the hitch height and the rain position, and the rest is for the admin.
void CaravanAuth::level_req_(AsyncWebServerRequest *req, bool tunnel, const uint8_t *key) {
  const bool post = req->method() == HTTP_POST;
  const std::string act = post ? req->arg("do") : "", val = post ? req->arg("val") : "";
  const char *error = nullptr;
  int code = 200;
  bool admin = false, sign_in = false;
  {
    std::lock_guard<std::mutex> lock(this->mu_);
    const int s = tunnel ? -1 : this->session_of_(req);
    const Level lv = tunnel ? LEVEL_CONTROL : this->level_of_(s, this->tailnet_peer_(req));
    if (tunnel) this->tunnel_seen_(key);
    admin = lv == LEVEL_ADMIN;
    const bool family = act == "save" || act == "clear";
    if (!this->host_ok_(req) && (post || tunnel || s < 0)) {
      code = 403;
      error = "Open this page by the unit's address or openarc.local.";
    } else if (!this->same_origin_(req)) {
      code = 403;
      error = "Request from another website refused.";
    } else if (lv == LEVEL_NONE) {
      code = 401;
      error = "Sign in first.";
    } else if (!post) {
      if (req->method() != HTTP_GET) {
        code = 400;
        error = "Unknown request.";
      }
    } else if (family ? lv < LEVEL_CONTROL : !admin) {
      code = 403;
      sign_in = !family && !tunnel;
      error = family ? "View only. Sign in to change this." : "Sign in as admin to change this.";
    } else if (!family && s >= 0 && this->admin_fresh_(s)) {
      this->admin_seen_[s] = stamp(millis());
    }
  }
  if (code == 200 && post) {
    error = this->level_act_(act, val);
    if (error != nullptr) code = 409;
  }
  if (code != 200) {
    this->send_json_(req, code, "{\"error\":" + json_str(error) + (sign_in ? ",\"admin\":true}" : "}"));
    return;
  }
  this->send_json_(req, 200, this->level_json_(!post && req->arg("open") == "1", !post && req->arg("wake") == "1", admin));
}

void CaravanAuth::handleRequest(AsyncWebServerRequest *req) {
  char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
  StringRef u = req->url_to(url_buf);
  std::string url(u.c_str());
  bool post = req->method() == HTTP_POST;
  uint8_t key[32];
  bool tunnel = this->tunnel_key_(req, key);
  if (url.compare(0, 8, "/app/v1/") == 0) { this->app_(req, url, tunnel); return; }
  this->body_.clear();  // a JSON body is only read by /app/v1/pair
  this->body_over_ = false;
  if (this->loads_json_ && (url == "/auth/loads" || url == "/auth/loads/stop")) {
    this->loads_(req, url != "/auth/loads", tunnel, key);
    return;
  }
  if (this->level_json_ && url == "/auth/level") {
    this->level_req_(req, tunnel, key);
    return;
  }
  std::lock_guard<std::mutex> lock(this->mu_);
  if (!this->host_ok_(req) && (req->method() != HTTP_GET || tunnel || this->session_of_(req) < 0)) {
    this->send_json_(req, 403, "{\"error\":\"Open this page by the unit's address or openarc.local.\"}");
    return;
  }
  // A paired phone over Tailcat gets family access from its key, never more, cookie or not.
  int s = tunnel ? -1 : this->session_of_(req);
  Level lv = tunnel ? LEVEL_CONTROL : this->level_of_(s, this->tailnet_peer_(req));
  if (tunnel) this->tunnel_seen_(key);

  if (url == "/auth/state") { this->state_(req, s, lv); return; }
  if (req->method() != HTTP_GET && !this->same_origin_(req)) {  // another website posting to this page
    this->send_json_(req, 403, "{\"error\":\"Request from another website refused.\"}");
    return;
  }
  if (url == "/auth/login" && post) {
    // A sign-in over the tunnel would never be used (the key decides there), so none is made.
    if (tunnel) this->send_json_(req, 403, "{\"error\":\"Sign in on the same Wi-Fi as the unit.\"}");
    else this->login_(req);
    return;
  }
  if (url == "/auth/logout" && post && !tunnel) {
    if (s >= 0) { memset(&this->store_.sessions[s], 0, sizeof(Session)); this->admin_seen_[s] = 0; this->save_(); }
    this->send_json_(req, 200, "{\"ok\":true}", std::string(COOKIE) + "=; Path=/; Max-Age=0");
    return;
  }

  bool is_auth = url.compare(0, 6, "/auth/") == 0;
  if (!is_auth) {  // a page or entity request this level may not make, or a locked output
    if (this->master_switch_hit_(req)) {
      this->send_json_(req, 403, "{\"error\":\"Use Master power on the home page.\"}");
      return;
    }
    // A change this level may make only comes here when the output is locked (see canHandle()).
    if (post && lv >= this->needed_(req)) { this->send_locked_(req); return; }
    // On the hotspot every address a phone tries gets the sign-in page, so its captive portal
    // check shows it.
    if (lv == LEVEL_NONE && !post && (url == "/" || url == "/index.html" || this->hotspot_())) {
      if (this->store_.has_pw) this->login_page_(req);
      else this->setup_closed_page_(req);
      return;
    }
    if (lv == LEVEL_NONE && !this->store_.has_pw) {
      this->send_json_(req, 401, "{\"error\":\"Setup is closed. Restart the unit. Within 30 minutes, set it up from its hotspot or the Wi-Fi it's on.\"}");
      return;
    }
    if (lv == LEVEL_NONE) { this->send_json_(req, 401, "{\"error\":\"Sign in first.\"}"); return; }
    if (!post) { this->send_json_(req, 403, "{\"error\":\"Sign in as admin to see this.\",\"admin\":true}"); return; }
    if (lv == LEVEL_VIEW) { this->send_json_(req, 403, "{\"error\":\"View only. Sign in to switch things.\",\"signin\":true}"); return; }
    this->send_json_(req, 403, "{\"error\":\"Sign in as admin to change this.\",\"admin\":true}");
    return;
  }
  if (!post) { this->send_json_(req, 400, "{\"error\":\"Unknown request.\"}"); return; }
  if (lv != LEVEL_ADMIN) {  // everything below changes sign-in settings
    this->send_json_(req, lv == LEVEL_NONE ? 401 : 403, "{\"error\":\"Sign in as admin to change this.\",\"admin\":true}");
    return;
  }
  if (s >= 0 && this->admin_fresh_(s)) this->admin_seen_[s] = stamp(millis());

  if (url == "/auth/master") {  // the page's Master power buttons, after it has asked
    if (!this->master_allowed_(s, lv)) {
      this->send_json_(req, 403, "{\"error\":\"Sign in as admin to switch master power.\"}");
      return;
    }
    const std::string act = req->arg("do");
    if (act != "on" && act != "off") { this->send_json_(req, 400, "{\"error\":\"Unknown request.\"}"); return; }
    if (req->arg("ticket").empty()) {  // a page still open from before an update
      this->send_json_(req, 409, "{\"error\":\"The unit has new software. Reload this page, then try again.\"}");
      return;
    }
    if (!this->ticket_ok_(req->arg("ticket"))) {
      this->send_json_(req, 409, "{\"error\":\"That took too long, or master power changed. Try again.\"}");
      return;
    }
    uint8_t raw[8];
    random_bytes(raw, sizeof(raw));
    char id[17];
    format_hex_to(id, sizeof(id), raw, sizeof(raw));
    ESP_LOGI(TAG, "Master power %s, from the page", act.c_str());
    this->start_master_(act == "on", id);
    this->send_json_(req, 200, "{\"ok\":true}");
    return;
  }

#ifdef USE_CRASH_REPORT
  if (url == "/auth/crash") {  // the crash report in Settings: read it, turn it on or off, clear it
    auto *cr = crash_report::global_crash_report;
    if (cr == nullptr) { this->send_json_(req, 400, "{\"error\":\"No crash report in this firmware.\"}"); return; }
    std::string act = req->arg("do");
    if (act == "on" || act == "off") cr->set_enabled(act == "on");
    else if (act == "clear") cr->clear();
    else if (!act.empty()) { this->send_json_(req, 400, "{\"error\":\"Unknown request.\"}"); return; }
    this->send_json_(req, 200, cr->json());
    return;
  }
#endif

  if (this->pair_admin_(req, url)) return;
  if (url == "/auth/password") {  // the admin password
    std::string nw = req->arg("new");
    if (!this->check_admin_pw_(req, s, "current")) return;
    if (nw.size() < 6) { this->send_json_(req, 400, "{\"error\":\"Use at least 6 characters.\"}"); return; }
    this->hash_pw_(nw, this->store_.pw);
    this->store_.has_pw = 1;
    for (int i = 0; i < SESSIONS; i++)  // other admin sign-ins end: the old password may have leaked
      if (i != s && this->store_.sessions[i].role == ROLE_ADMIN) { memset(&this->store_.sessions[i], 0, sizeof(Session)); this->admin_seen_[i] = 0; }
    this->recovered_ = 0;
    if (s >= 0) memset(&this->store_.sessions[s], 0, sizeof(Session));
    std::string tok = this->new_session_(ROLE_ADMIN);
    this->save_();
    ESP_LOGI(TAG, "Admin password changed");
    this->send_json_(req, 200, "{\"ok\":true}", this->cookie_(tok, true));
    return;
  }
  if (url == "/auth/access") {  // set, change or clear (empty) the access password
    std::string nw = req->arg("new");
    if (!nw.empty() && nw.size() < 6) { this->send_json_(req, 400, "{\"error\":\"Use at least 6 characters.\"}"); return; }
    if (!nw.empty()) {
      uint8_t h[32];
      this->hash_pw_(nw, h);
      if (this->store_.has_pw && constant_time_equals(h, this->store_.pw, 32)) {
        this->send_json_(req, 400, "{\"error\":\"Use a different password from the admin password.\"}");
        return;
      }
      memcpy(this->store_.access, h, 32);
    } else {
      memset(this->store_.access, 0, 32);
    }
    this->store_.has_access = !nw.empty();
    for (int i = 0; i < SESSIONS; i++)  // ordinary sign-ins need the new password
      if (this->store_.sessions[i].role == ROLE_USER) { memset(&this->store_.sessions[i], 0, sizeof(Session)); this->recovered_ &= ~(1 << i); }
    this->save_();
    ESP_LOGI(TAG, "Access password %s", nw.empty() ? "removed" : "set");
    this->send_json_(req, 200, "{\"ok\":true}");
    return;
  }
  if (url == "/auth/guest") {
    std::string m = req->arg("mode");
    int g = m == "control" ? GUEST_CONTROL : m == "view" ? GUEST_VIEW : m == "off" ? GUEST_OFF : -1;
    if (g < 0) { this->send_json_(req, 400, "{\"error\":\"Unknown choice.\"}"); return; }
    this->store_.guest = g;
    this->save_();
    ESP_LOGI(TAG, "Guests: %s", GUEST_NAMES[g]);
    this->send_json_(req, 200, "{\"ok\":true}");
    return;
  }
  if (url == "/auth/kiosk") {  // make this device a kiosk: it stays signed in, without admin
    std::string name = req->arg("name");
    if (name.empty()) name = "Kiosk";
    if (s >= 0) memset(&this->store_.sessions[s], 0, sizeof(Session));
    std::string tok = this->new_session_(ROLE_KIOSK, name);
    this->save_();
    ESP_LOGI(TAG, "Kiosk added: %s", name.c_str());
    this->send_json_(req, 200, "{\"ok\":true}", this->cookie_(tok, true));
    return;
  }
  if (url == "/auth/kiosk_remove") {
    int i = atoi(req->arg("id").c_str());
    if (i < 0 || i >= SESSIONS || this->store_.sessions[i].role != ROLE_KIOSK) {
      this->send_json_(req, 400, "{\"error\":\"No such kiosk.\"}");
      return;
    }
    ESP_LOGI(TAG, "Kiosk removed: %s", this->store_.sessions[i].name);
    memset(&this->store_.sessions[i], 0, sizeof(Session));
    this->save_();
    this->send_json_(req, 200, "{\"ok\":true}");
    return;
  }
  if (url == "/auth/codes") {
    if (!this->store_.has_pw) { this->send_json_(req, 400, "{\"error\":\"Set the admin password first.\"}"); return; }
    if (!this->check_admin_pw_(req, s, "current")) return;
    std::string json = "{\"codes\":[";
    for (int i = 0; i < CODES; i++) {
      uint8_t raw[10];
      random_bytes(raw, sizeof(raw));
      std::string c;
      for (uint8_t b : raw) c += CODE_CHARS[b % (sizeof(CODE_CHARS) - 1)];
      this->hash_code_(c, this->store_.codes[i]);
      json += (i ? "," : "") + json_str(c.substr(0, 5) + "-" + c.substr(5));
    }
    this->store_.codes_used = 0;
    this->store_.codes_set = CODES;
    this->save_();
    ESP_LOGI(TAG, "New backup codes made; old ones no longer work");
    this->send_json_(req, 200, json + "]}");
    return;
  }
  if (url == "/auth/signout_all") {  // every other phone and computer; kiosks stay
    Session keep{};
    bool had = s >= 0;
    if (had) keep = this->store_.sessions[s];
    this->clear_sessions_(true);
    if (had) { this->store_.sessions[s] = keep; this->admin_seen_[s] = stamp(millis()); }
    this->save_();
    this->send_json_(req, 200, "{\"ok\":true}");
    return;
  }
  this->send_json_(req, 400, "{\"error\":\"Unknown request.\"}");
}

// The sign-in page. Same colours as the main page: it reads the theme the main page saved
// on this device, so it matches from the second visit on.
static const char LOGIN_HTML[] = R"HTML(<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover"><title>Sign in</title><style>
*{box-sizing:border-box}html{background:var(--b1)}
body{margin:0;min-height:100vh;display:grid;place-items:center;padding:20px;color:var(--tx);font:16px/1.4 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;background:linear-gradient(160deg,var(--b1),var(--b2));background-attachment:fixed}
body:before{content:"";position:fixed;width:80vmax;height:80vmax;left:-20vmax;top:-30vmax;border-radius:50%;pointer-events:none;background:radial-gradient(circle,var(--lt) 0,transparent 60%);opacity:.55;animation:d 38s ease-in-out infinite alternate}
@keyframes d{50%{transform:translate(45vw,35vh)}100%{transform:translate(15vw,70vh)}}@media(prefers-reduced-motion:reduce){body:before{animation:none}}
.c{position:relative;width:100%;max-width:380px;padding:26px 22px;border-radius:28px;background:var(--gl);border:1px solid var(--ed);box-shadow:0 10px 30px rgba(0,0,0,.18),inset 0 1px 0 var(--hi);-webkit-backdrop-filter:blur(22px) saturate(1.5);backdrop-filter:blur(22px) saturate(1.5)}
.lk{width:64px;height:64px;margin:0 auto 10px;border-radius:50%;display:grid;place-items:center;background:var(--acc);color:#fff;box-shadow:0 0 26px var(--acc)}
h1{margin:0;text-align:center;font-size:26px;letter-spacing:-.02em}p{color:var(--mu);font-size:14px;text-align:center;margin:6px 0 18px}
input{display:block;width:100%;padding:13px 14px;border-radius:14px;border:1px solid var(--ed);background:var(--fi);color:inherit;font:inherit;margin:8px 0}
#code{letter-spacing:3px;text-align:center;text-transform:lowercase}
label{display:flex;gap:8px;align-items:center;font-size:14px;margin:10px 2px}label input{width:auto;margin:0;accent-color:var(--acc)}
button{width:100%;padding:13px;border-radius:14px;border:0;background:var(--acc);color:#fff;font:inherit;font-weight:600;margin-top:8px;cursor:pointer}
button:disabled{opacity:.5}.l{background:none;color:var(--mu);font-weight:400;font-size:14px;text-decoration:underline}
.e{color:var(--wa);text-align:center;font-size:14px;min-height:20px;margin:6px 0 0}.h{display:none}.s{font-size:12px;margin-top:16px}
</style></head><body><form class="c" id="f"><div class="lk"><svg width="30" height="30" viewBox="0 0 24 24" fill="currentColor"><path d="M12,17A2,2 0 0,0 14,15C14,13.89 13.1,13 12,13A2,2 0 0,0 10,15A2,2 0 0,0 12,17M18,8A2,2 0 0,1 20,10V20A2,2 0 0,1 18,22H6A2,2 0 0,1 4,20V10C4,8.89 4.9,8 6,8H7V6A5,5 0 0,1 12,1A5,5 0 0,1 17,6V8H18M12,3A3,3 0 0,0 9,6V8H15V6A3,3 0 0,0 12,3Z"/></svg></div>
<h1 id="t">Openarc</h1><p id="sub">Enter the password for this page.</p>
<div id="pw"><input id="p" type="password" autocomplete="current-password" placeholder="Password" autofocus></div>
<div id="cd" class="h"><input id="code" autocomplete="one-time-code" autocapitalize="off" placeholder="xxxxx-xxxxx" maxlength="11"></div>
<label><input type="checkbox" id="k" checked>Keep me signed in on this device</label>
<button id="go">Sign in</button><div class="e" id="e"></div>
<button type="button" class="l" id="sw">Use a backup code instead</button>
<p class="s">Backup codes are for the admin password. Lost the admin password and the codes: hold the button on the unit for 10 seconds, then let go. That clears the passwords so you can set new ones.</p></form>
<script>
var P={spring:{l:['#eef5ea','#f8eaf0','#ffffff','#4f8f3a'],d:['#13200f','#26141c','#6fbf5a','#8bd37a']},summer:{l:['#fdf3df','#e2f1f8','#fff7dd','#d98a1f'],d:['#211a0c','#0b1d26','#f0b050','#f3b862']},autumn:{l:['#f6ece2','#efe0d2','#fff2e0','#b5602b'],d:['#1e1611','#2a1c14','#d98b4b','#e39a62']},winter:{l:['#ebf1f8','#f4f5f9','#ffffff','#3d7fc0'],d:['#0d141e','#171b26','#7fb2e6','#8dbcec']}};
var ls={};try{ls=localStorage}catch(x){}
var th=P[ls.cvTheme]?ls.cvTheme:'autumn',md=ls.cvMode||'system',dk=md==='dark'||(md!=='light'&&matchMedia('(prefers-color-scheme: dark)').matches),c=P[th][dk?'d':'l'],r=document.documentElement.style;
[['b1',c[0]],['b2',c[1]],['lt',c[2]],['acc',c[3]]].forEach(function(v){r.setProperty('--'+v[0],v[1])});
var T=dk?{tx:'#f4efe9',mu:'rgba(244,239,233,.62)',gl:'rgba(255,255,255,.07)',ed:'rgba(255,255,255,.12)',hi:'rgba(255,255,255,.1)',fi:'rgba(0,0,0,.25)',wa:'#f29b8f'}:{tx:'#241d18',mu:'rgba(36,29,24,.58)',gl:'rgba(255,255,255,.55)',ed:'rgba(255,255,255,.75)',hi:'rgba(255,255,255,.9)',fi:'rgba(255,255,255,.7)',wa:'#b3372a'};
for(var k in T)r.setProperty('--'+k,T[k]);
var $=function(i){return document.getElementById(i)},useCode=false;
if(ls.cvTitle){$('t').textContent=ls.cvTitle;document.title=ls.cvTitle+': sign in'}
$('sw').onclick=function(){useCode=!useCode;$('pw').className=useCode?'h':'';$('cd').className=useCode?'':'h';
$('sub').textContent=useCode?'Type one of your backup codes. Each one works once.':'Enter the password for this page.';
$('sw').textContent=useCode?'Use the password instead':'Use a backup code instead';$('e').textContent='';(useCode?$('code'):$('p')).focus()};
$('f').onsubmit=function(ev){ev.preventDefault();var b=$('go');b.disabled=true;$('e').textContent='';
var body=(useCode?'code='+encodeURIComponent($('code').value):'password='+encodeURIComponent($('p').value))+'&keep='+($('k').checked?1:0);
fetch('/auth/login',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body,credentials:'same-origin'})
.then(function(x){return x.json().then(function(j){return[x.status,j]})}).then(function(a){
if(a[0]===200){try{ls.cvSigned=Date.now()}catch(x){}location.replace(a[1].recovered?'/#settings':'/');return}
$('e').textContent=a[1].wait?'Too many tries. Wait '+a[1].wait+' seconds and try again.':(a[1].error||'Could not sign in.');b.disabled=false})
.catch(function(){$('e').textContent='Could not reach the unit.';b.disabled=false})};
</script></body></html>)HTML";

static const char SETUP_CLOSED_HTML[] = R"HTML(<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Set up</title><style>
body{margin:0;min-height:100vh;display:grid;place-items:center;padding:20px;font:16px/1.4 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;background:#f6ece2;color:#241d18}
@media(prefers-color-scheme:dark){body{background:#1f1813;color:#f4efe9}}div{max-width:380px;text-align:center}
</style></head><body><div><h1>Restart to set up</h1><p>This unit has no admin password yet. To keep a stranger from setting one,
setup is open only for 30 minutes after the unit starts.</p><p>Unplug the unit, plug it back in, then open this page again and
set the admin password.</p><p>Over Tailscale, setup never opens: use the same Wi-Fi as the unit, or its hotspot.</p></div></body></html>)HTML";

void CaravanAuth::setup_closed_page_(AsyncWebServerRequest *req) {
  httpd_req_t *r = *req;
  httpd_resp_set_status(r, "200 OK");
  httpd_resp_set_type(r, "text/html");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_send(r, SETUP_CLOSED_HTML, sizeof(SETUP_CLOSED_HTML) - 1);
}

void CaravanAuth::login_page_(AsyncWebServerRequest *req) {
  httpd_req_t *r = *req;
  httpd_resp_set_status(r, "200 OK");
  httpd_resp_set_type(r, "text/html");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_send(r, LOGIN_HTML, sizeof(LOGIN_HTML) - 1);
}

}  // namespace esphome::caravan_auth
