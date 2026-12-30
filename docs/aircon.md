# Air conditioner

The AtomS3R can work the Webasto air conditioner in Zone RV vans, from the page, the unit's screen and Home Assistant. It sends to the aircon by infrared, the way the handheld remote does. Other aircons and other setups aren't supported.

> [!WARNING]
> **Air conditioner control is unreliable.** Expect missed commands, and don't count on it when you're away.

- **Range:** the AtomS3R's infrared light has a very short range. The unit has to sit directly under the air conditioner and point at it.
- **No feedback:** infrared is one-way. Openarc shows the last command it sent, not what the air conditioner is doing, and it can't tell if a command was missed.

## Where the unit goes

The AtomS3R's infrared light has a very short range. It works only with the unit right under the aircon, its top edge (opposite the USB-C socket) pointing at it. From further away, or at an angle, commands are missed. Try a spot before you fix the unit there: send a command from the page and listen for the aircon's beep.

## Turn it on

The aircon is off until an admin turns it on in Settings, **Your van** (or Your camper, Your motorhome, Your 4WD or Your setup), **Air conditioner**, **Show**. It also needs the Zone RV template. While it's set to **Hide**, the page and the screen don't show it, and the unit refuses every command, Off included.

## Using it

Tap the **Aircon** tile on the home page. The sheet has the mode (Cool, Heat, Auto, Dry, Fan), the temperature (16 to 30 °C), the fan speed, Sleep, and **Turn on** or **Turn off**. Turn on uses the last mode your phone or tablet saw it running in, or Auto if it hasn't seen it run. The sheet follows the remote's rules: Fan mode has no temperature, Dry runs on a low fan, and Auto fan and Sleep are only in Cool and Heat. While it's off, a temperature or fan change is kept for the next Turn on, not sent.

On the AtomS3R's screen, tap through to the **AIRCON** page, after the tanks. If the screen is dark, tap to wake it first. Hold the button for 1 to 3 seconds to turn the aircon off, or on in the mode it last ran in (Auto if the unit has restarted while the aircon was off).

Anyone who can switch the lights can use the aircon: family and friends, and a kiosk. See [access](sign-in.md).

## When it won't send

While air conditioner control is turned on, the unit always sends Turn off. It refuses everything else unless:

- the unit is connected to the RedVision display, and
- mains power is connected or the inverter is on (Module 3 Output 10 in Home Assistant).

The page greys out the other controls, and the screen says why, when it would refuse. In Home Assistant a refused command doesn't fail: the aircon entity stays as it was, and **Aircon Last Sent** says why it wasn't sent. Keep that in mind for automations that turn the aircon on or change its settings.

## Out of step

The aircon can't report back. The page shows what the unit last sent, so after a missed command, or after the handheld remote or the ceiling button changes the aircon, the page is out of step. Tap the resend icon at the top of the aircon sheet to send what the page shows. Each command carries the whole setting, so if it gets through, the aircon matches the page again. If the aircon missed Turn off, the page shows it as off, and resend sends Turn off again.
