# Van templates

A template fills in the page for one brand or model of caravan: names, icons, which outputs start
hidden, and the outputs the "All Lights" switch turns on and off. The unit finds the switches and
tanks itself. A template only changes how they look on the page.

The setup on the page lists the templates in this folder, once a release has published them. An
owner can also load a template from a file, and save their own setup as one to share.

## Format

```json
{
  "format": 1,
  "id": "zone-rv",
  "name": "Zone RV",
  "about": "Which vans it is for, in a sentence or two.",
  "match": ["48.15", "50.17"],
  "outputs": {
    "48.15": { "name": "Ceiling Lights", "icon": "ceiling" },
    "50.13": { "hidden": true, "option": true }
  },
  "groups": {
    "All Lights": ["48.16", "48.17", "48.18", "48.19"]
  }
}
```

Each output is written as `node.channel`: the Rogue's address and the channel on it. Outputs are
channels 12 to 21 and tank inputs 9 and 10. The page's "Save as a file" button writes them for you.

- `match`: outputs a van of this kind always has. The page suggests the template when the van has
  them all. Leave out options that only some vans have.
- `outputs`: only what differs from what RedVision already says. `name` replaces the RedVision
  name, `icon` is one of the page's icon names, `hidden` starts it hidden, and `option` marks it as
  fitted to some vans only.
- `groups`: only "All Lights" for now.

Names in Home Assistant are not set by templates: Home Assistant shows "Rogue 1 Output 4" and so
on until they are renamed there.

## Adding your van

Set the page up the way you want it, then use Settings, Switches, "Save as a file". The file holds the page's title and every RedVision name, so check them for anything personal (like a family name) before sharing. Add the file
here, add a line for it to `index.json`, and open a pull request. Check that `match` lists only
outputs every van of that model has.
