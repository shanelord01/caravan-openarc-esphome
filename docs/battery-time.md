# How long the battery lasts

The Status card says how long the battery lasts at current use, or when it will be full. The unit works it out, so its page, both apps and Home Assistant show the same time.

| On the card | What it means |
|---|---|
| **18 h left**, to 20% at current use | The charge reaches 20% in about 18 hours if nothing changes |
| **Over 2 days left** | Too far off to give a useful time |
| **1 h 10 min**, until full | At the rate it has been charging |
| **Charging slowly**, on solar alone | The sun left today isn't enough to fill it |
| **Holding steady** | Charging matches use |
| **Working it out** | Use or charging just changed, so it waits: about 10 minutes, or 20 to 25 after unplugging. On solar, it also waits until it has a day of solar to go by |
| **Timing this charge** | A lead-acid battery slows down over the last 20%. The unit times that once, then uses it |
| **Nearly full** | The charger is finishing off |
| **Over 2 days to full** | The charge is only just ahead of use |
| **At or under 20%**, needs charging | The charge has reached the level the time counts down to |

A full battery on charge shows no time.

## What it counts down to

Few batteries should be run flat. The time counts down to 20% for lithium and 50% for gel, AGM and other lead-acid types, going by the battery type set in RedVision. To change it, open **Settings**, the page for your van, then **Battery**, and pick another level under **Time left**. It only changes the time shown.

If your system turns things off at a higher charge than that, set the same level there, so the time ends when the power does.

## How it's worked out

The unit averages the battery current over 5 minutes at a time and keeps the last hour. A fridge that starts and stops evens out over that hour. When something big goes on or off for good, it goes by the use since then. Something big that comes and goes, like an air conditioner, is averaged in. Plugging in or unplugging mains or the vehicle starts it again, and after sunset it goes by the use since dark.

The time is the charge left above the cutoff, from RedVision's state of charge and the battery capacity set there, divided by that average. It's rounded: to 5 minutes under 2 hours, half an hour under 10 hours, and an hour past that.

It can only go by use so far. If you turn on the air conditioner later, the battery won't last as long. It's also only as good as RedVision's state of charge and capacity, so check that the capacity matches your battery. No time shows while the battery is calibrating.

Readings over 15 minutes old don't count. If **Check Every** is set to more than that, Home Assistant shows no time for part of each wait. Opening the page or an app connects to the display, and the time shows after a minute or so.
