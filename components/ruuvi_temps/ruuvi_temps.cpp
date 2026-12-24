#include "ruuvi_temps.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::ruuvi_temps {

static const char *const TAG = "ruuvi_temps";

static const uint32_t TICK_MS = 10000;
static const uint32_t REFRESH_MS = 60000;    // publish at least this often while the tag is heard
static const uint32_t LOG_MS = 600000;
static const uint32_t NEARBY_MS = 300000;    // a tag not heard for this long leaves the nearby list
static const int NEARBY_MARGIN_DB = 10;      // how much stronger a tag must be to take another's place

static void publish(sensor::Sensor *s, float v) {
  if (s != nullptr)
    s->publish_state(v);
}

void RuuviTemps::setup() {
  for (Place *p : this->places_) {
    // The saved address was published before this ran. Later changes come through the callback.
    this->choose_(*p, p->setup_->state);
    p->setup_->add_on_state_callback([this, p](const std::string &v) { this->choose_(*p, v); });
  }
  this->set_interval("tick", TICK_MS, [this]() { this->tick_(); });
  this->set_interval("log", LOG_MS, [this]() { this->log_places_(); });
}

// A sensor's setting changed. Corrections to a setting wait for the next loop, so the text entity
// finishes saving this value first.
void RuuviTemps::choose_(Place &p, const std::string &setup) {
  if (setup_length(setup.c_str(), setup.size()) < setup.size()) {
    this->defer([&p]() {
      const std::string &now = p.setup_->state;
      p.setup_->make_call().set_value(now.substr(0, setup_length(now.c_str(), now.size()))).perform();
    });
  }
  const uint64_t mac = parse_mac(setup.c_str(), std::min(setup.find(' '), setup.size()));
  if (mac == 0 && !setup.empty())
    ESP_LOGW(TAG, "Sensor %d: no valid address in its setting", p.number_);
  if (mac == p.mac_ && p.chosen_ms_ != 0)   // only its use or name changed
    return;
  // A tag has one place: choosing it here takes it from where it was.
  for (Place *other : this->places_) {
    if (mac == 0 || other == &p || other->mac_ != mac)
      continue;
    this->defer([&p, other]() {
      if (other->mac_ != 0 && other->mac_ == p.mac_)
        other->setup_->make_call().set_value("").perform();
    });
  }
  // Whatever the old tag said must not stay on show.
  p.mac_ = mac;
  p.chosen_ms_ = std::max<uint64_t>(millis_64(), 1);
  p.heard_ms_ = 0;
  p.shown_ms_ = 0;
  p.last_ = {NAN, NAN};
  p.stale_ = true;
  p.count_ = 0;
  p.longest_gap_ms_ = 0;
  publish(p.temperature_, NAN);
  publish(p.last_heard_, NAN);
  publish(p.signal_, NAN);
  publish(p.battery_, NAN);
}

bool RuuviTemps::parse_device(const ble_device_base::ESPBTDevice &device) {
  static const auto RUUVI = ble_device_base::ESPBTUUID::from_uint16(RUUVI_COMPANY_ID);
  const auto *data = ble_device_base::find_adv_data(device.get_manufacturer_datas(), RUUVI);
  Reading r;
  if (data == nullptr || !decode_format5(data->data(), data->size(), r))
    return false;

  const uint64_t now = std::max<uint64_t>(millis_64(), 1);
  const uint64_t mac = device.address_uint64();
  if (mac == 0)   // no real tag: 0 is how a place with no tag chosen is marked
    return false;
  this->note_nearby_(mac, r, device.get_rssi(), now);
  for (Place *place : this->places_) {
    Place &p = *place;
    if (p.mac_ != mac)
      continue;
    const uint64_t since = p.heard_ms_ != 0 ? p.heard_ms_ : p.chosen_ms_;
    p.longest_gap_ms_ = std::max(p.longest_gap_ms_, (uint32_t) std::min<uint64_t>(now - since, UINT32_MAX));
    p.count_++;
    p.heard_ms_ = now;
    p.last_ = r;
    p.rssi_ = device.get_rssi();
    if (p.stale_) {   // first reading, or back after a silence: show it now
      p.stale_ = false;
      ESP_LOGI(TAG, "Sensor %d: heard, %.1f C, %d dBm", p.number_, r.temperature, p.rssi_);
      this->show_(p, now);
    }
  }
  return true;
}

void RuuviTemps::show_(Place &p, uint64_t now) {
  p.shown_ms_ = now;
  publish(p.temperature_, p.last_.temperature);
  publish(p.battery_, p.last_.battery);
  publish(p.signal_, p.rssi_);
  publish(p.last_heard_, (now - p.heard_ms_) / 1000.0f);
}

void RuuviTemps::tick_() {
  const uint64_t now = millis_64();
  for (Place *place : this->places_) {
    Place &p = *place;
    if (p.mac_ == 0 || p.heard_ms_ == 0)
      continue;
    if (!p.stale_ && now - p.heard_ms_ >= this->timeout_ms_) {
      // Too old to trust: unknown, never the last value.
      p.stale_ = true;
      p.shown_ms_ = now;
      ESP_LOGW(TAG, "Sensor %d: not heard for %" PRIu32 " min, temperature unknown", p.number_, this->timeout_ms_ / 60000);
      publish(p.temperature_, NAN);
      publish(p.signal_, NAN);
      publish(p.battery_, NAN);
      publish(p.last_heard_, (now - p.heard_ms_) / 1000.0f);
      continue;
    }
    if (p.stale_) {
      if (now - p.shown_ms_ >= REFRESH_MS) {
        p.shown_ms_ = now;
        publish(p.last_heard_, (now - p.heard_ms_) / 1000.0f);
      }
      continue;
    }
    // A change that shows at one decimal, or a sensor that starts or stops failing, goes out on
    // the next tick. Otherwise once a minute, which also keeps "last heard" moving.
    const float was = p.temperature_ != nullptr ? p.temperature_->get_raw_state() : NAN, is = p.last_.temperature;
    const bool changed = std::isnan(was) != std::isnan(is) || std::fabs(was - is) >= 0.1f;
    if (changed || now - p.shown_ms_ >= REFRESH_MS)
      this->show_(p, now);
  }
  this->show_nearby_(now);
}

// Remembers the tags in range, so the page can offer them. When full, a clearly stronger tag takes
// the place of the weakest: at a camp ground the van's own are the strong ones.
void RuuviTemps::note_nearby_(uint64_t mac, const Reading &r, int rssi, uint64_t now) {
  Nearby *slot = nullptr, *weakest = &this->nearby_[0];
  for (auto &n : this->nearby_) {
    if (n.mac == mac) {
      slot = &n;
      break;
    }
    if (n.mac == 0) {
      if (slot == nullptr)
        slot = &n;
    } else if (n.rssi < weakest->rssi) {
      weakest = &n;
    }
  }
  if (slot == nullptr && rssi >= weakest->rssi + NEARBY_MARGIN_DB)
    slot = weakest;
  if (slot == nullptr)
    return;
  if (slot->mac != mac) {
    this->nearby_changed_ = true;
    slot->shown = NAN;
    slot->rssi = rssi;
  }
  slot->mac = mac;
  slot->heard_ms = now;
  slot->temperature = r.temperature;
  slot->rssi += (rssi - slot->rssi) / 8;
}

// "CB:B8:33:4C:88:4F 4.3 -67; ...", in address order so the page's list keeps still. "?" for a
// tag that sends no temperature. Published when a tag joins or leaves or a temperature moves. The
// signal changes with every broadcast, so on its own it goes out once a minute.
void RuuviTemps::show_nearby_(uint64_t now) {
  if (this->found_ == nullptr)
    return;
  bool changed = this->nearby_changed_;
  for (auto &n : this->nearby_) {
    if (n.mac == 0)
      continue;
    if (now - n.heard_ms > NEARBY_MS) {
      n = {};
      changed = true;
    } else if (std::isnan(n.shown) != std::isnan(n.temperature) || std::fabs(n.shown - n.temperature) >= 0.1f) {
      changed = true;
    }
  }
  if (!changed && now - this->nearby_shown_ms_ < REFRESH_MS)
    return;
  this->nearby_changed_ = false;
  this->nearby_shown_ms_ = now;
  std::sort(std::begin(this->nearby_), std::end(this->nearby_),
            [](const Nearby &a, const Nearby &b) { return a.mac != 0 && (b.mac == 0 || a.mac < b.mac); });
  char buf[MAX_NEARBY * 40];
  size_t at = 0;
  buf[0] = 0;
  for (auto &n : this->nearby_) {
    if (n.mac == 0)
      break;
    n.shown = n.temperature;
    char temp[12] = "?";
    if (!std::isnan(n.temperature))
      snprintf(temp, sizeof(temp), "%.1f", n.temperature);
    at += snprintf(buf + at, sizeof(buf) - at, "%s%02X:%02X:%02X:%02X:%02X:%02X %s %d", at ? "; " : "",
                   (unsigned) (n.mac >> 40) & 0xFF, (unsigned) (n.mac >> 32) & 0xFF, (unsigned) (n.mac >> 24) & 0xFF,
                   (unsigned) (n.mac >> 16) & 0xFF, (unsigned) (n.mac >> 8) & 0xFF, (unsigned) n.mac & 0xFF, temp,
                   (int) lroundf(n.rssi));
  }
  if (!this->found_->has_state() || this->found_->state != buf)
    this->found_->publish_state(buf);
}

// How well each tag is heard, to judge where it can sit. Gaps still open at the time count too.
void RuuviTemps::log_places_() {
  const uint64_t now = millis_64();
  for (Place *place : this->places_) {
    Place &p = *place;
    if (p.mac_ == 0)
      continue;
    const uint64_t open = now - (p.heard_ms_ != 0 ? p.heard_ms_ : p.chosen_ms_);
    const uint32_t gap = std::max(p.longest_gap_ms_, (uint32_t) std::min<uint64_t>(open, UINT32_MAX));
    if (p.count_ == 0)
      ESP_LOGI(TAG, "Sensor %d: not heard in the last 10 min, silent for %" PRIu32 " s", p.number_, gap / 1000);
    else
      ESP_LOGI(TAG, "Sensor %d: heard %" PRIu32 " times in 10 min, longest gap %" PRIu32 " s, last %.2f C, %d dBm", p.number_,
               p.count_, gap / 1000, p.last_.temperature, p.rssi_);
    p.count_ = 0;
    p.longest_gap_ms_ = 0;
  }
}

void RuuviTemps::dump_config() {
  ESP_LOGCONFIG(TAG, "Ruuvi temperature sensors: unknown after %" PRIu32 " s of silence", this->timeout_ms_ / 1000);
  for (Place *p : this->places_)
    ESP_LOGCONFIG(TAG, "  Sensor %d: %s", p->number_, p->mac_ != 0 ? "set up" : "not set up");
}

}  // namespace esphome::ruuvi_temps
