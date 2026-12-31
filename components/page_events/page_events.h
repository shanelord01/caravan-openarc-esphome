#pragma once

#include "esphome/components/switch/switch.h"
#include "esphome/core/component.h"

namespace esphome::page_events {

// Sends the states that changed while a page was still being sent the full list (see __init__.py).
class PageEvents : public Component {
 public:
  void loop() override;
  // Keeps this switch off the stream.
  void leave_out(switch_::Switch *s);
};

}  // namespace esphome::page_events
