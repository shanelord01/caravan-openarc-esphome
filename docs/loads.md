# See what's using power

The battery card on the home page shows the whole load, like **8.7 A**. Tap that figure and the card opens to show where the power is going: each switch that's on, what it draws, and the rest under **Mixed**. Tap it again to close it. Each switch has its own colour in the bar, matching the dot next to its name, and Mixed is grey.

<p align="center"><img src="images/loads-home.png" width="300" alt="The battery card with Loads open: Fridge 4.5 A, Starlink 3.6 A, GPS 0.1 A and Mixed 0.5 A, each in its own colour"></p>

**Loads**, at the bottom right of the card, opens the Loads page, with the same split and the watts for each.

<p align="center"><img src="images/loads-page.png" width="300" alt="The Loads page: what is using power now"></p>

## Two ways to learn

REDARC measures the total load, but not what each switch uses. So the unit works it out by watching the load as things turn on and off.

- **As you use it** needs no setup. It learns each switch as you use it, while the unit is connected to the display.
- **Step by step** (Beta) is more accurate. Openarc turns its switches off, then measures them one at a time. You help with things it can't switch, so they get a name and a figure too.

Everyday learning never changes a figure you measured. If the last few results keep coming out different, **Add or measure more** marks that switch **Changed?**. Tap it and choose which figure to keep.

## Learning as you use it

When you turn a switch on, the load goes up. When you turn it off, the load comes back down. The unit compares the load before the change with the load from 3 to 10 seconds after it. The difference is what that switch draws. If you turn something on for a few seconds and straight off again, it compares the load while it was on with the load before and after.

For example, if the load is 5.0 A and you turn the kitchen light on, and it settles at 6.9 A, the kitchen light draws about 1.9 A.

If the load is jumping about at the time, the unit skips that change rather than learn something wrong. Settings, **Your van**, **Loads**, **Learned so far** lists the switches still to learn and says whether the load is steady enough to learn one now. You only see it until you've used Step by step.

To teach it quickly:

1. In Settings, **Display**, **Bluetooth**, set the connection to **Always on**. On **Connect when in use** it only learns while the page or app is open. While it's on Always on, the RedVision app can't connect.
2. Wait until **Learned so far** says **Steady**.
3. Turn one thing on for about **20 seconds**, then off. Wait 20 seconds before the next.

You can also just use everything normally. It learns as you go.

### Things that draw more at first

Some things draw more when they start than they do later. The unit keeps two figures for each switch: one from when it turns on, and one from when it turns off after at least 10 minutes on. It uses the first for 10 minutes, then the second.

### Fridges

A fridge's compressor often starts 10 to 40 seconds after it gets power, and stops between cycles. So for a fridge the unit also checks the load up to 50 seconds after you turn it on and uses the higher figure. A fridge's draw can also climb for several minutes once the compressor is running, so it keeps the highest figure it has measured, not an average. Turning the fridge off after it has been running measures it best. A result well under its figure, when the compressor was resting, is set aside. One well over it counts only once a second result agrees, in case something else started at the same moment.

The unit treats a switch as a fridge if its RedVision name says Fridge or Freezer, or if you choose **Fridge or freezer** for it in Step by step.

### Things with their own battery

Something with its own battery, like a Starlink battery, draws more while that battery fills. Choose **Has its own battery** for it in Step by step. The extra is then counted as its own for up to two hours after it turns on.

## Step by step (Beta)

Settings, **Your van** (or Your camper, Your motorhome, Your 4WD or Your setup), **Loads** has it, for the admin only. Allow 30 minutes or more. You need to be at the van, on the same Wi-Fi as the unit.

To ensure a good baseline, if you have a fridge it will be turned off while it runs. If Openarc can't switch your fridge, turn it off and back on yourself.

<p align="center"><img src="images/loads-settings.png" width="300" alt="Loads in Settings, after a first run: Add or measure more, and Do it all again"></p>

### The first run

Tap **Start**.

**1. Choose what happens to each switch.** Openarc remembers your choices.

| Choice | What Openarc does |
|---|---|
| **Measure** | Turns it off, on for 30 seconds, then off again |
| **Fridge or freezer** | Turns it off first and back on first |
| **Has its own battery** | Turns it off last and measures the drop. Leave it on when you're asked to turn things off by hand |
| **Water pump** | For a pump that runs when you open a tap. Measures it with the taps closed like the rest, then asks you to open one |
| **Keep on** | Never switches it. Use this for your router, alarms, medical gear and whatever powers the Openarc unit |
| **Leave alone** | Never switches it. Turn it off yourself if it's safe to |

Use **Leave alone** for heaters, inverters, anything that moves or heats, and pumps that don't stop by themselves, like a grey water pump. Measure them only if you know it's safe. If a heater runs from one of these switches, turn it off at its own control and wait until it has completely stopped, including any fan.

If you choose Water pump for more than one switch, you also say whether they run the same pump. Some vans have one pump and a switch for each tank that opens its valve. Openarc then measures the pump running once, and counts it once when more than one of those switches is on.

You also say which switch powers the unit and which powers your Wi-Fi. If one does, it stays on Keep on, or the unit would turn itself off or you'd lose the page.

Say whether you have a heater, hot water or both that you turn on and off at their own control. They can run on diesel, gas or 12 V. If one unit does both, set Heater to Yes and leave Hot water on No. Leave them on No if you have neither.

**2. Read the warning.** Things turn on by themselves, so make sure nothing you set to Measure could cause harm, and nobody is working on the electrics. Batteries in things like Starlink need to be full before you start.

**3. Turn things off.** Openarc turns its switches off. You turn off the things it can't switch. Openarc only asks about a heater or hot water if you said you have one. It asks about each on its own. If it's running, leave it on until you're asked. Openarc then measures it as it goes off. If it's off, make sure it can't start by itself, then tap **No, it's off**. If you've just turned it on, its load can jump for a few minutes. Tap **Yes, measure it** once it's heating normally. One that heats on and off by itself needs to be heating when you tap. If it couldn't be measured, Openarc asks if it's still on, and you can measure it again. Some gas ones draw next to nothing, so nothing is added.

**4. Save what's always on.** Once the load has been steady for 30 seconds, tap what's still on, like a router or cameras, and save.

**5. One at a time.** Openarc measures each switch. Next it turns each water pump on again and asks you to open a cold tap, then to close it after 30 seconds. If a tank is empty, tap **Skip**. Then you can name and measure things without a switch, like a roof fan.

Some systems turn on a second output with the one you switch. Openarc notices when that output goes on and off with the one it's measuring, and counts the two as one. If several switches turn on the same output and it draws something itself, set it to **Measure** too, or its draw is counted once for each of them.

**6. Finish.** Openarc turns back on what was on before, fridge first. Turn back on anything you turned off by hand.

**Need more than 30 minutes?** In the last minute it counts down and you can add 5 or 10 more minutes, each time it asks. If nobody answers, it stops and puts everything back. If it's partway through measuring something, that one isn't saved.

### Add or measure more

Once you've done a run, **Loads** in Settings shows how many are measured and how many are to go. Tap **Add or measure more** and pick what you want:

- switches that aren't measured yet, or one you want to measure again
- a heater or hot water with its own control. Have it running before you start.
- something else without a switch, like a roof fan. Type its name.

It starts the same way as the first run: everything off, then the baseline. It compares the baseline with last time. If they match it says **Baseline confirmed** and measures only what you picked. If it's higher, something is still on, or there's something new that's always on. If it's lower, something that's always on is turned off, or gone. Fix it and it checks again, or save the new figure. It won't measure until the baseline matches or you save a new one. What you've measured is kept.

Anything under **Done** opens to show its figure, change what it is, measure it again or forget it.

**Do it all again** goes back to the first step and measures everything.

### Stopping

Press **Stop** at any time. It also stops when its time runs out, if master power goes off, RedVision goes into Storage mode or the display disconnects, or if the unit restarts. What you've measured is kept.

However it ends, Openarc puts everything back as it was by itself, fridge first. If the display is disconnected or master power is off, it waits and does it as soon as it can. It keeps trying a fridge until its switch reports that it's on. If another switch doesn't respond, Settings, **Loads** lists it for the admin. If a bad update makes the unit go back to its old version, it tries to put everything back first, for up to 10 minutes. It can't if it crashes again before it's done, can't reach the display, or master power is off. Check your fridge if that happens.

Nothing about a run shows on the home page.

If you switch something yourself while it runs, it stays how you left it, except the fridge, which goes back on. Openarc can't always tell it was you within about 15 seconds of master power or Storage mode changing, the unit restarting, or Openarc switching that same item. The same goes for something you turn off within 5 seconds of Openarc turning something else off, as it may have gone off by itself with it. If that happens, switch it again. If a switch turns on a second output by itself and you had turned that second one off, it comes on again when Openarc turns the switch back on.

> **Stay nearby.** Openarc switches through its Bluetooth link to the display. If that drops, the fridge may stay off, or the item being measured may stay on, until it reconnects. You may need to use the display.

### When it won't start

It won't start while the Storage Profile or Storage mode is on, master power is off, a switch hasn't reported its state yet, or the unit is reading names from the display. While it runs, the unit doesn't read names again.

## Can it mix things up?

It's built to avoid it:

- **Two things at once:** if another switch changes too close to it, the unit can't tell which one made the difference, so it skips that measurement. Turning on **All Lights** teaches it nothing for that reason.
- **Something starting by itself:** if the fridge compressor or a pump kicks in at the same moment you flick a light, that one measurement will be off. Once two results agree, one that doesn't is set aside until a second backs it up.
- **A real change:** if you swap a globe or plug in something bigger, the unit takes the new figure once two results agree on it. Measure it again with **Add or measure more**, or use **Start over**.

## What "Mixed" means

Mixed is everything not on a switch, like fans and always-on gear.

On the Loads page, tap Mixed to see the names you gave in Step by step: what's **always on**, and what **may also be on**. It can't tell which of those is running, as it only sees one total. Guests don't see the names.

The unit keeps a baseline: what is drawn apart from the switches. If you saved one in Step by step, it uses that. If not, it works one out whenever every switch that's on has been on for 10 minutes and has a settled figure, and none is a fridge or has its own battery. Until then it keeps the last one. **Always on**, in **Add or measure more**, says which switch it's waiting for.

Learned switches that are on share the load above the baseline. Switches that draw the same whenever they're on, like lights, take what they draw first. The fridge takes what's left, up to the most it draws, so it follows its compressor. The rest is Mixed. Turning a switch on doesn't take from the baseline.

The load jumps about from second to second, so the split uses the average of the last 30 seconds. It starts again 3 seconds after a switch changes, so a light still shows up quickly.

Something you can't switch that starts while the fridge is running, like a roof fan, is counted as fridge until the fridge reaches the most it draws.

If Mixed looks high, something you can't switch is using power.

## Getting it started

The split appears on the home page once the unit has learned at least one switch. Until then the battery card shows Loads as a plain figure, as before.

## How accurate it is

The figures are good for things that draw a steady amount, like lights, a GPS or a router. They're rougher for things that change by themselves:

- **A fridge** draws a lot while its compressor runs and very little between cycles. Its figure is the most it draws running, and it's shown drawing what's left above the baseline, up to that. The Loads page marks it **varies**. If you change the fridge, measure it again, or open it in **Add or measure more** and tap **Forget this figure**.
- **Water pumps** draw far more while a tap is open. One you measured in Step by step shows its figure with the taps closed, and goes up when the load jumps by about what the pump adds, until it drops back. Openarc can only go by the size of the jump. Anything else that draws about as much as the pump, such as a fridge starting, can be taken for a tap while a pump switch is on. If a resting fridge could explain the jump, Openarc picks whichever is closer, and stops counting it as a tap after 5 minutes. Otherwise it can last up to 30 minutes. A tap that's only open a little may not be noticed. A pump you haven't measured this way counts as one steady figure.
- **An inverter** draws more as you plug more into it.

If switches like lights add up to more than the load above the baseline on their own, they're scaled down together, and the fridge gets what's left, down to nothing. The split never adds up to more than the total load.

Watts are worked out from the amps and the battery voltage.

## Show, hide or start over

Settings, **Your van**, **Loads** also has:

- **On the home page**, **Show** or **Hide**. Hidden, Loads goes back to a plain figure on the home page.
- **Start over**, with three choices. Your item names and the energy totals in Home Assistant are kept.
  - **Forget learned figures** forgets what it learned from everyday use. Figures you measured are kept.
  - **Work out always on again** drops the baseline you saved. The unit works out its own.
  - **Forget everything** forgets the measured figures and the baseline too.

## In the apps

The iPhone and Android apps show the same split and names. Step by step (Beta) runs on the unit's page, not in the apps.

## In Home Assistant

The unit adds up the energy each switch uses, so Home Assistant's Energy dashboard can show where your battery goes over a day or a week. See [Add it to Home Assistant](home-assistant.md#energy-dashboard).
