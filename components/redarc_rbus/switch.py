import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import number, sensor, switch
from esphome.const import UNIT_PERCENT

from . import RedarcRbus, redarc_rbus_ns

CODEOWNERS = ["@duarte-hub"]
# The dependency on the hub is enforced by the `redarc_rbus_id` reference below
# (cv.use_id), not by a top-level component, so no DEPENDENCIES entry here.

CONF_REDARC_RBUS_ID = "redarc_rbus_id"
CONF_ON_FRAME = "on_frame"
CONF_OFF_FRAME = "off_frame"
CONF_CHANNEL = "channel"
CONF_NODE_ADDRESS = "node_address"
CONF_SLOT = "slot"
CONF_MODULE = "module"
CONF_OUTPUT = "output"
CONF_ENERGY = "energy"
CONF_BRIGHTNESS = "brightness"

RedarcRbusSwitch = redarc_rbus_ns.class_(
    "RedarcRbusSwitch", switch.Switch, cg.Component
)
RedarcRbusBrightness = redarc_rbus_ns.class_("RedarcRbusBrightness", number.Number)


def _hex_frame(value):
    """A raw R-Bus command frame as hex (e.g. '2f0024fa08cb00030701000000')."""
    s = cv.string_strict(value).replace(" ", "").replace(":", "")
    try:
        data = bytes.fromhex(s)
    except ValueError as err:
        raise cv.Invalid("on_frame/off_frame must be hex bytes") from err
    if not 1 <= len(data) <= 20:
        raise cv.Invalid("frame must be 1..20 bytes")
    return list(data)


def _one_mode(config):
    frames = CONF_ON_FRAME in config or CONF_OFF_FRAME in config
    modes = (CONF_CHANNEL in config) + frames + (CONF_SLOT in config)
    if modes > 1:
        raise cv.Invalid("use one of channel, slot or on_frame/off_frame")
    if CONF_ENERGY in config and CONF_SLOT not in config:
        raise cv.Invalid("energy is only for slot outputs")
    if CONF_BRIGHTNESS in config and CONF_SLOT not in config:
        raise cv.Invalid("brightness is only for slot outputs")
    if modes == 0 or (frames and not (CONF_ON_FRAME in config and CONF_OFF_FRAME in config)):
        raise cv.Invalid("set channel (recommended), slot, or both on_frame and off_frame")
    if CONF_SLOT in config and CONF_NODE_ADDRESS in config:
        raise cv.Invalid("a slot learns its node address from the RedVision layout")
    return config


CONFIG_SCHEMA = cv.All(
    switch.switch_schema(RedarcRbusSwitch)
    .extend(
        {
            cv.GenerateID(CONF_REDARC_RBUS_ID): cv.use_id(RedarcRbus),
            # IO channel number of the output (e.g. 7 for the Main Light on a TVMS). Switches it
            # the way the app does and follows the real state from the Distribution Box.
            cv.Optional(CONF_CHANNEL): cv.int_range(min=1, max=250),
            # R-Bus address of the node that owns the channel; learned automatically.
            cv.Optional(CONF_NODE_ADDRESS): cv.hex_int_range(min=0, max=0xFD),
            # Output N of the Nth IO module (Rogue, TVMS1280 or other, in the order found), bound
            # at boot from the RedVision layout the unit reads and saves. Hidden while that output
            # is not in use.
            cv.Optional(CONF_SLOT): cv.Schema(
                {
                    cv.Required(CONF_MODULE): cv.int_range(min=1, max=4),
                    cv.Required(CONF_OUTPUT): cv.int_range(min=1, max=12),
                }
            ),
            # Energy this output has used, from the draw the load split learns for it (see
            # load_split.h), for the Home Assistant Energy dashboard. Slot outputs only.
            cv.Optional(CONF_ENERGY): sensor.sensor_schema(
                unit_of_measurement="Wh",
                accuracy_decimals=0,
                device_class="energy",
                state_class="total_increasing",
            ),
            # Brightness, 1-100 %, for a light on an output that dims. Slot outputs only.
            cv.Optional(CONF_BRIGHTNESS): number.number_schema(
                RedarcRbusBrightness,
                unit_of_measurement=UNIT_PERCENT,
                icon="mdi:brightness-6",
            ),
            cv.Optional(CONF_ON_FRAME): _hex_frame,
            cv.Optional(CONF_OFF_FRAME): _hex_frame,
        }
    )
    .extend(cv.COMPONENT_SCHEMA),
    _one_mode,
)


async def to_code(config):
    var = await switch.new_switch(config)
    await cg.register_component(var, config)
    parent = await cg.get_variable(config[CONF_REDARC_RBUS_ID])
    cg.add(var.set_parent(parent))
    if CONF_CHANNEL in config:
        cg.add(var.set_channel(config[CONF_CHANNEL]))
        source = -1
        if CONF_NODE_ADDRESS in config:
            cg.add(var.set_node_address(config[CONF_NODE_ADDRESS]))
            # Each node numbers its own channels, so read back only from this node.
            source = config[CONF_NODE_ADDRESS]
        # Read-back: Digital IO Status (130304), 7 one-byte slots, state in bits 0-1.
        cg.add(parent.add_listener(var, 130304, 0, 2, config[CONF_CHANNEL], 7, 1, source))
    elif CONF_SLOT in config:
        slot = config[CONF_SLOT]
        cg.add(parent.add_slot_switch(var, slot[CONF_MODULE] - 1, slot[CONF_OUTPUT] - 1))
        if CONF_ENERGY in config:
            sens = await sensor.new_sensor(config[CONF_ENERGY])
            cg.add(parent.add_output_energy(var, slot[CONF_MODULE] - 1, slot[CONF_OUTPUT] - 1, sens))
        if CONF_BRIGHTNESS in config:
            bright = await number.new_number(config[CONF_BRIGHTNESS], min_value=1, max_value=100, step=1)
            cg.add(bright.set_parent(parent))
            cg.add(parent.add_slot_brightness(bright, slot[CONF_MODULE] - 1, slot[CONF_OUTPUT] - 1))
    else:
        cg.add(var.set_on_frame(config[CONF_ON_FRAME]))
        cg.add(var.set_off_frame(config[CONF_OFF_FRAME]))
