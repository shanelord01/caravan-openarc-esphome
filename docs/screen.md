# The AtomS3R's screen

The AtomS3R has a small screen. It shows everything at a glance, and the address of the page as a QR code to open on a phone.

## Pages

| Page | What it shows |
|---|---|
| Battery | Charge, voltage, current, charging stage and temperature, and how much the loads are drawing |
| Charging | Solar, mains and vehicle charging |
| Tanks | Each tank's level |
| Aircon | The air conditioner, when it's turned on (see [air conditioner](aircon.md)) |
| Connections | The display, Wi-Fi, remote access (VPN) and Home Assistant |
| Open the page | A QR code that opens the page |

A new unit that hasn't joined Wi-Fi shows a QR code on every page while its setup hotspot is open, for an hour after it starts. Scan it to join the hotspot. A unit away from its saved networks shows that QR code on **Open the page** once the hotspot opens.

## The button

Press the screen to use the button under it.

| Press | What it does |
|---|---|
| Tap | Next page. If the screen is dark, the first tap only wakes it |
| Hold 1 to 3 seconds | Back to the battery page. On the aircon page, turns the aircon on or off |
| Hold past 4 seconds | A countdown warns that the passwords are about to be cleared |
| Hold 10 to 60 seconds | Clears the passwords (see [access](sign-in.md)) |

## Settings

An admin sets the screen in Settings, **Display**, under **Screen on the unit**. **Brightness** has how bright it is, how soon it turns off and night mode. **Pages** has which pages show (the battery page always does) and how soon it goes back to the battery page. **Rotation and chip** has which way up it is. The default is upright with the USB cable out of the bottom.

Night mode dims the screen or turns it off at night. **When dark** goes by the solar panel, about 15 minutes after its voltage drops near zero, until first light. **Set hours** goes by the clock, between the hours you choose. Until the unit has the time from the internet, Set hours go by the solar panel too.

## Updates

While the unit installs an update from GitHub, the screen shows **UPDATING**: first "Waiting for Wi-Fi", then "Checking for the update", then "Installing the update". If the screen has gone dark, tap it to wake it. Don't unplug the unit until it restarts on the battery page, which takes a minute or two. If it can't install the update within 5 minutes, it restarts on the version it had.

## Timezone

Set hours need the unit's timezone. When an admin opens Settings, **Display**, **Brightness** and the unit has no timezone yet, the page sets it to that phone's or computer's. With **Set hours** chosen, that page shows the unit's timezone, and a button to use your device's when they differ, for example after you travel to another state.
