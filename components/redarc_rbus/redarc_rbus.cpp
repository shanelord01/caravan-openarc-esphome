#include "crash_report.h"
#include "redarc_rbus.h"
#include "fault_codes.h"

#ifdef USE_ESP32

#include "esphome/core/application.h"
#ifdef USE_CONTROLLER_REGISTRY
#include "esphome/core/controller_registry.h"
#endif
#include "esphome/core/defines.h"
#ifdef USE_LEAN_UPDATE
#include "esphome/components/lean_update/lean_update.h"
#endif
#ifdef USE_CRASH_REPORT
#include "esphome/components/crash_report/crash_report.h"
#endif
#include "esphome/core/log.h"
#include "esphome/components/esp32_ble_tracker/esp32_ble_tracker.h"

#include <cstring>
#include <cstdio>
#include <cctype>

namespace esphome {
namespace redarc_rbus {

static const char *const TAG = "redarc_rbus";

static const uint16_t SPN_IO_STATE = 203;  // Digital IO State: an output on (1) or off (0)
static const uint16_t SPN_IO_LEVEL = 346;  // level of a dimmable output, 1-100

// Initial write the app sends to char 8001 before the filter burst: "Keep Awake" (PGN 0xE6xx,
// broadcast). The app only sends it when it connects; the keep-awake watchdog re-sends it.
static const uint8_t INIT_8001[] = {0x2f, 0xe6, 0xff, 0xfa, 0x08, 0xff, 0xff,
                                    0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
// The TVMS sleeps (by design in Storage mode) and stops streaming while the BLE link stays
// up. Keep Awake is sent every KEEP_AWAKE_PERIOD_MS while connected; silence longer than
// KEEP_AWAKE_SILENCE_MS is logged once as "asleep". The link is kept: reconnecting to a
// sleeping system cost the BLE bond.
static const uint32_t KEEP_AWAKE_SILENCE_MS = 30000;
static const uint32_t KEEP_AWAKE_PERIOD_MS = 60000;

// The 32 filter-enrollment frames the RedVision app writes to char 8002, in order.
// Each is [index][0x2a][...]; they tell the R-Bus gateway which PGNs to forward.
// Captured 1:1 from a real app session (capture/session1.pklg). Entry 0x02 (f1 04)
// enrols the battery-SoC PGN 127236 and entry 0x0a (f2 0a) the voltage PGN 127498.
static const uint8_t FILTERS[][12] = {
    {0x00, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf0, 0x02, 0x00, 0x00, 0x00},
    {0x01, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf1, 0x00, 0x00, 0x00, 0x00},
    {0x02, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf1, 0x04, 0x00, 0x00, 0x00},
    {0x03, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf1, 0x08, 0x00, 0x00, 0x00},
    {0x04, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf1, 0x0a, 0x00, 0x03, 0xe8},
    {0x05, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf2, 0x00, 0x00, 0x03, 0xe8},
    {0x06, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf2, 0x04, 0x00, 0x03, 0xe8},
    {0x07, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf2, 0x06, 0x00, 0x03, 0xe8},
    {0x08, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf2, 0x08, 0x00, 0x03, 0xe8},
    {0x09, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf2, 0x07, 0x00, 0x00, 0x00},
    {0x0a, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf2, 0x0a, 0x00, 0x03, 0xe8},
    {0x0b, 0x2a, 0xa0, 0xff, 0xf9, 0x00, 0x00, 0xf2, 0x80, 0x00, 0x00, 0x00},
    {0x0c, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf3, 0x04, 0x00, 0x00, 0x00},
    {0x0d, 0x2a, 0xa3, 0xff, 0xfc, 0x00, 0x03, 0xf4, 0x00, 0x00, 0x00, 0x00},
    {0x0e, 0x2a, 0xa3, 0xff, 0xfe, 0x00, 0x03, 0xf4, 0x04, 0x00, 0x00, 0x00},
    {0x0f, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf4, 0x08, 0x00, 0x00, 0x00},
    {0x10, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf4, 0x0a, 0x00, 0x00, 0x00},
    {0x11, 0x2a, 0xa0, 0xff, 0xf9, 0x00, 0x00, 0xfc, 0xd0, 0x00, 0x00, 0x00},
    {0x12, 0x2a, 0xa0, 0xfe, 0x00, 0x00, 0x00, 0xfd, 0x00, 0x00, 0x00, 0x00},
    {0x13, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf2, 0x0f, 0x00, 0x00, 0x00},
    {0x14, 0x2a, 0xa0, 0xff, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00},
    {0x15, 0x2a, 0xa3, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x16, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf2, 0x01, 0x00, 0x03, 0xe8},
    {0x17, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf3, 0x08, 0x00, 0x00, 0x00},
    {0x18, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf1, 0x02, 0x00, 0x07, 0xd0},
    {0x19, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf4, 0x06, 0x00, 0x00, 0x00},
    {0x1a, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf2, 0x05, 0x00, 0x00, 0x00},
    {0x1b, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf1, 0x0e, 0x00, 0x00, 0x00},
    {0x1c, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf1, 0x10, 0x00, 0x00, 0x00},
    {0x1d, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf1, 0x12, 0x00, 0x00, 0x00},
    {0x1e, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf4, 0x0e, 0x00, 0x00, 0x00},
    {0x1f, 0x2a, 0xa0, 0xff, 0xff, 0x00, 0x00, 0xf2, 0x09, 0x00, 0x00, 0x00},
};
static const size_t FILTER_COUNT = sizeof(FILTERS) / sizeof(FILTERS[0]);
static const uint32_t FILTER_WRITE_INTERVAL_MS = 40;
// Re-publish an unchanged value at least this often, so HA graphs/history stay alive.
static const uint32_t PUBLISH_HEARTBEAT_MS = 60000;

// Link status while set_wanted(false) keeps the unit off the Display on purpose.
static const char *const STANDING_BY = "Standing by";
static const char *const PAUSED = "Paused after repeated failed connects, retrying soon";

void RedarcRbus::setup() {
  if (this->has_slots_())
    this->setup_slots_();
  this->set_interval("master_status", 250, [this]() { this->refresh_master_(); });
  if (this->last_crash_text_ != nullptr) {
    std::string crash = last_crash_summary();
    this->last_crash_text_->publish_state(crash.empty() ? "None" : crash);
  }
  this->configure_security_();
  this->setup_done_ = true;
  this->esp_bonded_ = this->esp_has_bond_();
  this->set_link_status_(this->wanted_ ? "Searching" : STANDING_BY);
  if (this->status_led_ != nullptr) {
    this->status_led_->setup();
    this->status_led_->digital_write(false);
  }
}

// Briefly light the status LED to show BLE traffic. loop() turns it back off,
// so continuous traffic makes it flicker ("flashing while talking over BT").
void RedarcRbus::blink_activity_() {
  if (this->status_led_ == nullptr)
    return;
  this->status_led_->digital_write(true);
  this->led_off_at_ = millis() + 30;
}

void RedarcRbus::configure_security_() {
  // The Display only streams to a BONDED central. It uses legacy passkey pairing:
  // it DISPLAYS a 6-digit passkey and we (the central) must enter it, so we present
  // KeyboardOnly IO and request MITM + bonding.
  esp_ble_auth_req_t auth_req = ESP_LE_AUTH_REQ_MITM | ESP_LE_AUTH_BOND;
  esp_ble_io_cap_t iocap = ESP_IO_CAP_IN;  // keyboard only -> we input the passkey
  uint8_t key_size = 16;
  uint8_t init_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
  uint8_t rsp_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
  esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth_req, sizeof(auth_req));
  esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &iocap, sizeof(iocap));
  esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size, sizeof(key_size));
  esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &init_key, sizeof(init_key));
  esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &rsp_key, sizeof(rsp_key));
}

void RedarcRbus::loop() {
  // Turn the activity LED back off a short time after the last blink.
  if (this->status_led_ != nullptr && this->led_off_at_ != 0 && millis() >= this->led_off_at_) {
    this->status_led_->digital_write(false);
    this->led_off_at_ = 0;
  }

  // Poll the live connection RSSI on the configured interval (result arrives via
  // gap_event_handler). 0 disables polling.
  if (this->rssi_sensor_ != nullptr && this->rssi_interval_ms_ != 0 && this->ready() &&
      this->parent() != nullptr && millis() - this->last_rssi_ms_ >= this->rssi_interval_ms_) {
    this->last_rssi_ms_ = millis();
    esp_ble_gap_read_rssi(this->parent()->get_remote_bda());
  }

  const uint32_t now = millis();
  // No saved layout yet: read it once the system has streamed for a while, so every Rogue has
  // reported its outputs. Retried every 5 minutes until a read finds something.
  if (this->has_slots_() && !this->layout_valid_ && this->ready() && this->last_frame_ms_ != 0 &&
      !this->sending_filters_ && this->label_phase_ == LabelPhase::IDLE) {
    if (this->layout_read_at_ == 0) {
      this->layout_read_at_ = now + 30000;
    } else if ((int32_t) (now - this->layout_read_at_) >= 0) {
      ESP_LOGI(TAG, "No saved layout: reading the RedVision layout to find switches and tanks");
      // Every 5 minutes at first, then hourly, for a system with nothing named yet.
      this->layout_read_at_ = now + (++this->layout_reads_ < 4 ? 5 : 60) * 60 * 1000;
      this->read_channel_labels();
    }
  }
  this->label_read_step_(now);
  this->request_history_();
  this->keep_awake_check_(now);
  this->update_gate_(now);
  // Connected, but no readings: as good as a connection that failed. Less than the 30 s the check
  // for "Connect when in use" waits before it lets go. Counted again as slowly as reconnecting would.
  if (this->link_up_ && this->wanted_ && !this->reached_stream_ && !this->passkey_asked_ &&
      now - this->stalled_ms_ >= (this->stalled_ ? 300000 : 25000)) {
    this->stalled_ = true;
    this->stalled_ms_ = now;
    this->failed_connects_++;
  }
#ifdef USE_TEXT_SENSOR
  this->publish_logs_(now);
#endif

  if (!this->sending_filters_)
    return;
  if (now - this->last_write_ms_ < FILTER_WRITE_INTERVAL_MS)
    return;
  if (this->filter_idx_ >= FILTER_COUNT) {
    this->sending_filters_ = false;
    ESP_LOGD(TAG, "Filter enrollment complete (%u frames)", (unsigned) FILTER_COUNT);
    if (this->label_phase_ == LabelPhase::RESTORING) {
      this->label_phase_ = LabelPhase::IDLE;
      this->publish_labels_();
      this->set_link_status_("Streaming");
    } else {
      this->set_link_status_("Streaming");
      this->reached_stream_ = true;
      this->fail_streak_ = 0;
      this->set_coex_prefer_bt_(false);
      this->request_conn_interval_();
      this->history_next_ms_ = now + 2000;  // first history read shortly after streaming starts
      this->publish_faults_();              // nodes only report faults when they happen
    }
    return;
  }
  esp_ble_gattc_write_char(this->parent()->get_gattc_if(), this->parent()->get_conn_id(),
                           this->write_handle_, 12, (uint8_t *) FILTERS[this->filter_idx_],
                           ESP_GATT_WRITE_TYPE_NO_RSP, ESP_GATT_AUTH_REQ_NONE);
  this->filter_idx_++;
  this->last_write_ms_ = now;
  this->blink_activity_();
}

// GAP events are delivered to every ble_client node, not just ours, so we must
// only act on events that belong to OUR Display. Otherwise we would hand our
// passkey to, or mark ourselves bonded against, some other peer the ESP32 is
// pairing with.
bool RedarcRbus::is_our_peer_(const uint8_t *bda) {
  return bda != nullptr && this->parent() != nullptr &&
         memcmp(bda, this->parent()->get_remote_bda(), 6) == 0;
}

// "3h12m", "4m05s", "12s".
static std::string fmt_duration(uint32_t ms) {
  uint32_t s = ms / 1000;
  char buf[24];
  if (s >= 3600)
    snprintf(buf, sizeof(buf), "%uh%02um", (unsigned) (s / 3600), (unsigned) (s / 60 % 60));
  else if (s >= 60)
    snprintf(buf, sizeof(buf), "%um%02us", (unsigned) (s / 60), (unsigned) (s % 60));
  else
    snprintf(buf, sizeof(buf), "%us", (unsigned) s);
  return buf;
}

// HCI disconnect reasons as reported in ESP_GATTC_DISCONNECT_EVT.
static const char *disconnect_reason_name(int reason) {
  switch (reason) {
    case 0x05: return "Authentication failure";
    case 0x06: return "Key missing (bond lost)";
    case 0x08: return "Supervision timeout (Display stopped answering)";
    case 0x13: return "Display closed the link";
    case 0x16: return "ESP closed the link";
    case 0x22: return "Link layer response timeout";
    case 0x3b: return "Unacceptable connection parameters";
    case 0x3d: return "MIC failure (encryption key mismatch)";
    case 0x3e: return "Connection failed to establish";
    case 0x100: return "Connection cancelled";
    default: return "Unknown";
  }
}

// SMP pairing failure reasons (Bluetooth Core spec, Vol 3 Part H 3.5.5).
static const char *pairing_fail_name(int reason) {
  switch (reason) {
    case 0x01: return "Passkey entry failed";
    case 0x03: return "Authentication requirements";
    case 0x04: return "Confirm value failed (wrong code)";
    case 0x05: return "Pairing not supported";
    case 0x06: return "Encryption key size";
    case 0x08: return "Unspecified";
    case 0x09: return "Repeated attempts";
    default: return "Other";
  }
}

void RedarcRbus::set_link_status_(const char *status) {
  if (this->link_status_ == status)
    return;
  this->link_status_ = status;
  ESP_LOGI(TAG, "Link: %s", status);
#ifdef USE_TEXT_SENSOR
  if (this->link_status_text_ != nullptr)
    this->link_status_text_->publish_state(status);
#endif
}

void RedarcRbus::set_pairing_required_(bool on) {
#ifdef USE_BINARY_SENSOR
  if (this->pairing_required_ != nullptr)
    this->pairing_required_->publish_state(on);
#endif
}

// Whether the ESP still holds a bond (keys) for our Display. If it does and the Display asks
// for a passkey anyway, the Display is the side that forgot the bond.
bool RedarcRbus::esp_has_bond_() {
  int n = esp_ble_get_bond_device_num();
  if (n <= 0)
    return false;
  std::vector<esp_ble_bond_dev_t> list(n);
  if (esp_ble_get_bond_device_list(&n, list.data()) != ESP_OK)
    return false;
  for (int i = 0; i < n; i++) {
    if (this->is_our_peer_(list[i].bd_addr))
      return true;
  }
  return false;
}

void RedarcRbus::gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) {
  switch (event) {
    case ESP_GAP_BLE_PASSKEY_REQ_EVT: {
      // Only handle a passkey request coming from our Display.
      if (!this->is_our_peer_(param->ble_security.ble_req.bd_addr))
        break;
      memcpy(this->pending_bda_, param->ble_security.ble_req.bd_addr, sizeof(esp_bd_addr_t));
      {
        this->paired_this_conn_ = true;
        this->pairing_requests_++;
        if (this->pairing_requests_sensor_ != nullptr)
          this->pairing_requests_sensor_->publish_state(this->pairing_requests_);
        const bool esp_bond = this->esp_has_bond_();
        char buf[160];
        snprintf(buf, sizeof(buf), "Code requested %s after connect, ESP uptime %s. %s",
                 fmt_duration(millis() - this->connected_at_ms_).c_str(),
                 fmt_duration(millis()).c_str(),
                 esp_bond ? "ESP still had the bond: the Display forgot it"
                          : "ESP had no bond for the Display");
        ESP_LOGW(TAG, "%s", buf);
#ifdef USE_TEXT_SENSOR
        if (this->last_pairing_text_ != nullptr)
          this->last_pairing_text_->publish_state(buf);
#endif
        this->set_pairing_required_(true);
        this->set_link_status_("Pairing required: enter the code on the Display");
      }
      // The Display picks a new random code for every pairing attempt, so a code typed
      // earlier can never match. (How long it waits for the answer is not measured yet.) Always wait for the code the Display
      // is showing now; set_passkey() answers as soon as it is entered.
      this->passkey_pending_ = true;
      this->passkey_asked_ = true;
      ESP_LOGW(TAG, "Display is requesting pairing. Enter the 6-digit code it is showing "
                    "NOW into 'REDARC Pairing Code'.");
      break;
    }
    case ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT:
      if (this->is_our_peer_(param->update_conn_params.bda)) {
        ESP_LOGI(TAG, "BLE connection params: status %d, interval %.2f ms, latency %u, timeout %u ms",
                 param->update_conn_params.status, param->update_conn_params.conn_int * 1.25f,
                 param->update_conn_params.latency, param->update_conn_params.timeout * 10);
      }
      break;
    case ESP_GAP_BLE_READ_RSSI_COMPLETE_EVT:
      if (this->rssi_sensor_ != nullptr && param->read_rssi_cmpl.status == ESP_BT_STATUS_SUCCESS &&
          this->is_our_peer_(param->read_rssi_cmpl.remote_addr))
        this->rssi_sensor_->publish_state(param->read_rssi_cmpl.rssi);
      break;
    case ESP_GAP_BLE_AUTH_CMPL_EVT:
      // Only treat auth completion for our Display as our bond.
      if (!this->is_our_peer_(param->ble_security.auth_cmpl.bd_addr))
        break;
      if (param->ble_security.auth_cmpl.success) {
        ESP_LOGI(TAG, "Bonded with Display (%s, auth mode %d, key type 0x%02x)",
                 this->paired_this_conn_ ? "new pairing" : "saved bond",
                 param->ble_security.auth_cmpl.auth_mode, param->ble_security.auth_cmpl.key_type);
        this->set_pairing_required_(false);
        this->set_link_status_("Bonded, starting stream");
        this->esp_bonded_ = true;
        this->pair_window_until_ = 0;
#ifdef USE_TEXT_SENSOR
        if (this->paired_this_conn_ && this->last_pairing_text_ != nullptr)
          this->last_pairing_text_->publish_state("Paired with a new code at ESP uptime " +
                                                  fmt_duration(millis()));
#endif
        this->bonded_ = true;
        this->start_notify_();
      } else {
        const int reason = param->ble_security.auth_cmpl.fail_reason;
        char buf[96];
        snprintf(buf, sizeof(buf), "Pairing failed: %s (0x%02x)", pairing_fail_name(reason), reason);
        ESP_LOGW(TAG, "%s", buf);
#ifdef USE_TEXT_SENSOR
        if (this->last_pairing_text_ != nullptr)
          this->last_pairing_text_->publish_state(buf);
#endif
        this->set_link_status_("Pairing failed");
        this->pair_window_until_ = 0;  // one attempt per Pair Now press
      }
      break;
    default:
      break;
  }
}

void RedarcRbus::gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                                     esp_ble_gattc_cb_param_t *param) {
  switch (event) {
    case ESP_GATTC_OPEN_EVT: {
      if (param->open.status != ESP_GATT_OK) {
        ESP_LOGW(TAG, "Connect failed, status 0x%02x", param->open.status);
        if (this->wanted_)
          this->failed_connects_++;
        this->set_link_status_(this->wanted_ ? "Connect failed, retrying" : STANDING_BY);
      } else {
        this->connected_at_ms_ = millis();
        this->stalled_ms_ = this->connected_at_ms_;
        this->stalled_ = false;
        this->link_up_ = true;
        this->reached_stream_ = false;
        this->paired_this_conn_ = false;
        this->passkey_asked_ = false;
        ESP_LOGI(TAG, "Connected; ESP %s saved bond for the Display (%d bonds stored)",
                 this->esp_has_bond_() ? "has a" : "has NO", esp_ble_get_bond_device_num());
        this->set_link_status_("Connected, securing link");
        // With a bond, re-encrypt at once. Without one, wait for service discovery to finish
        // before starting pairing, like the app does. Starting SMP during discovery coincided
        // with the Display going silent until the link timed out.
        if (this->esp_has_bond_()) {
          esp_ble_set_encryption(param->open.remote_bda, ESP_BLE_SEC_ENCRYPT_MITM);
        } else if (this->pairing_conn_params_) {
          // The app's captured pairing link runs at a 30 ms interval, latency 0 and survives
          // 9+ s of waiting for the passkey. Ask for the same so the Display keeps answering.
          esp_ble_conn_update_params_t p = {};
          memcpy(p.bda, param->open.remote_bda, sizeof(esp_bd_addr_t));
          p.min_int = 24;  // 30 ms (1.25 ms units)
          p.max_int = 24;
          p.latency = 0;
          p.timeout = 600;
          esp_ble_gap_update_conn_params(&p);
        }
      }
      break;
    }
    case ESP_GATTC_DISCONNECT_EVT: {
      {
        const int reason = param->disconnect.reason;
        const uint32_t now = millis();
        char buf[200];
        snprintf(buf, sizeof(buf), "%s (0x%02x) after %s connected; state was '%s'; last frame %s ago",
                 disconnect_reason_name(reason), reason,
                 fmt_duration(now - this->connected_at_ms_).c_str(), this->link_status_.c_str(),
                 this->last_frame_ms_ == 0 ? "n/a" : fmt_duration(now - this->last_frame_ms_).c_str());
        ESP_LOGW(TAG, "Disconnected: %s", buf);
#ifdef USE_TEXT_SENSOR
        if (this->last_disconnect_text_ != nullptr)
          this->last_disconnect_text_->publish_state(buf);
#endif
        this->disconnects_++;
        if (this->disconnects_sensor_ != nullptr)
          this->disconnects_sensor_->publish_state(this->disconnects_);
        this->set_pairing_required_(false);
        this->set_link_status_(this->wanted_ ? "Disconnected, searching" : STANDING_BY);
        this->set_coex_prefer_bt_(true);  // reconnect + discovery need the radio
        // Not one let go on purpose, one the Display refused because it forgot the pairing, or one
        // that hung and has counted already.
        if (this->link_up_ && this->wanted_ && !this->reached_stream_ && !this->passkey_asked_ && !this->stalled_)
          this->failed_connects_++;
        this->link_up_ = false;
        this->esp_bonded_ = this->esp_has_bond_();
        if (!this->reached_stream_ && this->fail_streak_ < 255)
          this->fail_streak_++;
        if (this->fail_streak_ >= 3) {
          const uint8_t steps = std::min<uint8_t>(this->fail_streak_ - 3, 4);
          const uint32_t wait = std::min<uint32_t>(30000u << steps, 300000u);
          this->backoff_until_ = deadline_after(now, wait);
          ESP_LOGW(TAG, "%u connects in a row failed; waiting %us before the next attempt",
                   (unsigned) this->fail_streak_, (unsigned) (wait / 1000));
        }
      }
      this->have_handles_ = false;
      this->bonded_ = false;
      this->notify_started_ = false;
      this->sending_filters_ = false;
      this->filter_idx_ = 0;
      this->passkey_pending_ = false;
      this->seen_pgns_.clear();
      this->source_addr_.clear();
#ifdef USE_TEXT_SENSOR
      this->io_heard_.clear();
#endif
      this->labels_.clear();
      this->label_phase_ = LabelPhase::IDLE;  // reconnect re-sends the standard filters
      this->history_next_ms_ = 0;
      this->history_sending_ = false;
      this->active_faults_.clear();
      this->last_frame_ms_ = 0;
      this->wake_tries_ = 0;
      if (this->status_led_ != nullptr) {
        this->status_led_->digital_write(false);
        this->led_off_at_ = 0;
      }
      break;
    }
    case ESP_GATTC_SEARCH_CMPL_EVT: {
      auto *chr_notify = this->parent()->get_characteristic(
          espbt::ESPBTUUID::from_raw(REDARC_SERVICE_UUID),
          espbt::ESPBTUUID::from_raw(REDARC_CHAR_8001_UUID));
      auto *chr_write = this->parent()->get_characteristic(
          espbt::ESPBTUUID::from_raw(REDARC_SERVICE_UUID),
          espbt::ESPBTUUID::from_raw(REDARC_CHAR_8002_UUID));
      if (chr_notify == nullptr || chr_write == nullptr) {
        ESP_LOGE(TAG, "REDARC characteristics not found (8001/8002)");
        return;
      }
      this->notify_handle_ = chr_notify->handle;
      this->write_handle_ = chr_write->handle;
      this->have_handles_ = true;
      ESP_LOGD(TAG, "Found 8001=0x%04x (notify) 8002=0x%04x (write)", this->notify_handle_,
               this->write_handle_);
      if (!this->esp_has_bond_()) {
        // Pair the way the app does: try the protected CCCD write unsecured. The Display
        // answers Insufficient Authentication and that starts pairing (see WRITE_DESCR_EVT).
        auto *probe = this->parent()->get_config_descriptor(this->notify_handle_);
        if (probe != nullptr) {
          uint8_t off[2] = {0x00, 0x00};
          ESP_LOGD(TAG, "Probing protected CCCD 0x%04x to trigger pairing", probe->handle);
          esp_ble_gattc_write_char_descr(gattc_if, this->parent()->get_conn_id(), probe->handle,
                                         sizeof(off), off, ESP_GATT_WRITE_TYPE_RSP,
                                         ESP_GATT_AUTH_REQ_NONE);
        } else {
          esp_ble_set_encryption(this->parent()->get_remote_bda(), ESP_BLE_SEC_ENCRYPT_MITM);
        }
      }
      this->start_notify_();  // runs only once we are also bonded
      break;
    }
    case ESP_GATTC_WRITE_DESCR_EVT: {
      const int st = param->write.status;
      if (!this->bonded_ && (st == ESP_GATT_INSUF_AUTHENTICATION || st == ESP_GATT_INSUF_ENCRYPTION)) {
        ESP_LOGI(TAG, "Display refused unsecured write (status 0x%02x); starting pairing", st);
        esp_ble_set_encryption(this->parent()->get_remote_bda(), ESP_BLE_SEC_ENCRYPT_MITM);
      }
      break;
    }
    case ESP_GATTC_REG_FOR_NOTIFY_EVT: {
      // Enable notifications by writing the CCCD, then replay the init + filters.
      auto *descr = this->parent()->get_config_descriptor(this->notify_handle_);
      if (descr == nullptr) {
        ESP_LOGW(TAG, "No CCCD for 8001; cannot enable notifications");
        return;
      }
      uint8_t cccd[2] = {0x01, 0x00};
      esp_ble_gattc_write_char_descr(gattc_if, this->parent()->get_conn_id(), descr->handle,
                                     sizeof(cccd), cccd, ESP_GATT_WRITE_TYPE_RSP,
                                     ESP_GATT_AUTH_REQ_MITM);
      // Initial 8001 write the app performs before the filter burst. It is a broadcast Keep
      // Awake that the Display puts on the R-Bus, so it is only sent when keep_awake is on.
      if (this->keep_awake_) {
        esp_ble_gattc_write_char(gattc_if, this->parent()->get_conn_id(), this->notify_handle_,
                                 sizeof(INIT_8001), (uint8_t *) INIT_8001,
                                 ESP_GATT_WRITE_TYPE_NO_RSP, ESP_GATT_AUTH_REQ_NONE);
      } else {
        ESP_LOGI(TAG, "keep_awake off: Keep Awake broadcast not sent");
      }
      // Kick off the paced filter enrollment (see loop()).
      this->filter_idx_ = 0;
      this->last_write_ms_ = millis();
      this->sending_filters_ = true;
      this->last_frame_ms_ = millis();  // start the silence clock from subscription
      this->wake_tries_ = 0;
      break;
    }
    case ESP_GATTC_NOTIFY_EVT: {
      if (param->notify.handle == this->notify_handle_) {
        this->blink_activity_();
        if (this->wake_tries_ != 0) {
          ESP_LOGI(TAG, "Telemetry resumed");
          this->set_link_status_("Streaming");
        }
        this->last_frame_ms_ = millis();
        this->has_streamed_ = true;
        this->wake_tries_ = 0;
        this->handle_frame_(param->notify.value, param->notify.value_len);
      }
      break;
    }
    default:
      break;
  }
}

void RedarcRbus::set_passkey(uint32_t passkey) {
  this->passkey_ = passkey;
  this->have_passkey_ = true;
  // The code rotates, so only a code entered while running counts as fresh. The YAML
  // `passkey:` is applied before setup() and must not be sent at the first connect after boot.
  if (!this->setup_done_)
    return;
  this->last_passkey_set_ms_ = millis();
  // If the Display is already waiting at a passkey prompt, answer it now with
  // the just-entered code. This is the path that makes a rotating code work.
  if (this->passkey_pending_) {
    ESP_LOGI(TAG, "Answering pending pairing with the entered code");
    esp_ble_passkey_reply(this->pending_bda_, true, passkey);
    this->passkey_pending_ = false;
  }
}

void RedarcRbus::set_remote_mac(const std::string &mac) {
  unsigned b[6];
  if (std::sscanf(mac.c_str(), "%x:%x:%x:%x:%x:%x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) {
    ESP_LOGW(TAG, "Ignoring invalid MAC '%s' (want AA:BB:CC:DD:EE:FF)", mac.c_str());
    return;
  }
  uint64_t addr = 0;
  for (int i = 0; i < 6; i++)
    addr = (addr << 8) | (b[i] & 0xFF);
  if (this->parent() == nullptr)
    return;
  ESP_LOGI(TAG, "Target MAC set to %s; connecting on next advertisement", mac.c_str());
  this->parent()->set_address(addr);
  // setup() looked for a bond against the old address (the placeholder when the MAC comes
  // from flash at boot), so look again for the new one.
  if (this->setup_done_)
    this->esp_bonded_ = this->esp_has_bond_();
  // Let the tracker re-promote it. Not while INIT: the client registers with the BLE stack
  // from INIT in its own loop, and forcing IDLE first (MAC applied from flash at boot) left it
  // unregistered, so it never connected.
  if (this->parent()->state() != espbt::ClientState::INIT)
    this->parent()->set_state(espbt::ClientState::IDLE);
}

void RedarcRbus::pair_now() {
  if (this->parent() == nullptr)
    return;
  // The Display only shows its code once we connect and it asks to pair, so open the gate for
  // a pairing window without a code; set_passkey() answers the request when the code is typed.
  const uint32_t now = millis();
  this->pair_window_until_ = deadline_after(now, PAIR_WINDOW_MS);
  this->backoff_until_ = 0;
  this->last_passkey_set_ms_ = 0;  // never auto-send an old code from the box
  ESP_LOGI(TAG, "Pair Now: connecting for up to %us; enter the code the Display shows",
           (unsigned) (PAIR_WINDOW_MS / 1000));
  if (this->link_up_ && !this->passkey_pending_) {
    // Linked on an old bond: drop it so the Display issues a fresh passkey challenge.
    uint8_t *bda = this->parent()->get_remote_bda();
    esp_ble_remove_bond_device(bda);
    this->esp_bonded_ = false;
    esp_ble_gap_disconnect(bda);
  }
}

bool RedarcRbus::send_command(const std::vector<uint8_t> &frame) {
  if (!this->ready() || this->parent() == nullptr) {
    ESP_LOGW(TAG, "Not connected/ready; command dropped");
    return false;
  }
  if (this->refuse_(frame))
    return false;
  esp_err_t err = esp_ble_gattc_write_char(
      this->parent()->get_gattc_if(), this->parent()->get_conn_id(), this->notify_handle_,
      frame.size(), const_cast<uint8_t *>(frame.data()), ESP_GATT_WRITE_TYPE_NO_RSP,
      ESP_GATT_AUTH_REQ_NONE);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "Command write failed: %d", err);
    return false;
  }
  this->blink_activity_();
  return true;
}

// Every command to the system goes through send_command(), so this holds for the page, the app, Home
// Assistant, groups, brightness and buttons alike. An IO module remembers a switch-on it gets while
// the Master Switch holds the output off, and does it when master power returns. So it is never
// sent. Switching off is always sent: it can only leave the output off, and it cancels a
// remembered switch-on. The Master Switch itself only changes through set_master().
bool RedarcRbus::refuse_(const std::vector<uint8_t> &frame) const {
#ifdef USE_TEXT_SENSOR
  if (frame.size() != 13 || frame[0] != 0x2f || frame[1] != 0x00 || frame[4] != 0x08)
    return false;
  const uint8_t dest = frame[2], ch = frame[8];
  const uint16_t spn = frame[5] | (frame[6] << 8);
  if (spn != SPN_IO_STATE && spn != SPN_IO_LEVEL)
    return false;
  if (ch == this->master_channel_(dest)) {
    if (this->master_sending_)
      return false;
    ESP_LOGW(TAG, "Refused: %u.%u is the Master Switch", dest, ch);
    return true;
  }
  const bool off = spn == SPN_IO_STATE && (frame[9] | frame[10] | frame[11] | frame[12]) == 0;
  if (off || !this->on_refused(dest, ch))
    return false;
  ESP_LOGW(TAG, "Refused: %u.%u is %s, not switched on", dest, ch,
           this->master_locked_(dest, ch) ? "locked by the Master Switch" : "not reported yet since connecting");
  return true;
#else
  return false;
#endif
}

// Would switching this output on be refused? While the Master Switch holds it off, and after
// connecting until its module has reported it: the last known state may be from before.
bool RedarcRbus::on_refused(uint8_t node, uint8_t ch) const {
#ifdef USE_TEXT_SENSOR
  return this->master_locked_(node, ch) || !this->io_heard_now_(node, ch);
#else
  return false;
#endif
}

// "RBUS Parameter Set" (PGN 65536, PDU1) as built by the app's toRBusFrameSetSPN, e.g. the
// captured Main Light ON frame 2f 00 24 fa | 08 | cb 00 | 03 | 07 | 01 00 00 00:
// [ID: 0x2f, PF 0x00, dest, src 0xfa][DLC 8][SPN LE16][priority 3][index][value LE32].
bool RedarcRbus::set_parameter(uint8_t dest, uint16_t spn, uint8_t index, uint32_t value) {
  std::vector<uint8_t> frame = {0x2f,
                                0x00,
                                dest,
                                0xfa,
                                0x08,
                                (uint8_t) (spn & 0xFF),
                                (uint8_t) (spn >> 8),
                                0x03,
                                index,
                                (uint8_t) (value & 0xFF),
                                (uint8_t) ((value >> 8) & 0xFF),
                                (uint8_t) ((value >> 16) & 0xFF),
                                (uint8_t) ((value >> 24) & 0xFF)};
  if (!this->send_command(frame))
    return false;
  this->note_change();
  ESP_LOGI(TAG, "Set SPN %u index %u = %u -> node 0x%02x", spn, index, (unsigned) value, dest);
  return true;
}

// Reading channel labels mirrors the RedVision app's channel-detail read (ReadConfigService:
// setIoDetailsFilters -> RBusNode.loadIOChannelGetLabelData -> setStandardFilters), using the
// exact frames the app sent in a captured session:
//  1. "iodetails" filters: gateway entries 0x00-0x0d cleared, 0x0e = forward PGNs 0xFCxx-0xFDxx
//     only, so label replies don't compete with the normal telemetry stream.
//  2. One PGN Request for "IO Channel Get Label Data" (0xFD04) to the IO node, in the app's
//     format: [requested PGN LE16][00][00][index 00][00 00 00].
//  3. Collect replies for a few seconds (the app's window was ~4 s).
//  4. Restore the standard filter list (identical to the one sent at connect).
static const size_t IODETAILS_FILTER_COUNT = 15;
static const uint32_t LABEL_COLLECT_MS = 4000;  // per request
static const size_t LABEL_PASSES = 2;           // requests per node

void RedarcRbus::read_channel_labels() {
  if (this->keep_layout_) {
    ESP_LOGW(TAG, "Step by step is running: channel labels not read");
    return;
  }
  if (!this->ready() || this->sending_filters_ || this->label_phase_ != LabelPhase::IDLE) {
    ESP_LOGW(TAG, "Can't read channel labels now (not connected, or busy)");
    return;
  }
  ESP_LOGI(TAG, "Reading channel labels (telemetry pauses ~8 s per IO node)");
  this->labels_.clear();
  // Ask every IO node heard so far (each Rogue numbers its own channels).
  this->label_dests_.clear();
  for (auto &kv : this->io_status_seen_) {
    const uint8_t node = (kv.first >> 8) & 0x7F;
    if (!(kv.first & 0x8000) &&
        std::find(this->label_dests_.begin(), this->label_dests_.end(), node) == this->label_dests_.end())
      this->label_dests_.push_back(node);
  }
  if (this->label_dests_.empty())
    this->label_dests_.push_back(this->source_of(PGN_DIGITAL_IO_STATUS, 0x24));
  this->label_req_idx_ = 0;
  this->label_idx_ = 0;
  this->label_phase_ = LabelPhase::FILTERING;
}

void RedarcRbus::label_read_step_(uint32_t now) {
  switch (this->label_phase_) {
    case LabelPhase::FILTERING: {
      if (now - this->last_write_ms_ < FILTER_WRITE_INTERVAL_MS)
        return;
      if (this->label_idx_ < IODETAILS_FILTER_COUNT) {
        uint8_t f[12] = {(uint8_t) this->label_idx_, 0x2a, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        if (this->label_idx_ == 0x0e) {
          const uint8_t io[10] = {0xa0, 0xfe, 0x00, 0x00, 0x00, 0xfd, 0x00, 0x00, 0x00, 0x00};
          memcpy(f + 2, io, sizeof(io));
        }
        esp_ble_gattc_write_char(this->parent()->get_gattc_if(), this->parent()->get_conn_id(),
                                 this->write_handle_, sizeof(f), f, ESP_GATT_WRITE_TYPE_NO_RSP,
                                 ESP_GATT_AUTH_REQ_NONE);
        this->label_idx_++;
        this->last_write_ms_ = now;
        return;
      }
      this->label_req_idx_ = 0;
      this->label_until_ = now;  // first request goes out on the next pass
      this->label_phase_ = LabelPhase::COLLECTING;
      return;
    }
    case LabelPhase::COLLECTING:
      if ((int32_t) (now - this->label_until_) < 0)
        return;
      // One node at a time, each asked LABEL_PASSES times: several nodes answering together
      // overrun the BLE link and chunks get lost. Later passes only fill chunks still missing.
      if (this->label_req_idx_ < this->label_dests_.size() * LABEL_PASSES) {
        const uint8_t dest = this->label_dests_[this->label_req_idx_++ / LABEL_PASSES];
        const uint16_t req = PGN_IO_CHANNEL_GET_LABEL & 0xFFFF;
        std::vector<uint8_t> frame = {0x2f, 0x03, dest, 0xfa, 0x08,
                                      (uint8_t) (req & 0xFF), (uint8_t) (req >> 8), 0x00, 0x00,
                                      0x00, 0x00, 0x00, 0x00};
        ESP_LOGD(TAG, "Requesting IO channel labels from node 0x%02x", dest);
        this->send_command(frame);
        this->last_write_ms_ = now;
        this->label_until_ = now + LABEL_COLLECT_MS;
        return;
      }
      // Always put the normal filters back, whatever arrived.
      this->label_phase_ = LabelPhase::RESTORING;
      this->filter_idx_ = 0;
      this->last_write_ms_ = now;
      this->sending_filters_ = true;
      return;
    default:
      return;
  }
}

// History logs (SoC hourly/daily min/max, solar daily/hourly) are not streamed; the app asks the
// Display for its cached copy with a 5-byte "request to read" frame [2f][PF][PS][fa][48] (DLC
// byte 0x48 = read request, no payload), which the Display answers itself without CAN traffic.
// These are the exact frames the app sends (captured), at the app's ~100 ms spacing.
static const uint8_t HISTORY_REQUESTS[][2] = {
    {0xfc, 0xd0},  // 130256 SoC log, hourly
    {0xfc, 0xd2},  // 130258 minimum SoC log, daily
    {0xfc, 0xd4},  // 130260 maximum SoC log, daily
    {0xfc, 0xd6},  // 130262 cumulative solar log, daily
    {0xfc, 0xd5},  // 130261 cumulative solar log, hourly
};
static const size_t HISTORY_REQUEST_COUNT = sizeof(HISTORY_REQUESTS) / sizeof(HISTORY_REQUESTS[0]);

void RedarcRbus::request_history_() {
  const uint32_t now = millis();
  if (this->history_interval_ms_ == 0 || !this->ready() || this->sending_filters_ ||
      this->label_phase_ != LabelPhase::IDLE)
    return;
  if (!this->history_sending_) {
    if (this->history_next_ms_ == 0 || (int32_t) (now - this->history_next_ms_) < 0)
      return;
    this->history_sending_ = true;
    this->history_idx_ = 0;
  }
  if (now - this->history_last_tx_ms_ < 100)
    return;
  if (this->history_idx_ >= HISTORY_REQUEST_COUNT) {
    this->history_sending_ = false;
    this->history_next_ms_ = now + this->history_interval_ms_;
    return;
  }
  const uint8_t *r = HISTORY_REQUESTS[this->history_idx_++];
  this->send_command({0x2f, r[0], r[1], 0xfa, 0x48});
  this->history_last_tx_ms_ = now;
}

#ifdef USE_TEXT_SENSOR
void RedarcRbus::handle_log_(uint32_t pgn, const uint8_t *pay, uint32_t now) {
  for (auto &b : this->logs_) {
    if (b.pgn != pgn)
      continue;
    for (uint8_t k = 0; k < b.per_frame; k++) {
      const size_t idx = (size_t) pay[0] * b.per_frame + k;
      const size_t off = 1 + k * b.value_bytes;
      if (idx >= b.values.size() || off + b.value_bytes > 8)
        continue;
      int32_t raw = pay[off];
      if (b.value_bytes == 2)
        raw |= pay[off + 1] << 8;
      const int32_t na = b.value_bytes == 2 ? 0xFFFB : 0xFB;
      const int32_t v = raw >= na ? -1 : raw;
      if (b.values[idx] != v) {
        b.values[idx] = v;
        b.dirty_ms = now;
      }
    }
  }
}

// Publish a log once its frames have stopped arriving, as "newest,...,oldest".
void RedarcRbus::publish_logs_(uint32_t now) {
  for (auto &b : this->logs_) {
    if (b.dirty_ms == 0 || now - b.dirty_ms < 1000)
      continue;
    b.dirty_ms = 0;
    std::string s;
    for (int32_t v : b.values) {
      if (v < 0)
        break;
      if (!s.empty())
        s += ',';
      s += std::to_string(v);
    }
    if (!s.empty())
      b.sensor->publish_state(s);
  }
}
#endif

static const FaultCode *find_fault(uint16_t code) {
  for (const auto &f : FAULT_CODES)
    if (f.code == code)
      return &f;
  return nullptr;
}

// Error Message: [code LE16][flags LE16: 1 notify, 2 visual, 4 audible, 8 stop charging,
// 0x10 user clearable, 0x20 unignorable][status bits 0-1: 1 active, 0 cleared].
void RedarcRbus::handle_fault_(uint8_t src, const uint8_t *pay) {
  const uint16_t code = pay[0] | (pay[1] << 8);
  const uint16_t flags = pay[2] | (pay[3] << 8);
  const uint8_t status = pay[4] & 0x03;
  if (code >= 0xFFFB || status > 1)
    return;
  const FaultCode *f = find_fault(code);
  ESP_LOGW(TAG, "Fault %s from node 0x%02x: 0x%04X %s (flags 0x%04X)", status ? "ACTIVE" : "cleared",
           src, code, f != nullptr ? f->title : "unknown", flags);
  const uint32_t key = ((uint32_t) src << 16) | code;
  const size_t before = this->active_faults_.size();
  if (status == 1) {
    auto it = this->active_faults_.find(key);
    if (it != this->active_faults_.end() && it->second == flags)
      return;  // repeat of a known active fault
    if (this->active_faults_.size() >= 16 && it == this->active_faults_.end())
      return;  // bound the set
    this->active_faults_[key] = flags;
  } else if (this->active_faults_.erase(key) == 0 && before != 0) {
    return;
  }
  this->publish_faults_();
}

void RedarcRbus::publish_faults_() {
#ifdef USE_BINARY_SENSOR
  if (this->fault_active_ != nullptr)
    this->fault_active_->publish_state(!this->active_faults_.empty());
#endif
#ifdef USE_TEXT_SENSOR
  if (this->faults_text_ == nullptr)
    return;
  std::string s;
  for (auto &kv : this->active_faults_) {
    const uint16_t code = kv.first & 0xFFFF;
    const FaultCode *f = find_fault(code);
    char buf[64];
    snprintf(buf, sizeof(buf), "%s%s (0x%04X)", s.empty() ? "" : "; ",
             f != nullptr ? f->title : "Unknown fault", code);
    if (s.size() + strlen(buf) > 250)
      break;
    s += buf;
  }
  this->faults_text_->publish_state(s.empty() ? "None" : s);
#endif
}

// [channel][chunk index][6 characters]; chunks concatenate into the channel's label.
void RedarcRbus::handle_label_(const uint8_t src, const uint8_t *pay) {
  // Bound what we store: only replies during our read, from the node we asked, real channel
  // numbers, and the app's maximum of 8 chunks (data index 0-7).
  if (this->label_phase_ != LabelPhase::COLLECTING || this->label_req_idx_ == 0 || pay[0] == 0 ||
      pay[0] > 64 || pay[1] > 7 || src != this->label_dests_[(this->label_req_idx_ - 1) / LABEL_PASSES])
    return;
  std::string text;
  for (int i = 2; i < 8; i++) {
    if (pay[i] == 0x00 || pay[i] == 0xFF)
      break;
    text += (char) pay[i];
  }
  this->labels_[(uint16_t) (src << 8) | pay[0]][pay[1]] = text;
}

// Device types, and the type an address stands for until the module gives its own.
static const uint8_t TYPE_ROGUE = 0x16, TYPE_1280 = 0x0E;
static uint8_t type_from_address(uint8_t node) {
  if (node == 0x24)
    return TYPE_1280;
  if (node >= 0x30 && node <= 0x37)
    return TYPE_ROGUE;
  return 0;
}

void RedarcRbus::publish_labels_() {
  std::string all;
  for (auto &ch : this->labels_) {
    std::string label;
    for (auto &chunk : ch.second)
      label += chunk.second;
    const unsigned node = ch.first >> 8, chan = ch.first & 0xFF;
    ESP_LOGI(TAG, "IO node 0x%02x channel %u label: \"%s\"", node, chan, label.c_str());
    // "node.channel=Label; ...", node in decimal (e.g. 48.15=Ceiling Lights).
    if (all.size() < 2000)
      all += (all.empty() ? "" : "; ") + std::to_string(node) + "." + std::to_string(chan) + "=" + label;
  }
  ESP_LOGI(TAG, "Channel label read finished: %u channels", (unsigned) this->labels_.size());
  if (this->has_slots_())
    this->save_layout_from_labels_();
#ifdef USE_TEXT_SENSOR
  if (this->labels_sensor_ != nullptr)
    this->labels_sensor_->publish_state(all.empty() ? "none received" : all);
}

// Outputs off for now, whatever they are set up as: "Overridden by Master Switch" (7) and, in
// Storage mode, "Overridden by Charging Mode" (9). Until that ends, a switched output and a circuit
// RedVision keeps on by itself report the same.
static bool held_off(uint8_t origin) { return origin == 7 || origin == 9; }

// A circuit the system holds on by itself ("Overridden by Logic", 5), also while the Master Switch
// or Storage mode holds it off, if it was seen before that.
bool RedarcRbus::held_by_logic_(uint16_t key, uint8_t origin) const {
  return origin == 5 || (held_off(origin) && this->logic_seen_.count(key) != 0);
}

// The IO channel that carries the module's Master Switch, or 0 if not known for its type.
uint8_t RedarcRbus::master_channel_(uint8_t node) const {
  auto dt = this->device_type_.find(node);
  const uint8_t code = dt != this->device_type_.end() ? dt->second : type_from_address(node);
  return code == TYPE_ROGUE ? 11 : code == TYPE_1280 ? 15 : 0;
}

// "Master Power": "On", "Off", or "Partly off" when the modules differ. "Locked Outputs": the
// outputs the Master Switch holds off, as "node.channel" list.
void RedarcRbus::publish_master_() {
  if (this->master_sensor_ == nullptr) return;
  bool on = false, off = false;
  for (auto &kv : this->io_states_) {
    if ((kv.first & 0xff) != this->master_channel_(kv.first >> 8) || kv.second > 1) continue;
    auto o = this->origins_.find(kv.first);
    // Storage mode turns every channel off, so then it says nothing about the Master Switch.
    if (o != this->origins_.end() && (o->second == 9 || o->second == 62)) continue;
    (kv.second == 1 ? on : off) = true;
  }
  if (!on && !off) return;
  const char *v = !off ? "On" : on ? "Partly off" : "Off";
  if (!this->master_sensor_->has_state() || this->master_sensor_->state != v) this->master_sensor_->publish_state(v);
}

// Each module reports in a frame of its own, so wait for them all before publishing.
void RedarcRbus::update_master_() {
  this->set_timeout("master_power", 1500, [this]() { this->publish_master_(); });
}

void RedarcRbus::publish_locked_() {
  if (this->locked_sensor_ == nullptr) return;
  std::string out;
  for (auto &kv : this->origins_) {
    const uint8_t node = kv.first >> 8, ch = kv.first & 0xff;
    if (kv.second != 7 || ch == this->master_channel_(node)) continue;
    if (!out.empty()) out += ' ';
    out += to_string(node) + "." + to_string(ch);
  }
  if (out.empty()) out = "none";
  if (out != this->locked_sensor_->state) this->locked_sensor_->publish_state(out);
}

// Has the module reported this channel since connecting? A status frame carries 7 channels.
bool RedarcRbus::io_heard_now_(uint8_t node, uint8_t ch) const {
  auto it = this->io_heard_.upper_bound(((uint16_t) node << 8) | ch);
  if (it == this->io_heard_.begin()) return false;
  --it;
  return (*it >> 8) == node && ch - (*it & 0xff) < 7;
}

// Circuits the system holds on by itself, also while the Master Switch or Storage mode holds them
// off: not the switched outputs. Published as "node.channel=state/origin ...", e.g.
// "48.12=1/5 49.16=0/9".
void RedarcRbus::publish_circuits_() {
  if (this->circuits_sensor_ == nullptr) return;
  std::string out;
  for (auto &kv : this->origins_) {
    if (!this->held_by_logic_(kv.first, kv.second)) continue;
    const uint8_t node = kv.first >> 8, ch = kv.first & 0xff;
    bool slot = false;
    if (this->layout_valid_)
      for (uint8_t r = 0; r < this->layout_.count && !slot; r++)
        if (this->layout_.node[r] == node)
          for (uint8_t i = 0; i < SLOT_OUTPUTS; i++)
            slot = slot || this->layout_.out_ch[r][i] == ch;
    if (slot) continue;
    auto st = this->io_states_.find(kv.first);
    if (!out.empty()) out += ' ';
    out += to_string(node) + "." + to_string(ch) + "=" + to_string(st == this->io_states_.end() ? 0 : st->second) +
           "/" + to_string(kv.second);
  }
  if (out.empty()) out = "none";
  if (out != this->circuits_sensor_->state) this->circuits_sensor_->publish_state(out);
}

// Outputs the system itself holds in their state: "Overridden by Logic" (5), e.g. circuits set
// up in RedVision as always on, and "Channel Disabled" (62). Switching them does nothing, so the
// page hides them. Published as "node.channel" list, e.g. "48.12 49.14".
void RedarcRbus::publish_fixed_() {
  if (this->fixed_sensor_ == nullptr) return;
  std::string out;
  for (auto &kv : this->origins_) {
    if (kv.second != 62 && !this->held_by_logic_(kv.first, kv.second)) continue;
    if (!out.empty()) out += ' ';
    out += to_string(kv.first >> 8) + "." + to_string(kv.first & 0xff);
  }
  if (out.empty()) out = "none";
  if (out != this->fixed_sensor_->state) this->fixed_sensor_->publish_state(out);
#endif
}

void RedarcRbus::request_conn_interval_() {
  if (this->conn_interval_ms_ == 0 || this->parent() == nullptr)
    return;
  // Units: interval 1.25 ms, supervision timeout 10 ms. Allow +25 ms of slack for the peer.
  esp_ble_conn_update_params_t p = {};
  memcpy(p.bda, this->parent()->get_remote_bda(), sizeof(esp_bd_addr_t));
  p.min_int = (uint16_t) (this->conn_interval_ms_ * 4 / 5);
  p.max_int = p.min_int + 20;
  p.latency = 0;
  p.timeout = 600;  // 6 s
  ESP_LOGD(TAG, "Requesting BLE connection interval %u-%u ms", (unsigned) this->conn_interval_ms_,
           (unsigned) (this->conn_interval_ms_ + 25));
  esp_ble_gap_update_conn_params(&p);
}

void RedarcRbus::keep_awake_check_(uint32_t now) {
  if (!this->keep_awake_ || !this->ready() || this->sending_filters_ ||
      this->label_phase_ != LabelPhase::IDLE || this->last_frame_ms_ == 0)
    return;
  // Never drop the link here: reconnecting while the system sleeps made the Display ask for a
  // new passkey, whereas staying connected keeps the bond and streaming resumes on wake.
  if (this->wake_tries_ == 0 && now - this->last_frame_ms_ >= KEEP_AWAKE_SILENCE_MS) {
    this->wake_tries_ = 1;  // "asleep" until the next frame (see ESP_GATTC_NOTIFY_EVT)
    this->set_link_status_("Connected, system asleep (no telemetry)");
    ESP_LOGW(TAG, "No telemetry for %us: system asleep (e.g. Storage mode). Staying connected, "
                  "sending Keep Awake every %us",
             (unsigned) ((now - this->last_frame_ms_) / 1000), (unsigned) (KEEP_AWAKE_PERIOD_MS / 1000));
  }
  if (now - this->last_wake_ms_ < KEEP_AWAKE_PERIOD_MS)
    return;
  this->last_wake_ms_ = now;
  this->send_command(std::vector<uint8_t>(INIT_8001, INIT_8001 + sizeof(INIT_8001)));
}

static const uint8_t LAYOUT_VERSION = 2;

// Where each known type of IO module keeps its outputs and tank inputs. The type comes from the
// identity each device broadcasts (DGN 0x1F404); until that is heard, from the address REDARC
// gives the type. A type not in this list gets as outputs the channels it reports a state for and
// names itself (see save_layout_from_labels_), and no tanks.
struct ModuleType {
  uint8_t code;      // device type in the identity broadcast (DGN 0x1F404, payload byte 6 from 0)
  const char *name;  // as the page shows it
  uint8_t out_first, outs, tank_first, tanks;
};
static const ModuleType MODULE_TYPES[] = {
    {0x16, "Rogue", 12, 10, 9, 2},
    // TVMS1280: channels from community notes on its CAN traffic, not yet seen on a van here.
    {0x0E, "Prime", 4, 11, 21, 6},
};
static const ModuleType *module_type(uint8_t code) {
  for (const auto &t : MODULE_TYPES)
    if (t.code == code)
      return &t;
  return nullptr;
}

// Runs from setup(), above setup_priority::AFTER_WIFI, so hiding unused slots takes effect
// before the API and web server list the entities.
void RedarcRbus::setup_slots_() {
  this->layout_pref_ = global_preferences->make_preference<SlotLayout>(fnv1_hash("redarc_module_layout"), true);
  SlotLayout l{};
  if (this->layout_pref_.load(&l) && l.version == LAYOUT_VERSION && l.count >= 1 && l.count <= SLOT_MODULES) {
    this->layout_ = l;
    this->layout_valid_ = true;
  } else {
    // A layout saved before modules had types: the same outputs, now as Module 1, 2 ...
    auto old_pref = global_preferences->make_preference<SlotLayoutV1>(fnv1_hash("redarc_slot_layout"), true);
    SlotLayoutV1 o{};
    if (old_pref.load(&o) && o.version == 1 && o.count >= 1 && o.count <= 4) {
      memset(&l, 0, sizeof(l));
      l.version = LAYOUT_VERSION;
      l.count = o.count;
      for (uint8_t r = 0; r < o.count; r++) {
        l.node[r] = o.rogue[r];
        l.type[r] = TYPE_ROGUE;
        for (uint8_t i = 0; i < 10; i++)
          if ((o.outputs[r] >> i) & 1)
            l.out_ch[r][i] = 12 + i;
        for (uint8_t i = 0; i < 2; i++)
          if ((o.tanks[r] >> i) & 1)
            l.tank_ch[r][i] = 9 + i;
      }
      this->layout_pref_.save(&l);
      global_preferences->sync();
      this->layout_ = l;
      this->layout_valid_ = true;
      ESP_LOGI(TAG, "Layout moved to the module format (%u modules)", l.count);
    }
  }
  for (auto &s : this->slot_switches_) {
    const uint8_t channel = this->out_channel_(s.module, s.output);
    if (channel == 0) {
      s.sw->set_internal(true);
      continue;
    }
    const uint8_t node = this->layout_.node[s.module];
    s.sw->set_node_address(node);
    s.sw->set_channel(channel);
    this->add_listener(s.sw, PGN_DIGITAL_IO_STATUS, 0, 2, channel, 7, 1, node);
  }
  this->dimmable_pref_ = global_preferences->make_preference<Dimmable>(fnv1_hash("redarc_dimmable"), true);
#ifdef USE_NUMBER
  Dimmable dim{};
  if (!this->dimmable_pref_.load(&dim))
    dim.keys[0] = 0;
  dim.keys[sizeof(dim.keys) - 1] = 0;
  const std::string dims = std::string(" ") + dim.keys + " ";
  for (auto &b : this->slot_brightness_) {
    const uint8_t channel = this->out_channel_(b.module, b.output);
    bool used = channel != 0;
    if (used) {
      char key[12];
      snprintf(key, sizeof(key), " %u.%u ", this->layout_.node[b.module], channel);
      used = dims.find(key) != std::string::npos;
    }
    if (!used) {
      b.b->set_internal(true);
      continue;
    }
    const uint8_t node = this->layout_.node[b.module];
    b.b->bind(node, channel);
    // PGN 130322: first IO channel, then one level byte (0-100) per channel, 7 per frame.
    this->add_listener(b.b, 130322, 0, 8, channel, 7, 1, node);
  }
#endif
  for (auto &t : this->slot_tanks_) {
    const uint8_t channel = this->tank_channel_(t.module, t.tank);
    if (channel == 0) {
      t.sensor->set_internal(true);
      continue;
    }
    this->add_sensor(t.sensor, 130306, 0, 16, 0, 1.0f, -1, channel, 3, 2, this->layout_.node[t.module]);
  }
  this->names_pref_ = global_preferences->make_preference<SlotNames>(fnv1_hash("redarc_slot_names"), true);
#ifdef USE_TEXT_SENSOR
  SlotNames saved{};
  if (this->layout_valid_ && this->labels_sensor_ != nullptr && this->names_pref_.load(&saved)) {
    saved.text[sizeof(saved.text) - 1] = 0;
    if (saved.text[0])
      this->labels_sensor_->publish_state(saved.text);
  }
#endif
  if (this->layout_valid_) {
    const SlotLayout &L = this->layout_;
    for (uint8_t r = 0; r < L.count; r++) {
      const ModuleType *t = module_type(L.type[r]);
      ESP_LOGI(TAG, "Layout: Module %u is node 0x%02x (%s)", r + 1, L.node[r], t ? t->name : "unknown type");
    }
  } else {
    ESP_LOGI(TAG, "No layout saved yet: switches and tanks appear after the first layout read");
  }
}

uint8_t RedarcRbus::out_channel_(uint8_t module, uint8_t output) const {
  if (!this->layout_valid_ || module >= this->layout_.count || output >= SLOT_OUTPUTS)
    return 0;
  return this->layout_.out_ch[module][output];
}
bool RedarcRbus::slot_cycles(uint8_t module, uint8_t output) const {
#ifdef USE_TEXT_SENSOR
  const uint8_t ch = this->out_channel_(module, output);
  if (ch == 0 || this->labels_sensor_ == nullptr || !this->labels_sensor_->has_state())
    return false;
  // "node.channel=Label; ...", as the Switch Names sensor holds them.
  const std::string &all = this->labels_sensor_->state;
  const std::string key = std::to_string(this->layout_.node[module]) + "." + std::to_string(ch) + "=";
  size_t at = 0;
  while ((at = all.find(key, at)) != std::string::npos) {
    if (at == 0 || (at >= 2 && all.compare(at - 2, 2, "; ") == 0))
      break;
    at += key.size();
  }
  if (at == std::string::npos)
    return false;
  const size_t from = at + key.size(), end = all.find(';', from);
  std::string name = all.substr(from, end == std::string::npos ? std::string::npos : end - from);
  for (auto &c : name)
    c = (char) tolower((unsigned char) c);
  return name.find("fridge") != std::string::npos || name.find("freezer") != std::string::npos;
#else
  return false;
#endif
}

uint8_t RedarcRbus::tank_channel_(uint8_t module, uint8_t tank) const {
  if (!this->layout_valid_ || module >= this->layout_.count || tank >= SLOT_TANKS)
    return 0;
  return this->layout_.tank_ch[module][tank];
}

// RedVision's own name for an unused channel ("Dimmable Output 7", "Generic Analog Input 2"),
// also when its last chunks were lost ("Dimmab", "Dimmable Out").
static bool is_default_name(const std::string &s, const char *base) {
  const size_t n = strlen(base);
  if (s.size() >= n)
    return s.compare(0, n, base) == 0;
  return s.size() >= 6 && std::string(base).compare(0, s.size(), s) == 0;
}

// After a label read: an output is a switch when RedVision gives it a name of its own and does
// not hold it on or disable it ("Overridden by Logic" or "Channel Disabled"). A sensor input is
// a tank when it has a name of its own. Unused channels keep names like "Dimmable Output 7".
// A changed layout is saved and the unit restarts, so Home Assistant sees the new set.
void RedarcRbus::save_layout_from_labels_() {
  std::map<uint16_t, std::string> names;
  std::set<uint8_t> nodes;
  for (auto &ch : this->labels_) {
    nodes.insert(ch.first >> 8);
    // A label with a chunk missing from its start or middle is not an answer: its channel keeps
    // what was saved. (A missing last chunk cannot be told apart, see is_default_name.)
    std::string s;
    uint8_t want = 0;
    bool whole = true;
    for (auto &chunk : ch.second) {
      if (chunk.first != want++) {
        whole = false;
        break;
      }
      s += chunk.second;
    }
    if (whole)
      names[ch.first] = s;
  }
  // Each module keeps the slot position it was first given, so Home Assistant's "Module 2 Output 6"
  // always means the same output. A module or channel that did not answer this read keeps what
  // was saved: only a name RedVision actually reports changes the layout.
  SlotLayout l;
  memset(&l, 0, sizeof(l));
  l.version = LAYOUT_VERSION;
  if (this->layout_valid_) {
    l.count = this->layout_.count;
    memcpy(l.node, this->layout_.node, sizeof(l.node));
    memcpy(l.type, this->layout_.type, sizeof(l.type));
  }
  auto slot_of = [&l](uint8_t node) -> int {
    for (uint8_t r = 0; r < l.count; r++)
      if (l.node[r] == node)
        return r;
    return -1;
  };
  // Was this channel in use in the saved layout?
  auto was_output = [this](int old, uint8_t ch) {
    if (old < 0)
      return false;
    for (uint8_t i = 0; i < SLOT_OUTPUTS; i++)
      if (this->layout_.out_ch[old][i] == ch)
        return true;
    return false;
  };
  auto was_tank = [this](int old, uint8_t ch) {
    if (old < 0)
      return false;
    for (uint8_t i = 0; i < SLOT_TANKS; i++)
      if (this->layout_.tank_ch[old][i] == ch)
        return true;
    return false;
  };
  for (uint8_t node : nodes) {
    const int old = slot_of(node);
    uint8_t code = 0;
    auto dt = this->device_type_.find(node);
    if (dt != this->device_type_.end())
      code = dt->second;
    else if (old >= 0)
      code = this->layout_.type[old];
    if (code == 0)
      code = type_from_address(node);
    const ModuleType *type = module_type(code);
    // The channels that can be outputs: the type's own, or for a type not known, every channel
    // the module reports a state for.
    std::vector<uint8_t> out_chs, tank_chs;
    if (type != nullptr) {
      for (uint8_t i = 0; i < type->outs; i++)
        out_chs.push_back(type->out_first + i);
      for (uint8_t i = 0; i < type->tanks; i++)
        tank_chs.push_back(type->tank_first + i);
    } else {
#ifdef USE_TEXT_SENSOR
      for (auto &o : this->origins_)
        if ((o.first >> 8) == node)
          out_chs.push_back(o.first & 0xFF);
#endif
      if (out_chs.size() > SLOT_OUTPUTS)
        out_chs.resize(SLOT_OUTPUTS);
    }
    uint8_t outs[SLOT_OUTPUTS] = {}, tanks[SLOT_TANKS] = {};
    uint8_t n_out = 0, n_tank = 0;
    for (uint8_t ch : out_chs) {
      const uint16_t key = ((uint16_t) node << 8) | ch;
      auto n = names.find(key);
      bool used;
      if (n == names.end()) {  // no answer for this channel: keep what was saved
        used = was_output(old, ch);
      } else if (n->second.empty() || is_default_name(n->second, "Dimmable Output")) {
        used = false;
      } else {
        used = true;
#ifdef USE_TEXT_SENSOR
        auto o = this->origins_.find(key);
        if (o == this->origins_.end())  // no IO status for it yet: keep what was saved
          used = was_output(old, ch);
        else if (this->held_by_logic_(key, o->second) && (this->logic_seen_[key] & 0x03) == 0) {
          // RedVision's logic holds it off. It can be a switch locked for now, such as one of two
          // awning lights while the other is on, or a circuit the system runs by itself. It is a
          // switch if it was saved as one, or was under normal control before.
          used = was_output(old, ch) || (this->logic_seen_[key] & LOGIC_ON_SWITCH) != 0;
          if (!used)
            ESP_LOGW(TAG, "Layout: %u.%u left out while RedVision holds it off. If it is a switch, unlock it and read the names again", node, ch);
        } else if (o->second == 62 || this->held_by_logic_(key, o->second))
          used = false;
        else if (held_off(o->second) && old >= 0) {
          // The Master Switch or Storage mode hides what it is set up as: keep what was saved. On a
          // module's first read it counts as a switch, and the page hides it later if RedVision
          // turns out to hold it on.
          used = was_output(old, ch);
          if (!used)
            ESP_LOGW(TAG, "Layout: %u.%u left out while its module is held off. Read the names again after", node, ch);
        }
#endif
      }
      if (used && n_out < SLOT_OUTPUTS)
        outs[n_out++] = ch;
    }
    for (uint8_t ch : tank_chs) {
      auto n = names.find(((uint16_t) node << 8) | ch);
      const bool used = n == names.end() ? was_tank(old, ch)
                                         : !n->second.empty() && !is_default_name(n->second, "Generic Analog Input");
      if (used && n_tank < SLOT_TANKS)
        tanks[n_tank++] = ch;
    }
    int r = old;
    if (r < 0) {
      if (n_out == 0 && n_tank == 0)
        continue;  // nothing on this node to show
      if (l.count >= SLOT_MODULES) {
        ESP_LOGW(TAG, "Layout: more than %u IO modules, node 0x%02x left out", SLOT_MODULES, node);
        continue;
      }
      r = l.count++;
      l.node[r] = node;
    }
    l.type[r] = code;
    // A slot keeps its channel while that channel stays in use, so Module 1 Output 3 does not
    // move to another output when one before it is taken out of use.
    uint8_t *slot_out = l.out_ch[r], *slot_tank = l.tank_ch[r];
    if (old >= 0) {
      for (uint8_t i = 0; i < SLOT_OUTPUTS; i++) {
        const uint8_t ch = this->layout_.out_ch[old][i];
        for (uint8_t k = 0; ch && k < n_out; k++)
          if (outs[k] == ch) {
            slot_out[i] = ch;
            outs[k] = 0;
          }
      }
      for (uint8_t i = 0; i < SLOT_TANKS; i++) {
        const uint8_t ch = this->layout_.tank_ch[old][i];
        for (uint8_t k = 0; ch && k < n_tank; k++)
          if (tanks[k] == ch) {
            slot_tank[i] = ch;
            tanks[k] = 0;
          }
      }
    }
    for (uint8_t k = 0; k < n_out; k++) {
      if (outs[k] == 0)
        continue;
      // A Rogue's outputs keep the position RedVision numbers them by (Output 6 = channel 17).
      const int want = type != nullptr ? outs[k] - type->out_first : -1;
      uint8_t i = 0;
      if (want >= 0 && want < SLOT_OUTPUTS && slot_out[want] == 0)
        i = want;
      else
        while (i < SLOT_OUTPUTS && slot_out[i] != 0)
          i++;
      if (i < SLOT_OUTPUTS)
        slot_out[i] = outs[k];
    }
    for (uint8_t k = 0; k < n_tank; k++) {
      if (tanks[k] == 0)
        continue;
      const int want = type != nullptr ? tanks[k] - type->tank_first : -1;
      uint8_t i = 0;
      if (want >= 0 && want < SLOT_TANKS && slot_tank[want] == 0)
        i = want;
      else
        while (i < SLOT_TANKS && slot_tank[i] != 0)
          i++;
      if (i < SLOT_TANKS)
        slot_tank[i] = tanks[k];
    }
  }
  // Modules that did not answer at all keep their saved outputs and tanks.
  for (uint8_t r = 0; r < l.count; r++)
    if (this->layout_valid_ && r < this->layout_.count && !nodes.count(l.node[r])) {
      memcpy(l.out_ch[r], this->layout_.out_ch[r], sizeof(l.out_ch[r]));
      memcpy(l.tank_ch[r], this->layout_.tank_ch[r], sizeof(l.tank_ch[r]));
      ESP_LOGW(TAG, "Layout: node 0x%02x did not answer; keeping its saved outputs", l.node[r]);
    }
  bool any = false;
  for (uint8_t r = 0; r < l.count; r++)
    for (uint8_t i = 0; i < SLOT_OUTPUTS || i < SLOT_TANKS; i++)
      any = any || (i < SLOT_OUTPUTS && l.out_ch[r][i]) || (i < SLOT_TANKS && l.tank_ch[r][i]);
  if (l.count == 0 || !any) {
    ESP_LOGW(TAG, "Layout read found no switches or tanks; keeping the saved layout");
    return;
  }
  std::string kept;
  for (uint8_t r = 0; r < l.count; r++) {
    for (uint8_t i = 0; i < SLOT_OUTPUTS + SLOT_TANKS; i++) {
      const uint8_t ch = i < SLOT_OUTPUTS ? l.out_ch[r][i] : l.tank_ch[r][i - SLOT_OUTPUTS];
      if (ch == 0)
        continue;
      auto n = names.find(((uint16_t) l.node[r] << 8) | ch);
      if (n == names.end())
        continue;
      std::string e = std::to_string(l.node[r]) + "." + std::to_string(ch) + "=" + n->second;
      if (kept.size() + e.size() + 2 < sizeof(SlotNames::text))
        kept += (kept.empty() ? "" : "; ") + e;
    }
  }
  // Names of the circuits the system holds on itself, for the page's Storage mode details.
#ifdef USE_TEXT_SENSOR
  for (auto &kv : this->origins_) {
    if (!this->held_by_logic_(kv.first, kv.second)) {
      // Held off for now, so it may be one of them: outputs only.
      if (!held_off(kv.second)) continue;
      auto dt = this->device_type_.find(kv.first >> 8);
      const ModuleType *t = module_type(dt != this->device_type_.end() ? dt->second : type_from_address(kv.first >> 8));
      const uint8_t ch = kv.first & 0xff;
      if (t == nullptr || ch < t->out_first || ch >= t->out_first + t->outs) continue;
    }
    auto n = names.find(kv.first);
    if (n == names.end() || n->second.empty()) continue;
    if (!this->held_by_logic_(kv.first, kv.second) && is_default_name(n->second, "Dimmable Output")) continue;
    std::string e = std::to_string(kv.first >> 8) + "." + std::to_string(kv.first & 0xff) + "=" + n->second;
    const std::string key = std::to_string(kv.first >> 8) + "." + std::to_string(kv.first & 0xff) + "=";
    if (kept.compare(0, key.size(), key) != 0 && kept.find("; " + key) == std::string::npos &&
        kept.size() + e.size() + 2 < sizeof(SlotNames::text))
      kept += (kept.empty() ? "" : "; ") + e;
  }
#endif
  this->save_slot_names_(kept);
  if (this->layout_valid_ && memcmp(&l, &this->layout_, sizeof(l)) == 0) {
    ESP_LOGI(TAG, "Layout unchanged");
    return;
  }
  this->layout_pref_.save(&l);
  global_preferences->sync();
  ESP_LOGI(TAG, "New layout saved (%u IO modules); restarting so the switches and tanks appear", l.count);
  this->layout_restart_ = true;
  this->set_timeout("layout_restart", 3000, []() {
#ifdef USE_CRASH_REPORT
    crash_report::note_restart("New switch layout read from the display");
#endif
    App.safe_reboot();
  });
}

void RedarcRbus::set_dimmable(const std::string &keys) {
  Dimmable cur{}, next{};
  strncpy(next.keys, keys.c_str(), sizeof(next.keys) - 1);
  this->dimmable_pref_ = global_preferences->make_preference<Dimmable>(fnv1_hash("redarc_dimmable"), true);
  if (!this->dimmable_pref_.load(&cur))
    cur.keys[0] = 0;
  cur.keys[sizeof(cur.keys) - 1] = 0;
  if (strcmp(cur.keys, next.keys) == 0)
    return;
  this->dimmable_pref_.save(&next);
  global_preferences->sync();
  ESP_LOGI(TAG, "Dimmable lights now \"%s\"; restarting so their brightness appears", next.keys);
  this->set_timeout("dimmable_restart", 3000, []() {
#ifdef USE_CRASH_REPORT
    crash_report::note_restart("Dimmable lights changed");
#endif
    App.safe_reboot();
  });
}

void RedarcRbus::save_slot_names_(const std::string &names) {
  SlotNames cur{}, next{};
  strncpy(next.text, names.c_str(), sizeof(next.text) - 1);
  if (this->names_pref_.load(&cur) && memcmp(&cur, &next, sizeof(next)) == 0)
    return;
  this->names_pref_.save(&next);
  global_preferences->sync();
}

std::string RedarcRbus::channel_map() const {
  std::string out;
  if (!this->layout_valid_)
    return out;
  const SlotLayout &L = this->layout_;
  for (uint8_t r = 0; r < L.count; r++) {
    const std::string node = std::to_string(L.node[r]);
    const std::string module = "Module " + std::to_string(r + 1);
    for (uint8_t i = 0; i < SLOT_OUTPUTS; i++)
      if (L.out_ch[r][i])
        out += module + " Output " + std::to_string(i + 1) + "=" + node + "." + std::to_string(L.out_ch[r][i]) + ";";
    for (uint8_t i = 0; i < SLOT_TANKS; i++)
      if (L.tank_ch[r][i])
        out += module + " Tank " + std::to_string(i + 1) + "=" + node + "." + std::to_string(L.tank_ch[r][i]) + ";";
  }
  if (!out.empty())
    out.pop_back();
  return out;
}

std::string RedarcRbus::module_types() const {
  std::string out;
  if (!this->layout_valid_)
    return out;
  for (uint8_t r = 0; r < this->layout_.count; r++) {
    const ModuleType *t = module_type(this->layout_.type[r]);
    out += (out.empty() ? "" : ";") + std::to_string(this->layout_.node[r]) + "=" + (t ? t->name : "IO module");
  }
  return out;
}

static bool key_in(const std::string &keys, uint8_t node, uint8_t channel) {
  char k[10];
  snprintf(k, sizeof(k), "%u.%u", node, channel);
  const size_t n = strlen(k);
  for (size_t p = keys.find(k); p != std::string::npos; p = keys.find(k, p + 1)) {
    const bool start = p == 0 || !isdigit((unsigned char) keys[p - 1]);
    const bool end = p + n == keys.size() || !isdigit((unsigned char) keys[p + n]);
    if (start && end)
      return true;
  }
  return false;
}

#ifdef USE_TEXT_SENSOR
// For the web server, which runs in a task of its own: which entities are locked now.
void RedarcRbus::update_locks_() {
  if (!this->layout_valid_)
    return;
  const SlotLayout &L = this->layout_;
  for (auto &s : this->slot_switches_) {
    const uint8_t ch = this->out_channel_(s.module, s.output);
    s.sw->locked.store(ch != 0 && this->master_locked_(L.node[s.module], ch));
  }
#ifdef USE_NUMBER
  for (auto &b : this->slot_brightness_) {
    const uint8_t ch = this->out_channel_(b.module, b.output);
    b.b->locked.store(ch != 0 && this->master_locked_(L.node[b.module], ch));
  }
#endif
}
#endif

bool RedarcRbus::entity_locked(const EntityBase *e) const {
  for (auto &s : this->slot_switches_)
    if (s.sw == e)
      return s.sw->locked.load();
#ifdef USE_NUMBER
  for (auto &b : this->slot_brightness_)
    if (b.b == e)
      return b.b->locked.load();
#endif
  return false;
}

bool RedarcRbus::outputs_held() const {
  if (!this->layout_valid_)
    return false;
  // Just after connecting, and while no module has reported (the system may be asleep), wait for
  // every output's first report. After that, one with no report belongs to a module that has gone,
  // which must not hold the rest up.
  const bool settling = millis() - this->connected_ms_ < 60000 || this->io_heard_.empty();
  for (auto &s : this->slot_switches_) {
    const uint8_t ch = this->out_channel_(s.module, s.output);
    const uint8_t node = this->layout_.node[s.module];
    if (ch != 0 && (this->master_locked_(node, ch) || (settling && !this->io_heard_now_(node, ch))))
      return true;
  }
  return false;
}

bool RedarcRbus::output_reported(uint8_t module, uint8_t output) const {
#ifdef USE_TEXT_SENSOR
  const uint8_t ch = this->out_channel_(module, output);
  return ch != 0 && this->io_heard_now_(this->layout_.node[module], ch);
#else
  return false;
#endif
}

int8_t RedarcRbus::output_state(uint8_t module, uint8_t output) const {
#ifdef USE_TEXT_SENSOR
  const uint8_t ch = this->out_channel_(module, output);
  if (ch == 0 || !this->ready() || !this->io_heard_now_(this->layout_.node[module], ch))
    return -1;
  const auto it = this->io_states_.find(((uint16_t) this->layout_.node[module] << 8) | ch);
  return it == this->io_states_.end() || it->second > 1 ? -1 : (int8_t) it->second;
#else
  return -1;
#endif
}

uint32_t RedarcRbus::layout_id(uint8_t modules) const {
  uint32_t h = 2166136261UL;
  for (uint8_t i = 0; i < modules && i < this->layout_.count; i++)
    h = (h ^ this->layout_.node[i]) * 16777619UL;
  return h;
}

bool RedarcRbus::reading_names() const { return this->label_phase_ != LabelPhase::IDLE || this->layout_restart_; }

void RedarcRbus::watch_output(uint8_t module, uint8_t output) {
  this->watch_ch_ = this->out_channel_(module, output);
  this->watch_node_ = this->watch_ch_ != 0 ? this->layout_.node[module] : 0;
  this->watched_ = -1;
}

void RedarcRbus::resend_state(switch_::Switch *sw) {
#ifdef USE_CONTROLLER_REGISTRY
  if (sw->has_state())
    ControllerRegistry::notify_switch_update(sw);
#endif
}

// The modules whose Master Switch can be switched now, or why none can.
const char *RedarcRbus::master_targets_(std::vector<uint8_t> &nodes) const {
#ifdef USE_TEXT_SENSOR
  if (!this->ready())
    return "not_connected";
  for (auto &kv : this->io_states_) {
    const uint8_t node = kv.first >> 8, ch = kv.first & 0xff;
    if (ch != this->master_channel_(node) || kv.second > 1 || !this->io_heard_now_(node, ch))
      continue;
    auto o = this->origins_.find(kv.first);
    if (o == this->origins_.end() || o->second == 62)
      continue;
    if (o->second == 9)
      return "storage_mode";
    nodes.push_back(node);
  }
#endif
  return nodes.empty() ? "no_master" : nullptr;
}

void RedarcRbus::refresh_master_() {
  std::vector<uint8_t> nodes;
  const char *block = this->master_targets_(nodes);
  const char *state = "unknown";
#ifdef USE_TEXT_SENSOR
  if (block == nullptr) {
    bool on = false, off = false;
    for (uint8_t node : nodes)
      (this->io_states_.at(((uint16_t) node << 8) | this->master_channel_(node)) == 1 ? on : off) = true;
    state = !off ? "on" : on ? "partly" : "off";
  }
#endif
  this->master_state_.store(state);
  this->master_block_.store(block);
}

// Turns master power on or off on every IO module that has reported its Master Switch since
// connecting, back to back, as the display does. Sent once and never repeated: only for a tap by an
// admin on the page or by an allowed phone in the app.
bool RedarcRbus::set_master(bool on) {
#ifdef USE_TEXT_SENSOR
  std::vector<uint8_t> nodes;
  this->master_sent_.clear();
  if (const char *block = this->master_targets_(nodes)) {
    ESP_LOGW(TAG, "Master Switch not changed: %s", block);
    return false;
  }
  ESP_LOGI(TAG, "Master Switch %s", on ? "on" : "off");
  if (this->master_sent_ms_ == 0 || millis() - this->master_sent_ms_ >= 10000)
    this->master_stale_.clear();
  else if (this->master_want_ != on)
    this->master_stale_ = nodes;
  this->master_sent_ = nodes;
  this->master_want_ = on;
  this->master_sent_ms_ = std::max<uint32_t>(millis(), 1);
  bool ok = true;
  this->master_sending_ = true;
  for (uint8_t node : nodes)
    ok = this->set_parameter(node, SPN_IO_STATE, this->master_channel_(node), on ? 1 : 0) && ok;
  this->master_sending_ = false;
  return ok;
#else
  return false;
#endif
}

bool RedarcRbus::master_confirmed() {
#ifdef USE_TEXT_SENSOR
  if (!this->master_stale_.empty())
    return false;
  for (uint8_t node : this->master_sent_) {
    const uint8_t ch = this->master_channel_(node);
    const uint16_t key = ((uint16_t) node << 8) | ch;
    auto st = this->io_states_.find(key);
    auto o = this->origins_.find(key);
    if (st == this->io_states_.end() || st->second != (this->master_want_ ? 1 : 0) || !this->io_heard_now_(node, ch) ||
        o == this->origins_.end() || o->second == 9 || o->second == 62)
      return false;
  }
  if (this->master_sent_.empty())
    return false;
  this->refresh_master_();  // so master_state() agrees from the same moment
  return true;
#else
  return false;
#endif
}

// Is this output held off by the Master Switch? Switching it on would do nothing.
bool RedarcRbus::master_locked_(uint8_t node, uint8_t ch) const {
#ifdef USE_TEXT_SENSOR
  auto o = this->origins_.find(((uint16_t) node << 8) | ch);
  return o != this->origins_.end() && o->second == 7;
#else
  return false;
#endif
}

// On only while every output in the group is on (and the group has at least one). Outputs the
// Master Switch holds off don't count. Also notes whether every output in the group is locked.
bool RedarcRbus::group_on(const std::string &keys) {
  if (!this->layout_valid_)
    return false;
  bool any = false, all_on = true, found = false, all_locked = true;
  for (auto &s : this->slot_switches_) {
    const uint8_t ch = this->out_channel_(s.module, s.output);
    if (ch == 0 || !key_in(keys, this->layout_.node[s.module], ch))
      continue;
    found = true;
    const bool locked = this->master_locked_(this->layout_.node[s.module], ch);
    all_locked = all_locked && locked;
    if (s.sw->state)
      any = true;
    else if (!locked)
      all_on = false;
  }
  this->group_locked_.store(found && all_locked);
  return any && all_on;
}

void RedarcRbus::group_set(const std::string &keys, bool on) {
  if (!this->layout_valid_)
    return;
  // Back to back, as the display's own All Lights sends them.
  for (auto &s : this->slot_switches_) {
    const uint8_t ch = this->out_channel_(s.module, s.output);
    if (ch == 0 || !key_in(keys, this->layout_.node[s.module], ch))
      continue;
    on ? s.sw->turn_on() : s.sw->turn_off();
  }
}

std::string RedarcRbus::on_keys() const {
  std::string out;
  if (!this->layout_valid_)
    return out;
  for (auto &s : this->slot_switches_) {
    const uint8_t ch = this->out_channel_(s.module, s.output);
    if (ch == 0 || !s.sw->state)
      continue;
    char k[12];
    snprintf(k, sizeof(k), "%u.%u", this->layout_.node[s.module], ch);
    if (!out.empty())
      out += ' ';
    out += k;
  }
  return out;
}

void RedarcRbus::all_off_except(const std::string &keys) {
  if (!this->layout_valid_)
    return;
  for (auto &s : this->slot_switches_) {
    const uint8_t ch = this->out_channel_(s.module, s.output);
    if (ch == 0 || !s.sw->state || key_in(keys, this->layout_.node[s.module], ch))
      continue;
    s.sw->turn_off();
  }
}

uint8_t RedarcRbus::source_of(uint32_t pgn, uint8_t fallback) const {
  auto it = this->source_addr_.find(pgn);
  return it == this->source_addr_.end() ? fallback : it->second;
}

void RedarcRbusSwitch::write_state(bool state) {
  if (this->parent_ == nullptr)
    return;
  if (this->channel_ == 0) {
    if (this->on_frame_.empty())
      return;  // a slot that is not in use
    const std::vector<uint8_t> &frame = state ? this->on_frame_ : this->off_frame_;
    if (this->parent_->send_command(frame)) {
      this->parent_->note_change();
      this->publish_state(state);  // optimistic; raw frames have no read-back
    }
    return;
  }
  const uint8_t dest = this->node_address_ >= 0 ? (uint8_t) this->node_address_
                                                : this->parent_->source_of(130304, 0x24);
  // Index = IO channel (app: ControlNotifier.toggleChannelState).
  if (this->parent_->set_parameter(dest, SPN_IO_STATE, this->channel_, state ? 1 : 0)) {
    this->commanded_ = state;
    this->hold_until_ = deadline_after(millis(), COMMAND_HOLD_MS);
    this->publish_state(state);
    return;
  }
  // Not sent. Locked is off, whatever was asked just before the lock. Then say the state again, so
  // whoever asked shows the real one.
  if (state && this->parent_->master_locked_(dest, this->channel_)) {
    this->commanded_ = false;
    this->hold_until_ = 0;
    this->publish_state(false);
  }
  RedarcRbus::resend_state(this);
}

void RedarcRbusSwitch::on_raw(uint32_t raw) {
  if (raw > 1)
    return;  // 2 = error
  const bool state = raw == 1;
  if (state != this->commanded_ && deadline_pending(this->hold_until_, millis()))
    return;  // still waiting for the node to report the commanded state
  this->hold_until_ = 0;
  this->commanded_ = state;
  if (!this->has_state() || state != this->state) {
    if (this->has_state())
      this->parent_->note_change();  // switched at the display, a wall switch or the phone app
    this->publish_state(state);
  }
}

void RedarcRbusSwitch::dump_config() {
  LOG_SWITCH("", "REDARC Output Switch", this);
  if (this->channel_ != 0) {
    ESP_LOGCONFIG(TAG, "  IO channel: %u", this->channel_);
  }
}

#ifdef USE_NUMBER
void RedarcRbusBrightness::control(float value) {
  if (this->parent_ == nullptr || this->channel_ == 0 || std::isnan(value))
    return;
  const uint8_t level = (uint8_t) std::max(1.0f, std::min(100.0f, std::round(value)));
  // Index = IO channel. Setting a level turns the output on.
  if (this->parent_->set_parameter(this->node_, SPN_IO_LEVEL, this->channel_, level)) {
    this->commanded_ = level;
    this->hold_until_ = deadline_after(millis(), COMMAND_HOLD_MS);
    this->publish_state(level);
  } else if (this->has_state()) {
    this->publish_state(this->state);  // not sent: whoever asked goes back to the real level
  }
}

void RedarcRbusBrightness::on_raw(uint32_t raw) {
  if (raw == 0 || raw > 100)
    return;  // off: keep the last level
  if (raw != this->commanded_ && deadline_pending(this->hold_until_, millis()))
    return;  // still waiting for the Rogue to report the commanded level
  this->hold_until_ = 0;
  this->commanded_ = raw;
  if (!this->has_state() || (uint32_t) this->state != raw)
    this->publish_state(raw);
}
#endif

#ifdef USE_SELECT
void RedarcRbusSelect::control(size_t index) {
  if (this->parent_ == nullptr)
    return;
  const uint8_t dest =
      this->dest_pgn_ ? this->parent_->source_of(this->dest_pgn_, this->dest_fallback_) : this->dest_fallback_;
  if (this->parent_->set_parameter(dest, this->spn_, this->index_, (uint32_t) index)) {
    this->commanded_ = index;
    this->hold_until_ = deadline_after(millis(), COMMAND_HOLD_MS);
    this->publish_state(index);
  }
}

void RedarcRbusSelect::on_raw(uint32_t raw) {
  if (raw >= this->size())
    return;
  if (raw != this->commanded_ && deadline_pending(this->hold_until_, millis()))
    return;
  this->hold_until_ = 0;
  this->commanded_ = raw;
  if (!this->has_state() || this->active_index_ != raw)
    this->publish_state((size_t) raw);
}

void RedarcRbusSelect::dump_config() { LOG_SELECT("", "REDARC Setting", this); }
#endif

static const uint32_t SETTING_REPLY_MS = 3000;

bool SettingTarget::send_(uint16_t spn, uint32_t raw) {
  if (this->parent_ == nullptr)
    return false;
  const uint8_t dest =
      this->dest_pgn_ ? this->parent_->source_of(this->dest_pgn_, this->dest_fallback_) : this->dest_fallback_;
  return this->parent_->set_parameter(dest, spn, this->index_, raw);
}

static uint32_t setting_pref_key(const char *kind, uint16_t spn) {
  return fnv1_hash(std::string("redarc_setting_") + kind + std::to_string(spn));
}

#ifdef USE_NUMBER
void RedarcRbusSetting::setup() {
  this->parent_->add_ack_listener(this);
  if (this->readback_)
    return;
  this->pref_ = global_preferences->make_preference<float>(setting_pref_key("n", this->spn_), true);
  float v;
  if (this->pref_.load(&v) && !std::isnan(v))
    this->publish_state(v);
}

void RedarcRbusSetting::control(float value) {
  if (std::isnan(value))
    return;
  if (this->held_) {  // kept for when the hold ends
    this->publish_state(value);
    if (!this->readback_)
      this->pref_.save(&value);
    return;
  }
  this->send_value_(value, true);
}

void RedarcRbusSetting::send_value_(float value, bool remember) {
  const uint32_t raw = (uint32_t) std::lround(value * this->scale_);
  if (!this->send_(this->spn_, raw)) {
    ESP_LOGW(TAG, "%s: not sent, the display is not connected", this->get_name().c_str());
    if (this->has_state())
      this->publish_state(this->state);  // put the page back to the current value
    return;
  }
  this->pending_ = true;
  this->pending_until_ = millis() + SETTING_REPLY_MS;
  this->pending_value_ = value;
  this->pending_remember_ = remember;
  this->previous_value_ = this->has_state() ? this->state : NAN;
  if (this->readback_ && remember) {
    this->hold_until_ = deadline_after(millis(), COMMAND_HOLD_MS);
    this->publish_state(value);
  }
}

void RedarcRbusSetting::on_ack(uint8_t src, uint16_t spn, uint8_t index, uint8_t status) {
  if (!this->pending_ || spn != this->spn_ || status != 0)
    return;
  this->pending_ = false;
  ESP_LOGI(TAG, "%s: node 0x%02x accepted %.1f", this->get_name().c_str(), src, this->pending_value_);
  if (this->readback_ || !this->pending_remember_)
    return;
  this->publish_state(this->pending_value_);
  this->pref_.save(&this->pending_value_);
}

void RedarcRbusSetting::loop() {
  if (!this->pending_ || (int32_t) (millis() - this->pending_until_) < 0)
    return;
  this->pending_ = false;
  this->hold_until_ = 0;
  ESP_LOGW(TAG, "%s: no node accepted %.1f", this->get_name().c_str(), this->pending_value_);
  if (!std::isnan(this->previous_value_))
    this->publish_state(this->previous_value_);
}

void RedarcRbusSetting::on_raw(uint32_t raw) {
  if (!this->readback_)
    return;
  const float v = (float) raw / this->scale_;
  if (std::fabs(v - this->pending_value_) > 0.001f && deadline_pending(this->hold_until_, millis()))
    return;  // still waiting for the system to report the value just set
  this->hold_until_ = 0;
  if (!this->has_state() || std::fabs(this->state - v) > 0.001f)
    this->publish_state(v);
}

void RedarcRbusSetting::dump_config() {
  LOG_NUMBER("", "REDARC Setting", this);
  ESP_LOGCONFIG(TAG, "  SPN: %u, index: %u, read-back: %s", this->spn_, this->index_, YESNO(this->readback_));
}
#endif

#ifdef USE_SELECT
void RedarcRbusSettingSelect::setup() {
  this->parent_->add_ack_listener(this);
  this->pref_ = global_preferences->make_preference<uint8_t>(setting_pref_key("s", this->spn_), true);
  uint8_t v;
  if (this->pref_.load(&v) && v < this->size())
    this->publish_state((size_t) v);
}

void RedarcRbusSettingSelect::control(size_t index) {
  if (!this->send_(this->spn_, (uint32_t) index)) {
    ESP_LOGW(TAG, "%s: not sent, the display is not connected", this->get_name().c_str());
    if (this->has_state())
      this->publish_state(this->active_index_);
    return;
  }
  this->pending_ = true;
  this->pending_until_ = millis() + SETTING_REPLY_MS;
  this->pending_index_ = (uint8_t) index;
}

void RedarcRbusSettingSelect::on_ack(uint8_t src, uint16_t spn, uint8_t index, uint8_t status) {
  if (!this->pending_ || spn != this->spn_ || status != 0)
    return;
  this->pending_ = false;
  this->pref_.save(&this->pending_index_);
  this->publish_state((size_t) this->pending_index_);
}

void RedarcRbusSettingSelect::loop() {
  if (!this->pending_ || (int32_t) (millis() - this->pending_until_) < 0)
    return;
  this->pending_ = false;
  ESP_LOGW(TAG, "%s: no node accepted the change", this->get_name().c_str());
  if (this->has_state())
    this->publish_state(this->active_index_);
}

void RedarcRbusSettingSelect::dump_config() {
  LOG_SELECT("", "REDARC Setting", this);
  ESP_LOGCONFIG(TAG, "  SPN: %u, index: %u", this->spn_, this->index_);
}
#endif

#ifdef USE_DATETIME_TIME
void RedarcRbusSettingTime::setup() {
  this->parent_->add_ack_listener(this);
  this->pref_ = global_preferences->make_preference<uint16_t>(setting_pref_key("t", this->spn_), true);
  uint16_t m;
  if (this->pref_.load(&m) && m < 24 * 60) {
    this->hour_ = m / 60;
    this->minute_ = m % 60;
    this->second_ = 0;
    this->publish_state();
  }
}

void RedarcRbusSettingTime::control(const datetime::TimeCall &call) {
  const uint8_t hour = call.get_hour().value_or(this->hour_);
  const uint8_t minute = call.get_minute().value_or(this->minute_);
  if (hour > 23 || minute > 59)
    return;
  // The display sends the hour then the minute. Both must be accepted before the time is kept.
  if (!this->send_(this->spn_, hour) || !this->send_(this->spn_ + 1, minute)) {
    ESP_LOGW(TAG, "%s: not sent, the display is not connected", this->get_name().c_str());
    if (this->has_state())
      this->publish_state();
    return;
  }
  this->pending_ = true;
  this->pending_until_ = millis() + SETTING_REPLY_MS;
  this->acked_ = 0;
  this->pending_hour_ = hour;
  this->pending_minute_ = minute;
}

void RedarcRbusSettingTime::on_ack(uint8_t src, uint16_t spn, uint8_t index, uint8_t status) {
  if (!this->pending_ || status != 0 || (spn != this->spn_ && spn != this->spn_ + 1))
    return;
  this->acked_ |= spn == this->spn_ ? 1 : 2;
  if (this->acked_ != 3)
    return;  // both the hour and the minute must be accepted
  this->pending_ = false;
  this->hour_ = this->pending_hour_;
  this->minute_ = this->pending_minute_;
  this->second_ = 0;
  uint16_t m = this->hour_ * 60 + this->minute_;
  this->pref_.save(&m);
  this->publish_state();
}

void RedarcRbusSettingTime::loop() {
  if (!this->pending_ || (int32_t) (millis() - this->pending_until_) < 0)
    return;
  this->pending_ = false;
  ESP_LOGW(TAG, "%s: no node accepted the change", this->get_name().c_str());
  if (this->has_state())
    this->publish_state();
}

void RedarcRbusSettingTime::dump_config() {
  LOG_DATETIME_TIME("", "REDARC Setting", this);
  ESP_LOGCONFIG(TAG, "  SPN: %u (hour), %u (minute), index: %u", this->spn_, this->spn_ + 1, this->index_);
}
#endif

#ifdef USE_BUTTON
void RedarcRbusButton::press_action() {
  if (this->parent_ == nullptr)
    return;
  if (this->read_labels_) {
    this->parent_->read_channel_labels();
    return;
  }
  const uint8_t dest =
      this->dest_pgn_ ? this->parent_->source_of(this->dest_pgn_, this->dest_fallback_) : this->dest_fallback_;
  this->parent_->set_parameter(dest, this->spn_, this->index_, this->value_);
}

void RedarcRbusButton::dump_config() { LOG_BUTTON("", "REDARC Action", this); }
#endif

void RedarcRbus::start_notify_() {
  if (this->notify_started_ || !this->have_handles_ || !this->bonded_)
    return;
  this->notify_started_ = true;
  this->connected_ms_ = millis();
  ESP_LOGD(TAG, "Registering for notifications on 8001");
  esp_ble_gattc_register_for_notify(this->parent()->get_gattc_if(),
                                    this->parent()->get_remote_bda(), this->notify_handle_);
}

bool PublishGate::due(float v, uint32_t now, uint32_t min_interval_ms) {
  if (v == this->last && now - this->last_ms < PUBLISH_HEARTBEAT_MS)
    return false;
  // Rate-limit changing values; frames repeat every ~0.5-2 s, so the latest value still goes
  // out within one interval.
  if (v != this->last && min_interval_ms != 0 && !std::isnan(this->last) &&
      now - this->last_ms < min_interval_ms)
    return false;
  this->last = v;
  this->last_ms = now;
  return true;
}

// J1939 reserves the top of each field's range: for >=8-bit fields 0xFB..0xFF (per byte)
// mean error / not available; for short fields the all-ones value means not available.
bool RedarcRbus::field_raw_(const FieldSpec &f, uint64_t payload, uint32_t &raw) {
  const uint8_t index = payload & 0xFF;  // byte 0: log frame number / first IO channel
  if (f.mux >= 0 && index != f.mux)
    return false;
  uint32_t shift = f.shift;
  if (f.channel != 0) {
    if (f.channel < index || f.channel >= index + f.per_frame)
      return false;
    shift += (1 + (f.channel - index) * f.slot_bytes) * 8;
  }
  const uint64_t mask = (f.bits >= 32) ? 0xFFFFFFFFULL : ((1ULL << f.bits) - 1);
  raw = (uint32_t) ((payload >> shift) & mask);
  if (f.bits >= 8)
    return raw <= mask - 5;
  return raw != mask;
}

bool RedarcRbus::field_value_(const FieldSpec &f, uint64_t payload, float &value) {
  uint32_t raw;
  if (!field_raw_(f, payload, raw))
    return false;
  value = (float) ((double) ((int64_t) raw + f.offset) * f.scale);
  return true;
}

// Power from a "status" frame laid out as I = bytes0-3 (offset -1e6, mA), V = bytes4-5 (mV).
void RedarcRbus::publish_power_(sensor::Sensor *s, PublishGate &gate, uint64_t payload, uint32_t now) {
  static const FieldSpec CURRENT{0, 0, 32, -1000000, 0.001f};
  static const FieldSpec VOLTAGE{0, 32, 16, 0, 0.001f};
  float i, v;
  if (s == nullptr || !field_value_(CURRENT, payload, i) || !field_value_(VOLTAGE, payload, v))
    return;
  const float w = roundf(v * i * 10.0f) / 10.0f;
  if (gate.due(w, now, this->min_publish_ms_))
    s->publish_state(w);
}

void RedarcRbus::hold_link(bool hold) {
  this->held_link_ = hold;
  this->set_wanted(this->asked_);
}

void RedarcRbus::set_wanted(bool wanted) {
  this->asked_ = wanted;
  wanted = wanted || this->held_link_;
  const bool changed = wanted != this->wanted_;
  this->wanted_ = wanted;
  // With a connection open, the disconnect event sets the text. Not paired keeps its own text,
  // and so does a start made only to install an update.
  if (changed && this->setup_done_ && !this->link_up_ && !this->lean_said_) {
    if (this->gate_open_)
      this->set_link_status_(wanted ? "Searching" : STANDING_BY);
    else if (this->esp_bonded_)
      this->set_link_status_(wanted ? PAUSED : STANDING_BY);
  }
  if (this->parent() != nullptr)
    this->parent()->set_enabled(wanted && this->gate_open_);
}

void RedarcRbus::update_gate_(uint32_t now) {
#ifdef USE_LEAN_UPDATE
  // A start made only to install an update keeps Bluetooth off: say so, not "Not paired".
  auto *lu = lean_update::global_lean_update;
  if (lu != nullptr && lu->is_lean()) {
    if (!this->lean_said_) {
      this->lean_said_ = true;
      this->set_link_status_("Updating: Bluetooth is off until the update is installed");
    }
    return;
  }
#endif
  // Evaluated on every pass, link up or not, so a passed deadline is cleared before it can read
  // as future again 24.8 days later.
  const bool backing_off = deadline_pending(this->backoff_until_, now);
  const bool pairing = deadline_pending(this->pair_window_until_, now);
  if (this->parent() == nullptr || this->link_up_ || now - this->last_gate_ms_ < 500)
    return;
  this->last_gate_ms_ = now;
  // The bond list may not be readable yet when the Display MAC is applied at boot, so keep
  // looking while we think there is none.
  if (!this->esp_bonded_)
    this->esp_bonded_ = this->esp_has_bond_();
  // Pair Now always opens the gate: the user is at the Display.
  const bool open = pairing || (this->esp_bonded_ && !backing_off);
  if (open == this->gate_open_)
    return;
  this->gate_open_ = open;
  this->parent()->set_enabled(open && this->wanted_);
  if (open) {
    this->set_pairing_required_(false);
    this->set_link_status_(pairing  ? "Pair Now: connecting, the Display will show a code"
                           : this->wanted_ ? "Disconnected, searching"
                                           : STANDING_BY);
  } else if (!this->esp_bonded_) {
    this->set_pairing_required_(true);
    this->set_link_status_("Not paired: press Pair Now, then enter the code the Display shows");
  } else {
    this->set_link_status_(this->wanted_ ? PAUSED : STANDING_BY);
  }
}

// Coexistence: ESPHome sets "prefer Bluetooth" to connect and only reverts once no BLE
// connection is open, i.e. never for this always-on link. Once our handshake and filter
// enrollment are done we only receive notifications, so balanced is enough for BLE and gives
// Wi-Fi (the HA API) its airtime back.
void RedarcRbus::set_coex_prefer_bt_(bool prefer_bt) {
#ifdef USE_ESP32_BLE_SOFTWARE_COEXISTENCE
  if (!this->balance_coex_)
    return;
  esp_coex_preference_set(prefer_bt ? ESP_COEX_PREFER_BT : ESP_COEX_PREFER_BALANCE);
  ESP_LOGI(TAG, "Radio coexistence: %s", prefer_bt ? "prefer Bluetooth" : "balanced (streaming)");
#endif
}

// Same rules as the app's ModelUtils._formatTimeRemaining: positive = to full (hours rounded
// up), negative = to flat (rounded down); "Full" when charging at 100 % SoC; "< 1 hr";
// hours up to 23, then days; over 28 days = "More than 28 days". The battery monitor caps the
// value at about +-50000 min (35 days) when the current is near zero, so the numeric sensor
// goes unknown for "Full" and over-28-day values instead of swinging between the caps.
void RedarcRbus::publish_time_remaining_(uint64_t payload, uint32_t now) {
  static const FieldSpec SOC{PGN_BATTERY_CHARGE_STATUS, 0, 8, 0, 1.0f};
  static const FieldSpec TIME{PGN_BATTERY_CHARGE_STATUS, 16, 16, -32127, 5.0f};
  float soc, minutes;
  if (!field_value_(TIME, payload, minutes))
    return;
  const bool have_soc = field_value_(SOC, payload, soc) && soc <= 100;  // 250 = calibrating
  const bool charging = minutes > 0;
  const bool full = charging && have_soc && soc >= 100;
  const float hours = std::fabs(minutes) / 60.0f;
  const float h = charging ? std::ceil(hours) : std::floor(hours);
  const float d = charging ? std::ceil(hours / 24.0f) : std::floor(hours / 24.0f);
  const bool beyond = h > 23 && d > 28;

  if (this->time_remaining_sensor_ != nullptr) {
    if (full || beyond) {
      if (!std::isnan(this->time_remaining_gate_.last) || !this->time_remaining_sensor_->has_state()) {
        this->time_remaining_gate_.last = NAN;
        this->time_remaining_gate_.last_ms = now;
        this->time_remaining_sensor_->publish_state(NAN);
      }
    } else if (this->time_remaining_gate_.due(minutes, now, this->min_publish_ms_)) {
      this->time_remaining_sensor_->publish_state(minutes);
    }
  }
#ifdef USE_TEXT_SENSOR
  if (this->time_remaining_text_ == nullptr)
    return;
  const char *dir = charging ? "to full" : "to flat";
  char buf[40];
  if (full)
    snprintf(buf, sizeof(buf), "Full");
  else if (h < 1)
    snprintf(buf, sizeof(buf), "Less than 1 hr %s", dir);
  else if (h <= 23)
    snprintf(buf, sizeof(buf), "%.0f hr%s %s", h, h == 1 ? "" : "s", dir);
  else if (d > 28)
    snprintf(buf, sizeof(buf), "More than 28 days %s", dir);
  else
    snprintf(buf, sizeof(buf), "%.0f day%s %s", d, d == 1 ? "" : "s", dir);
  if (this->time_remaining_text_->state != buf)
    this->time_remaining_text_->publish_state(buf);
#endif
}

// R-Bus telemetry frame = [4-byte J1939 29-bit CAN id][DLC=0x08][8-byte payload].
// The app's CANBytesParser reads fields as (value >> ((startByte-1)*8 + startBit-1)) & mask over
// the payload; that is plain little-endian extraction, so each field is a shift into a LE u64.
void RedarcRbus::handle_frame_(const uint8_t *data, uint16_t len) {
  if (len < 13 || data[4] != 0x08)
    return;
  const uint8_t *hdr = data;
  const uint8_t *pay = data + 5;  // 8-byte payload

  const uint8_t pf = hdr[1];
  const uint8_t ps = hdr[2];
  const uint8_t dp = hdr[0] & 0x01;
  const uint32_t pgn = (pf >= 240) ? (((uint32_t) dp << 16) | ((uint32_t) pf << 8) | ps)
                                   : (((uint32_t) dp << 16) | ((uint32_t) pf << 8));

  // Log each distinct PGN once per connection with its payload, so missing data
  // (e.g. voltage on a different PGN for some hardware) is easy to diagnose.
  if (this->seen_pgns_.insert(pgn).second) {
    ESP_LOGD(TAG, "RX R-Bus PGN %u payload=%02x%02x%02x%02x%02x%02x%02x%02x", (unsigned) pgn, pay[0], pay[1],
             pay[2], pay[3], pay[4], pay[5], pay[6], pay[7]);
  }

  uint64_t payload = 0;
  for (int i = 7; i >= 0; i--)
    payload = (payload << 8) | pay[i];
  const uint32_t now = millis();
  this->source_addr_[pgn] = hdr[3];

  // Diagnostic: log every Digital IO Status (130304) and Analog IO Status (130306, tank
  // levels) report per sending node and first channel whenever it changes, to map outputs
  // and tanks to nodes (e.g. three Rogues).
  if (pgn == 130306) {
    const uint16_t key = 0x8000 | ((uint16_t) hdr[3] << 8) | pay[0];
    auto it = this->io_status_seen_.find(key);
    if (it == this->io_status_seen_.end() || it->second != payload) {
      this->io_status_seen_[key] = payload;
      ESP_LOGD(TAG, "Analog status from node 0x%02x first ch %u: %u %u %u", hdr[3], pay[0],
               pay[1] | (pay[2] << 8), pay[3] | (pay[4] << 8), pay[5] | (pay[6] << 8));
    }
  }
  if (pgn == 130304) {
    const uint16_t key = ((uint16_t) hdr[3] << 8) | pay[0];
    const int watch = (int) this->watch_ch_ - pay[0];
    if (this->watch_ch_ != 0 && hdr[3] == this->watch_node_ && watch >= 0 && watch < 7 &&
        (pay[1 + watch] >> 2) != 0x3f && (pay[1 + watch] & 0x03) <= 1)
      this->watched_ = pay[1 + watch] & 0x03;
#ifdef USE_TEXT_SENSOR
    this->io_heard_.insert(key);
#endif
    auto it = this->io_status_seen_.find(key);
    if (it == this->io_status_seen_.end() || it->second != payload) {
      this->io_status_seen_[key] = payload;
      ESP_LOGI(TAG, "IO status from node 0x%02x first ch %u: %02x %02x %02x %02x %02x %02x %02x", hdr[3],
               pay[0], pay[1], pay[2], pay[3], pay[4], pay[5], pay[6], pay[7]);
#ifdef USE_TEXT_SENSOR
      // Each slot: state in bits 0-1, origin in bits 2-7 (0x3f = no channel).
      bool changed = false;
      for (int i = 0; i < 7; i++) {
        uint8_t origin = pay[1 + i] >> 2;
        if (origin == 0x3f) continue;
        uint16_t ck = ((uint16_t) hdr[3] << 8) | (uint8_t) (pay[0] + i);
        this->io_states_[ck] = pay[1 + i] & 0x03;
        auto o = this->origins_.find(ck);
        if (origin == 5) {
          uint8_t &held = this->logic_seen_[ck];
          const bool was_switch = (held & LOGIC_ON_SWITCH) || (o != this->origins_.end() && o->second == 0);
          held = (pay[1 + i] & 0x03) | (was_switch ? LOGIC_ON_SWITCH : 0);
        } else if (!held_off(origin)) {
          this->logic_seen_.erase(ck);
        }
        if (o == this->origins_.end() || o->second != origin) { this->origins_[ck] = origin; changed = true; }
      }
      if (changed) this->publish_fixed_();
      this->publish_circuits_();
      this->publish_locked_();
      this->update_locks_();
      this->update_master_();
#endif
    }
#ifdef USE_TEXT_SENSOR
    // Also when it says the same as before: the module has reported since the last change was sent.
    if (!this->master_stale_.empty()) {
      const int slot = (int) this->master_channel_(hdr[3]) - pay[0];
      if (slot >= 0 && slot < 7 && (pay[1 + slot] >> 2) != 0x3f) std::erase(this->master_stale_, hdr[3]);
    }
#endif
  }

  // Levels of dimmable outputs: PGN 130322 carries a level per output (first channel,
  // then one byte each, 0x64 = 100), and 130324 follows the same layout. Logged per node and
  // first channel whenever it changes, to confirm what they carry while a light is dimmed.
  if (pgn == 130322 || pgn == 130324) {
    const uint32_t key = (pgn << 16) | ((uint32_t) hdr[3] << 8) | pay[0];
    auto it = this->level_seen_.find(key);
    if (it == this->level_seen_.end() || it->second != payload) {
      this->level_seen_[key] = payload;
      ESP_LOGD(TAG, "PGN %u from node 0x%02x first ch %u: %u %u %u %u %u %u %u", (unsigned) pgn, hdr[3], pay[0],
               pay[1], pay[2], pay[3], pay[4], pay[5], pay[6], pay[7]);
    }
  }

  // Identity, about once a second from every device: byte 6 is its device type.
  if (pgn == PGN_DEVICE_IDENTITY) {
    auto it = this->device_type_.find(hdr[3]);
    if (it == this->device_type_.end() || it->second != pay[6]) {
      this->device_type_[hdr[3]] = pay[6];
      ESP_LOGI(TAG, "Device at node 0x%02x is type 0x%02x", hdr[3], pay[6]);
#ifdef USE_TEXT_SENSOR
      this->publish_locked_();
      this->update_master_();  // the type says which channel is the Master Switch
#endif
    }
  }
  if (pgn == PGN_IO_CHANNEL_GET_LABEL)
    this->handle_label_(hdr[3], pay);
  if (pgn == PGN_ERROR_MESSAGE)
    this->handle_fault_(hdr[3], pay);
#ifdef USE_TEXT_SENSOR
  this->handle_log_(pgn, pay, now);
#endif
  if (pgn == PGN_ACKNOWLEDGEMENT) {  // reply to our parameter sets: type, SPN, index, status
    // Logged at info so commands sent by the display (for example while dimming) show up too.
    ESP_LOGI(TAG, "Ack from node 0x%02x: type %u SPN %u index %u status %u", hdr[3], pay[0],
             pay[1] | (pay[2] << 8), pay[3], pay[4]);
    for (auto *l : this->ack_listeners_)
      l->on_ack(hdr[3], pay[1] | (pay[2] << 8), pay[3], pay[4]);
  }

  auto only = this->pgn_source_.find(pgn);
  if (only != this->pgn_source_.end() && only->second != hdr[3])
    return;  // same PGN from another node; entities follow the configured one

  for (auto &b : this->listeners_) {
    uint32_t raw;
    if (b.field.pgn == pgn && (b.source < 0 || b.source == hdr[3]) && field_raw_(b.field, payload, raw))
      b.listener->on_raw(raw);
  }

  // The battery monitor sends 250 in place of the state of charge while it calibrates.
  const bool calibrating = pgn == PGN_BATTERY_CHARGE_STATUS && pay[0] == 0xFA;
#ifdef USE_BINARY_SENSOR
  if (pgn == PGN_BATTERY_CHARGE_STATUS && this->battery_calibrating_ != nullptr &&
      (!this->battery_calibrating_->has_state() || this->battery_calibrating_->state != calibrating))
    this->battery_calibrating_->publish_state(calibrating);
#endif

  for (auto &b : this->sensors_) {
    float v;
    if (b.field.pgn != pgn || (b.source >= 0 && b.source != hdr[3]))
      continue;
    if (calibrating && b.field.shift == 0 && b.field.bits == 8) {  // state of charge: unknown
      if (!std::isnan(b.gate.last) || !b.sensor->has_state()) {
        b.gate.last = NAN;
        b.gate.last_ms = now;
        b.sensor->publish_state(NAN);
      }
      continue;
    }
    if (field_value_(b.field, payload, v) && b.gate.due(v, now, this->min_publish_ms_))
      b.sensor->publish_state(v);
  }
#ifdef USE_BINARY_SENSOR
  for (auto &b : this->binary_sensors_) {
    uint32_t raw;
    // 2 = error: leave the last good state rather than guessing.
    if (b.field.pgn == pgn && field_raw_(b.field, payload, raw) && raw <= 1 &&
        b.gate.due((float) raw, now))
      b.sensor->publish_state(raw == 1);
  }
#endif
#ifdef USE_TEXT_SENSOR
  for (auto &b : this->text_sensors_) {
    uint32_t raw;
    if (b.field.pgn != pgn || !field_raw_(b.field, payload, raw) || !b.gate.due((float) raw, now))
      continue;
    if (raw < b.names.size() && !b.names[raw].empty()) {
      b.sensor->publish_state(b.names[raw]);
    } else {
      char buf[16];
      snprintf(buf, sizeof(buf), "Unknown (%u)", (unsigned) raw);
      b.sensor->publish_state(buf);
    }
  }
#endif

  if (pgn == PGN_BATTERY_CHARGE_STATUS)
    this->publish_time_remaining_(payload, now);
  if (pgn == PGN_BATTERY_SENSOR_MEASUREMENTS)
    this->publish_power_(this->battery_power_sensor_, this->battery_power_gate_, payload, now);
  else if (pgn == PGN_SOLAR_INPUT_STATUS)
    this->publish_power_(this->solar_power_sensor_, this->solar_power_gate_, payload, now);
}

void RedarcRbus::dump_config() {
  ESP_LOGCONFIG(TAG, "REDARC RedVision R-Bus BLE proxy:");
  ESP_LOGCONFIG(TAG, "  Passkey configured: %s", YESNO(this->have_passkey_));
  ESP_LOGCONFIG(TAG, "  Saved bond for Display: %s (%d bonds stored)", YESNO(this->esp_has_bond_()),
                esp_ble_get_bond_device_num());
  ESP_LOGCONFIG(TAG, "  Link: %s", this->link_status_.c_str());
  for (auto &b : this->sensors_)
    LOG_SENSOR("  ", "Field", b.sensor);
  ESP_LOGCONFIG(TAG, "  Control read-back bindings: %u", (unsigned) this->listeners_.size());
  LOG_SENSOR("  ", "Battery Power", this->battery_power_sensor_);
  LOG_SENSOR("  ", "Solar Power", this->solar_power_sensor_);
#ifdef USE_BINARY_SENSOR
  for (auto &b : this->binary_sensors_)
    LOG_BINARY_SENSOR("  ", "Field", b.sensor);
#endif
#ifdef USE_TEXT_SENSOR
  for (auto &b : this->text_sensors_)
    LOG_TEXT_SENSOR("  ", "Field", b.sensor);
#endif
}

}  // namespace redarc_rbus
}  // namespace esphome

#endif  // USE_ESP32
