#!/usr/bin/env python3
"""Bump the pinned ESPHome and esp-web-tools versions.

  deps.py esphome  [--min-age-days N | --to VERSION]   newest ESPHome on PyPI at least N days old
  deps.py webtools [--min-age-days N | --to VERSION]   newest esp-web-tools on npm at least N days
                                                       old, same major

Each command rewrites its pin when there is a newer release and prints "OLD NEW"; it prints
nothing when the pin is current. A new esp-web-tools major prints "MAJOR OLD NEW" and changes
nothing, because its page API can change.

ESPHome brings ESP-IDF and the components the firmware is built from (mDNS, libsodium, noise-c,
ArduinoJson), so its pin is how their security fixes reach the firmware.
"""
import argparse
import base64
import datetime
import hashlib
import json
import os
import re
import sys
import urllib.request

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
WORKFLOW = os.path.join(ROOT, ".github", "workflows", "caravan.yml")
INSTALLER = os.path.join(ROOT, "installer", "index.html")


def get(url):
    req = urllib.request.Request(url, headers={"User-Agent": "caravan-redvision-deps"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.read()


def age_days(iso):
    t = datetime.datetime.fromisoformat(iso.replace("Z", "+00:00"))
    if t.tzinfo is None:
        t = t.replace(tzinfo=datetime.timezone.utc)
    return (datetime.datetime.now(datetime.timezone.utc) - t).days


def vkey(v):
    return tuple(int(x) for x in v.split("."))


def esphome(args):
    s = open(WORKFLOW).read()
    old = re.search(r'ESPHOME_VERSION: "([\d.]+)"', s).group(1)
    data = json.loads(get("https://pypi.org/pypi/esphome/json"))
    best = None
    if args.to:
        best = args.to if args.to in data["releases"] else None
    for v, files in ([] if args.to else data["releases"].items()):
        if not re.fullmatch(r"\d+\.\d+\.\d+", v) or not files or any(f.get("yanked") for f in files):
            continue
        if age_days(min(f["upload_time_iso_8601"] for f in files)) < args.min_age_days:
            continue
        if best is None or vkey(v) > vkey(best):
            best = v
    if best and vkey(best) > vkey(old):
        open(WORKFLOW, "w").write(s.replace(f'ESPHOME_VERSION: "{old}"', f'ESPHOME_VERSION: "{best}"'))
        print(old, best)


def webtools(args):
    s = open(INSTALLER).read()
    m = re.search(r'esp-web-tools@([\d.]+)/dist/web/install-button\.js" integrity="(sha384-[^"]+)"', s)
    old, old_sri = m.group(1), m.group(2)
    data = json.loads(get("https://registry.npmjs.org/esp-web-tools"))
    best = None
    if args.to:
        best = args.to if args.to in data["versions"] else None
    for v, when in ([] if args.to else data["time"].items()):
        if not re.fullmatch(r"\d+\.\d+\.\d+", v) or v not in data["versions"]:
            continue
        if data["versions"][v].get("deprecated") or age_days(when) < args.min_age_days:
            continue
        if best is None or vkey(v) > vkey(best):
            best = v
    if not best or vkey(best) <= vkey(old):
        return
    if vkey(best)[0] != vkey(old)[0]:
        print("MAJOR", old, best)
        return
    js = get(f"https://unpkg.com/esp-web-tools@{best}/dist/web/install-button.js")
    sri = "sha384-" + base64.b64encode(hashlib.sha384(js).digest()).decode()
    s = s.replace(f"esp-web-tools@{old}/", f"esp-web-tools@{best}/").replace(old_sri, sri)
    open(INSTALLER, "w").write(s)
    print(old, best)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("what", choices=["esphome", "webtools"])
    ap.add_argument("--min-age-days", type=int, default=0)
    ap.add_argument("--to", help="apply this version instead of looking for the newest")
    a = ap.parse_args()
    if a.to and not re.fullmatch(r"\d+\.\d+\.\d+", a.to):
        sys.exit(f"not a version: {a.to}")
    {"esphome": esphome, "webtools": webtools}[a.what](a)


if __name__ == "__main__":
    sys.exit(main())
