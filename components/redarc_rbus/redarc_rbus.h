#pragma once

#ifdef USE_ESP32

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/preferences.h"
#include "esphome/components/ble_client/ble_client.h"
#include "esphome/components/esp32_ble_tracker/esp32_ble_tracker.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/switch/switch.h"
#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif
#ifdef USE_SELECT
#include "esphome/components/select/select.h"
#endif
#ifdef USE_BUTTON
#include "esphome/components/button/button.h"
#endif
#ifdef USE_NUMBER
#include "esphome/components/number/number.h"
#endif
#ifdef USE_DATETIME_TIME
#include "esphome/components/datetime/time_entity.h"
#endif

#include <esp_gap_ble_api.h>
#include <esp_gattc_api.h>
#ifdef USE_ESP32_BLE_SOFTWARE_COEXISTENCE
#include <esp_coexist.h>
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace esphome {
namespace redarc_rbus {

namespace espbt = esphome::esp32_ble_tracker;

// Deadlines on millis(), which wraps every 49.7 days. 0 means "no deadline". A signed compare
// against 0, or against a deadline left set for 24.8 days, reads as still in the future, so
// deadline_pending() treats 0 as none and clears a deadline once it has passed.
inline uint32_t deadline_after(uint32_t now, uint32_t ms) {
  const uint32_t t = now + ms;
  return t != 0 ? t : 1;
}
inline bool deadline_pending(uint32_t &until, uint32_t now) {
  if (until == 0)
    return false;
  if ((int32_t) (now - until) < 0)
    return true;
  until = 0;
  return false;
}

// REDARC custom GATT service "09022015-...-524544415243" (UUID tail = ASCII "REDARC").
//   char ...8001 = telemetry NOTIFY source (and init write)
//   char ...8002 = filter / gateway control writes
static const char *const REDARC_SERVICE_UUID = "09022015-5160-4000-8000-524544415243";
static const char *const REDARC_CHAR_8001_UUID = "09022015-5160-4000-8001-524544415243";
static const char *const REDARC_CHAR_8002_UUID = "09022015-5160-4000-8002-524544415243";

// R-Bus PGNs used for derived values (REDARC's own J1939 numbering, from the reversed app).
// Every other field is described by a FieldSpec supplied from the Python field tables.
static const uint32_t PGN_BATTERY_SENSOR_MEASUREMENTS = 127234;  // I bytes0-3, V bytes4-5, T byte6
static const uint32_t PGN_BATTERY_CHARGE_STATUS = 127236;        // SoC byte0, time to full/flat bytes2-3
static const uint32_t PGN_SOLAR_INPUT_STATUS = 127496;           // I bytes0-3, V bytes4-5
static const uint32_t PGN_ACKNOWLEDGEMENT = 66560;
static const uint32_t PGN_DIGITAL_IO_STATUS = 130304;
static const uint32_t PGN_IO_CHANNEL_GET_LABEL = 130308;  // [channel][chunk][6 chars]
static const uint32_t PGN_DEVICE_IDENTITY = 128004;     // DGN 0x1F404: serial bytes 0-5, device type byte 6
static const uint32_t PGN_ERROR_MESSAGE = 126978;         // [code LE16][flags LE16][status]

// R-Bus broadcast destination (the app's "-1" address, masked to a byte).
static const uint8_t RBUS_BROADCAST = 0xFF;

// Where a field lives in the 8-byte payload, and how to scale it:
//   raw = (payload as little-endian u64 >> shift) & ((1 << bits) - 1)
//   value = (raw + offset) * scale
// Raw values in the J1939 "not available / error" band are dropped (see field_raw_()).
//
// Two kinds of multiplexed PGN put an index in payload byte 0:
//  - logs (e.g. daily solar Wh): byte 0 is a frame number; `mux` selects one frame.
//  - IO channels (e.g. digital IO status): byte 0 is the first channel in the frame, followed
//    by `per_frame` slots of `slot_bytes` each; `channel` picks the slot and `shift` is the
//    bit offset inside that slot.
struct FieldSpec {
  uint32_t pgn;
  uint8_t shift;
  uint8_t bits;
  int32_t offset;
  float scale;
  int16_t mux{-1};
  uint8_t channel{0};
  uint8_t per_frame{0};
  uint8_t slot_bytes{0};
};

// Publish-on-change with a periodic heartbeat, so ~1 Hz telemetry doesn't flood HA.
struct PublishGate {
  float last{NAN};
  uint32_t last_ms{0};
  // min_interval_ms: rate limit for changing values (0 = publish every change).
  bool due(float v, uint32_t now, uint32_t min_interval_ms = 0);
};

// An entity that wants the raw value of one field each time it streams (control read-back).
class RawListener {
 public:
  virtual void on_raw(uint32_t raw) = 0;
};

// Told of every parameter acknowledgement (PGN 59392 replies to "parameter set"), from any node.
// Status 0 = accepted.
class AckListener {
 public:
  virtual void on_ack(uint8_t src, uint16_t spn, uint8_t index, uint8_t status) = 0;
};

class RedarcRbusSwitch;
class RedarcRbusBrightness;

// Slots: up to 4 IO modules (a TVMS Rogue, a TVMS1280 Prime, or a type not known yet), each with
// up to 12 outputs and 6 tank inputs. Which IO channel each slot uses depends on the module's
// type, read from the identity it broadcasts (MODULE_TYPES in redarc_rbus.cpp).
static const uint8_t SLOT_MODULES = 4;
static const uint8_t SLOT_OUTPUTS = 12;
static const uint8_t SLOT_TANKS = 6;

class RedarcRbus : public Component, public ble_client::BLEClientNode {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_BLUETOOTH; }

  void gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                           esp_ble_gattc_cb_param_t *param) override;
  void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) override;

  // Set the pairing passkey. If the Display is currently waiting at a passkey
  // prompt, this answers it immediately (so you enter the code it shows *now*).
  void set_passkey(uint32_t passkey);
  // Start pairing: connect for up to 60 s without a stored bond so the Display shows its code,
  // then answer with the code entered into the pairing-code box. Re-pairs an existing link.
  void pair_now();

  // Set the Display's BLE MAC at runtime (e.g. from a text field in HA), as
  // "AA:BB:CC:DD:EE:FF". Lets you point this hub at a unit without recompiling;
  // the connection picks up on the next advertisement.
  void set_remote_mac(const std::string &mac);

  // Write a raw R-Bus command frame to char 8001 (used by output switches).
  // Returns false if not connected/ready, so the switch can reflect the failure.
  bool send_command(const std::vector<uint8_t> &frame);
  // Send an "RBUS Parameter Set" (PGN 65536) exactly as the RedVision app does:
  // SPN (16 bit), priority 3, index, 32-bit value, addressed to `dest`.
  bool set_parameter(uint8_t dest, uint16_t spn, uint8_t index, uint32_t value);
  // Node address that last sent `pgn` (so commands go to the node that owns the data),
  // or `fallback` if that PGN hasn't been seen yet.
  uint8_t source_of(uint32_t pgn, uint8_t fallback) const;
  void add_ack_listener(AckListener *l) { this->ack_listeners_.push_back(l); }
  // Whether the unit should be connected to the display. The gate below still holds it off while
  // it isn't paired, or rests after repeated failed connects.
  void set_wanted(bool wanted);
  // While held, the connection to the display is wanted whatever set_wanted() was last told. For Step
  // by step, which must be able to put back what it turned off.
  void hold_link(bool hold);
  // True while the Bluetooth connection to the Display is open, streaming or not.
  bool link_up() const { return this->link_up_; }
  // For update_guard, since start-up: whether live readings have arrived, how many connections
  // failed before any did, and whether the unit holds a pairing with the display.
  bool has_streamed() const { return this->has_streamed_; }
  // Goes up with each setting or output changed, from here or anywhere else.
  uint32_t changes() const { return this->changes_; }
  void note_change() { this->changes_++; }
  uint32_t failed_connects() const { return this->failed_connects_; }
  bool paired() const { return this->esp_bonded_; }
  // Someone is waiting: end the rest after repeated failed connects (the gate then connects).
  void retry_now() { this->backoff_until_ = 0; }
  bool ready() const { return this->notify_started_ && this->notify_handle_ != 0; }

  // Bind an entity to an R-Bus field (called from the generated code).
  void add_sensor(sensor::Sensor *s, uint32_t pgn, uint8_t shift, uint8_t bits, int32_t offset,
                  float scale, int16_t mux, uint8_t channel, uint8_t per_frame, uint8_t slot_bytes,
                  int16_t source = -1) {
    this->sensors_.push_back(
        {s, {pgn, shift, bits, offset, scale, mux, channel, per_frame, slot_bytes}, {}, source});
  }
#ifdef USE_BINARY_SENSOR
  // 2-bit J1939 boolean: 0 = off, 1 = on, 2 = error, 3 = not available.
  void add_binary_sensor(binary_sensor::BinarySensor *s, uint32_t pgn, uint8_t shift, uint8_t bits,
                         uint8_t channel, uint8_t per_frame, uint8_t slot_bytes) {
    this->binary_sensors_.push_back(
        {s, {pgn, shift, bits, 0, 1.0f, -1, channel, per_frame, slot_bytes}, {}});
  }
#endif
#ifdef USE_TEXT_SENSOR
  // Enum field rendered through a name table indexed by raw value.
  void add_text_sensor(text_sensor::TextSensor *s, uint32_t pgn, uint8_t shift, uint8_t bits,
                       uint8_t channel, uint8_t per_frame, uint8_t slot_bytes,
                       const std::vector<std::string> &names) {
    this->text_sensors_.push_back(
        {s, {pgn, shift, bits, 0, 1.0f, -1, channel, per_frame, slot_bytes}, names, {}});
  }
#endif
  // source: node address the value must come from (-1 = any node). Needed when several nodes
  // (e.g. three Rogues) each report their own channels on the same PGN.
  void add_listener(RawListener *l, uint32_t pgn, uint8_t shift, uint8_t bits, uint8_t channel,
                    uint8_t per_frame, uint8_t slot_bytes, int16_t source = -1) {
    this->listeners_.push_back({l, {pgn, shift, bits, 0, 1.0f, -1, channel, per_frame, slot_bytes}, source});
  }
  // Derived: battery power = battery V x I (127234); solar power = solar V x I (127496).
  void set_battery_power_sensor(sensor::Sensor *s) { this->battery_power_sensor_ = s; }
  void set_solar_power_sensor(sensor::Sensor *s) { this->solar_power_sensor_ = s; }
  // Battery time to full (+) / flat (-) in minutes (127236), shown the way the app shows it.
  void set_time_remaining_sensor(sensor::Sensor *s) { this->time_remaining_sensor_ = s; }
#ifdef USE_TEXT_SENSOR
  void set_time_remaining_text_sensor(text_sensor::TextSensor *s) { this->time_remaining_text_ = s; }
#endif
  // Hand the shared radio back to Wi-Fi (balanced coexistence) once streaming. ESPHome keeps
  // "prefer Bluetooth" for as long as a BLE connection is open, which starves the API.
  void set_balance_coexistence(bool on) { this->balance_coex_ = on; }
  void set_rssi_sensor(sensor::Sensor *s) { this->rssi_sensor_ = s; }
  void set_rssi_interval(uint32_t ms) { this->rssi_interval_ms_ = ms; }
  // Wake the TVMS (Keep Awake, then reconnect) when telemetry stops. Off = let it sleep.
  void set_keep_awake(bool on) { this->keep_awake_ = on; }
  void set_pairing_conn_params(bool on) { this->pairing_conn_params_ = on; }
  // How often to ask the Display for its cached history logs (0 = never).
  void set_history_interval(uint32_t ms) { this->history_interval_ms_ = ms; }
#ifdef USE_TEXT_SENSOR
  // Multi-frame log rendered as "v1,v2,..." newest first. byte 0 of each frame is the frame
  // number; `per_frame` values of `value_bytes` each follow.
  void add_log_text_sensor(text_sensor::TextSensor *s, uint32_t pgn, uint8_t per_frame,
                           uint8_t value_bytes, uint8_t max_entries) {
    this->logs_.push_back({s, pgn, per_frame, value_bytes, std::vector<int32_t>(max_entries, -1), 0});
  }
  void set_active_faults_sensor(text_sensor::TextSensor *s) { this->faults_text_ = s; }
  // The last crash from the core dump in flash (see crash_report.h), published once at boot.
  void set_last_crash_sensor(text_sensor::TextSensor *s) { this->last_crash_text_ = s; }
#endif
#ifdef USE_BINARY_SENSOR
  void set_fault_active_sensor(binary_sensor::BinarySensor *s) { this->fault_active_ = s; }
#endif
  // Numeric sensors publish a changed value at most this often (switches/text stay instant).
  void set_min_publish_interval(uint32_t ms) { this->min_publish_ms_ = ms; }
  // Only accept `pgn` from node `addr`. Some PGNs are sent by several nodes with different
  // contents (e.g. load disconnect status from both the charger and the distribution box).
  void set_pgn_source(uint32_t pgn, uint8_t addr) { this->pgn_source_[pgn] = addr; }
  // BLE connection interval requested once streaming starts. ESPHome's client otherwise runs
  // ~7.5-11 ms, which with the Display's steady notifications starves Wi-Fi on the shared radio.
  void set_conn_interval(uint32_t ms) { this->conn_interval_ms_ = ms; }
  // Read the IO channel labels (names shown on the Display) once, the way the RedVision app
  // does; see label_read_step_(). Triggered by a button, never automatically.
  void read_channel_labels();
#ifdef USE_TEXT_SENSOR
  void set_labels_sensor(text_sensor::TextSensor *s) { this->labels_sensor_ = s; }
  void set_fixed_sensor(text_sensor::TextSensor *s) { this->fixed_sensor_ = s; }
  void set_circuits_sensor(text_sensor::TextSensor *s) { this->circuits_sensor_ = s; }
  void set_master_sensor(text_sensor::TextSensor *s) { this->master_sensor_ = s; }
  void set_locked_sensor(text_sensor::TextSensor *s) { this->locked_sensor_ = s; }
#endif

  // Link diagnostics, so HA history shows when and why the link dropped or the bond was lost.
#ifdef USE_TEXT_SENSOR
  void set_link_status_sensor(text_sensor::TextSensor *s) { this->link_status_text_ = s; }
  void set_last_disconnect_sensor(text_sensor::TextSensor *s) { this->last_disconnect_text_ = s; }
  void set_last_pairing_sensor(text_sensor::TextSensor *s) { this->last_pairing_text_ = s; }
#endif
#ifdef USE_BINARY_SENSOR
  void set_pairing_required_sensor(binary_sensor::BinarySensor *s) { this->pairing_required_ = s; }
  // On while the battery monitor is calibrating (it sends 250 in place of the state of charge).
  void set_battery_calibrating_sensor(binary_sensor::BinarySensor *s) { this->battery_calibrating_ = s; }
#endif
  void set_disconnects_sensor(sensor::Sensor *s) { this->disconnects_sensor_ = s; }
  void set_pairing_requests_sensor(sensor::Sensor *s) { this->pairing_requests_sensor_ = s; }

  // Optional activity LED: pulsed whenever BLE frames flow (e.g. the onboard
  // blue LED on GPIO2 of a standard esp32dev board).
  void set_status_led(GPIOPin *pin) { this->status_led_ = pin; }

  // Slots: switches and tanks that are not tied to an output when built. The unit reads the
  // RedVision layout (the channel labels), saves which outputs and sensor inputs of each IO
  // module are in use, and binds each slot to one at boot. Unused slots are hidden.
  // module/output/tank count from 0.
  void add_slot_switch(RedarcRbusSwitch *sw, uint8_t module, uint8_t output) {
    this->slot_switches_.push_back({sw, module, output});
  }
  void add_slot_tank(sensor::Sensor *s, uint8_t module, uint8_t tank) {
    this->slot_tanks_.push_back({s, module, tank});
  }
  // Brightness of a slot output, for lights on an output that dims. Hidden with its output.
  void add_slot_brightness(RedarcRbusBrightness *b, uint8_t module, uint8_t output) {
    this->slot_brightness_.push_back({b, module, output});
  }
  // The outputs marked dimmable on the page, as "48.17 49.12" (node.channel). Only those show a
  // brightness. A change is saved and the unit restarts, so Home Assistant sees the new set.
  void set_dimmable(const std::string &keys);
  // "Module 1 Output 6=48.17;..." for the page, from the saved layout ("" until one is saved).
  std::string channel_map() const;
  // "48=Rogue;36=Prime" for the page: the type of each IO module in the saved layout.
  std::string module_types() const;
  // Energy sensors of the slot outputs, for the load split (load_split.h).
  struct OutputEnergy {
    RedarcRbusSwitch *sw;
    uint8_t module;
    uint8_t output;
    sensor::Sensor *energy;
  };
  void add_output_energy(RedarcRbusSwitch *sw, uint8_t module, uint8_t output, sensor::Sensor *energy) {
    this->output_energy_.push_back({sw, module, output, energy});
  }
  const std::vector<OutputEnergy> &output_energy() const { return this->output_energy_; }
  // Groups of slot switches, as "48.16 48.17 ..." (node.channel). group_on: any of them on.
  // group_set: switches each one, back to back, as the display's own All Lights does.
  bool group_on(const std::string &keys);
  // Every output of the group group_on() last looked at is locked. Safe from any task.
  bool group_locked() const { return this->group_locked_.load(); }
  bool master_locked_(uint8_t node, uint8_t ch) const;
  // Switching this output on would be refused (see refuse_()).
  bool on_refused(uint8_t node, uint8_t ch) const;
  // This output switch or brightness is held off by the Master Switch. Safe from any task.
  bool entity_locked(const EntityBase *e) const;
  // Some output slot is locked or, in the first minute after connecting, not reported yet.
  bool outputs_held() const;
  // Has this output's module reported it since connecting?
  bool output_reported(uint8_t module, uint8_t output) const;
  // Its state as the module last reported it since connecting: 0 (off), 1 (on), or -1 if that isn't known.
  int8_t output_state(uint8_t module, uint8_t output) const;
  // Tells whether the first modules are still the ones they were. A new one goes after them.
  uint32_t layout_id(uint8_t modules) const;
  uint8_t layout_modules() const { return this->layout_.count; }
  // Are the names being read from the display, or about to change the outputs?
  bool reading_names() const;
  // While set the names aren't read again: that pauses the readings, and can change which output is which.
  void keep_layout(bool keep) { this->keep_layout_ = keep; }
  // Watches one output for its module's next report: watched() is then 0 (off) or 1 (on), and -1 until
  // it comes. Unlike the switch, this never shows a change that was only sent.
  void watch_output(uint8_t module, uint8_t output);
  int8_t watched() const { return this->watched_; }
  // Sends a switch's state to the page, the app and Home Assistant again, though it has not changed.
  static void resend_state(switch_::Switch *sw);
  // Master power on or off, for an admin on the page or an allowed phone in the app. False if nothing or not all was sent.
  bool set_master(bool on);
  // Whether every module set_master() last sent to reports the new state. Main loop only.
  bool master_confirmed();
  // Why master power can't be switched now ("not_connected", "storage_mode", "no_master"), or null.
  // Refreshed a few times a second. Safe from any task.
  const char *master_block() const { return this->master_block_.load(); }
  // "on", "off", "partly" when the modules differ, or "unknown". Safe from any task.
  const char *master_state() const { return this->master_state_.load(); }
  void group_set(const std::string &keys, bool on);
  // The outputs that are on now, as "48.16 50.17". Empty if none or before the layout is known.
  std::string on_keys() const;
  // Switches off every output that is on and not in `keep`, back to back.
  void all_off_except(const std::string &keys);
  // Whether the RedVision name of an output slot (both from 0) says it cycles by itself after
  // power reaches it: a fridge or freezer, whose compressor starts on its own and stops between
  // cycles.
  bool slot_cycles(uint8_t module, uint8_t output) const;

 protected:
  bool refuse_(const std::vector<uint8_t> &frame) const;
  bool master_sending_{false};  // only while set_master() sends
  std::vector<uint8_t> master_sent_;  // the modules set_master() last sent to
  bool master_want_{false};
  uint32_t master_sent_ms_{0};
  // After a quick change the other way: the modules whose last report may be from before it, so it
  // proves nothing until they report again.
  std::vector<uint8_t> master_stale_;
  std::atomic<const char *> master_block_{"not_connected"};
  std::atomic<const char *> master_state_{"unknown"};
  const char *master_targets_(std::vector<uint8_t> &nodes) const;
  void refresh_master_();
  std::atomic<bool> group_locked_{false};
  struct SlotLayout {
    uint8_t version;
    uint8_t count;                               // IO modules in use
    uint8_t node[SLOT_MODULES];                  // node addresses, in the order first found
    uint8_t type[SLOT_MODULES];                  // device type from its identity, 0 if not heard
    uint8_t out_ch[SLOT_MODULES][SLOT_OUTPUTS];  // IO channel of each output slot, 0 = not in use
    uint8_t tank_ch[SLOT_MODULES][SLOT_TANKS];   // IO channel of each tank slot, 0 = not in use
  };
  // The layout as saved before modules had types: Rogue channels only.
  struct SlotLayoutV1 {
    uint8_t version;
    uint8_t count;
    uint8_t rogue[4];
    uint16_t outputs[4];  // bit i = channel 12 + i
    uint8_t tanks[4];     // bit i = channel 9 + i
  };
  // IO channel of a slot from the saved layout, 0 when the slot is not in use.
  uint8_t out_channel_(uint8_t module, uint8_t output) const;
  uint8_t tank_channel_(uint8_t module, uint8_t tank) const;
  struct SlotSwitch {
    RedarcRbusSwitch *sw;
    uint8_t module;
    uint8_t output;
  };
  struct SlotTank {
    sensor::Sensor *sensor;
    uint8_t module;
    uint8_t tank;
  };
  struct SlotBrightness {
    RedarcRbusBrightness *b;
    uint8_t module;
    uint8_t output;
  };
  std::vector<SlotBrightness> slot_brightness_;
  struct Dimmable {
    char keys[256];
  };
  ESPPreferenceObject dimmable_pref_;
  bool has_slots_() const { return !this->slot_switches_.empty() || !this->slot_tanks_.empty(); }
  void setup_slots_();
  void save_layout_from_labels_();
  std::vector<SlotSwitch> slot_switches_;
  std::vector<OutputEnergy> output_energy_;
  std::vector<SlotTank> slot_tanks_;
  SlotLayout layout_{};
  bool layout_valid_{false};
  ESPPreferenceObject layout_pref_;
  // The RedVision names of the outputs and tanks in use ("48.15=Ceiling Lights; ..."), kept so the
  // page has them straight after a restart, before the next name read.
  struct SlotNames {
    char text[1536];
  };
  ESPPreferenceObject names_pref_;
  void save_slot_names_(const std::string &names);
  uint8_t layout_reads_{0};    // layout reads tried without finding anything
  uint32_t layout_read_at_{0};  // when to read the layout if none is saved (0 = not yet planned)

  void configure_security_();
  void start_notify_();
  void handle_frame_(const uint8_t *data, uint16_t len);
  bool is_our_peer_(const uint8_t *bda);
  void blink_activity_();  // pulse the status LED on BLE traffic
  static bool field_raw_(const FieldSpec &f, uint64_t payload, uint32_t &raw);
  static bool field_value_(const FieldSpec &f, uint64_t payload, float &value);
  void publish_power_(sensor::Sensor *s, PublishGate &gate, uint64_t payload, uint32_t now);
  void publish_time_remaining_(uint64_t payload, uint32_t now);
  void set_coex_prefer_bt_(bool prefer_bt);

  struct SensorBinding {
    sensor::Sensor *sensor;
    FieldSpec field;
    PublishGate gate;
    int16_t source;  // node address the value must come from, -1 = any node
  };
  std::vector<SensorBinding> sensors_;
#ifdef USE_BINARY_SENSOR
  struct BinarySensorBinding {
    binary_sensor::BinarySensor *sensor;
    FieldSpec field;
    PublishGate gate;
  };
  std::vector<BinarySensorBinding> binary_sensors_;
#endif
#ifdef USE_TEXT_SENSOR
  struct TextSensorBinding {
    text_sensor::TextSensor *sensor;
    FieldSpec field;
    std::vector<std::string> names;
    PublishGate gate;
  };
  std::vector<TextSensorBinding> text_sensors_;
#endif
  struct ListenerBinding {
    RawListener *listener;
    FieldSpec field;
    int16_t source;  // -1 = any node
  };
  std::vector<ListenerBinding> listeners_;
  std::map<uint32_t, uint8_t> source_addr_;  // PGN -> node address that sends it
  std::map<uint32_t, uint8_t> pgn_source_;   // PGN -> only node accepted for entities
  uint32_t min_publish_ms_{5000};

  // Keep-awake watchdog: re-wake the system when the stream goes quiet.
  void keep_awake_check_(uint32_t now);
  bool keep_awake_{true};
  bool pairing_conn_params_{true};
  uint32_t last_frame_ms_{0};
  uint32_t last_wake_ms_{0};
  uint8_t wake_tries_{0};

  // History logs: cached reads served by the Display ("request to read", see request_history_()).
  void request_history_();
  uint32_t history_interval_ms_{15 * 60 * 1000};
  uint32_t history_next_ms_{0};
  size_t history_idx_{0};
  uint32_t history_last_tx_ms_{0};
  bool history_sending_{false};
#ifdef USE_TEXT_SENSOR
  struct LogBinding {
    text_sensor::TextSensor *sensor;
    uint32_t pgn;
    uint8_t per_frame;
    uint8_t value_bytes;
    std::vector<int32_t> values;  // -1 = not available
    uint32_t dirty_ms;
  };
  std::vector<LogBinding> logs_;
  void handle_log_(uint32_t pgn, const uint8_t *pay, uint32_t now);
  void publish_logs_(uint32_t now);
#endif

  // Faults: active (node, code) -> flags, from Error Message frames.
  void handle_fault_(uint8_t src, const uint8_t *pay);
  void publish_faults_();
  std::map<uint32_t, uint16_t> active_faults_;
#ifdef USE_TEXT_SENSOR
  text_sensor::TextSensor *faults_text_{nullptr};
  text_sensor::TextSensor *last_crash_text_{nullptr};
#endif
#ifdef USE_BINARY_SENSOR
  binary_sensor::BinarySensor *fault_active_{nullptr};
#endif

  // IO channel label read (button-triggered).
  enum class LabelPhase { IDLE, FILTERING, COLLECTING, RESTORING };
  void label_read_step_(uint32_t now);
  void handle_label_(uint8_t src, const uint8_t *pay);
  void publish_labels_();
  // (node << 8 | channel) -> chunk -> text. Every IO node (e.g. each Rogue) numbers its own
  // channels, so labels are kept per node.
  std::map<uint16_t, std::map<uint8_t, std::string>> labels_;
  LabelPhase label_phase_{LabelPhase::IDLE};
  size_t label_idx_{0};
  std::vector<uint8_t> label_dests_;  // IO nodes asked for their labels
  size_t label_req_idx_{0};
  uint32_t label_until_{0};
#ifdef USE_TEXT_SENSOR
  text_sensor::TextSensor *labels_sensor_{nullptr};
  text_sensor::TextSensor *fixed_sensor_{nullptr};
  text_sensor::TextSensor *circuits_sensor_{nullptr};
  text_sensor::TextSensor *master_sensor_{nullptr};
  text_sensor::TextSensor *locked_sensor_{nullptr};
  void publish_circuits_();
  void publish_master_();
  void update_master_();
  void publish_locked_();
  bool held_by_logic_(uint16_t key, uint8_t origin) const;
  void update_locks_();
  uint8_t master_channel_(uint8_t node) const;
  bool io_heard_now_(uint8_t node, uint8_t ch) const;
  uint32_t connected_ms_{0};     // when the display connection last became ready
  std::set<uint16_t> io_heard_;  // (node<<8|first channel) of the IO status frames since connecting
  std::map<uint16_t, uint8_t> origins_;  // (node<<8|channel) -> origin from Digital IO Status
  std::map<uint16_t, uint8_t> io_states_;  // (node<<8|channel) -> state bits (0 off, 1 on)
  // Channels RedVision logic holds (origin 5) -> the state it holds them in, plus LOGIC_ON_SWITCH
  // when it took over from normal control (origin 0).
  std::map<uint16_t, uint8_t> logic_seen_;
  static const uint8_t LOGIC_ON_SWITCH = 0x80;
  void publish_fixed_();
#endif

  sensor::Sensor *battery_power_sensor_{nullptr};
  sensor::Sensor *solar_power_sensor_{nullptr};
  sensor::Sensor *time_remaining_sensor_{nullptr};
  PublishGate time_remaining_gate_;
#ifdef USE_TEXT_SENSOR
  text_sensor::TextSensor *time_remaining_text_{nullptr};
#endif
  bool balance_coex_{true};
  PublishGate battery_power_gate_;
  PublishGate solar_power_gate_;

  GPIOPin *status_led_{nullptr};
  uint32_t led_off_at_{0};

  sensor::Sensor *rssi_sensor_{nullptr};
  uint32_t rssi_interval_ms_{60000};
  uint32_t conn_interval_ms_{0};
  void request_conn_interval_();
  uint32_t last_rssi_ms_{0};

  // Link diagnostics.
  void set_link_status_(const char *status);
  void set_pairing_required_(bool on);
  bool esp_has_bond_();
  std::string link_status_;
  uint32_t connected_at_ms_{0};
  bool paired_this_conn_{false};  // a passkey was requested on the current connection

  // Connection gate: without a stored bond, stay off the Display until a code is entered (then
  // answer its passkey request at once); back off after repeated failed connects. Hammering the
  // Display with doomed pairing attempts kept it refusing us.
  void update_gate_(uint32_t now);
  bool code_fresh_(uint32_t now) const {
    return this->last_passkey_set_ms_ != 0 && now - this->last_passkey_set_ms_ < PASSKEY_FRESH_MS;
  }
  static const uint32_t PASSKEY_FRESH_MS = 30000;
  bool link_up_{false};          // BLE connection open (OPEN .. DISCONNECT)
  uint32_t changes_{0};
  bool has_streamed_{false};     // a frame has arrived since start-up
  uint32_t failed_connects_{0};  // connections since start-up that failed, or hung, before streaming
  uint32_t stalled_ms_{0};       // when this connection opened, or last counted as one
  bool stalled_{false};          // this connection has counted as one
  bool passkey_asked_{false};    // the Display asked for a passkey on this connection
  bool reached_stream_{false};   // current connection got as far as streaming
  bool esp_bonded_{false};       // cached esp_has_bond_()
  bool gate_open_{true};
  bool wanted_{true};       // see set_wanted()
  bool asked_{true};        // what it was last told
  bool held_link_{false};   // see hold_link()
  bool keep_layout_{false};
  bool layout_restart_{false};
  uint8_t watch_node_{0};   // see watch_output()
  uint8_t watch_ch_{0};
  int8_t watched_{-1};
  bool lean_said_{false};   // told the page this start is only for an update
  uint8_t fail_streak_{0};       // consecutive connections that never reached streaming
  uint32_t backoff_until_{0};
  uint32_t last_gate_ms_{0};
  uint32_t pair_window_until_{0};  // Pair Now: connect without a code so the Display shows one
  static const uint32_t PAIR_WINDOW_MS = 60000;
  uint32_t disconnects_{0};
  uint32_t pairing_requests_{0};
#ifdef USE_TEXT_SENSOR
  text_sensor::TextSensor *link_status_text_{nullptr};
  text_sensor::TextSensor *last_disconnect_text_{nullptr};
  text_sensor::TextSensor *last_pairing_text_{nullptr};
#endif
#ifdef USE_BINARY_SENSOR
  binary_sensor::BinarySensor *pairing_required_{nullptr};
  binary_sensor::BinarySensor *battery_calibrating_{nullptr};
#endif
  std::vector<AckListener *> ack_listeners_;
  sensor::Sensor *disconnects_sensor_{nullptr};
  sensor::Sensor *pairing_requests_sensor_{nullptr};

  uint32_t passkey_{0};
  bool have_passkey_{false};
  uint32_t last_passkey_set_ms_{0};
  bool setup_done_{false};          // set_passkey() calls before this are the YAML default
  bool passkey_pending_{false};     // Display is waiting for us to supply a passkey
  esp_bd_addr_t pending_bda_{};     // peer that issued the pending passkey request
  std::set<uint32_t> seen_pgns_;    // which R-Bus PGNs have streamed (logged once each)
  // IO nodes that send Digital IO Status (each Rogue), and the last status logged for each
  // (node << 8 | first channel; analog status keys have bit 15 set).
  std::map<uint16_t, uint64_t> io_status_seen_;
  // Device type each node gives in its identity broadcast (DGN 0x1F404): 0x16 Rogue, 0x0E TVMS1280.
  std::map<uint8_t, uint8_t> device_type_;
  std::map<uint32_t, uint64_t> level_seen_;  // PGN 130322 / 130324 per node and channel

  uint16_t notify_handle_{0};  // char 8001 value handle
  uint16_t write_handle_{0};   // char 8002 value handle
  bool have_handles_{false};
  bool bonded_{false};
  bool notify_started_{false};

  // Replay of the filter-enrollment writes the RedVision app sends to char 8002.
  bool sending_filters_{false};
  size_t filter_idx_{0};
  uint32_t last_write_ms_{0};
};

// After a command, ignore contradicting read-back for this long: the node reports the new
// state a few seconds later (≈5 s observed), and stale frames would otherwise flip the UI back.
static const uint32_t COMMAND_HOLD_MS = 10000;

// Turns a REDARC output on/off. Two modes:
//  - channel: sends "set parameter" SPN 203 (Digital IO State) for that IO channel, like the
//    app's control screen, and reports the real state from Digital IO Status (PGN 130304).
//  - on_frame/off_frame: replays captured raw frames; state is assumed.
class RedarcRbusSwitch : public switch_::Switch, public Component, public RawListener {
 public:
  void set_parent(RedarcRbus *parent) { this->parent_ = parent; }
  void set_on_frame(const std::vector<uint8_t> &f) { this->on_frame_ = f; }
  void set_off_frame(const std::vector<uint8_t> &f) { this->off_frame_ = f; }
  void set_channel(uint8_t channel) { this->channel_ = channel; }
  void set_node_address(uint8_t addr) { this->node_address_ = addr; }
  void dump_config() override;
  bool assumed_state() override { return this->channel_ == 0; }
  void on_raw(uint32_t raw) override;
  std::atomic<bool> locked{false};  // held off by the Master Switch, for the web server's task

 protected:
  void write_state(bool state) override;

  RedarcRbus *parent_{nullptr};
  std::vector<uint8_t> on_frame_;  // (a slot not in use has no channel and no frames: it ignores writes)
  std::vector<uint8_t> off_frame_;
  uint8_t channel_{0};
  int16_t node_address_{-1};  // -1 = learn from the node that sends PGN 130304
  bool commanded_{false};
  uint32_t hold_until_{0};
};

#ifdef USE_NUMBER
// Brightness of a dimmable output, 1-100 %. Sets SPN 346 for the IO channel, which the Rogue
// applies at once (the display's press-and-hold ramps instead), and follows the level the Rogue
// reports in PGN 130322. An output that is off reports 0: the last level is kept for when it
// comes back on. A Rogue that cannot dim rejects the set, and the level falls back to the report.
class RedarcRbusBrightness : public number::Number, public RawListener {
 public:
  void set_parent(RedarcRbus *parent) { this->parent_ = parent; }
  void bind(uint8_t node, uint8_t channel) {
    this->node_ = node;
    this->channel_ = channel;
  }
  void on_raw(uint32_t raw) override;
  std::atomic<bool> locked{false};  // as RedarcRbusSwitch

 protected:
  void control(float value) override;

  RedarcRbus *parent_{nullptr};
  uint8_t node_{0};
  uint8_t channel_{0};  // 0 = a slot not in use
  uint8_t commanded_{0};
  uint32_t hold_until_{0};
};
#endif

#ifdef USE_SELECT
// A select whose options map 1:1 to raw values of an R-Bus setting (option index = value).
// Writes "set parameter" (index 0) to the owning node and follows the streamed read-back.
class RedarcRbusSelect : public select::Select, public Component, public RawListener {
 public:
  void set_parent(RedarcRbus *parent) { this->parent_ = parent; }
  void set_spn(uint16_t spn) { this->spn_ = spn; }
  void set_index(uint8_t index) { this->index_ = index; }
  // Destination: the node that sends `pgn`, or `fallback` until it has been seen.
  // pgn = 0 means always use `fallback` (e.g. broadcast).
  void set_destination(uint32_t pgn, uint8_t fallback) {
    this->dest_pgn_ = pgn;
    this->dest_fallback_ = fallback;
  }
  void dump_config() override;
  void on_raw(uint32_t raw) override;

 protected:
  void control(size_t index) override;

  RedarcRbus *parent_{nullptr};
  uint16_t spn_{0};
  uint8_t index_{0};
  uint32_t dest_pgn_{0};
  uint8_t dest_fallback_{RBUS_BROADCAST};
  size_t commanded_{0};
  uint32_t hold_until_{0};
};
#endif

// Shared by the settings below: where a "parameter set" goes and how its reply is tracked.
// A setting with no streamed read-back keeps the last value the system accepted (saved across
// restarts), and is unknown until one has been set here. A value no node accepts within 3 s is
// dropped and the entity falls back to what it showed before.
class SettingTarget {
 public:
  void set_parent(RedarcRbus *parent) { this->parent_ = parent; }
  void set_spn(uint16_t spn) { this->spn_ = spn; }
  void set_index(uint8_t index) { this->index_ = index; }
  void set_destination(uint32_t pgn, uint8_t fallback) {
    this->dest_pgn_ = pgn;
    this->dest_fallback_ = fallback;
  }

 protected:
  bool send_(uint16_t spn, uint32_t raw);
  RedarcRbus *parent_{nullptr};
  uint16_t spn_{0};
  uint8_t index_{0};
  uint32_t dest_pgn_{0};
  uint8_t dest_fallback_{RBUS_BROADCAST};
  bool pending_{false};
  uint32_t pending_until_{0};
};

#ifdef USE_NUMBER
// A number setting: value x scale = the raw value sent. With a read-back it follows what the
// system streams; without one see SettingTarget.
class RedarcRbusSetting : public number::Number, public Component, public RawListener, public AckListener,
                          public SettingTarget {
 public:
  void set_scale(float scale) { this->scale_ = scale; }
  void set_readback(bool on) { this->readback_ = on; }
  void setup() override;
  void loop() override;
  void dump_config() override;
  void on_raw(uint32_t raw) override;
  void on_ack(uint8_t src, uint16_t spn, uint8_t index, uint8_t status) override;
  // Send a value without making it this setting's own (the storage profile uses this).
  void apply(float value) { this->send_value_(value, false); }
  // While held, changes are kept for later and not sent (the storage profile holds the AC limit).
  void set_held(bool held) { this->held_ = held; }
  bool is_held() const { return this->held_; }

 protected:
  void control(float value) override;
  void send_value_(float value, bool remember);
  float scale_{1.0f};
  bool readback_{false};
  bool held_{false};
  float pending_value_{NAN};
  float previous_value_{NAN};
  bool pending_remember_{false};
  uint32_t hold_until_{0};
  ESPPreferenceObject pref_;
};
#endif

#ifdef USE_SELECT
// A setting whose options are its raw values (option index = value), with no read-back: blank
// until set here, then the last value the system accepted. Night mode on/off uses it.
class RedarcRbusSettingSelect : public select::Select, public Component, public AckListener, public SettingTarget {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  void on_ack(uint8_t src, uint16_t spn, uint8_t index, uint8_t status) override;

 protected:
  void control(size_t index) override;
  uint8_t pending_index_{0};
  ESPPreferenceObject pref_;
};
#endif

#ifdef USE_DATETIME_TIME
// A time of day set as two parameters: the hour to `spn`, then the minute to `spn` + 1. Kept only
// once both are accepted.
class RedarcRbusSettingTime : public datetime::TimeEntity, public Component, public AckListener,
                              public SettingTarget {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  void on_ack(uint8_t src, uint16_t spn, uint8_t index, uint8_t status) override;

 protected:
  void control(const datetime::TimeCall &call) override;
  uint8_t pending_hour_{0};
  uint8_t pending_minute_{0};
  uint8_t acked_{0};  // bit 0: hour accepted, bit 1: minute
  ESPPreferenceObject pref_;
};
#endif

#ifdef USE_BUTTON
// A button that sends one fixed "set parameter" (e.g. sync battery SoC to 100 %).
class RedarcRbusButton : public button::Button, public Component {
 public:
  void set_parent(RedarcRbus *parent) { this->parent_ = parent; }
  void set_parameter(uint16_t spn, uint8_t index, uint32_t value) {
    this->spn_ = spn;
    this->index_ = index;
    this->value_ = value;
  }
  void set_destination(uint32_t pgn, uint8_t fallback) {
    this->dest_pgn_ = pgn;
    this->dest_fallback_ = fallback;
  }
  void set_read_labels(bool on) { this->read_labels_ = on; }
  void dump_config() override;

 protected:
  void press_action() override;
  bool read_labels_{false};

  RedarcRbus *parent_{nullptr};
  uint16_t spn_{0};
  uint8_t index_{0};
  uint32_t value_{0};
  uint32_t dest_pgn_{0};
  uint8_t dest_fallback_{RBUS_BROADCAST};
};
#endif

}  // namespace redarc_rbus
}  // namespace esphome

#include "load_split.h"  // after the hub, which it uses

#endif  // USE_ESP32
