import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import pins
from esphome.components import ble_client, sensor, text_sensor
from esphome.const import CONF_ID, ENTITY_CATEGORY_DIAGNOSTIC, STATE_CLASS_MEASUREMENT
from esphome.core import CORE
import esphome.final_validate as fv
from esphome.components.esp32 import add_idf_sdkconfig_option

from . import RedarcRbus, redarc_rbus_ns, zigbee_filter

CODEOWNERS = ["@duarte-hub"]
DEPENDENCIES = ["ble_client", "esp32_ble"]

CONF_PASSKEY = "passkey"
CONF_STATUS_LED = "status_led"
CONF_RSSI = "rssi"
CONF_RSSI_UPDATE_INTERVAL = "rssi_update_interval"
CONF_CONNECTION_INTERVAL = "connection_interval"
CONF_MIN_PUBLISH_INTERVAL = "min_publish_interval"
CONF_HISTORY_INTERVAL = "history_interval"
CONF_KEEP_AWAKE = "keep_awake"
CONF_PAIRING_CONN_PARAMS = "pairing_connection_params"
CONF_BALANCE_COEXISTENCE = "balance_coexistence"
CONF_TIME_REMAINING = "time_remaining"
CONF_LOAD_DISCONNECT_NODE = "load_disconnect_node"
CONF_BATTERY_POWER = "battery_power"
CONF_SOLAR_POWER = "solar_power"
CONF_ANALOG_CHANNELS = "analog_channels"
CONF_TANK_SLOTS = "tank_slots"
CONF_CHANNEL = "channel"
CONF_DISCONNECTS = "disconnects"
CONF_PAIRING_REQUESTS = "pairing_requests"
CONF_LOAD_SPLIT = "load_split"
CONF_VOLTAGE_ID = "voltage_id"
CONF_LOAD_POWER = "load_power"
CONF_LOAD_ENERGY = "load_energy"
CONF_MIXED_POWER = "mixed_power"
CONF_MIXED_ENERGY = "mixed_energy"
CONF_SPLIT = "split"
CONF_ALWAYS_ON_CURRENT = "always_on_current"
CONF_ALWAYS_ON_ITEMS = "always_on_items"
CONF_OTHER_ITEMS = "other_items"
CONF_MODULE_LOADS = "module_loads"
CONF_BATTERY_POWER_ID = "battery_power_id"
CONF_BATTERY_CHARGE_ENERGY = "battery_charge_energy"
CONF_BATTERY_DISCHARGE_ENERGY = "battery_discharge_energy"
CONF_CAR_VOLTAGE_ID = "car_voltage_id"
CONF_CAR_CURRENT_ID = "car_current_id"
CONF_CAR_POWER = "car_power"
CONF_CAR_ENERGY = "car_energy"
CONF_MAINS_VOLTAGE_ID = "mains_voltage_id"
CONF_MAINS_CURRENT_ID = "mains_current_id"
CONF_MAINS_POWER = "mains_power"
CONF_MAINS_ENERGY = "mains_energy"

LoadSplit = redarc_rbus_ns.class_("LoadSplit", cg.Component)


def _power():
    return sensor.sensor_schema(unit_of_measurement="W", accuracy_decimals=0, device_class="power",
                                state_class=STATE_CLASS_MEASUREMENT)


def _energy():
    return sensor.sensor_schema(unit_of_measurement="Wh", accuracy_decimals=0, device_class="energy",
                                state_class="total_increasing")

# R-Bus fields, from the RedVision app's generated PGN catalogue (see pgn_table.md in the
# research repo). Each: (pgn, start byte, start bit, bits, offset, scale) then entity defaults
# (unit, device_class, accuracy_decimals, entity_category). Value = (raw + offset) * scale.
# Device class / unit strings are literals: some esphome.const names are missing on older releases.
_I32 = dict(bits=32, offset=-1000000, scale=0.001)  # signed current, mA with 1e6 bias
_MV = dict(bits=16, offset=0, scale=0.001)  # millivolts
_AVG_A = dict(bits=16, offset=-10000, scale=0.1)  # averaged current, 0.1 A with 1e4 bias


def _f(pgn, byte, bit=0, bits=8, offset=0, scale=1.0, unit=None, dc=None, dec=0, diag=False,
       icon=None, mux=-1, sc="measurement"):
    return dict(pgn=pgn, byte=byte, bit=bit, bits=bits, offset=offset, scale=scale,
                unit=unit, dc=dc, dec=dec, diag=diag, icon=icon, mux=mux, sc=sc)


FIELDS = {
    # Battery Charge Status (127236)
    "state_of_charge": _f(127236, 0, unit="%", dc="battery"),
    "state_of_health": _f(127236, 1, unit="%", icon="mdi:battery-heart-variant"),
    # Battery Sensor Measurements (127234)
    "voltage": _f(127234, 4, **_MV, unit="V", dc="voltage", dec=3),
    "current": _f(127234, 0, **_I32, unit="A", dc="current", dec=2),
    "temperature": _f(127234, 6, offset=-60, unit="°C", dc="temperature"),
    # Battery Sensor Measurements - Averaged (127616)
    "load_current": _f(127616, 4, **_AVG_A, unit="A", dc="current", dec=1),
    # Charger inputs / output (127492 AC, 127494 DC, 127496 solar, 127498 output)
    "ac_input_voltage": _f(127492, 4, bits=16, unit="V", dc="voltage"),
    "ac_input_current": _f(127492, 0, **_I32, unit="A", dc="current", dec=2),
    "dc_input_voltage": _f(127494, 4, **_MV, unit="V", dc="voltage", dec=2),
    "dc_input_current": _f(127494, 0, **_I32, unit="A", dc="current", dec=2),
    "solar_voltage": _f(127496, 4, **_MV, unit="V", dc="voltage", dec=2),
    "solar_current": _f(127496, 0, **_I32, unit="A", dc="current", dec=2),
    "charger_output_voltage": _f(127498, 4, **_MV, unit="V", dc="voltage", dec=2),
    "charger_output_current": _f(127498, 0, **_I32, unit="A", dc="current", dec=2),
    # Inverter Status (130288); power field is kW x 0.001, i.e. raw watts
    "inverter_output_voltage": _f(130288, 2, bits=16, unit="V", dc="voltage"),
    "inverter_power": _f(130288, 4, bits=16, unit="W", dc="power"),
    # Alarm / load-disconnect set-points (127242, 127240)
    "low_battery_soc_setpoint": _f(127242, 1, unit="%", diag=True),
    "low_battery_voltage_setpoint": _f(127242, 2, **_MV, unit="V", dc="voltage", dec=2, diag=True),
    "load_disconnect_voltage_off": _f(127240, 1, **_MV, unit="V", dc="voltage", dec=2, diag=True),
    "load_disconnect_voltage_on": _f(127240, 3, **_MV, unit="V", dc="voltage", dec=2, diag=True),
    "load_disconnect_soc_off": _f(127240, 5, unit="%", diag=True),
    "load_disconnect_soc_on": _f(127240, 6, unit="%", diag=True),
    # Battery / charger configuration (127232, 128008)
    "battery_capacity": _f(127232, 1, bits=16, unit="Ah", diag=True, icon="mdi:battery"),
    "battery_max_charge_current": _f(127232, 4, unit="A", dc="current", diag=True),
    "charger_max_output_current": _f(128008, 0, bits=16, scale=0.1, unit="A", dc="current",
                                     dec=1, diag=True),
    # Logs: byte 0 = frame number, newest entry first. Frame 0 entry 1 of the daily solar log
    # grows during the day (today); the daily SoC min/max entry 1 did not move while SoC fell,
    # so it is the last completed day.
    "solar_energy_today": _f(130262, 1, bits=16, mux=0, unit="Wh", dc="energy",
                             sc="total_increasing"),
    "solar_energy_yesterday": _f(130262, 3, bits=16, mux=0, unit="Wh", dc="energy", sc=None),
    "soc_min_last_day": _f(130258, 1, mux=0, unit="%", dc="battery", sc=None),
    "soc_max_last_day": _f(130260, 1, mux=0, unit="%", dc="battery", sc=None),
}


def _field_schema(f):
    kw = dict(accuracy_decimals=f["dec"])
    if f["unit"]:
        kw["unit_of_measurement"] = f["unit"]
    if f["dc"]:
        kw["device_class"] = f["dc"]
    if f["icon"]:
        kw["icon"] = f["icon"]
    if f["diag"]:
        kw["entity_category"] = "diagnostic"
    elif f["sc"]:
        kw["state_class"] = f["sc"]
    return sensor.sensor_schema(**kw)


CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(RedarcRbus),
            # 6-digit passkey shown on the Display's Settings -> Bluetooth screen.
            cv.Optional(CONF_PASSKEY): cv.int_range(min=0, max=999999),
            # Optional activity LED, pulsed while BLE frames flow (e.g. onboard GPIO2).
            cv.Optional(CONF_STATUS_LED): pins.gpio_output_pin_schema,
            **{cv.Optional(key): _field_schema(f) for key, f in FIELDS.items()},
            # Derived from V x I in the same frame; negative battery power = discharging.
            cv.Optional(CONF_BATTERY_POWER): sensor.sensor_schema(
                unit_of_measurement="W",
                accuracy_decimals=1,
                device_class="power",
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            # Raw analog IO channel values (tank levels, sense voltages). Channels number on from
            # the digital IO channels (17+ on a TVMS); units depend on the channel, so add
            # unit_of_measurement / filters yourself.
            cv.Optional(CONF_ANALOG_CHANNELS): cv.ensure_list(
                sensor.sensor_schema(accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT).extend(
                    {
                        cv.Required(CONF_CHANNEL): cv.int_range(min=1, max=250),
                        # R-Bus address of the node that owns the channel. Needed when several
                        # nodes (e.g. three Rogues) each number their own channels.
                        cv.Optional("node_address"): cv.hex_int_range(min=0, max=0xFD),
                    }
                )
            ),
            # Tank inputs not tied to a channel when built: sensor input `tank` of the Nth IO
            # module in the order found, bound at boot from the saved RedVision layout (see the
            # switch `slot` option). Hidden while that input is not in use.
            cv.Optional(CONF_TANK_SLOTS): cv.ensure_list(
                sensor.sensor_schema(
                    unit_of_measurement="%", accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT
                ).extend(
                    {
                        cv.Required("module"): cv.int_range(min=1, max=4),
                        cv.Required("tank"): cv.int_range(min=1, max=6),
                    }
                )
            ),
            # Minutes to full (+) / flat (-). Unknown when full or beyond 28 days, like the app
            # (the battery monitor caps it at ~35 days when the current is near zero).
            cv.Optional(CONF_TIME_REMAINING): sensor.sensor_schema(
                unit_of_measurement="min",
                accuracy_decimals=0,
                icon="mdi:timer-sand",
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_SOLAR_POWER): sensor.sensor_schema(
                unit_of_measurement="W",
                accuracy_decimals=1,
                device_class="power",
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_RSSI): sensor.sensor_schema(
                unit_of_measurement="dBm",
                accuracy_decimals=0,
                device_class="signal_strength",
                state_class=STATE_CLASS_MEASUREMENT,
                entity_category="diagnostic",
            ),
            # Link diagnostics: BLE disconnects / passkey requests since the ESP booted.
            **{
                cv.Optional(key): sensor.sensor_schema(
                    accuracy_decimals=0, icon=icon, entity_category="diagnostic",
                    state_class="total_increasing",
                )
                for key, icon in ((CONF_DISCONNECTS, "mdi:bluetooth-off"),
                                  (CONF_PAIRING_REQUESTS, "mdi:key-wireless"))
            },
            # How often to poll connection RSSI (set 0s to disable polling).
            cv.Optional(
                CONF_RSSI_UPDATE_INTERVAL, default="60s"
            ): cv.positive_time_period_milliseconds,
            # Experimental: BLE connection interval to request once streaming (0ms = leave as
            # negotiated). Meant to leave the shared radio to Wi-Fi, but 75ms stopped telemetry on
            # a DISP4300, so it is off by default.
            # Changed sensor values go to HA at most this often (0s = every change).
            # Splits the load current between the IO module outputs by learning each one's draw when it
            # switches, and adds up energy for the Energy dashboard (see load_split.h). The
            # outputs' own energy sensors are on their switches.
            cv.Optional(CONF_LOAD_SPLIT): cv.Schema(
                {
                    cv.GenerateID(): cv.declare_id(LoadSplit),
                    cv.Required(CONF_VOLTAGE_ID): cv.use_id(sensor.Sensor),
                    cv.Optional(CONF_LOAD_POWER): _power(),
                    cv.Optional(CONF_LOAD_ENERGY): _energy(),
                    cv.Optional(CONF_MIXED_POWER): _power(),
                    cv.Optional(CONF_MIXED_ENERGY): _energy(),
                    # The finished split, for the page and the apps (see split_text_ in load_split.cpp).
                    cv.Optional(CONF_SPLIT): text_sensor.text_sensor_schema(
                        entity_category=ENTITY_CATEGORY_DIAGNOSTIC
                    ),
                    # What it has learned and measured, for Home Assistant (see show_figures_).
                    cv.Optional(CONF_ALWAYS_ON_CURRENT): sensor.sensor_schema(
                        unit_of_measurement="A",
                        accuracy_decimals=2,
                        device_class="current",
                        state_class=STATE_CLASS_MEASUREMENT,
                    ),
                    cv.Optional(CONF_ALWAYS_ON_ITEMS): text_sensor.text_sensor_schema(
                        entity_category=ENTITY_CATEGORY_DIAGNOSTIC
                    ),
                    cv.Optional(CONF_OTHER_ITEMS): text_sensor.text_sensor_schema(
                        entity_category=ENTITY_CATEGORY_DIAGNOSTIC
                    ),
                    cv.Optional(CONF_MODULE_LOADS): cv.All(
                        cv.ensure_list(
                            text_sensor.text_sensor_schema(entity_category=ENTITY_CATEGORY_DIAGNOSTIC)
                        ),
                        cv.Length(max=4),
                    ),
                    # Energy into and out of the battery, from its power.
                    cv.Inclusive(CONF_BATTERY_POWER_ID, "battery"): cv.use_id(sensor.Sensor),
                    cv.Inclusive(CONF_BATTERY_CHARGE_ENERGY, "battery"): _energy(),
                    cv.Inclusive(CONF_BATTERY_DISCHARGE_ENERGY, "battery"): _energy(),
                    # Energy in from the car (DC-DC) and mains chargers, from their volts and amps.
                    cv.Inclusive(CONF_CAR_VOLTAGE_ID, "car"): cv.use_id(sensor.Sensor),
                    cv.Inclusive(CONF_CAR_CURRENT_ID, "car"): cv.use_id(sensor.Sensor),
                    cv.Optional(CONF_CAR_POWER): _power(),
                    cv.Optional(CONF_CAR_ENERGY): _energy(),
                    cv.Inclusive(CONF_MAINS_VOLTAGE_ID, "mains"): cv.use_id(sensor.Sensor),
                    cv.Inclusive(CONF_MAINS_CURRENT_ID, "mains"): cv.use_id(sensor.Sensor),
                    cv.Optional(CONF_MAINS_POWER): _power(),
                    cv.Optional(CONF_MAINS_ENERGY): _energy(),
                }
            ).extend(cv.COMPONENT_SCHEMA),
            cv.Optional(CONF_MIN_PUBLISH_INTERVAL, default="5s"): cv.positive_time_period_milliseconds,
            # How often to read the Display's cached history logs (SoC / solar). Feeds the
            # *_log text sensors and solar_energy_* / soc_*_last_day. 0s = never.
            cv.Optional(CONF_HISTORY_INTERVAL, default="15min"): cv.positive_time_period_milliseconds,
            # Re-wake the TVMS when telemetry stops (it sleeps and stops streaming while the
            # BLE link stays up). Keeps it awake, so it uses a little more battery. false = allow sleep.
            cv.Optional(CONF_KEEP_AWAKE, default=True): cv.boolean,
            # Switch the radio from "prefer Bluetooth" back to balanced once streaming, so Wi-Fi
            # (the HA API) is not starved by the always-open BLE link.
            cv.Optional(CONF_BALANCE_COEXISTENCE, default=True): cv.boolean,
            # Before pairing, ask the Display for the app's link timing (30 ms, 6 s timeout).
            # Needed on the ESP32-C6; on the ESP32-C5 the link drops when the change applies.
            cv.Optional(CONF_PAIRING_CONN_PARAMS, default=True): cv.boolean,
            # Load Disconnect Status (127240) comes from both the charger (0x01) and the
            # distribution box (0x24) with different settings; follow this node's values.
            cv.Optional(CONF_LOAD_DISCONNECT_NODE, default=0x24): cv.hex_int_range(min=0, max=0xFD),
            cv.Optional(CONF_CONNECTION_INTERVAL, default="0ms"): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(max=cv.TimePeriod(milliseconds=1000)),
            ),
        }
    )
    .extend(ble_client.BLE_CLIENT_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)


def _final_validate(config):
    # Updates come over the network to units already in vans, so a build must be able to recover
    # from a bad image: rollback to the previous firmware needs safe_mode and OTA rollback on.
    full = fv.full_config.get()
    if "ota" in full:
        if full.get("safe_mode", {"disabled": True}).get("disabled", False):
            raise cv.Invalid("safe_mode must be on, so a bad update rolls back")
        adv = full.get("esp32", {}).get("framework", {}).get("advanced", {})
        if adv.get("enable_ota_rollback") is False:
            raise cv.Invalid("esp32 enable_ota_rollback must stay on, so a bad update rolls back")
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    # Internal RAM must keep room for the https download of a firmware update, or the update
    # fails with TLS alloc errors. Measured on a Freenove S3 with Tailscale, lowest internal free
    # since boot: 44 KB with only TLS in PSRAM, 105 KB with all of these.
    if "psram" in CORE.config:
        add_idf_sdkconfig_option("CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC", True)  # TLS buffers
        add_idf_sdkconfig_option("CONFIG_BT_ALLOCATION_FROM_SPIRAM_FIRST", True)  # Bluetooth host
        add_idf_sdkconfig_option("CONFIG_BT_BLE_DYNAMIC_ENV_MEMORY", True)
        add_idf_sdkconfig_option("CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP", True)  # Wi-Fi and lwIP
        add_idf_sdkconfig_option("CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL", 1024)  # mallocs above 1 KB
    else:
        # No PSRAM: TLS buffers only while a connection sends or receives.
        add_idf_sdkconfig_option("CONFIG_MBEDTLS_DYNAMIC_BUFFER", True)
    # Zigbee reports without bindings for the entities exposed on Zigbee (does nothing without `zigbee:`)
    CORE.add_job(zigbee_filter.sync_to_code)
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await ble_client.register_ble_node(var, config)

    if CONF_PASSKEY in config:
        cg.add(var.set_passkey(config[CONF_PASSKEY]))
    if CONF_STATUS_LED in config:
        pin = await cg.gpio_pin_expression(config[CONF_STATUS_LED])
        cg.add(var.set_status_led(pin))
    for key, f in FIELDS.items():
        if key in config:
            sens = await sensor.new_sensor(config[key])
            shift = f["byte"] * 8 + f["bit"]
            cg.add(var.add_sensor(sens, f["pgn"], shift, f["bits"], f["offset"], f["scale"],
                                  f["mux"], 0, 0, 0))
    # Analog IO Status (130306): byte 0 = first channel, then 3 x 16-bit raw channel values.
    for conf in config.get(CONF_ANALOG_CHANNELS, []):
        sens = await sensor.new_sensor(conf)
        cg.add(var.add_sensor(sens, 130306, 0, 16, 0, 1.0, -1, conf[CONF_CHANNEL], 3, 2,
                              conf.get("node_address", -1)))
    for conf in config.get(CONF_TANK_SLOTS, []):
        sens = await sensor.new_sensor(conf)
        cg.add(var.add_slot_tank(sens, conf["module"] - 1, conf["tank"] - 1))
    if CONF_BATTERY_POWER in config:
        sens = await sensor.new_sensor(config[CONF_BATTERY_POWER])
        cg.add(var.set_battery_power_sensor(sens))
    if CONF_TIME_REMAINING in config:
        sens = await sensor.new_sensor(config[CONF_TIME_REMAINING])
        cg.add(var.set_time_remaining_sensor(sens))
    if CONF_SOLAR_POWER in config:
        sens = await sensor.new_sensor(config[CONF_SOLAR_POWER])
        cg.add(var.set_solar_power_sensor(sens))
    if CONF_RSSI in config:
        sens = await sensor.new_sensor(config[CONF_RSSI])
        cg.add(var.set_rssi_sensor(sens))
    if CONF_DISCONNECTS in config:
        sens = await sensor.new_sensor(config[CONF_DISCONNECTS])
        cg.add(var.set_disconnects_sensor(sens))
    if CONF_PAIRING_REQUESTS in config:
        sens = await sensor.new_sensor(config[CONF_PAIRING_REQUESTS])
        cg.add(var.set_pairing_requests_sensor(sens))
    if CONF_LOAD_SPLIT in config:
        conf = config[CONF_LOAD_SPLIT]
        ls = cg.new_Pvariable(conf[CONF_ID])
        await cg.register_component(ls, conf)
        cg.add(ls.set_hub(var))
        cg.add(ls.set_voltage_sensor(await cg.get_variable(conf[CONF_VOLTAGE_ID])))
        for key, setter in ((CONF_LOAD_POWER, "set_load_power_sensor"),
                            (CONF_LOAD_ENERGY, "set_load_energy_sensor"),
                            (CONF_MIXED_POWER, "set_mixed_power_sensor"),
                            (CONF_MIXED_ENERGY, "set_mixed_energy_sensor"),
                            (CONF_BATTERY_CHARGE_ENERGY, "set_battery_charge_energy_sensor"),
                            (CONF_BATTERY_DISCHARGE_ENERGY, "set_battery_discharge_energy_sensor"),
                            (CONF_CAR_POWER, "set_car_power_sensor"),
                            (CONF_CAR_ENERGY, "set_car_energy_sensor"),
                            (CONF_MAINS_POWER, "set_mains_power_sensor"),
                            (CONF_MAINS_ENERGY, "set_mains_energy_sensor")):
            if key in conf:
                sens = await sensor.new_sensor(conf[key])
                cg.add(getattr(ls, setter)(sens))
        if CONF_SPLIT in conf:
            cg.add(ls.set_split_sensor(await text_sensor.new_text_sensor(conf[CONF_SPLIT])))
        if CONF_ALWAYS_ON_CURRENT in conf:
            cg.add(ls.set_base_sensor(await sensor.new_sensor(conf[CONF_ALWAYS_ON_CURRENT])))
        for key, setter in ((CONF_ALWAYS_ON_ITEMS, ls.set_always_sensor), (CONF_OTHER_ITEMS, ls.set_others_sensor)):
            if key in conf:
                cg.add(setter(await text_sensor.new_text_sensor(conf[key])))
        for i, c in enumerate(conf.get(CONF_MODULE_LOADS, [])):
            cg.add(ls.set_module_sensor(i, await text_sensor.new_text_sensor(c)))
        if CONF_BATTERY_POWER_ID in conf:
            cg.add(ls.set_battery_power_source(await cg.get_variable(conf[CONF_BATTERY_POWER_ID])))
        if CONF_CAR_VOLTAGE_ID in conf:
            cg.add(ls.set_car_sources(await cg.get_variable(conf[CONF_CAR_VOLTAGE_ID]),
                                      await cg.get_variable(conf[CONF_CAR_CURRENT_ID])))
        if CONF_MAINS_VOLTAGE_ID in conf:
            cg.add(ls.set_mains_sources(await cg.get_variable(conf[CONF_MAINS_VOLTAGE_ID]),
                                        await cg.get_variable(conf[CONF_MAINS_CURRENT_ID])))
        # Every streamed Load Current reading (127616, bytes 4-5), not just the published ones.
        cg.add(var.add_listener(ls, 127616, 32, 16, 0, 0, 0))
    cg.add(var.set_rssi_interval(config[CONF_RSSI_UPDATE_INTERVAL].total_milliseconds))
    cg.add(var.set_conn_interval(config[CONF_CONNECTION_INTERVAL].total_milliseconds))
    cg.add(var.set_min_publish_interval(config[CONF_MIN_PUBLISH_INTERVAL].total_milliseconds))
    cg.add(var.set_history_interval(config[CONF_HISTORY_INTERVAL].total_milliseconds))
    cg.add(var.set_keep_awake(config[CONF_KEEP_AWAKE]))
    cg.add(var.set_pairing_conn_params(config[CONF_PAIRING_CONN_PARAMS]))
    cg.add(var.set_balance_coexistence(config[CONF_BALANCE_COEXISTENCE]))
    cg.add(var.set_pgn_source(127240, config[CONF_LOAD_DISCONNECT_NODE]))
