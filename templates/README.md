# Van templates

A template fills in the page for one brand or model of caravan: names, icons, which outputs start
hidden or are options, which lights dim, the tank order, and the outputs the "All Lights" switch
turns on and off. The unit finds the switches and
tanks itself. A template only changes how they look on the page.

The page reads this folder on GitHub live, so a template added here shows on every unit within a
few minutes, without a new release. Each release also builds the templates into the page, so the
list still works in a van with no internet. Owners pick one at the top of the Switches page (Settings,
Your van, Switches and template), which lists the templates that match their van first, with every brand
and a search box a tap away. The setup shows the matching ones, with the rest a tap away.

After a template is applied, the page asks "Working as intended?" with **Yes, keep it** and **Put
it back**. Put it back restores the names, icons, hidden switches, All Lights and template name
from before. If a save fails partway, the page puts everything back by itself.

## Folders

One folder per brand, one file per template, named after its `id`:

```
templates/
  index.json            built from the folders, never edited by hand
  zone-rv/
    zone-rv.json        suits the whole Zone RV range
  jayco/
    jayco-journey.json  (an example)
```

## Format

```json
{
  "format": 1,
  "id": "zone-rv",
  "name": "Zone RV",
  "brand": "Zone RV",
  "status": "project",
  "version": 1,
  "about": "Which vans it is for, in a sentence or two.",
  "match": ["48.15", "50.17"],
  "outputs": {
    "48.15": { "name": "Ceiling Lights", "icon": "ceiling" },
    "50.13": { "hidden": true, "option": true },
    "48.16": { "dim": true },
    "50.9": { "order": 1 }
  },
  "groups": {
    "All Lights": ["48.16", "48.17", "48.18", "48.19"]
  }
}
```

Each output is written as `node.channel`: the IO module's address and the channel on it. On a
TVMS Rogue, outputs are channels 12 to 21 and tank inputs 9 and 10. On a TVMS1280, outputs are
channels 4 to 14 and tank inputs 21 to 26. The page's "Save as a file" button writes them for you.

- `id`: lower case words joined by dashes. The file is `<id>.json`.
- `name`: what owners see in the list, like `Zone RV` or `Jayco Journey`.
- `brand`: the brand heading it is listed under. The folder is the brand in lower case with dashes.
- `status`: `project` for templates the project has checked on a van, `community` for ones shared
  by an owner. The page marks community templates "Shared by an owner".
- `version`: starts at 1. Raise it when a template changes, and units using it are told a newer
  version is available.
- `match`: outputs a van of this kind always has. The page suggests the template when the van has
  them all. Leave out options that only some vans have.
- `outputs`: only what differs from what RedVision already says. `name` (up to 24 characters)
  replaces the RedVision name, `icon` is one of the page's icon names, `hidden` starts it hidden,
  `option` marks it as fitted to some vans only, `dim` marks a light that dims, and `order` (1 to
  99) sets a tank's place on the home page. A template with no `dim` keeps the van's own dimming,
  and one with no `order` keeps its own tank order. Applying a template that changes which lights
  dim restarts the unit.
- `groups`: only "All Lights" for now. The page warns before applying a template whose All Lights
  includes something that doesn't look like a light.

Names in Home Assistant are not set by templates: Home Assistant shows "Module 1 Output 4" and so
on until they are renamed there.

## Adding a template from Discussions

Owners share templates in the [Templates](https://github.com/shanelord01/caravan-openarc-esphome/discussions/categories/templates)
category, using its form. To add one:

1. Save the file as `templates/<brand>/<id>.json`.
2. Set `brand`, `status` (`community` until it has been checked on a van) and `version` 1.
3. Remove the `redvision` names and anything personal in `name` or `about`.
4. Check `match` lists only outputs every van of that model has.
5. Run `python3 .github/scripts/templates.py` to rebuild `index.json`, and commit both.

The "Van templates" check runs on every change here. It fails if a file is wrong or `index.json`
is out of date, if `redvision` names are still in a file, or if two templates share a name. A
name can be up to 52 characters, without `~` or `|`, and can't end in a version like "v2".
