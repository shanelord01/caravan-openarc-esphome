#!/usr/bin/env python3
"""Checks the van templates and builds templates/index.json from them.

    python3 .github/scripts/templates.py           write index.json
    python3 .github/scripts/templates.py --check   fail if a template is wrong or index.json is out of date

Templates live in templates/<brand>/<id>.json, one folder per brand.
"""
import glob
import json
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
DIR = os.path.join(ROOT, "templates")
# fullmatch, not match with $: $ also matches before a trailing newline.
KEY = re.compile(r"\d+\.\d+")
SLUG = re.compile(r"[a-z0-9]+(-[a-z0-9]+)*")
CONTROL = re.compile(r"[\x00-\x1f\x7f]")
STATUS = ("project", "community")


def icons():
    s = open(os.path.join(ROOT, "web", "caravan_ui.js"), encoding="utf-8").read()
    m = re.search(r"var PICK = \[(.*?)\];", s, re.S)
    return set(re.findall(r"'([a-z]+)'", m.group(1))) if m else set()


def gh(s):
    """Text for a workflow message: a file can't start its own workflow commands with a newline."""
    return str(s).replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")


def slug(s):
    return re.sub(r"[^a-z0-9]+", "-", s.lower()).strip("-")


def check(path, t, pick):
    errs, warns = [], []
    rel = os.path.relpath(path, DIR).replace(os.sep, "/")
    if not isinstance(t, dict) or t.get("format") != 1:
        return ["format must be 1"], warns
    for f in ("id", "name", "brand", "about"):
        if not isinstance(t.get(f), str) or not t[f].strip():
            errs.append(f"{f} is missing")
    if errs:
        return errs, warns
    if not SLUG.fullmatch(t["id"]):
        return ["id must be lower case words joined by dashes"], warns
    if len(t["brand"]) > 40 or CONTROL.search(t["brand"]) or re.search(r"[~|]", t["brand"]):
        errs.append("brand must be up to 40 characters, on one line, without ~ or |")
    if len(t["about"]) > 400 or CONTROL.search(t["about"]):
        errs.append("about must be up to 400 characters, on one line")
    n = t["name"]
    if n != n.strip() or len(n) > 52 or re.search(r"[~|]", n) or n.lower() == "none" or re.search(r"\sv\d+$", n, re.I):
        errs.append("name must be up to 52 characters, without ~ or |, not None, and not end in a version like v2")
    folder, _, name = rel.rpartition("/")
    if folder != slug(t["brand"]):
        errs.append(f"should be in templates/{slug(t['brand'])}/ for brand {t['brand']!r}")
    if name != t["id"] + ".json":
        errs.append(f"file name should be {t['id']}.json")
    if t.get("status") not in STATUS:
        errs.append("status must be project or community")
    v = t.get("version")
    if not isinstance(v, int) or isinstance(v, bool) or v < 1:
        errs.append("version must be a whole number from 1")
    m = t.get("match", [])
    if not isinstance(m, list) or not m or not all(isinstance(k, str) and KEY.fullmatch(k) for k in m):
        errs.append("match must list outputs like 48.15")
    outs = t.get("outputs", {})
    if not isinstance(outs, dict):
        errs.append("outputs must be an object")
        outs = {}
    for k, o in outs.items():
        if not KEY.fullmatch(k) or not isinstance(o, dict):
            errs.append(f"output {k!r} is not like 48.15 with settings")
            continue
        if "name" in o and (not isinstance(o["name"], str) or len(o["name"]) > 24 or re.search(r"[~|]", o["name"])):
            errs.append(f"{k}: name must be up to 24 characters, without ~ or |")
        if "icon" in o and (not isinstance(o["icon"], str) or o["icon"] not in pick):
            errs.append(f"{k}: icon {o['icon']!r} is not one of the page's icons")
        for b in ("hidden", "option", "dim"):
            if b in o and not isinstance(o[b], bool):
                errs.append(f"{k}: {b} must be true or false")
        if "order" in o and (not isinstance(o["order"], int) or isinstance(o["order"], bool) or not 1 <= o["order"] <= 99):
            errs.append(f"{k}: order must be a whole number from 1 to 99")
    g = t.get("groups", {})
    al = g.get("All Lights", []) if isinstance(g, dict) else None
    if not isinstance(al, list) or not all(isinstance(k, str) and KEY.fullmatch(k) for k in al):
        errs.append("groups All Lights must list outputs like 48.16")
    if "redvision" in t:
        errs.append("still holds the owner's RedVision names: remove them before adding")
    return errs, warns


def build():
    pick, entries, problems, ids, names = icons(), [], 0, {}, {}
    for path in sorted(glob.glob(os.path.join(DIR, "*", "*.json"))):
        rel = os.path.relpath(path, DIR).replace(os.sep, "/")
        try:
            t = json.load(open(path, encoding="utf-8"))
        except ValueError as e:
            print(f"::error file=templates/{gh(rel)}::not valid JSON: {gh(e)}")
            problems += 1
            continue
        errs, warns = check(path, t, pick)
        if not errs and t["id"] in ids:
            errs.append(f"id {t['id']} is also used by {ids[t['id']]}")
        if not errs and t["name"].lower() in names:
            errs.append(f"name {t['name']} is also used by {names[t['name'].lower()]}")
        for e in errs:
            print(f"::error file=templates/{gh(rel)}::{gh(e)}")
        for w in warns:
            print(f"::warning file=templates/{gh(rel)}::{gh(w)}")
        problems += len(errs)
        if not errs:
            ids[t["id"]] = rel
            names[t["name"].lower()] = rel
            entries.append({"file": rel, "id": t["id"], "name": t["name"], "brand": t["brand"],
                            "status": t["status"], "version": t["version"]})
    entries.sort(key=lambda e: (e["brand"].lower(), e["name"].lower()))
    return problems, json.dumps({"format": 2, "templates": entries}, indent=2) + "\n"


def main():
    problems, text = build()
    path = os.path.join(DIR, "index.json")
    if "--check" in sys.argv:
        old = open(path, encoding="utf-8").read() if os.path.exists(path) else ""
        if old != text:
            print("::error file=templates/index.json::out of date: run python3 .github/scripts/templates.py and commit it")
            problems += 1
    elif not problems:
        open(path, "w", encoding="utf-8").write(text)
    n = text.count('"file"')
    print(f"{n} templates, {problems} problems")
    sys.exit(1 if problems else 0)


if __name__ == "__main__":
    main()
