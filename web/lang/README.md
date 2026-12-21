# Languages for the unit's page

The page the unit serves (`web/caravan_ui.js`) is written in English. Each file here adds a
language: it pairs the page's English text with its translation. The release build puts every
language into the page, so they work without internet.

The page picks the language from the phone or computer. Settings, Display, Appearance, Language overrides
it for that device only. Text a language does not cover shows in English, so a half-finished
translation still works.

## Add or update a language

1. Copy `en.json` to a file named by the language code, such as `de.json`, `fr.json` or `pt-br.json`.
2. Set `"@name"` to the language's own name, such as `"Deutsch"`.
3. Replace each English value with the translation. Leave a value empty (`""`) to show the English.
4. Keep every `{name}` part as it is, in the place the sentence needs it. It stands for a number,
   a switch name or an address.
5. Run `python3 web/lang/lang.py check`, then open a pull request.

Translations are plain text. Markup such as `<b>` is refused.

Some sentences on the page are split by bold words or buttons, so they arrive as pieces, such as
`Tap the` and `button (the square with an arrow).` Translate each piece so the sentence reads
in order.

## What stays in English

Switch and tank names (they come from the RedVision display or the owner), van templates, the
unit's log, restart reasons the firmware reports, and names Home Assistant shows.

## When the page's English changes

`en.json` lists every text the page shows. To rebuild it, open the demo page
(`web/demo/index.html`, served from any local web server alongside a copy of `caravan_ui.js`) and
run `openarcCollectText()` in the browser console. It visits every view and downloads the text it
found. Then:

```
python3 web/lang/lang.py en ~/Downloads/en.json
python3 web/lang/lang.py test
python3 web/lang/lang.py check
```

`lang.py en` drops the demo's sample names and numbers, turns text with numbers in it into
`{name}` patterns, and adds messages the demo does not show (the `PATTERNS` and `EXTRA` lists in
`lang.py`). `lang.py check` then lists, for each language, the text it no longer matches.

## The test language

`qps.json` (Test (accents)) puts every text in brackets with accents, so English the page leaves
untranslated stands out. It is marked `"@test": true`, and `lang.py bundle` leaves it out of a
release unless given `--test`. Rebuild it with `lang.py test`.
