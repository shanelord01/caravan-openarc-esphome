#include "page_events.h"

#include <algorithm>
#include <cstring>
#include <string_view>
#include <vector>

#include "esphome/components/caravan_auth/caravan_auth.h"
#include "esphome/components/web_server/web_server.h"

using esphome::web_server::AsyncEventSource;
using esphome::web_server::AsyncEventSourceResponse;
using esphome::web_server::message_generator_t;

// web_server's own function, and the one its callers reach instead (-Wl,--wrap in __init__.py).
// Both run on the main loop only.
#define SEND_STATE(prefix) \
  prefix##_ZN7esphome10web_server16AsyncEventSource21deferrable_send_stateEPvPFvPNS0_9WebServerES2_RNS_4json11JsonBuilderEE
#define SEND_LISTED(prefix) \
  prefix##_ZN7esphome10web_server24AsyncEventSourceResponse21deferrable_send_stateEPvbPFvPNS0_9WebServerES2_RNS_4json11JsonBuilderEE
#define SEND_TEXT(prefix) prefix##_ZN7esphome10web_server16AsyncEventSource16try_send_nodeferEPKcjS3_mm
extern "C" {
void SEND_TEXT(__real_)(AsyncEventSource *events, const char *message, size_t len, const char *event, uint32_t id,
                        uint32_t reconnect);
void SEND_TEXT(__wrap_)(AsyncEventSource *events, const char *message, size_t len, const char *event, uint32_t id,
                        uint32_t reconnect);
void SEND_STATE(__real_)(AsyncEventSource *events, void *source, message_generator_t *generator);
void SEND_STATE(__wrap_)(AsyncEventSource *events, void *source, message_generator_t *generator);
void SEND_LISTED(__real_)(AsyncEventSourceResponse *stream, void *source, bool all, message_generator_t *generator);
void SEND_LISTED(__wrap_)(AsyncEventSourceResponse *stream, void *source, bool all, message_generator_t *generator);
}

namespace esphome::page_events {

namespace {

struct Missed {
  AsyncEventSource *events;
  void *source;
  message_generator_t *generator;
  bool operator==(const Missed &o) const {
    return this->events == o.events && this->source == o.source && this->generator == o.generator;
  }
};
// At most one entry for each entity. Each is sent with the state the entity has by then.
std::vector<Missed> s_missed;

// Kept off the stream. Set before setup, never changed.
std::vector<const void *> s_left_out;

bool left_out(const void *source) {
  return std::find(s_left_out.begin(), s_left_out.end(), source) != s_left_out.end();
}

// The stream list and each stream's place in the entity list are protected members of web_server.
struct Streams : AsyncEventSource {
  static AsyncEventSourceResponse *first(AsyncEventSource *e) { return e->*(&Streams::sessions_); }
};
struct Stream : AsyncEventSourceResponse {
  static AsyncEventSourceResponse *next(AsyncEventSourceResponse *s) { return s->*(&Stream::next_); }
  static bool listing(AsyncEventSourceResponse *s) {
    // A closing stream no longer moves through the list, and gets nothing more.
    return s->is_connected() && !s->is_closing() && !(s->*(&Stream::entities_iterator_)).completed();
  }
};

bool any_listing(AsyncEventSource *events) {
  for (auto *s = Streams::first(events); s != nullptr; s = Stream::next(s)) {
    if (Stream::listing(s))
      return true;
  }
  return false;
}

// To every stream that may have it.
void send_state(AsyncEventSource *events, void *source, message_generator_t *generator) {
  if (!caravan_auth::admin_only(source)) {
    SEND_STATE(__real_)(events, source, generator);
    return;
  }
  for (auto *s = Streams::first(events); s != nullptr; s = Stream::next(s)) {
    if (s->is_connected() && caravan_auth::stream_sees_admin(s->log_id()))
      s->deferrable_send_state(source, false, generator);
  }
}

}  // namespace

void PageEvents::leave_out(switch_::Switch *s) { s_left_out.push_back(s); }

void PageEvents::loop() {
  if (s_missed.empty() || any_listing(s_missed.front().events))
    return;
  std::vector<Missed> missed;
  missed.swap(s_missed);
  for (const auto &m : missed)
    send_state(m.events, m.source, m.generator);
}

}  // namespace esphome::page_events

void SEND_STATE(__wrap_)(AsyncEventSource *events, void *source, message_generator_t *generator) {
  using namespace esphome::page_events;
  if (left_out(source))
    return;
  send_state(events, source, generator);
  if (!any_listing(events))
    return;
  const Missed m{events, source, generator};
  if (std::find(s_missed.begin(), s_missed.end(), m) == s_missed.end())
    s_missed.push_back(m);
}

void SEND_LISTED(__wrap_)(AsyncEventSourceResponse *stream, void *source, bool all, message_generator_t *generator) {
  using namespace esphome;
  if (page_events::left_out(source))
    return;
  if (!caravan_auth::admin_only(source) || caravan_auth::stream_sees_admin(stream->log_id()))
    SEND_LISTED(__real_)(stream, source, all, generator);
}

// The pings every 10 seconds, and the log.
void SEND_TEXT(__wrap_)(AsyncEventSource *events, const char *message, size_t len, const char *event, uint32_t id,
                        uint32_t reconnect) {
  using namespace esphome;
  if (event == nullptr || strcmp(event, "log") != 0) {
    SEND_TEXT(__real_)(events, message, len, event, id, reconnect);
    return;
  }
  // By its tag, at the start of the line. Other lines can name networks, phones and the unit's address.
  std::string_view line(message, len);
  if (line.starts_with('\033'))  // the colour, up to its m
    line.remove_prefix(std::min(line.size(), line.find('m') + 1));
  const bool vpn = line.size() > 3 && line.substr(3).starts_with("[vpn_diag:");  // after the level, like [I]
  for (auto *s = page_events::Streams::first(events); s != nullptr; s = page_events::Stream::next(s)) {
    const int fd = s->log_id();
    if (s->is_connected() && (vpn ? caravan_auth::stream_sees_vpn_log(fd) : caravan_auth::stream_sees_admin(fd)))
      s->try_send_nodefer(message, len, event, id, reconnect);
  }
}
