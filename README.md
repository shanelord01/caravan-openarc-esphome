# Openarc

**Remote Access for Redarc**

See your caravan's battery and water tanks on your phone, tablet or computer, and switch the lights and pumps from anywhere in the van. It also works with Home Assistant, and with Tailscale if you want to check the van from home.

It runs on a small ESP32-S3 board (an M5Stack Atom or a Freenove board) that plugs into USB power near your REDARC RedVision display and talks to it over Bluetooth. On your Wi-Fi the unit is called `openarc`, so its page is at `http://openarc.local`. Nothing is wired into the caravan, and RedVision settings only change when an admin applies them.

Works with caravans that have a REDARC RedVision display and Manager with TVMS Rogues. Vans with a TVMS1280 should work too, but none has been tried yet. The unit reads your switches and tanks from RedVision itself, so it isn't tied to one brand. A [template](templates) for your brand or model fills in names, icons and the All Lights switch. Zone RV has one so far, and you can save your own setup as a template to share.

**[Try the demo](https://shanelord01.github.io/caravan-openarc-esphome/demo/)**: the full page with a sample caravan, running in your browser. Switch lights and pumps, change colours, apply a template or run the setup. Nothing is connected to a real van, and changes stay in your browser.

> This is a community project. It is not made, supported or endorsed by REDARC or Zone RV. Use it at your own risk. It does not replace the RedVision display or app, and it does not change how your system is set up.

<p align="center">
  <img src="docs/images/home-summer.png" width="260" alt="Home page: battery, charging, water tanks and switches">
  <img src="docs/images/home-winter-dark.png" width="260" alt="Winter colours in dark mode">
  <img src="docs/images/settings.png" width="260" alt="Settings page">
</p>

## What it does

- **Battery:** charge level, voltage, current in and out, and charging stage.
- **Charging:** whether mains, the car or solar is charging, and how much.
- **History:** tap the battery to see its charge over the last 24 hours, its lowest and highest charge each day for a month, and solar each day and hour. The RedVision display keeps this history, so it covers times the page wasn't open.
- **Loads:** tap Loads in the battery card to see what's drawing power now, split between the switches that are on and the rest. The unit learns what each switch draws when it turns on or off, and gives Home Assistant the energy each one uses for its Energy dashboard. Hide it in Settings, **Your van**, **Loads**. See [how Loads works](docs/loads.md).
- **Water:** each tank's level, with a warning when water is low or grey water is nearly full. Tanks show in name order with grey water last, and you can change the order.
- **Switches:** lights, pumps, fridge, inverter, Starlink and more, with the names you set in RedVision. Rename them, change icons, or hide ones you never use.
- **Dimming:** mark the lights that dim in Settings, **Your van**, **Switches and template**. Their icon switches them on and off, and the rest of the tile opens a brightness slider. Home Assistant gets a brightness for each one.
- **RedVision settings:** battery type and size, charge and current limits, alarms, Touring or Storage mode and night mode, under Settings, **Your van**. The page warns before a change that makes the battery recalibrate or turns outputs off.
- **Storage profile:** for a parked van, lowers the AC current limit and turns off every output you haven't ticked to stay on. Turning it off puts them back.
- **Screen (AtomS3R):** battery, charging, tanks and connections at a glance, and a QR code that opens the page. Night mode dims it or turns it off when the solar panel goes dark or between set hours. See [the screen](docs/screen.md).
- **Air conditioner (Zone RV, AtomS3R):** the Webasto aircon in Zone RV vans, from the page, the unit's screen and Home Assistant. The AtomS3R sends to it by infrared, which reaches only with the unit right under the aircon. It's off until turned on in Settings, **Your van**, **Air conditioner**. See [air conditioner](docs/aircon.md).
- **Any screen:** one column on a phone, and on a tablet or computer the battery, charging and water sit beside the switches.
- **Looks:** spring, summer, autumn and winter colours, in light or dark mode.
- **Access:** an admin password for settings, with backup codes, an optional access password for family and friends, and kiosk mode for a tablet in the van.
- **Updates:** the page tells you when a new version is out, and installs it with one tap.
- **Home Assistant:** everything shows up in Home Assistant automatically.
- **Remote access:** with Tailscale on your caravan router, or on the unit itself (AtomS3R or Freenove board).
- **Diagnostics:** the unit lists its last 12 restarts and why each happened, and shows the newest in Home Assistant. Turn on the crash report in Settings, **This unit**, **Diagnostics**, and it keeps its last 3 crashes too, even after a power cut, to send in a GitHub issue.

## What you need

| | |
|---|---|
| **A small ESP32-S3 board** | An M5Stack AtomS3 Lite (cheapest) or AtomS3R, or a Freenove ESP32-S3-WROOM (N8R8). The AtomS3R and the Freenove board have extra memory, so they can run Tailscale and the Openarc Remote app by themselves. See [which board to buy](docs/install.md#which-board-to-buy). |
| **A USB-C cable and power** | A USB socket in the van near the RedVision display. The unit uses very little power. |
| **A computer with Chrome or Edge** | Only for the first install. After that, updates come over Wi-Fi. |
| **Wi-Fi in the van** | Your caravan's router or a phone hotspot. |

## Get started

1. **[Install](docs/install.md)** the software onto the unit from your web browser, and connect it to your Wi-Fi.
2. **[Set it up](docs/install.md#set-it-up):** open the page, find your display, pair, and choose an admin password. A step-by-step setup walks you through it.
3. **[Put it on your home screen](docs/home-screen.md)** so it opens like an app.

Then, if you want:

- **[See what's using power](docs/loads.md)**
- **[Add it to Home Assistant](docs/home-assistant.md)**
- **[Check the van from anywhere with Tailscale](docs/remote-access.md)**
- **[Read about security](docs/security.md)**, especially if the van is stored away from home
- **[Build your own app](docs/build-an-app.md)** for the unit: pairing, the API and what each reading means

Every feature is explained with screenshots in the **[wiki](https://github.com/shanelord01/caravan-openarc-esphome/wiki)**. Questions and van templates go in **[Discussions](https://github.com/shanelord01/caravan-openarc-esphome/discussions)**.

If something isn't working, see [Troubleshooting](docs/troubleshooting.md) and [Access, passwords and kiosks](docs/sign-in.md).

## Updates

The unit checks for a new version twice a day. When there is one, the home page shows **Update ready**. Open Settings and tap **Install update**. The unit restarts with Bluetooth off to install it, so the page and the display link drop for a minute or two. Your settings stay as they are. If an update doesn't finish, the unit keeps its old version, and if a new version can't start properly, it goes back to the one it had.

Versions are numbered like `1.00.00`: the last two digits go up for fixes, the middle two for new features.

## For developers

- Firmware: [`firmware/`](firmware) (shared config in `caravan-common.yaml`, switches and tanks in `caravan-switches.yaml`, one file per board).
- Van templates: [`templates/`](templates), with the format and how to add a van.
- Components: [`components/redarc_rbus`](components/redarc_rbus) (the REDARC Bluetooth bridge), [`components/caravan_auth`](components/caravan_auth) (sign-in, access levels, backup codes and kiosks), [`components/tailscale`](components/tailscale) (Tailscale on the unit), [`components/crash_report`](components/crash_report) (why the unit restarted, and its last crashes).
- Page: [`web/caravan_ui.js`](web/caravan_ui.js), served by ESPHome's web server.
- Demo: [`web/demo/demo.js`](web/demo/demo.js) stands in for the unit, so the page runs in a browser with a sample caravan. Each release publishes it at `/demo/` with that release's page.
- Releases: push a tag like `v1.00.00`. [`.github/workflows/caravan.yml`](.github/workflows/caravan.yml) builds every board, publishes the web installer and update files to GitHub Pages, and makes a GitHub release with each board's `.elf` file for decoding a crash report.
- The protocol notes and original component documentation are in [docs/upstream-readme.md](docs/upstream-readme.md).

Build locally:

```bash
esphome -s components_source ../components compile firmware/caravan-atoms3-lite.yaml
```

## Credits and licence

Based on [duarte-hub/redarc-rbus-esphome](https://github.com/duarte-hub/redarc-rbus-esphome), which worked out the REDARC Bluetooth protocol. MIT licence: see [LICENSE](LICENSE). Icons from [Material Design Icons](https://pictogrammers.com/library/mdi/) (Apache 2.0).

REDARC, RedVision and Zone RV are trademarks of their owners and are used here only to say what this works with.
