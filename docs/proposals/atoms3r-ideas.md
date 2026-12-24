# AtomS3R: ideas not built yet

Status: not built. These are ideas for the AtomS3R's motion sensor, a separate infrared unit to improve aircon control, and marking old readings on the screen. The AtomS3R's [screen](../screen.md) and [air conditioner](../aircon.md) control are built and have their own pages.

The [original write-up](https://github.com/shanelord01/caravan-openarc-esphome/blob/01d5b9cdda149848b0b081ed4cbd2fc9f11e7de9/docs/proposals/atoms3r-screen-and-ir.md) has the full research behind the screen, the aircon protocol and these ideas, with sources and mockups.

## Level indicator

The AtomS3R's BMI270 motion sensor gives the unit's tilt. ESPHome's `motion` platform turns that into pitch and roll sensors, and its `motion.calibrate_level` action with `save: true` keeps the level position in flash.

1. Fix the unit firmly to the van body, not hanging on its USB lead.
2. With the van on ground checked with a spirit level, press "Set as level" in Settings.
3. A Level page then shows side and end tilt in degrees. With the axle width and hitch-to-axle length entered, it can also say how far to raise a side or the jockey wheel.

- **Effort:** about 1 day, including the page card and the screen page.
- **Mounting:** a unit that gets knocked needs levelling again. The axis mapping depends on how it is mounted, so the page needs a mounting choice, applied at run time (`axis_map` itself is set when the firmware is built).
- **Drift:** the BMI270's offsets move a little with temperature. Averaging over a second or two should hold a few tenths of a degree, which needs measuring.
- **To test:** calibrate on a flat board, tilt it with packing and compare with a spirit level. Check the reading holds over an hour as the van warms up.

The sensor shares the backlight's I2C bus, `sys_i2c` in `firmware/caravan-screen.yaml`.

## Movement sensor

The `motion` binary sensor type `moving` can report that the van is moving, for a Home Assistant alert, or a warning when the van moves with the awning output or step light still on.

- **Effort:** half a day, alongside the level indicator.
- **Limits:** the unit can't send a notification itself, so an alert needs Home Assistant. People walking inside, wind and passing trucks also rock a parked van, so it isn't an alarm.

## Infrared unit on the Grove port

The AtomS3R's own infrared light reaches the aircon only from right under it. M5Stack's [Unit IR (U002)](https://docs.m5stack.com/en/unit/ir) has a transmitter and a 38 kHz receiver on a Grove cable, so it can sit where it sees the aircon's ceiling panel while the AtomS3R stays where it is.

- **Sending:** a setting to send through the Grove unit instead of the built-in light. M5Stack quotes its range as under 5 m.
- **Following the handheld remote:** the remote sends the aircon's whole state with every press, and `components/webasto_ac/webasto_ir.h` already checks and decodes those frames. With the receiver, the page could follow changes made on the remote. It still wouldn't see the button on the ceiling panel.
- **Effort:** about half a day for following the remote. Sending through the unit hasn't been estimated.
- **To test:** the Grove port's pins (expected to be G1 and G2) against M5Stack's documentation, then the unit's range in the van.
- **One port:** the Grove port can't take another sensor at the same time without a hub.

## Old readings on the screen

With the display connection set to **Connect when in use**, the screen can show readings that are minutes old. Grey them and show when they were last read. The battery page already shows the display's status when it isn't streaming, but the charging and tanks pages show nothing.

## Looked at and left out

- **Compass:** the van's steel and the battery and charger cables swamp the Earth's magnetic field. A phone held away from the van does this better.
- **CI-BUS link to the aircon:** some Cool Top Trail 28 units have an optional CI-BUS module, which would give real state back. It runs on a modified LIN bus, needs a LIN transceiver, and its aircon messages aren't published.
