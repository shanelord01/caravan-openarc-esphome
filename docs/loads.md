# See what's using power

The battery card on the home page shows the whole load, like **8.7 A**. Tap **Loads** under that figure and the card opens to show where the power is going: each switch that's on, what it draws, and the rest under **Mixed**. Tap **Loads** again to close it. Each switch has its own colour in the bar, matching the dot next to its name, and Mixed is grey.

<p align="center"><img src="images/loads-home.png" width="300" alt="The battery card with Loads open: Fridge 4.0 A, Starlink 2.5 A, Kitchen Light 1.9 A, GPS 0.1 A and Mixed 0.7 A, each in its own colour"></p>

**More detail** opens the Loads page, which also lists every switch and what the unit has learned it draws.

<p align="center"><img src="images/loads-page.png" width="300" alt="The Loads page: using now, and what each switch draws"></p>

## How it knows what each switch draws

REDARC measures the total load, but not what each switch uses. So the unit works it out by watching.

When you turn a switch on, the load goes up. When you turn it off, the load comes back down. The unit notes the load just before you switched, waits 3 seconds for things to settle, then notes it again. The difference is what that switch draws. If you turn something on for a few seconds and straight off again, it compares the load while it was on with the load before and after.

For example, if the load is 5.0 A and you turn the kitchen light on, and it settles at 6.9 A, the kitchen light draws about 1.9 A.

A fridge is different: its compressor often starts 10 to 40 seconds after it gets power, and stops between cycles. For a switch named Fridge or Freezer in RedVision, the unit also checks the load up to 50 seconds after you turn it on and uses the higher figure. A fridge's draw can also climb for several minutes once the compressor is running, so it keeps the highest figure it has measured, not an average. Turning the fridge off after it has been running measures it best. A result well under its figure, when the compressor was resting, is set aside. One well over it counts only once a second result agrees, in case something else started at the same moment.

It does this every time a switch turns on or off, whether you switch it from the page, Home Assistant or the RedVision display, and averages the results for everything but a fridge. So the figures get steadier the more you use it. The Loads page shows how many times it has measured each switch.

## Can it mix things up?

It's built to avoid it:

- **Two things at once:** if another switch changes within about 6 seconds, it can't tell which one made the difference, so it skips that measurement. Turning on **All Lights** teaches it nothing for that reason.
- **Something starting by itself:** if the fridge compressor or a pump kicks in at the same moment you flick a light, that one measurement will be off. Once a switch has been measured four times, a result far from what it knows is set aside.
- **A real change:** if you swap a globe or plug in something bigger, the results will keep coming out different. After three in a row it accepts the new figure and starts again from there. You can also start over yourself with **Learn again**.

## What "Mixed" means

Mixed is everything not on a switch, like fans and always-on gear.

The unit keeps a baseline: what is drawn apart from the switches. It updates it whenever every switch that's on has been learned and isn't a fridge, so it follows fans that come and go. While the fridge is on, it keeps the last figure. Learned switches that are on share the load above the baseline. Switches that draw the same whenever they're on, like lights, take what they draw first. The fridge takes what's left, up to the most it draws, so it follows its compressor. The rest is Mixed. Turning a switch on doesn't take from the baseline.

Something you can't switch that starts while the fridge is running, like a roof fan, is counted as fridge until the fridge reaches the most it draws.

If Mixed looks high, something you can't switch is using power.

## Getting it started

The split appears on the home page once the unit has learned at least one switch. Until then the battery card shows Loads as a plain figure, as before.

To teach it quickly:

1. In Settings, **Display**, **Bluetooth**, set the connection to **Always on**. The unit only learns while it's connected to the display, so on **Connect when in use** it misses changes made while the page and app are closed.
2. Turn things on and off one at a time. Leave each one on for at least **6 seconds**, and wait about 6 seconds before the next. The unit needs a few seconds of steady load either side of a change to measure it.
3. Do each switch two or three times.

You can also just use everything normally. It learns as you go.

## How accurate it is

The figures are good for things that draw a steady amount, like lights, a GPS or a router. They're rougher for things that change by themselves:

- **A fridge** draws a lot while its compressor runs and very little between cycles. Its figure is the most it draws running, and it's shown drawing what's left above the baseline, up to that. The Loads page marks it **varies**. If you change the fridge, use **Learn again**.
- **Water pumps** only run while a tap is open.
- **An inverter** draws more as you plug more into it.

If switches like lights add up to more than the load above the baseline on their own, they're scaled down together, and the fridge gets what's left, down to nothing. The split never adds up to more than the total load.

Watts are worked out from the amps and the battery voltage.

## Show, hide or start again

Settings, **Your van** (or Your camper, Your motorhome, Your 4WD or Your setup), **Loads** shows how many switches the unit has learned. It also has:

- **Show** or **Hide**, to keep the split off the home page. Loads then goes back to a plain figure.
- **More detail**, which opens the Loads page.
- **Learn again**, which forgets what each switch draws and starts learning from scratch. Use it after you change lights or appliances. The energy totals in Home Assistant are kept.

Only the admin sees this page.

<p align="center"><img src="images/loads-settings.png" width="300" alt="Loads in Settings"></p>

## In Home Assistant

The unit adds up the energy each switch uses, so Home Assistant's Energy dashboard can show where your battery goes over a day or a week. See [Add it to Home Assistant](home-assistant.md#energy-dashboard).
