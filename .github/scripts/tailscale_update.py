#!/usr/bin/env python3
"""Keep the vendored Tailscale component (esphome-tailscale + microlink) up to date.

  tailscale_update.py latest [--min-age-days N]   newest upstream release at least N days old,
                                                  printed only if newer than the vendored one
  tailscale_update.py apply TAG --commit SHA      apply upstream's changes since the vendored
                                                  commit on top of this tree (3-way), then check.
                                                  Refused unless TAG is at SHA, the commit that was
                                                  reviewed, so a tag moved later can't slip in
  tailscale_update.py check                       confirm this project's own patches are present
  tailscale_update.py notes OLD NEW               upstream changelog entries between two releases

The vendored release is in components/tailscale/UPSTREAM_VERSION. `apply` exits 1 when a change
does not apply cleanly (conflict markers are left in place) or a patch check fails.
"""
import argparse
import datetime
import json
import os
import re
import subprocess
import sys
import tempfile
import urllib.request

UPSTREAM = "Csontikka/esphome-tailscale"
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
VERSION_FILE = os.path.join(ROOT, "components", "tailscale", "UPSTREAM_VERSION")
UPSTREAM_MD = os.path.join(ROOT, "components", "tailscale", "UPSTREAM.md")
# Upstream paths that are vendored here. Everything else upstream (docs, examples, CI) is not.
PATHS = ["components/tailscale", "microlink/components"]

# This project's changes to the vendored code (see UPSTREAM.md). An upstream update must not drop
# any of them. Each entry: file, text that must be present, what it protects.
PATCHES = [
    ("components/tailscale/__init__.py", 'cv.Optional(CONF_AUTH_KEY, default="")',
     "auth key optional (entered on the page, kept on the unit)"),
    ("components/tailscale/__init__.py", "cv.Optional(CONF_DISABLE_TELEMETRY, default=True)",
     "telemetry off by default"),
    ("components/tailscale/__init__.py", 'add_idf_sdkconfig_option("CONFIG_ML_ENABLE_CONFIG_HTTPD", False)',
     "unauthenticated microlink config server kept out of the firmware"),
    ("microlink/components/microlink/src/ml_coord.c", "const bool key_tls = ml->use_tls || default_saas;",
     "control server key fetch: HTTPS for the default host, warning for http://"),
    ("microlink/components/microlink/components/wireguard_lwip/src/wireguardif.c",
     "the endpoint is not moved on a cookie reply",
     "a forged WireGuard cookie reply cannot move a peer's endpoint"),
    ("microlink/components/microlink/src/ml_coord.c", "ml_psram_malloc(body_len < 3 ? 3 : body_len)",
     "Noise message 2 buffer overrun fix"),
    ("microlink/components/microlink/src/microlink.c", "ml_task_create",
     "VPN task stacks in PSRAM"),
    ("components/tailscale/tailscale.cpp", "GUARD_MAX_CRASHES",
     "crash guard (VPN paused after 3 crashes in a row)"),
    ("firmware/caravan-tailscale.yaml", "netcheck_override: true",
     "home relay picked by measured latency (upstream netcheck_override)"),
    ("microlink/components/microlink/src/ml_tailcat.c", 'ml_task_create(ml_relay_tx_task, "ml_tc_tx"',
     "Tailcat relay task stacks in PSRAM"),
    ("microlink/components/microlink/src/ml_coord.c",
     "ml_task_delete_self();   /* redarc-rbus-esphome: its stack may be in PSRAM */",
     "Tailcat-alone coord task frees its PSRAM stack"),
    ("microlink/components/microlink/src/ml_derp.c", "only the writer may call mbedtls_ssl_write",
     "DERP PONG sent by the writer task, not the reader"),
    ("microlink/components/microlink/src/ml_stun.c", "if (!txid_v4_valid || memcmp(data + 8, txid_v4, 12) != 0)",
     "unsolicited STUN responses refused"),
    ("microlink/components/microlink/src/ml_peer_nvs.c", "s_table->count > ML_NVS_MAX_PEERS ||",
     "peer cache count checked on load"),
]


def run(*cmd, cwd=None, check=True):
    return subprocess.run(cmd, cwd=cwd, check=check, text=True, capture_output=True)


def vendored():
    return open(VERSION_FILE).read().strip()


def vendored_commit():
    m = re.search(r"at release v[\d.]+,\ncommit `([0-9a-f]{40})`", open(UPSTREAM_MD).read())
    if not m:
        raise SystemExit("UPSTREAM.md does not name the vendored commit")
    return m.group(1)


def vkey(tag):
    return tuple(int(x) for x in re.findall(r"\d+", tag))


def gh_json(url):
    req = urllib.request.Request(url, headers={"Accept": "application/vnd.github+json"})
    token = os.environ.get("GITHUB_TOKEN")
    if token:
        req.add_header("Authorization", f"Bearer {token}")
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.load(r)


def cmd_latest(args):
    now = datetime.datetime.now(datetime.timezone.utc)
    best = None
    for rel in gh_json(f"https://api.github.com/repos/{UPSTREAM}/releases?per_page=30"):
        if rel["draft"] or rel["prerelease"] or not re.fullmatch(r"v\d+\.\d+\.\d+", rel["tag_name"]):
            continue
        age = now - datetime.datetime.fromisoformat(rel["published_at"].replace("Z", "+00:00"))
        if age.days < args.min_age_days:
            continue
        if best is None or vkey(rel["tag_name"]) > vkey(best):
            best = rel["tag_name"]
    if best and vkey(best) > vkey(vendored()):
        sha = gh_json(f"https://api.github.com/repos/{UPSTREAM}/commits/{best}")["sha"]
        print(best, sha)


def clone(tmp):
    d = os.path.join(tmp, "upstream")
    run("git", "clone", "--quiet", f"https://github.com/{UPSTREAM}.git", d)
    return d


def show(repo, rev, path):
    return subprocess.run(["git", "show", f"{rev}:{path}"], cwd=repo, check=True,
                          capture_output=True).stdout


def cmd_check(_args=None):
    bad = 0
    for path, needle, what in PATCHES:
        p = os.path.join(ROOT, path)
        if not os.path.exists(p) or needle not in open(p).read():
            print(f"MISSING: {what} ({path})")
            bad += 1
    if bad:
        print(f"{bad} of this project's patches are missing")
        return 1
    print(f"All {len(PATCHES)} patches present")
    return 0


def cmd_apply(args):
    vendored_tag_was = vendored()
    # The base is the commit recorded when the vendored release was applied, not its tag name.
    old, new = vendored_commit(), args.tag
    if not re.fullmatch(r"v\d+\.\d+\.\d+", new):
        print(f"not a release tag: {new}")
        return 1
    if not re.fullmatch(r"[0-9a-f]{40}", args.commit or ""):
        print("--commit must be the full 40-character commit the release was reviewed at")
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        up = clone(tmp)
        at = run("git", "rev-list", "-n1", new, cwd=up).stdout.strip()
        if at != args.commit:
            print(f"{new} is at {at}, not the reviewed {args.commit}: refusing")
            return 1
        new = args.commit
        # Only files vendored here, plus files upstream added in this range.
        status = run("git", "diff", "--name-status", old, new, "--", *PATHS, cwd=up).stdout.split("\n")
        files, conflicts = [], []
        for line in filter(None, status):
            parts = line.split("\t")
            st, path = parts[0], parts[-1]
            local = os.path.join(ROOT, path)
            if st.startswith("R"):  # renamed upstream: not handled automatically
                conflicts.append(f"{parts[1]} -> {path} (renamed upstream)")
                continue
            if st.startswith("A"):
                if os.path.exists(local):
                    conflicts.append(f"{path} (added upstream, already exists here)")
                    continue
                os.makedirs(os.path.dirname(local), exist_ok=True)
                open(local, "wb").write(show(up, new, path))
                files.append(path)
                continue
            if not os.path.exists(local):  # a file not vendored here
                continue
            if st.startswith("D"):
                if open(local, "rb").read() == show(up, old, path):
                    os.remove(local)
                    files.append(path)
                else:
                    conflicts.append(f"{path} (deleted upstream, changed here)")
                continue
            # Three-way merge: this tree's copy against upstream's old and new release.
            base = os.path.join(tmp, "base")
            theirs = os.path.join(tmp, "theirs")
            open(base, "wb").write(show(up, old, path))
            open(theirs, "wb").write(show(up, new, path))
            r = run("git", "merge-file", "-L", "this project", "-L", old, "-L", new,
                    local, base, theirs, check=False)
            files.append(path)
            if r.returncode != 0:
                conflicts.append(f"{path} (conflict markers left in the file)")
        commit = run("git", "rev-list", "-n1", new, cwd=up).stdout.strip()
        date = run("git", "log", "-1", "--format=%ad", "--date=short", new, cwd=up).stdout.strip()
    open(VERSION_FILE, "w").write(args.tag + "\n")
    md = open(UPSTREAM_MD).read()
    md = re.sub(r"at release v[\d.]+,\ncommit `[0-9a-f]+` \([\d-]+\)",
                f"at release {args.tag},\ncommit `{commit}` ({date})", md)
    open(UPSTREAM_MD, "w").write(md)
    print(f"{vendored_tag_was} -> {args.tag}: {len(files)} files")
    if conflicts:
        print("Upstream changes did not apply cleanly, resolve these by hand:")
        print("\n".join("  " + c for c in conflicts))
        return 1
    return cmd_check()


def cmd_notes(args):
    with tempfile.TemporaryDirectory() as tmp:
        up = clone(tmp)
        log = run("git", "show", f"{args.new}:CHANGELOG.md", cwd=up).stdout
    out, keep = [], False
    for line in log.split("\n"):
        m = re.match(r"## \[([\d.]+)\]", line)
        if m:
            v = "v" + m.group(1)
            keep = vkey(args.old) < vkey(v) <= vkey(args.new)
            if keep:
                out.append(f"### {v}")
            continue
        if keep:
            out.append(re.sub(r"^### ", "#### ", line))
    print("\n".join(out).strip())


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("latest")
    p.add_argument("--min-age-days", type=int, default=0)
    p = sub.add_parser("apply")
    p.add_argument("tag")
    p.add_argument("--commit", required=True)
    sub.add_parser("check")
    p = sub.add_parser("notes")
    p.add_argument("old")
    p.add_argument("new")
    a = ap.parse_args()
    sys.exit({"latest": cmd_latest, "apply": cmd_apply, "check": cmd_check, "notes": cmd_notes}[a.cmd](a) or 0)


if __name__ == "__main__":
    main()
