#include "page_events.h"

#include <algorithm>
#include <vector>

#include "esphome/components/web_server/web_server.h"

using esphome::web_server::AsyncEventSource;
using esphome::web_server::AsyncEventSourceResponse;
using esphome::web_server::message_generator_t;

// web_server's own function, and the one its callers reach instead (-Wl,--wrap in __init__.py).
// Both run on the main loop only.
#define SEND_STATE(prefix) \
  prefix##_ZN7esphome10web_server16AsyncEventSource21deferrable_send_stateEPvPFvPNS0_9WebServerES2_RNS_4json11JsonBuilderEE
extern "C" {
void SEND_STATE(__real_)(AsyncEventSource *events, void *source, message_generator_t *generator);
void SEND_STATE(__wrap_)(AsyncEventSource *events, void *source, message_generator_t *generator);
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

}  // namespace

void PageEvents::loop() {
  if (s_missed.empty() || any_listing(s_missed.front().events))
    return;
  std::vector<Missed> missed;
  missed.swap(s_missed);
  for (const auto &m : missed)
    SEND_STATE(__real_)(m.events, m.source, m.generator);
}

}  // namespace esphome::page_events

void SEND_STATE(__wrap_)(AsyncEventSource *events, void *source, message_generator_t *generator) {
  using namespace esphome::page_events;
  SEND_STATE(__real_)(events, source, generator);
  if (!any_listing(events))
    return;
  const Missed m{events, source, generator};
  if (std::find(s_missed.begin(), s_missed.end(), m) == s_missed.end())
    s_missed.push_back(m);
}
