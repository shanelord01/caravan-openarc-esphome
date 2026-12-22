# AtomS3R: screen, infrared aircon and level sensor

Status: the screen and the infrared aircon are built (version 1.08.00): see [the screen](../screen.md) and [air conditioner](../aircon.md). In the van, the S3R's infrared LED reached the aircon only from right under it, less far than the handheld remote. The level sensor is not built.

This looks at what the AtomS3R's extra hardware could add to the caravan firmware: the 0.85 inch screen, the button under it, the infrared LED and the motion sensor. Each idea below gives its feasibility, effort, risks and what needs testing on real hardware. A recommended first step is at the end.

> This is a community project. It is not made, supported or endorsed by REDARC, Zone RV, Webasto or Houghton.

## Contents

1. [What the S3R does today](#1-what-the-s3r-does-today)
2. [Screen pages and screen settings](#2-screen-pages-and-screen-settings)
3. [Infrared control of the Cool Top Trail 28 aircon](#3-infrared-control-of-the-cool-top-trail-28-aircon)
4. [Motion sensor: level indicator and movement alert](#4-motion-sensor-level-indicator-and-movement-alert)
5. [Compass](#5-compass)
6. [Summary](#6-summary)
7. [Recommended first step](#7-recommended-first-step)
8. [Sources](#8-sources)

## 1. What the S3R does today

### The screen is blank

`firmware/caravan-atoms3r.yaml` adds only the chip, PSRAM and Tailscale to the shared `caravan-common.yaml` and `caravan-switches.yaml`. None of the three files has a `display:`, `spi:`, `i2c:` or backlight section, so the screen stays dark and the backlight driver (an LP5562 on I2C) is never switched on. The same files build the AtomS3 Lite and the Freenove S3, which have no screen.

### The button

The button is GPIO41 (`button_pin` in the board file). In `caravan-common.yaml` it is `binary_sensor` `unit_button` with one trigger:

```yaml
on_click:
  - min_length: 10s
    max_length: 60s
    then:
      - lambda: id(page_auth).reset();
```

Holding it for 10 to 60 seconds and then letting go clears both page passwords, the backup codes and every sign-in (`CaravanAuth::reset()` in `components/caravan_auth`). Nothing else uses the button. Any new press pattern must stay well clear of that 10 second hold. Section 2 shows how.

### It is a button, not a touch screen

"Pressing on the screen" works because the whole screen is the cap of the button. M5Stack describes the AtomS3R as having a "programmable button below the screen", and its pin map lists the button (USER_BUT) on G41 and no touch controller. There is one input: one button that can be tapped or held.

### Both screen revisions are supported by ESPHome 2026.11

The build venv has ESPHome 2026.11.3. Its `mipi_spi` display component has ready-made models for both revisions, in `esphome/components/mipi_spi/models/m5stack.py`:

| Model name | Chip | Units | Pins set by the model |
|---|---|---|---|
| `M5STACK-ATOMS3R-ST7735` | ST7735 | From 14 May 2026 | CS 14, DC 42, reset 48, 40 MHz, BGR, inverted, needs PSRAM |
| `M5STACK-ATOMS3R-GC9107` | GC9107 | Before then | CS 14, DC 42, reset 48, 40 MHz, inverted, needs PSRAM |

Both are 128x128 with the right offsets already worked out. The SPI bus is MOSI G21 and SCK G15. There is no MISO line, so the firmware cannot read the chip's ID to tell the two apart.

The other parts have components too:

- **Backlight:** `lp5562` (an output on the `white` channel) on I2C, SCL G0 and SDA G45. That component leaves the LP5562 at its default PWM rate, about 256 Hz. M5Stack recommends 500 Hz, which is the chip's 558 Hz setting (the `PWM_HF` bit). That takes one extra register write at boot, or a small change upstream.
- **QR code:** `qr_code`, whose text can be changed at run time, so it can show the unit's current address.
- **Motion sensor:** `bmi270`, with the BMM150 compass behind it (`aux_device: BMM150`). The `motion` platform gives pitch and roll sensors, a "set as level" calibration that can be saved to flash, and "moving" and "shake" detection. See section 4.

**Handling the two revisions: one build that detects the chip.** A wrong driver usually still lights the screen, but with shifted or wrongly coloured pixels. The screen has no MISO line, but both chips answer the "read display ID" command (0x04) back over the MOSI line. M5Stack's own M5GFX library tells the two apart this way: an ST7735 answers 0x7683 or 0x897C, and a GC9107 answers 0x079100, sometimes only at a slower clock. The prototype does the same:

- Very early at boot, before the SPI bus takes the pins, `firmware/screen_detect.h` resets the panel and reads the ID by driving the pins directly.
- Both `mipi_spi` drivers are in the build, sharing the pins and the drawing code. Before the displays start, the unit calls `disable_loop()` on the one that doesn't match. In ESPHome 2026.11 that skips its setup and polling without raising an error, so only one driver touches the panel and only one 32 KB buffer is allocated.
- If the ID isn't recognised, it uses the ST7735, as M5GFX does. A "Screen chip" setting on the page (Auto, ST7735, GC9107) forces one, and changing it restarts the unit. "Screen chip found" shows what was read.

This gives one firmware for every AtomS3R, so there is no second manifest and no question in the web installer.

**Shane to test:** that Settings, Screen shows the chip found and an ID that matches, and the picture is sharp with the right colours. Then set Screen chip to the other chip: the picture should go wrong, which confirms the setting works. Set it back to Auto afterwards.

### Memory, CPU and flash headroom

The last build in `firmware/.esphome` was the Freenove S3, which has the same chip, PSRAM and Tailscale setup as the S3R (built 14 December 2026, ESPHome 2026.11.3). Its app is 1.73 MB in a 3.75 MB OTA slot (44%). Static internal RAM is about 79 KB of data and bss plus 94 KB of IRAM code, which is the 46% RAM figure the build reports.

The screen would add roughly:

| Item | Where | Size |
|---|---|---|
| Frame buffer, 128x128 at 16 bit | PSRAM (the models require it) | 32 KB |
| Fonts (3 or 4 sizes, digits and basic Latin) | Flash | 30 to 60 KB |
| Display, SPI and LP5562 code | Flash | 40 to 80 KB |
| Page drawing code and QR code | Flash, plus a little internal RAM | 20 to 40 KB, a few KB RAM |

Flash use would go from about 44% to about 48%, with internal RAM nearly unchanged. Redrawing the whole screen sends 32 KB over SPI at 40 MHz, about 7 ms. Drawing once a second, and not at all while the screen is asleep, is a small load beside Bluetooth, Wi-Fi and Tailscale. Avoid LVGL: it would cost several hundred KB of flash and a lot more RAM than plain ESPHome drawing, and 128x128 with one button doesn't need it.

These are estimates. A bench build gives the real numbers in one compile.

## 2. Screen pages and screen settings

### Pages

Every page below uses data the firmware already has. The mockups are 128x128, the screen's real size.

![All proposed pages](atoms3r-mockups/all-pages.png)

The SVG files for each page are in [`atoms3r-mockups/`](atoms3r-mockups/).

| Page | Shows | Comes from |
|---|---|---|
| Battery (home) | State of charge in large type, voltage, current (green charging, amber discharging), charging stage, battery temperature, load current | `Battery State of Charge`, `Battery Voltage`, `Battery Current`, `Charging Stage`, `Battery Temperature`, `Load Current` |
| Charging | Solar, car and mains, each lit while active, with power or voltage and current. Charger output and solar energy today. | `Solar Power`, `Solar Current`, `Car Input *`, `Mains Input *`, the three `* Charging` / `Mains Connected` binary sensors, `Charger Output Current`, `Solar Energy Today` |
| Tanks | One bar per tank in use, with its name from RedVision or the template | The tank slots in `caravan-switches.yaml` (only the ones bound to a tank) |
| Connections | Display link (streaming, checking, busy with the phone app), Wi-Fi name and signal, VPN, Home Assistant | `Bluetooth Link Status`, `Display Busy`, `Wi-Fi Signal`, `VPN Connected`, the API connection state |
| Open the page | The unit's address as text and as a QR code, so a phone can open the page by scanning | Wi-Fi IP, the `openarc.local` name, or the VPN IP |

The page should show a stale marker (the values greyed, with "last read 4 min ago") when the display link is in "Connect when in use" mode and the readings are old. That is normal in that mode, and a frozen number with no marker would mislead.

Two pages depend on later sections: **Level** (section 4) and **Aircon** (section 3). Each shows only when its feature is on.

Switch and light status is left off the screen on purpose: the page and the phone already show and control them, and one button is too easy to press by accident to switch anything.

### Button

The button only moves between pages. Every setting lives on the web page, so there is no menu on the screen.

| Press | Does |
|---|---|
| Tap | Next page. If the screen is asleep (timeout or night mode), the first tap only wakes it. |
| Hold 1 to 3 s, then let go | Back to the home page (Battery) |
| Hold past 4 s | Shows the countdown (last mockup): "Keep holding to clear passwords" |
| Hold 10 to 60 s, then let go | Clears the passwords, as today |

How it avoids the reset:

- The home page hold has an upper limit of 3 s (`on_click` with `min_length: 1s`, `max_length: 3s`). A 10 second hold never matches it.
- The existing `on_click` 10 to 60 s trigger is left exactly as it is. The new triggers go in an S3R-only package that extends `unit_button` with `!extend`, so the Lite and Freenove builds don't change.
- Letting go between 3 and 10 seconds does nothing. The countdown from 4 s tells the person what is about to happen, which the Lite cannot do. That is a real safety gain: today a 10 second hold has no feedback at all.

With no double tap, a tap changes the page the moment it is released. ESPHome doesn't have to wait to rule out a second tap.

### Screen settings, on the web page

The settings go in a new **Screen** section of the page's Settings. **It appears only on an S3R.** The setting entities are defined in the S3R-only screen package, so the AtomS3 Lite and Freenove builds don't have them at all. The page draws the Screen section only when the unit reports those entities, the same way `vpnCard()` in `web/caravan_ui.js` already hides the Remote access section on a Lite, which has no Tailscale: it draws nothing when the VPN entities are missing. A Lite user never sees an empty or useless Screen section. Each one is an ESPHome `select` or `number` entity with `entity_category: config` and `restore_value: true`, like the page's existing settings (Page Theme, Display Connection). They survive restarts and firmware updates, and Home Assistant gets them too when it is there. Like the other settings, they need the admin sign-in.

| Setting | Values | Default |
|---|---|---|
| Brightness | 10% to 100% in steps of 10 | 70% |
| Screen off after | Never, 30 s, 1, 2, 5, 10 min | 2 min |
| Night mode | Off, Dim (to 10%), or Screen off | Screen off |
| Night is | When dark, or set hours (for example 21:00 to 07:00) | When dark |
| Pages | Each page on or off (Battery always on) | All on |
| Home page after | Off, 30 s, 1 min, 5 min | 1 min |
| Rotation | 0°, 90°, 180°, 270° | 180° (upright with the USB cable out of the bottom) |

**Night mode** turns the screen off (or dims it) automatically at night, whatever "Screen off after" is set to. With "Screen off after: Never", the screen stays on all day and goes dark at night. A tap at night wakes the screen for the normal timeout, then it goes dark again.

"When dark" comes from the solar panel: solar voltage near zero for 15 minutes means night, and it ends when the panel wakes in the morning. That works anywhere, with no internet and no setup. Rain or heavy shade can make a dull day look like dusk, which is why there is a 15 minute delay. "Set hours" uses the clock, which needs SNTP time (the unit has it whenever it can reach the internet). With no clock yet, set hours fall back to "When dark".

A **Show on screen** button in the same section could jump the screen to a page (for example the address and QR page), which helps when finding the unit in a dark cupboard.

**Rotation** at run time depends on whether `mipi_spi` can change its orientation after boot. If it can't, software rotation through the display base class is the fallback, at a small CPU cost. This needs checking in the code before promising it.

### Feasibility, effort, risks, testing

- **Feasibility:** high. Every part has a stock ESPHome 2026.11 component. The drawing is a `lambda` with a page index, like many ESPHome screen projects.
- **Effort:** about 2 to 3 days for the screen, the five core pages, the button and the reset countdown. Add 1 to 2 days for the setting entities, night mode and the Screen section on the page (`web/caravan_ui.js`). Dropping the screen menu saves about a day.
- **Risks:**
  - The display revision question above.
  - Screen burn-in is not a concern on IPS, but a lit screen in a dark van at night is, hence the timeout and night mode defaults.
  - GPIO0 (backlight I2C clock) is a boot strapping pin. M5Stack's own design uses it, so it is safe on this board, but nothing else should go on it.
- **Shane to test (on the bench S3R, not the van):** screen revision, legibility at arm's length, brightness steps, the button feel (tap and hold), and that a 10 second hold still clears the passwords and nothing shorter does.

## 3. Infrared control of the Cool Top Trail 28 aircon

### Which aircon, and which remote

Shane's aircon is a **Webasto Cool Top Trail 28** (manual 9042924B, July 2023). It is a Houghton Belaire H2800 sold under the Webasto name:

- The manual's technical specifications give "Manufacturer model name Belaire H2800".
- Its EC declaration of conformity (manual page 24) names the manufacturer as **Houghton Leisure Products Pty Ltd, Adelaide, SA, Australia**, for "Belaire H2800 / Cool Top Trail 28". It was signed in Zhejiang, China, in August 2021, so the units are designed in Adelaide and built in China.
- The Cool Top Trail 34 manual, sold by Caravans Plus, has the same kind of declaration for "Belaire H3400 / Cool Top Trail 34". The Webasto Cool Top Trail range is Houghton's Belaire range under Webasto's name.

**Who sells Houghton Belaire now.** Houghton Leisure Products sells it under its own brand through Australian caravan retailers (My Generator, Caravan RV Camping, Award RV and others), with a two year warranty. Houghton's site lists these current models:

- 240 V single speed roof-top units: H2400, H2800, H3400 (its most popular) and T3500
- New inverter roof-top units: H2800V and H3600V
- New 48 V DC units: Aeolus H2800 and Aeolus H3400
- The H2400D under-bunk unit

Older retailer listings use an HB prefix (HB2400, HB2800, HB3400, HB3500). **Truma is not involved.** Nothing I found links Houghton to Truma. In Australia, Truma (and Air Command) are distributed by Dometic, a separate company. "Webasto / Houghton Belaire" is right: Webasto is the badge, Houghton is the maker.

**Which remotes they ship with.** Every Houghton roof-top unit I found comes with a handheld IR remote, and the air distributor ("plenum") has a touch pad that cycles cool, heat, fan and off when the remote isn't working (Houghton FAQ). Retailers sell one spare remote for the HB2400, HB2800, HB3200, HB3400 and HB3500. The H2400D under-bunk unit adds a wall key pad. Houghton's FAQ also mentions a Wi-Fi version, the H3400A, still used "as normal with the remote". The new inverter and 48 V models' remotes are not described anywhere I found, so they may or may not use the same protocol. Shane's single speed H2800-based unit is the same generation as the units the projects below tested.

The CTT 28 ships with a Webasto-branded handheld remote (manual, figure 33): on/off, mode (cool, dry, fan, heat, auto), fan (low, medium, high, auto), up and down, sleep, timer, set time, hour/min, display, light, dim, lock and °C/°F. The remote has its own LCD showing the set point, mode, fan, clock and timers. That pattern almost always means each press sends the whole state, and the evidence below confirms it.

What matters for reach, from the manual:

- The IR receiver is in the **air distributor**, the unit on the **ceiling inside the van**, not on the roof. "When using the remote control, point it at the air distributor to have the best signal transmission. The air distributor beeps as soon as it receives a signal."
- The air distributor also has a single touch button (off, cool, fan, heat) and a display.
- Some CTT 28 indoor units have an optional CI-BUS module. The manual describes a two-pin Molex Mini-Fit Jr. lead to the van's CI-BUS system, and an ID switch when two units share the bus. CI-BUS is the German caravan industry body's (CIVD) standard and runs on a modified LIN bus, a single-wire 12 V bus. It is not CAN, so a CAN transceiver such as the M5Stack Unit Mini CAN (U179) can't talk to it. A wired link would need a LIN transceiver on the Grove port, a check that this unit has the module fitted at all (it is optional, and CI-BUS panels are rare in Australian vans), and the message format. The CIVD specification is not public, and no open project documents the CI-BUS aircon messages, so they would have to be captured from a real CI-BUS panel driving the unit. The payoff would be real state read back from the unit instead of a guess. That is a research project with no known starting point, so IR stays the recommendation.

### The protocol is known: CARRIER_AC128

Two independent open source projects have worked this out:

1. **[gszigethy/HA-Webasto-Cool-Top-Trail](https://github.com/gszigethy/HA-Webasto-Cool-Top-Trail)** (MIT, release 1.0.0, last updated 10 December 2026). It is built for "Houghton-made Webasto Cool Top Trail" units and identifies the remote as `CARRIER_AC128`. All 31 captured frames pass both checksums. It was physically tested on a real Cool Top Trail on 18 November 2026: power, all five modes, set point, all fan speeds, sleep, panel display, panel lock, both timers and following the handheld remote all passed. Its ESPHome part is one codec header (`components/webasto_ir/webasto_ir.h`) for ESP32 with ESP-IDF, the same framework this firmware uses. Its climate entity, though, lives in a **Home Assistant integration**, not on the ESP32.
2. **[mrmees/esphome-houghton-ac](https://github.com/mrmees/esphome-houghton-ac)** (MIT). A native ESPHome `climate` platform, `carrier_ac128`, built on `climate_ir`, for Houghton and RecPro RV units. It includes a byte-level protocol spec from about 360 captures. It was tested on an ESP8285.

Both credit [IRremoteESP8266](https://github.com/crankyoldgit/IRremoteESP8266), which named the protocol (`CARRIER_AC128`, issues [#1797](https://github.com/crankyoldgit/IRremoteESP8266/issues/1797), [#2009](https://github.com/crankyoldgit/IRremoteESP8266/issues/2009) and [#2247](https://github.com/crankyoldgit/IRremoteESP8266/issues/2247)). The name is a library label: these units are not made by Carrier.

From the mrmees spec:

- 16 bytes, sent as two 8-byte halves about 20 ms apart, on a 38 kHz carrier, about 250 ms per press.
- **Every press sends the complete state:** mode, fan, power flag, set point in °C and °F, sleep, display, lock, both timers and the current time (hours, minutes, seconds), all in BCD.
- Each half has its own checksum: the sum of all hex digits, modulo 16.

Full state in every frame is what a proper climate entity needs. There are no toggle codes to keep in step: whatever the unit sends becomes the aircon's state.

I found no entry for this unit in the SmartIR code database. None is needed, since the protocol can be built from scratch and Shane doesn't need to capture or learn any codes.

### Is a climate entity on the S3R feasible?

Yes. The S3R's IR LED is on G47 and ESPHome's `remote_transmitter` drives it through the ESP32-S3's RMT peripheral, just like the boards in both projects.

The climate entity belongs **on the unit**, not in Home Assistant. This firmware is designed to work with no Home Assistant in the van (`api: reboot_timeout: 0s`, "it usually is [away], in a caravan"). A climate entity in ESPHome shows on the caravan page, on the screen and in Home Assistant when it is there. gszigethy's Home Assistant integration would only work while Home Assistant is reachable.

Two ways to build it:

- **Use mrmees' `carrier_ac128` platform** as an external component, pinned to a commit. Least work, but it was tested only on ESP8285 and against Houghton or RecPro units, not this Webasto.
- **Write a small `climate_ir` platform in this repo** using gszigethy's `webasto_ir.h` codec, which was tested on a real Cool Top Trail from ESP32 with ESP-IDF. Copy it with its MIT licence into `licenses/`, as already done for Tailscale and the icons. More work, but it matches this exact aircon and keeps all components in this repository. This is the better choice.

What the entity would offer:

- Modes: off, cool, heat, heat/cool (auto), dry and fan only.
- Fan: low, medium, high and auto.
- Set point: 16 to 30 °C in 1 °C steps.
- Sleep as a preset. Panel display and lock as switches.
- The AC's own timers are optional and could be left out. The page or Home Assistant can schedule on and off better.

**Clock:** every frame carries the time. The S3R build already has SNTP time (`caravan-tailscale.yaml`). With no internet, send the last known time, or 00:00 if there is none. It only matters for the AC's own timers.

**State is a guess.** IR is one way. The entity shows what it last sent, not what the aircon is doing. If someone uses the handheld remote or the ceiling touch button, the entity is wrong until the next command, and that next command overwrites their change with the entity's full state. The aircon card should say "Sent 2 min ago", as in the mockup, and not pretend to know. An IR receiver (below) closes most of this gap for handheld remote presses, but nothing sees the touch button.

**A battery guard this firmware can add.** Unlike a plain IR blaster, this unit knows whether mains power is connected and the battery's state of charge. The CTT 28 needs mains-quality AC ("requires a mains-quality AC power source", manual 6.4). Turning it on from the phone while the van runs off an inverter could flatten the battery. The firmware refuses every command, Off included, unless `Mains Connected` is on or the inverter output (50.21) is on, read over a live link to the display. The page greys out the controls when it would refuse. Nothing else can offer that.

**The aircon beeps** at every frame it receives. Night-time automations will be heard.

### Reach and line of sight

This is the biggest unknown.

- The receiver is on the ceiling air distributor, inside the van, which helps.
- M5Stack quotes the S3R's IR LED at a 180° beam and about 12 m.
- The README says the Atom "plugs into USB power near your REDARC RedVision display". RedVision displays are usually wall-mounted in the living area, so there may well be a clear view of the ceiling. If the Atom is inside a cupboard, IR will not get out.
- IR bounces reasonably well off light-coloured ceilings and walls, but a beam aimed away from the receiver is not something to rely on.

**If the Atom can't see the ceiling:**

1. **Move the Atom.** It needs only USB power and Bluetooth range to the RedVision display, which is about 10 m, not line of sight.
2. **Use a Grove IR unit on a cable.** M5Stack's Unit IR (U002, about US$4) has an IR LED and a 38 kHz receiver on a Grove cable. Its range is quoted as under 5 m. Put the small unit where it can see the air distributor and leave the Atom where it is. It uses the Grove port's G1 and G2 pins (one to send, one to receive).

**Shane to test, with no firmware at all:** stand where the Atom is or would be mounted, hold the handheld remote right beside it, aim it the way the Atom faces, and press a button. If the aircon beeps, the Atom's LED will almost certainly reach too, since it is wider and at least as strong. If it only beeps when aimed straight at the ceiling, plan on the Grove unit.

### Capturing codes, and checking it is the same protocol

No capture is needed to build this. One quick check is still worth doing before relying on it: that Shane's remote really sends `CARRIER_AC128`. His manual's remote matches the Cool Top Trail 20/24 manual gszigethy worked from, but the 28 has not been tested by anyone else.

The S3R can't receive IR. Options, cheapest first:

- **M5Stack Unit IR (U002) on the Grove port.** ESPHome's `remote_receiver` with `dump: raw` (or the codec's `decode`) shows whether frames start with `0x16` and pass both checksums. This is the best choice, since the same unit then stays fitted as the remote follower.
- **Any 38 kHz IR receiver module** (VS1838B or TSOP38238) wired to Grove G1, 3.3 V and ground.
- **A Flipper Zero or Broadlink** if Shane already owns one. The raw timings can be compared against the spec. Neither is worth buying for this.

### Feasibility, effort, risks, testing

- **Feasibility:** high for sending. The protocol is documented, full state, and already tested on a Cool Top Trail from an ESP32. Line of sight is the open question.
- **Effort:** about 2 days for a `climate_ir` platform built on the existing codec, with the battery guard and the screen page. Add about 1 to 2 days for an aircon card on the caravan page, since `web/caravan_ui.js` has no climate support yet. Following the handheld remote (with a receiver) adds half a day.
- **Risks:**
  - The CTT 28 may differ from the tested unit in some field. Low risk, since the remote and manual match, but it is untested.
  - The state guessing described above.
  - Line of sight.
  - Remote control of a 240 V appliance from the internet through Tailscale. Built: the aircon needs the same level as switching the lights, so family and friends and a kiosk can use it, and it is off until an admin sets it to Show.
- **Shane to test:** the remote reach test above. Then, on the bench S3R carried into the van (not the van unit), check that on, off, mode, set point and fan each get a beep and the right result. If a receiver is fitted, check that a handheld remote press shows up on the page.

## 4. Motion sensor: level indicator and movement alert

### Level indicator

The BMI270 accelerometer gives the unit's tilt. ESPHome 2026.11's `motion` platform turns it into `pitch` and `roll` sensors. Its `motion.calibrate_level` action, with `save: true`, records the current position as level and keeps it in flash.

How it would work:

1. Mount the Atom firmly to the van body: screwed or stuck down, not hanging on its USB lead.
2. Once, with the van on known level ground (checked with a spirit level on the floor), press "Set as level" in the page's Settings.
3. After that, the Level page shows a bubble with side and end tilt in degrees. With the van's axle width and hitch-to-axle length entered on the page, it can also say how much to raise a side or the jockey wheel ("Raise left 38 mm"), the same way commercial caravan levelling apps do.

The page, and Home Assistant if present, get the same two numbers, so the phone becomes the level while you're at the wheel chocks.

- **Feasibility:** high. Stock components, a few lines of YAML, and the arithmetic for the millimetres.
- **Effort:** about 1 day including the page card. The screen page is an hour once the screen exists.
- **Risks:**
  - Accuracy depends on the mounting not shifting. A unit knocked on its sticky pad needs re-levelling.
  - BMI270 offsets drift a little with temperature. Averaging over a second or two should give a steady reading to a few tenths of a degree, which is good enough for caravan levelling (most people aim for within half a degree). This needs measuring, not assuming.
  - The axis mapping depends on how the Atom is mounted. The `motion` component has an `axis_map` for that, set from a mounting choice on the page.
- **Shane to test:** mount the bench S3R on a flat board, calibrate, then tilt the board with packing under one end and compare against a spirit level or a phone level app. Check that the reading holds steady over an hour as the van warms up.

### Movement alert

The `motion` binary sensor type `moving` (threshold and duration settable) and the `shake` event can flag when the van moves.

- **Uses:**
  - A "van moving" sensor in Home Assistant for an away alert.
  - A check before towing: moving while the awning output or the step light is on.
- **The catch:** an alert needs somewhere to go. With no Home Assistant and nobody looking at the page, the unit can't notify anyone. The firmware has no push notification path, and adding one is a separate project. People walking inside, wind and a passing truck also rock a parked van, so the threshold needs tuning to avoid false alarms.
- **Effort:** half a day for the sensor. The alert itself lives in Home Assistant.
- **Verdict:** worth adding as a plain binary sensor alongside the level feature, since it costs almost nothing. Don't market it as an alarm.

The BMI270 also reports its own temperature. That is the chip's temperature inside the case, warmed by the ESP32, not the room temperature, so it shouldn't be shown as "inside". For a real inside temperature on the aircon card, a Grove sensor such as M5Stack's ENV unit would do it. The Grove port can't hold that and the IR unit at the same time without a hub.

## 5. Compass

The BMM150 magnetometer works with ESPHome (`aux_device: BMM150`, `magnetic_field_x/y/z`) but is not useful here:

- The Atom sits next to the RedVision gear, near battery and charger cables that carry tens of amps of DC. Each of those makes a magnetic field that changes with the current, swamping the Earth's much weaker field.
- The van's steel chassis, the fridge and speaker magnets distort the field further. Correcting for that (hard and soft iron calibration) means rotating the whole sensor through every direction, which means turning the van around in a full circle, and redoing it whenever the load changes.
- The only caravan use, which way the van faces for solar or a satellite dish, is better done with a phone's compass held away from the van.

Recommendation: leave the compass out.

## 6. Summary

| Idea | Feasible | Effort | Main risk | Needs Shane |
|---|---|---|---|---|
| Screen with five pages | Yes, stock components | 2 to 3 days | Two screen revisions | Revision check, bench look and feel |
| Button (pages only) and reset countdown | Yes | Included above | None of note | Button feel, reset still at 10 s only |
| Screen settings on the web page, with night mode | Yes | 1 to 2 days | Run-time rotation unverified, solar "dark" on dull days | Defaults look right, night mode timing |
| IR climate entity for the CTT 28 | Yes, protocol known and tested on a CTT | 3 to 4 days with page card | Line of sight from the mount | Remote reach test, then bench test in the van |
| Following the handheld remote | Yes, with a Grove IR unit (about US$4) | Half a day | Doesn't see the ceiling touch button | Fit the unit, press the remote |
| Battery guard for the aircon | Yes, unique to this firmware | Included above | Getting the default right | Choose the rule |
| Level indicator | Yes | About 1 day | Mounting must not shift | Compare against a spirit level |
| Movement sensor | Yes | Half a day | False alarms, no alert path without Home Assistant | Threshold tuning |
| Compass | Works, not useful | | Steel and DC cables | Nothing |

## 7. Recommended first step

Two small things, done together, answer the open questions before any larger work:

1. **Shane, about 10 minutes in the van, no firmware:**
   - Note where the Atom would sit.
   - Do the handheld remote reach test from that spot (section 3).
   - Check which screen revision his S3R has. The ship date may settle it. If not, the bench build below will.
2. **A bench build on the spare S3R (never the van unit):**
   - The screen with the Battery and Open the page (QR) pages.
   - Screen timeout.
   - The tap, hold and reset countdown button.
   - Brightness, screen timeout and night mode as settings on the page.

   That one build settles the screen revision, the real flash and RAM cost, the legibility and the button feel. Everything else in this proposal builds on top of it.

If the reach test passes, the IR climate entity is the next most valuable piece, because the protocol work is already done and tested. Otherwise, order a Grove IR unit first, which also gives the receiver for following the handheld remote.

## 8. Sources

**This repository** (branch `caravan`, commit `c49b780`):

- `firmware/caravan-atoms3r.yaml`, `caravan-common.yaml`, `caravan-switches.yaml`, `caravan-tailscale.yaml`
- `components/caravan_auth/caravan_auth.h`
- The build output in `firmware/.esphome`: Freenove S3 build of 14 December 2026, sizes read from `firmware.elf` with `llvm-size`, and `partitions.csv`

**ESPHome 2026.11.3**, from the local build venv: `components/mipi_spi/models/m5stack.py`, `components/lp5562/`, `components/bmi270/`, `components/motion/`, `components/qr_code/`

**M5Stack:**

- AtomS3R documentation and pin map: <https://docs.m5stack.com/en/core/AtomS3R>
- AtomS3R product page (SKU C126): <https://docs.m5stack.com/en/products/sku/C126>
- Unit IR (U002): <https://docs.m5stack.com/en/unit/ir>

**Webasto:** Cool Top Trail 28 operating and installation instructions, 9042924B (July 2023), supplied by Shane. Sections 4, 6.1, 6.4 to 6.17, figure 33, technical specifications (section 10) and the declaration of conformity (figure 59).

**Infrared protocol:**

- gszigethy, HA-Webasto-Cool-Top-Trail: <https://github.com/gszigethy/HA-Webasto-Cool-Top-Trail>. Its protocol notes are in `docs/ir-protocol.md` and its physical test results in `docs/validation.md`.
- mrmees, esphome-houghton-ac: <https://github.com/mrmees/esphome-houghton-ac>. The protocol spec is in `docs/protocol-spec.md`.
- IRremoteESP8266: <https://github.com/crankyoldgit/IRremoteESP8266>. Issues [#1797](https://github.com/crankyoldgit/IRremoteESP8266/issues/1797), [#2009](https://github.com/crankyoldgit/IRremoteESP8266/issues/2009) and [#2247](https://github.com/crankyoldgit/IRremoteESP8266/issues/2247).
- SmartIR (searched, no entry for this unit): <https://community.home-assistant.io/t/smartir-control-your-climate-tv-and-fan-devices-via-ir-rf-controllers/100798>

**Webasto Cool Top Trail 34 manual**, with the "Belaire H3400 / Cool Top Trail 34" declaration: <https://www.caravansplus.com.au/pdf/051506_WEBASTO_ROOF_AIRCON_CTT34-2.pdf>

**Houghton Leisure Products** (read 14 December 2026): the home page and model list at <https://houghtonleisure.com/> and <https://houghtonleisure.com/products/>, the H3400 and H2400D pages under <https://houghtonleisure.com/products/>, and the FAQ (remote, touch pad, H3400A Wi-Fi) at <https://houghtonleisure.com/faq/>

**Houghton Belaire in Australian retail:** <https://www.mygenerator.com.au/brand/houghton-belaire/>, <https://www.caravanrvcamping.com.au/caravan-air-conditioner/houghton>, and the spare remote at <https://www.caravanrvcamping.com.au/houghton-belaire-spare-remote-control-for-roof-top-air-conditioner>. Dometic distributing Truma and Air Command: <https://mygenerator.com.au/blog/comparing-the-best-caravan-aircons>

**CI-BUS** (read 14 December 2026): the CTT 28 manual, chapters 4, 5.7 and 5.14 (optional CI-BUS unit, two-pin Molex Mini-Fit Jr. lead, ID switch). CIVD's description at <https://www.civd.de/en/artikel/ci-bus-board-management-system/>. "Modified LIN bus" from the Pekaway forum at <https://forum.pekaway.de/t/ci-bus-camper-buss-system/1592>. The EH21 talk on reverse engineering the caravan LIN bus, at <https://www.classcentral.com/course/youtube-eh21-ci-bus-nda-oweh-ein-tiefer-einblick-in-den-caravan-lin-bus-306980> (not watched).
