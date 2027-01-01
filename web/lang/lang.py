#!/usr/bin/env python3
"""Language files for the unit's page (web/caravan_ui.js).

  lang.py en COLLECTED.json   write en.json from the text collected on the demo page (openarcCollectText)
                              and the whole sentences in caravan_ui.js
  lang.py check               check every language file against en.json
  lang.py test                rewrite qps.json, the test language: every text in brackets with accents,
                              so text the page leaves in English stands out
  lang.py bundle [--test] PAGE.js   put every language into the page, replacing "var LANGS = {};"

A language file maps the page's English text to the translation. "{name}" in a key stands for a
number or a name and must appear in the translation too. Keys starting with "@" are settings:
"@name" is the language's own name, shown in the language picker, and "@test": true marks a
language made only for testing, which "bundle" leaves out unless given --test.
"""
import json
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
PH = re.compile(r'\{(\w+)\}')

# Text the demo shows that is not the page's own wording: its sample switch and tank names,
# numbers, dates and addresses. These stay as the unit or Home Assistant names them.
SAMPLE = re.compile(r'^(Module \d|Rogue \d|Water Tank \d|Grey Water$|Bed Light|Kitchen Light|Lounge Light|'
                    r'Toilet Light|External Lights|Ceiling Lights Master|Fresh Water Pump|Fridge$|Inverter$|'
                    r'Starlink$|GPS$|Apple TV$|Demo caravan|Zone RV|Lounge tablet|\w+ chart$|http|tskey|D4:|'
                    r'\d\d/\d\d/\d{4}|\d{1,2}:\d\d|[\d.]+ (min|h)( \d+ min)?$)')
NUMBER = re.compile(r'^[+\-]?[\d.,/:% ]+\s*(A|Ah|V|W|Wh|kWh|times|days ago|hours ago|on)?$')

# Text with a number or name in it, as a pattern: (what the demo shows, the key to use).
PATTERNS = [
    (r'^Step \d+ of \d+: .*$', 'Step {n} of {total}: {step}'),
    (r'^\d+ tablet$', '{n} tablet'),
    (r'^Highest \d+%$', 'Highest {n}%'),
    (r'^Lowest \d+%$', 'Lowest {n}%'),
    (r'^\d+ of \d+ left$', '{n} of {total} left'),
    (r'^\d+% charging$', '{n}% charging'),
    (r'^Display saved: .*$', 'Display saved: {address}'),
    (r'^Paired display: .*$', 'Paired display: {address}'),
    (r'^Read \d+ names\.$', 'Read {n} names.'),
    (r'^Status: Connected, .*$', 'Status: Connected, {address}'),
    (r'^Key added .*$', 'Key added {date}'),
    (r'^Version dev\. (.*)$', 'Version {version}. Up to date. Checks twice a day.'),
    (r'^Installed (?!automatically).*\d.*\.$', 'Installed {date}.'),
    (r'^Timezone: .*$', 'Timezone: {zone}.'),
    (r'^Status: .*$', 'Status: {status}'),
    (r'^Display seen nearby: .*$', 'Display seen nearby: {name}'),
    (r'^Auth key: .*$', 'Auth key: {source}'),
    (r'^\d+ on$', '{n} on'),
    (r'^\d+ hours ago$', '{n} hours ago'),
    (r'^\d+ days ago$', '{n} days ago'),
    (r'^\d+ times$', '{n} times'),
    (r'^\d+ switches learned$', '{n} switches learned'),
    (r'^\d+ of \d+ switches learned$', '{n} of {total} switches learned'),
    (r'^\d+ of \d+ learned$', '{n} of {total} learned'),
    (r'^\d+ of \d+ switches$', '{n} of {total} switches'),
    (r'^\d+ measured, \d+ to go$', '{n} measured, {left} to go'),
    (r'^\d+ measured$', '{n} measured'),
    (r'^Start with \d+ picked$', 'Start with {n} picked'),
    (r'^Always on: .*$', 'Always on: {names}'),
    (r'^May also be on: .*$', 'May also be on: {names}'),
    (r'^\d+ switch(es)? still to choose$', '{n} switches still to choose'),
    (r'^Lately it draws about .*$', 'Lately it draws about {amps}'),
    (r'^Keep [\d.]+ A$', 'Keep {amps}'),
    (r'^Use [\d.]+ A$', 'Use {amps}'),
    (r'^[\d.]+ A when it starts$', '{amps} when it starts'),
    (r'^[\d.]+ A with a tap open$', '{amps} with a tap open'),
    (r'^AC limit .* A$', 'AC limit {n} A'),
    (r'^Off after .*$', 'Off after {time}'),
    (r'^[\d.]+ (min|h)( \d+ min)? left$', '{time} left'),
    (r'^To \d+% at current use$', 'To {n}% at current use'),
    (r'^At or under \d+%$', 'At or under {n}%'),
    (r'^Saved \w.*\d.*$', 'Saved {time}'),
    (r'^Last read \d+ min ago$', 'Last read {n} min ago'),
    (r'^Left \S+( mm| in)?, nose up .*$', 'Left {size}, nose up {rise}'),
    (r'^Left \S+( mm| in)?, nose down .*$', 'Left {size}, nose down {rise}'),
    (r'^Right \S+( mm| in)?, nose up .*$', 'Right {size}, nose up {rise}'),
    (r'^Right \S+( mm| in)?, nose down .*$', 'Right {size}, nose down {rise}'),
    (r'^Left [\d.¼½¾]+(°| mm| in)$', 'Left {size}'),
    (r'^Right [\d.¼½¾]+(°| mm| in)$', 'Right {size}'),
    (r'^Nose up [\d.¼½¾]+(°| mm| in)$', 'Nose up {size}'),
    (r'^Nose down [\d.¼½¾]+(°| mm| in)$', 'Nose down {size}'),
    (r'^Hitch is .* low\..*$', 'Hitch is {deg} low. Wind the jockey wheel and this should change.'),
]
# Messages built from parts in caravan_ui.js, which the demo does not show.
EXTRA = ['Level', 'Hitch', 'Close', 'Connecting', 'This can take a few seconds.', 'Paused', 'Not used for 10 minutes.', 'Carry on', 'Try again', 'No reading',
         'The Savvy app may be using the sensor, or it has no power.', "The unit isn't answering.", 'No level sensor', 'An admin can add one in Settings, Extras.',
         'Raise hitch', 'Lower hitch', 'Rain position', 'Save rain position', 'Change rain position', 'Sitting at this position', 'Replace the saved rain position?', 'Clear the saved rain position?', 'Rain position saved.',
         'Remove this sensor? Saved positions go too.', 'Left {size}', 'Right {size}', 'Nose up {size}', 'Nose down {size}', 'Left {size}, nose up {rise}', 'Left {size}, nose down {rise}', 'Right {size}, nose up {rise}', 'Right {size}, nose down {rise}',
         'Side to side', 'Front to back', 'Leaning left', 'Leaning right', 'Nose down', 'Nose up', 'Wind 100 mm above the ball', 'Wind 4 in above the ball', 'Save hitch height',
         'Check the ball is clear', 'Ready', 'Saved {time}', 'Clear', 'Save new', 'Hitch height saved.', 'Cleared.', 'Sensor saved.', 'Sensor removed.', 'Saved.',
         'Looking for the sensor', 'This can take 20 seconds.', 'No sensor found', 'Close the Savvy app and check the sensor has power.', 'Is this your sensor?', 'Use this sensor', 'Not mine',
         'Hitch is {deg} low. Wind the jockey wheel and this should change.', 'Hitch is {deg} high. Wind the jockey wheel and this should change.',
         'Front is {deg} low. Check that looks right.', 'Front is {deg} high. Check that looks right.', 'Close the Savvy app first.', 'Find sensor', 'Front to back wheels',
         'Last read just now', 'Last read {n} min ago', 'Last read over an hour ago', 'Not set up',
         '{name} is on again.', '{name} is off again.', '{name} did not switch. Try again.', '{name} on', '{name} nearly full',
         'Put back how it was. The unit restarts to apply the dimming.', 'Saved {file}',
         '{name} low', '{name} template', '{n} switch learned', '{n} hidden', 'All shown', 'Always on', 'Screen always on', 'Off after {time}', '{n} phone paired',
         '{n} phones paired', '{n} crash recorded', '{n} crashes recorded', 'Shown', 'Hidden', 'Paused', 'Display saved', 'Screen', 'Streaming', 'Standing by', 'Language', 'English',
         'Automatic follows your phone or computer. Set on this device only.',
         'Highest {n}%', 'Lowest {n}%',
         'Allow', 'Download on the App Store', 'Get it on Google Play',
         'Auth key: {source}', 'Done', 'Stop', 'Cancel', 'Name', 'Router', 'Cameras', 'Toilet fan', 'Name, such as Roof fan', 'Such as Roof fan', 'Name, such as Camera', 'Added {n} minutes.',
         '{n} switch still to choose', 'Save {amps}', 'Measure my {n}', 'Start with {n} picked', '{n} of {total} switches', '{n} measured', '{n} measured, {left} to go',
         'Baseline', 'Baseline confirmed', 'Last time {amps}', '{amps} more than last time', '{amps} less than last time',
         '{n} min left', '{n} seconds left', '{n} seconds to go', '{n} seconds to go. Leave it on.', '{n} seconds to go. Leave the tap open.',
         'Lately it draws about {amps}', 'Always on: {names}', 'May also be on: {names}', 'varies', 'Saved', 'Suggested', 'Changed?', 'Next', 'Off', 'On', 'Skip', 'Remove', 'Measure',
         '5 more minutes', '10 more minutes', 'Keep {amps}', 'Use {amps}', 'Something else',
         "is still on, and its draw isn't known. Turn it off, or carry on without saving.",
         "is still on. Turn it off.",
         "is on, but wasn't last time.", "is on, but wasn't last time. Turn it off.", "was on last time. Turn it on.",
         "is on, and its draw isn't known. Save it as it is now.",
         "is on, and its draw isn't known. Carry on without saving.",
         'has just come on, so this updates in 10 minutes.', "has no settled figure yet, so this isn't updating.", "is on, so this isn't updating.",
         'With a tap open', 'Another switch comes on with it', 'Comes on with another switch', 'Water pump', '{amps} with a tap open',
         'Still off', 'Still on', 'Dismiss', 'More about this', 'No switch',
         'Steady', 'Settling', 'Jumping', 'Waiting', 'Measuring', 'Checking', 'Measured', 'Skipped', 'Finished', 'Finish',
         'Locked by Master Switch', 'Locked by Master Switch. To unlock, press the power button on the display twice.',
         'wants to pair', 'Master power off', 'Master power partly off', 'Partly off', 'Asks before turning off',
         'Allow master power on this phone?\n\nIt can then turn off everything on the Master Switch, which can include the fridge, from anywhere.',
         'Can switch master power (Beta)', 'Can\'t switch master power', 'Don\'t allow',
         'The power was cut while version {version} was starting, so the unit went back to {current}.',
         'The power was cut while version {version} was starting, so the unit went back to the version before.',
         'Version {version} stopped just after it started, so the unit went back to {current}.',
         'Version {version} stopped just after it started, so the unit went back to the version before.',
         'Version {version} kept crashing, so the unit went back to {current}.',
         'Version {version} kept crashing, so the unit went back to the version before.',
         "Version {version} couldn't connect to your Wi-Fi, so the unit went back to {current}.",
         "Version {version} couldn't connect to your Wi-Fi, so the unit went back to the version before.",
         "Version {version} couldn't connect to your display, so the unit went back to {current}.",
         "Version {version} couldn't connect to your display, so the unit went back to the version before.",
         "Version {version} couldn't restore remote access, so the unit went back to {current}.",
         "Version {version} couldn't restore remote access, so the unit went back to the version before.",
         'Installed {date}.',
         'Installed automatically {date}.',
         'Went back {date}.',
         "The download wasn't version {version} for this unit, so it wasn't installed.",
         "The file wasn't for this unit, so it wasn't installed.",
         'Refused {date}.',
         'Timezone: {zone}.',
         '{time} left', 'To {n}% at current use', 'To empty at current use', 'To cutoff at current use', 'At or under {n}%', 'Full', 'Using']


def load(p):
    return json.loads(pathlib.Path(p).read_text(encoding='utf-8'))


def write(p, d):
    pathlib.Path(p).write_text(json.dumps(d, ensure_ascii=False, indent=2, sort_keys=True) + '\n', encoding='utf-8')


# What the unit can be fitted in, as caravan_ui.js words it.
FITTED = ['van', 'camper', 'motorhome', '4WD']


def fitted_texts(src):
    """Both wordings of each worded('...', '...') in caravan_ui.js: the first once for each thing the
    unit can be fitted in, so a language can word each one its own way. A second wording with a name
    in it gives way to "unit" while the unit has no name."""
    out = set()
    s = r"'((?:[^'\\\n]|\\.)*)'"
    for a, b in re.findall(r'\bworded\(' + s + r',\s*' + s + r'\)', src):
        a, b = (x.replace("\\'", "'") for x in (a, b))
        out.update(a.replace('{van}', w) for w in FITTED + ['unit'] * ('{name}' in b))
        out.add(b)
    return out


def source_texts():
    """Whole pieces of text in caravan_ui.js's string literals, including views the demo cannot
    reach (signed out, setup steps, errors). Entity names in Title Case are left out."""
    src = (HERE.parent / 'caravan_ui.js').read_text(encoding='utf-8')
    src = src[src.index('(function ()'):]
    out = fitted_texts(src)
    for m in re.finditer(r"'((?:[^'\\\n]|\\.)*)'", src):
        for part in re.split(r'<[^>]*>', m.group(1).replace("\\'", "'")):
            t = part.strip()
            if (re.fullmatch(r"[A-Z][A-Za-z0-9 ,.'?:()/%&-]+", t) and ' ' in t and not SAMPLE.match(t)
                    and not re.fullmatch(r'([A-Z][A-Za-z]*|AC|SOC)( [A-Z][A-Za-z]*| AC| SOC)+', t)):
                out.add(t)
    return out


def cmd_en(collected):
    out = source_texts()
    for k in load(collected):
        if k.startswith('@') or not re.search(r'[A-Za-z]{2}', k) or SAMPLE.match(k):
            continue
        for rx, key in PATTERNS:
            if re.match(rx, k):
                k = key
                break
        else:
            if NUMBER.match(k):
                continue
        out.add(k)
    out.update(EXTRA)
    en = {'@name': 'English'}
    en.update({k: k for k in out})
    write(HERE / 'en.json', en)
    print(f'en.json: {len(en) - 1} texts')


class Pairs(list):
    """A JSON object's key and value pairs as written, so a repeated key is seen."""


def problems(f, en):
    """What is wrong with one language file, and how much of it is translated."""
    out = []
    if not re.fullmatch(r'[a-z]{2,3}(-[a-z0-9]{2,8})?', f.stem):
        return ['name the file by its language code, such as de.json or pt-br.json'], 0
    try:
        pairs = json.loads(f.read_text(encoding='utf-8'), object_pairs_hook=Pairs)
    except ValueError as e:
        return [f'not valid JSON: {e}'], 0
    if not isinstance(pairs, Pairs):
        return ['must be an object of "English": "translation" pairs'], 0
    seen = set()
    for k, _ in pairs:
        if k in seen:
            out.append(f'"{k}" appears twice')
        seen.add(k)
    d = dict(pairs)
    done = 0
    if not isinstance(d.get('@name'), str) or not d['@name'].strip():
        out.append('"@name" (the language\'s own name) is missing')
    for k, v in d.items():
        if k.startswith('@'):
            continue
        if k not in en:
            out.append(f'"{k}" is not text the page shows (not in en.json)'); continue
        if not isinstance(v, str):
            out.append(f'"{k}" must be text'); continue
        if v and sorted(PH.findall(k)) != sorted(PH.findall(v)):
            out.append(f'"{k}" needs the same {{...}} parts in the translation')
        if v and re.search(r'<[a-zA-Z/!]', v):
            out.append(f'"{k}" has markup; translations are plain text')
        done += bool(v)
    return out, done


def check_en(en):
    """en.json's own keys must make safe patterns: real words around every {part}."""
    return [f'en.json: "{k}" needs words around its {{...}} parts' for k in en
            if not k.startswith('@') and (not re.search(r'[A-Za-z]', PH.sub('', k)) or re.search(r'\}\s*\{', k))]


def langs():
    return [f for f in sorted(HERE.glob('*.json')) if f.name != 'en.json']


def cmd_check():
    en = load(HERE / 'en.json')
    total = len([k for k in en if not k.startswith('@')])
    bad = check_en(en)
    for m in bad:
        print(m)
    for f in langs():
        out, done = problems(f, en)
        for m in out:
            print(f'{f.name}: {m}')
        bad += out
        print(f'{f.name}: {done} of {total} translated' + ('' if done == total else ', the rest shows in English'))
    sys.exit(1 if bad else 0)


def cmd_test():
    acc = dict(zip('aceinouyACEINOUY', 'àçéîñøüýÀÇÉÎÑØÜÝ'))
    out = {'@name': 'Test (accents)', '@test': True}
    for k in load(HERE / 'en.json'):
        if not k.startswith('@'):
            out[k] = '[' + ''.join(p if PH.fullmatch(p) else ''.join(acc.get(c, c) for c in p) for p in re.split(r'(\{\w+\})', k)) + ']'
    write(HERE / 'qps.json', out)
    print(f'qps.json: {len(out) - 2} texts')


def cmd_bundle(page, test=False):
    en = load(HERE / 'en.json')
    if check_en(en) or any(problems(f, en)[0] for f in langs()):
        sys.exit('lang.py check finds problems: fix them before bundling')
    out = {}
    for f in langs():
        d = {k: v for k, v in load(f).items() if v}
        if d.get('@test') and not test:
            continue
        out[f.stem] = d
    p = pathlib.Path(page)
    s = p.read_text(encoding='utf-8')
    marker = 'var LANGS = {};'
    if s.count(marker) != 1:
        sys.exit(f'{page}: "{marker}" not found once')
    # Line and paragraph separators are written escaped: older Safari refuses them raw in a script.
    js = json.dumps(out, ensure_ascii=False, separators=(',', ':')).replace('\u2028', '\\u2028').replace('\u2029', '\\u2029')
    p.write_text(s.replace(marker, 'var LANGS = ' + js + ';'), encoding='utf-8')
    print(f'{page}: {len(out)} language(s) bundled: {", ".join(out) or "none"}')


if __name__ == '__main__':
    a = sys.argv[1:]
    if a[:1] == ['en'] and len(a) == 2:
        cmd_en(a[1])
    elif a == ['test']:
        cmd_test()
    elif a == ['check']:
        cmd_check()
    elif a[:1] == ['bundle'] and len([x for x in a[1:] if x != '--test']) == 1:
        cmd_bundle([x for x in a[1:] if x != '--test'][0], '--test' in a)
    else:
        sys.exit(__doc__)
