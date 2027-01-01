# Openarc

**Remote access for REDARC RedVision**

Openarc puts the RedVision system in your caravan, camper or 4WD on a web page. Check the battery, charging and water tanks, and switch lights and pumps, from a phone, tablet or computer on the same Wi-Fi. It works with Home Assistant, and with Tailscale for access from anywhere.

It runs on a small ESP32-S3 board (M5Stack Atom or Freenove) powered by USB, and connects to the RedVision display over Bluetooth. Once it's on your Wi-Fi, open `http://openarc.local`.

**[Try the demo](https://shanelord01.github.io/caravan-openarc-esphome/demo/)** in your browser with a sample caravan.

<p align="center">
  <img src="docs/images/home-summer.png" width="260" alt="Home page: battery, charging, water tanks and switches">
  <img src="docs/images/home-winter-dark.png" width="260" alt="Winter colours in dark mode">
  <img src="docs/images/settings.png" width="260" alt="Settings page">
</p>

> The Openarc firmware is a community project, and Openarc Remote is an independent app. Neither is made, supported or endorsed by REDARC or Zone RV. They don't replace the RedVision display or app. Use them at your own risk.

## Compatibility

You need a REDARC RedVision display and a Manager with TVMS Rogues. The TVMS1280 works too: one owner has confirmed their switches and tanks with version 1.09.09.

Switches and tanks are read from RedVision, so it isn't tied to one brand. [Templates](templates) fill in names, icons and the All Lights switch for a brand or model. Zone RV is the only one so far. You can save your own setup as a template and share it.

## Features

- **Battery and charging:** charge level, voltage, current and charging stage, with mains, vehicle and solar input.
- **History:** hourly charge for the last 24 hours, daily highs and lows for a month, and solar by day and hour.
- **Battery time:** how long the battery lasts at current use, and when it will be full. [How it works](docs/battery-time.md)
- **Loads:** what's drawing power now, and estimated energy use per switch for the Home Assistant Energy dashboard. [How it works](docs/loads.md).
- **Water:** tank levels, with a warning when water is low or grey water is nearly full.
- **Level sensor (optional):** with a SavvyLevel fitted, which way the van leans and by how much, with a saved rain position and hitch height. [How it works](docs/level.md).
- **Switches and dimming:** lights, pumps, fridge, inverter and other outputs. Rename, hide or change the icon of any switch, and set brightness on lights that dim.
- **RedVision settings:** battery type and size, current limits, alarms, Touring and Storage modes, and night mode.
- **Storage profile:** lowers the AC current limit and turns off every switch except the ones you choose to leave on.
- **Access control:** an admin password for settings, an optional password for family and friends, and a kiosk mode for a wall tablet. [Access and passwords](docs/sign-in.md).
- **Remote access:** Tailscale on your router, or on the unit itself with an AtomS3R or Freenove board. [Set it up](docs/remote-access.md).
- **Openarc Remote app (optional, paid):** another way to reach the unit from your phone, with no Tailscale account. You don't need it: the unit's web page is free and will stay free, on the same Wi-Fi as the unit and over Tailscale. The app is on the [App Store](https://apps.apple.com/app/id6848922802) and [Google Play](https://play.google.com/store/apps/details?id=app.openarc.remote), and details are at [openarc.au](https://openarc.au).
- **Home Assistant:** once you add the unit, its entities are created automatically. [Set it up](docs/home-assistant.md).
- **AtomS3R screen:** battery, charging, tanks and connection status, plus a QR code for the page. [The screen](docs/screen.md).
- **Appearance:** four seasonal colour themes, in light or dark.
- **Diagnostics:** the last 12 restarts and their causes, with optional crash reports.

### Air conditioner (Zone RV, AtomS3R only)

> [!WARNING]
> **Air conditioner control is unreliable.** Expect missed commands, and don't count on it when you're away.

The AtomS3R can send infrared commands to the Webasto air conditioner in Zone RV vans. There are two limits:

- **Range:** the AtomS3R's infrared light has a very short range. The unit has to sit directly under the air conditioner and point at it. Further away or at an angle, commands don't get through.
- **No feedback:** infrared is one-way. Openarc shows the last command it sent, not what the air conditioner is doing. It can't tell if a command was missed, or if someone used the handheld remote or the ceiling button.

It's off by default. See [air conditioner](docs/aircon.md) before turning it on.

## What you need

| | |
|---|---|
| **Board** | M5Stack AtomS3 Lite (cheapest), M5Stack AtomS3R, or Freenove ESP32-S3-WROOM (N8R8). Choose the AtomS3R or Freenove to run Tailscale on the unit itself or use the Openarc Remote app. The app is optional. See [which board to buy](docs/install.md#which-board-to-buy). |
| **Power** | A USB-C cable and a USB socket near the RedVision display. |
| **Wi-Fi** | A router or a phone hotspot. |
| **Computer** | Chrome or Edge, for the first install only. |

## Get started

1. **[Install the firmware](docs/install.md)** from your browser and connect the unit to Wi-Fi.
2. **[Set it up](docs/install.md#set-it-up):** pair with the display and choose an admin password.
3. **[Add it to your home screen](docs/home-screen.md).**

If it's stored away from home, read [security](docs/security.md) too.

## Updates

The unit checks for updates twice a day. When the home page shows **Update ready**, open Settings as admin and tap **Install update**. The page is unavailable for a minute or two while it installs. Your settings are kept.

To have updates install by themselves, turn on **Install updates automatically** in Settings, **This unit**. They install between 2 and 5 am, 3 days after the unit first sees a release, and wait if the page was just opened or a switch was just changed.

If a new version keeps crashing, or can't get back on your Wi-Fi, to your display or to remote access, the unit goes back to the version before. The page says so.

## Help

- [Troubleshooting](docs/troubleshooting.md)
- [Wiki](https://github.com/shanelord01/caravan-openarc-esphome/wiki): every feature, with screenshots
- [Discussions](https://github.com/shanelord01/caravan-openarc-esphome/discussions): questions and templates

## For developers

- Firmware: [`firmware/`](firmware), with one file per board. Shared config is in `caravan-common.yaml`, and switches and tanks are in `caravan-switches.yaml`.
- Templates: [`templates/`](templates), including the format and how to add one.
- Components:
  - [`components/redarc_rbus`](components/redarc_rbus): REDARC Bluetooth bridge
  - [`components/caravan_auth`](components/caravan_auth): sign-in, access levels, backup codes and kiosks
  - [`components/tailscale`](components/tailscale): Tailscale on the unit
  - [`components/crash_report`](components/crash_report): restart reasons and crash reports
- Web page: [`web/caravan_ui.js`](web/caravan_ui.js), served by ESPHome's web server.
- Demo: [`web/demo/demo.js`](web/demo/demo.js) simulates the unit. Each release publishes it at `/demo/`.
- App API: [build your own app](docs/build-an-app.md) covers pairing, endpoints and readings.
- Protocol notes and the original component documentation: [docs/upstream-readme.md](docs/upstream-readme.md).

Build locally:

```bash
esphome -s components_source ../components compile firmware/caravan-atoms3-lite.yaml
```

Updates are signed, so a release is built and signed off GitHub, then published by [`.github/workflows/caravan.yml`](.github/workflows/caravan.yml). See [releasing](docs/releasing.md).

## Credits and licence

Based on [duarte-hub/redarc-rbus-esphome](https://github.com/duarte-hub/redarc-rbus-esphome), which worked out the REDARC Bluetooth protocol. MIT licence: see [LICENSE](LICENSE). Icons from [Material Design Icons](https://pictogrammers.com/library/mdi/) (Apache 2.0).

REDARC, RedVision and Zone RV are trademarks of their owners.
