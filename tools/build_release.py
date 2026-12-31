#!/usr/bin/env python3
"""Builds a release from one commit: the firmware for every board, their manifests, the web installer,
the van templates and the demo.

  python3 tools/build_release.py 1.10.00 --commit v1.10.00 --out <new folder>

Works on its own copy of that commit, so nothing in the checkout, or not committed, gets in. Makes:

  <out>/site   what GitHub Pages serves. The update images are not signed: see tools/sign_release.py
  <out>/elf    each board's .elf file, to decode the addresses in a crash report
  <out>/src    the copy it built from

Stops if the Tailscale patches are missing, a template or language file is wrong, or a board's image
needs more internal RAM than it can spare. Run it with the Python that has ESPHome, in the version
.github/workflows/caravan.yml names.
"""
import argparse
import hashlib
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys

BOARDS = {"atoms3-lite": "AtomS3 Lite", "atoms3r": "AtomS3R", "freenove-s3": "Freenove ESP32-S3"}
REPO = "shanelord01/caravan-openarc-esphome"
ROOT = pathlib.Path(__file__).resolve().parent.parent


def stop(msg):
    sys.exit(f"build_release: {msg}")


def run(*cmd, cwd, **kw):
    return subprocess.run([str(c) for c in cmd], cwd=cwd, check=True, **kw)


def summary(text):
    print(text, flush=True)
    if path := os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(path, "a") as f:
            f.write(text + "\n")


def export(commit, src):
    """The files of the commit, and nothing else."""
    src.mkdir(parents=True)
    tar = subprocess.Popen(["git", "archive", "--format=tar", commit], cwd=ROOT, stdout=subprocess.PIPE)
    run("tar", "-x", "-C", src, cwd=ROOT, stdin=tar.stdout)
    tar.stdout.close()
    if tar.wait() != 0:
        stop(f"can't read {commit}")


def esphome_version(src):
    want = re.search(r'ESPHOME_VERSION: "([\d.]+)"', (src / ".github/workflows/caravan.yml").read_text())[1]
    have = subprocess.run([sys.executable, "-m", "esphome", "version"], capture_output=True, text=True).stdout
    if f"{want}\n" not in have.replace("Version: ", "") + "\n":
        stop(f"this needs ESPHome {want}, not {have.strip() or 'none'}")


def fill_page(src):
    """The page carries the templates and languages of this release, so they work without internet."""
    run(sys.executable, ".github/scripts/tailscale_update.py", "check", cwd=src)
    run(sys.executable, ".github/scripts/templates.py", "--check", cwd=src)
    templates = [json.loads(p.read_text()) for p in sorted(src.glob("templates/*/*.json"))]
    page = src / "web/caravan_ui.js"
    text, old = page.read_text(), "var BUILTIN = [];"
    if text.count(old) != 1:
        stop("BUILTIN marker missing in the page")
    page.write_text(text.replace(old, "var BUILTIN = " + json.dumps(templates, separators=(",", ":")) + ";"))
    print(f"{len(templates)} templates in the page")
    run(sys.executable, "web/lang/lang.py", "check", cwd=src)
    run(sys.executable, "web/lang/lang.py", "bundle", "web/caravan_ui.js", cwd=src)


def compile_board(src, out, board, version):
    build = src / "firmware/.esphome/build/openarc"
    shutil.rmtree(build, ignore_errors=True)  # never the board before's files
    log = out / f"build-{board}.log"
    with open(log, "w") as f:
        done = subprocess.run(
            [sys.executable, "-m", "esphome", "-s", "version", version, "-s", "components_source", "../components",
             "compile", f"firmware/caravan-{board}.yaml"], cwd=src, stdout=f, stderr=subprocess.STDOUT)
    lines = log.read_text(errors="replace").splitlines()
    if done.returncode != 0:
        print("\n".join(lines[-60:]))
        stop(f"{board} did not build, see {log}")
    summary(f"## {board}\n" + "\n".join(x for x in lines if re.match(r"(RAM|Flash):", x)))
    found = {}
    for name in ("firmware.ota.bin", "firmware.factory.bin", "firmware.elf"):
        files = sorted(build.rglob(name))
        if not files:
            stop(f"{board}: no {name}")
        found[name] = files[0]
    elf = out / "elf" / f"caravan-{board}-{version}.elf"
    shutil.copy(found["firmware.elf"], elf)
    ram = subprocess.run([sys.executable, ".github/scripts/ram_check.py", board, elf, build / "sdkconfig.openarc"],
                         cwd=src, capture_output=True, text=True)
    summary(ram.stdout + ram.stderr)
    if ram.returncode != 0:
        stop(f"{board} needs more internal RAM than it can spare")
    return found["firmware.ota.bin"], found["firmware.factory.bin"]


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    p.add_argument("version", help="1.10.00, or anything else for a test build")
    p.add_argument("--commit", default="HEAD")
    p.add_argument("--out", type=pathlib.Path, required=True, help="a new folder")
    a = p.parse_args()
    if a.out.exists() and any(a.out.iterdir()):
        stop(f"{a.out} is not empty")
    if re.fullmatch(r"\d+\.\d\d\.\d\d", a.version):  # a release: built from its tag and nothing else
        ids = [subprocess.run(["git", "rev-parse", "--verify", "-q", f"{x}^{{commit}}"], cwd=ROOT, capture_output=True,
                              text=True).stdout for x in (f"v{a.version}", a.commit)]
        if not ids[0] or ids[0] != ids[1]:
            stop(f"{a.commit} is not the commit tagged v{a.version}")
    out = a.out.resolve()
    src, site = out / "src", out / "site"
    export(a.commit, src)
    esphome_version(src)
    fill_page(src)

    shutil.copytree(src / "installer", site)
    (site / "img").mkdir()
    shutil.copy(src / "docs/images/wizard.png", site / "img")
    shutil.copytree(src / "templates", site / "templates")
    # The demo runs this release's page, templates included, against a fake unit in the browser.
    (site / "demo").mkdir()
    for f in ("web/demo/index.html", "web/demo/demo.js", "web/caravan_ui.js"):
        shutil.copy(src / f, site / "demo")
    for f in (site / "index.html", site / "demo/demo.js"):
        f.write_text(f.read_text().replace("__VERSION__", a.version))

    (out / "elf").mkdir()
    for board, name in BOARDS.items():
        ota, factory = f"caravan-{board}-{a.version}.ota.bin", f"caravan-{board}-{a.version}.factory.bin"
        built_ota, built_factory = compile_board(src, out, board, a.version)
        shutil.copy(built_ota, site / ota)
        shutil.copy(built_factory, site / factory)
        # One file serves both the web installer (parts) and the unit's updates (ota).
        manifest = {
            "name": f"Openarc ({name})",
            "version": a.version,
            "home_assistant_domain": "esphome",
            "new_install_prompt_erase": True,
            "builds": [{
                "chipFamily": "ESP32-S3",
                "parts": [{"path": factory, "offset": 0}],
                "ota": {
                    "path": ota,
                    "md5": hashlib.md5((site / ota).read_bytes()).hexdigest(),
                    "release_url": f"https://github.com/{REPO}/releases/tag/v{a.version}",
                    "summary": f"Openarc {a.version}",
                },
            }],
        }
        (site / f"{board}.json").write_text(json.dumps(manifest, indent=2))
    print(f"built {a.version} from {a.commit} in {out}, not signed")


if __name__ == "__main__":
    main()
