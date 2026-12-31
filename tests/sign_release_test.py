#!/usr/bin/env python3
"""Tests tools/sign_release.py with keys made here and thrown away. Give it an update image:

  python3 tests/sign_release_test.py <any .ota.bin from a release>
"""
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import tempfile

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import rsa

BLOCKS = 4096  # a signature sector the image given may already have

TOOL = pathlib.Path(__file__).resolve().parent.parent / "tools" / "sign_release.py"
IMAGE = pathlib.Path(sys.argv[1]).read_bytes()
sys.path.insert(0, str(TOOL.parent))
import sign_release  # noqa: E402

UNSIGNED = IMAGE[:sign_release.image_length(IMAGE)]
BOARD, VERSION = (x.split(b"\0")[0].decode() for x in (IMAGE[292:316], IMAGE[316:332]))


def mended(d):
    """The same image with its own checksum and hash put right."""
    d = bytearray(d)
    n, pos, xor = sign_release.image_length(d), 24, 0xEF
    for _ in range(d[1]):
        size = int.from_bytes(d[pos + 4:pos + 8], "little")
        for byte in d[pos + 8:pos + 8 + size]:
            xor ^= byte
        pos += 8 + size
    d[n - 33] = xor
    d[n - 32:n] = hashlib.sha256(d[:n - 32]).digest()
    return bytes(d)


def espsecure(*args):
    return subprocess.run([sys.executable, "-m", "espsecure", *map(str, args)], capture_output=True, text=True)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        keys = {}
        for name in ("main", "spare", "wrong"):
            pem = rsa.generate_private_key(public_exponent=65537, key_size=3072).private_bytes(
                serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption())
            (tmp / name).write_bytes(pem)
            espsecure("digest-sbv2-public-key", "--keyfile", tmp / name, "--output", tmp / f"{name}.digest")
            keys[name] = (pem, (tmp / f"{name}.digest").read_bytes().hex())
        trusted = tmp / "keys.yaml"
        trusted.write_text(f'substitutions:\n  signing_key: "{keys["main"][1]}"\n  spare_signing_key: {keys["spare"][1]}\n')
        site = tmp / "site"
        site.mkdir()
        image, manifest = site / "b.ota.bin", site / f"{BOARD}.json"

        def fresh(data=IMAGE, md5=None, version=VERSION, usb=UNSIGNED):
            image.write_bytes(data)
            (site / "b.factory.bin").write_bytes(b"\xff" * 0x10000 + usb + b"\xff" * 100)
            manifest.write_text(json.dumps({"name": "b", "version": version, "builds": [{"chipFamily": "ESP32-S3", "parts": [
                {"path": "b.factory.bin", "offset": 0}], "ota": {
                "path": "b.ota.bin", "md5": md5 or hashlib.md5(data).hexdigest()}}]}))

        def run(key, trusted=trusted):
            return subprocess.run([sys.executable, TOOL, site, "--keys", trusted], input=keys[key][0], capture_output=True)

        def refused(why, r):
            assert r.returncode == 1 and why in r.stderr.decode(), (why, r)
            assert b"PRIVATE KEY" not in r.stdout + r.stderr
            assert image.read_bytes() == before[0] and manifest.read_bytes() == before[1], "changed after a refusal"

        fresh()
        for key in ("main", "spare", "main"):  # each replaces the signature before it
            r = run(key)
            assert r.returncode == 0, r.stderr.decode()
            v = espsecure("verify-signature", "--version", "2", "--keyfile", tmp / key, image)
            assert v.returncode == 0, v.stdout + v.stderr
            assert json.loads(manifest.read_text())["builds"][0]["ota"]["md5"] == hashlib.md5(image.read_bytes()).hexdigest()
            assert image.read_bytes()[:len(IMAGE.rstrip(b"\xff")) - BLOCKS] == IMAGE[:len(IMAGE.rstrip(b"\xff")) - BLOCKS]

        fresh()
        before = image.read_bytes(), manifest.read_bytes()
        refused("don't trust this key", run("wrong"))
        refused("no key digests", run("main", TOOL.parent / "sign_release.py"))
        fresh(md5="0" * 32)
        before = image.read_bytes(), manifest.read_bytes()
        refused("is not the file", run("main"))
        for bad, why in ((IMAGE[:100000], "cut short"), (b"\0" * 9000, "not an ESP32")):
            fresh(bad)
            before = image.read_bytes(), manifest.read_bytes()
            refused(why, run("main"))
        assert sorted(p.name for p in site.iterdir()) == sorted([manifest.name, "b.factory.bin", "b.ota.bin"])

        # Another version or board than the manifest says, or another image for USB.
        fresh(version="9.99.99")
        before = image.read_bytes(), manifest.read_bytes()
        refused(f"is {VERSION} for {BOARD}, not 9.99.99", run("main"))
        fresh(usb=UNSIGNED[:-1] + b"?")
        before = image.read_bytes(), manifest.read_bytes()
        refused("same firmware", run("main"))
        fresh(mended(IMAGE[:288] + b"\0" * 44 + IMAGE[332:]))
        before = image.read_bytes(), manifest.read_bytes()
        refused("doesn't say which board", run("main"))
        fresh()
        manifest.rename(site / "other.json")
        r = run("main")
        assert r.returncode == 1 and b"not " in r.stderr and b"for other" in r.stderr, r
        (site / "other.json").unlink()

        # Checking a release: no key, and nothing changes.
        def checked(*more):
            before = image.read_bytes(), manifest.read_bytes()
            r = subprocess.run([sys.executable, TOOL, site, "--keys", trusted, "--check", *more],
                               stdin=subprocess.DEVNULL, capture_output=True)
            assert before == (image.read_bytes(), manifest.read_bytes())
            return r.returncode, r.stderr.decode()

        fresh(UNSIGNED)
        assert "not signed" in checked()[1]
        assert run("main").returncode == 0
        assert checked("--version", VERSION)[0] == 0
        assert f"offers {VERSION}, not 2" in checked("--version", "2")[1]
        good = image.read_bytes()
        altered = good[:5000] + bytes([good[5000] ^ 1]) + good[5001:]
        fresh(altered, usb=altered)
        assert "image is damaged" in checked()[1]
        altered = mended(altered)
        fresh(altered, usb=altered)
        assert "does not match" in checked()[1]
        fresh(good)
        assert checked("--boards", BOARD)[0] == 0 and "not atoms3r,x" in checked("--boards", "atoms3r,x")[1]
        for part, why in (("ota", "no update"), ("parts", "no image for the web")):
            fresh(good)
            m = json.loads(manifest.read_text())
            del m["builds"][0][part]
            manifest.write_text(json.dumps(m))
            assert why in checked()[1]
        fresh(good[:-4096] + good[-4096:-3000] + b"\0" + good[-2999:])
        assert "block is damaged" in checked()[1]

        # Changing keys: a release that lists a new key and the spare, signed with the spare.
        fresh()
        assert run("spare").returncode == 0
        trusted.write_text(f'  signing_key: "{keys["wrong"][1]}"\n  spare_signing_key: "{keys["spare"][1]}"\n')
        assert checked("--version", VERSION)[0] == 0
        fresh()
        assert run("main").returncode == 1 and run("wrong").returncode == 0
        trusted.write_text(f'  signing_key: "{keys["main"][1]}"\n  spare_signing_key: "{keys["spare"][1]}"\n')

        # A failure part way through puts everything back, and it can be run again.
        fresh()
        before = {p.name: p.read_bytes() for p in site.iterdir()}
        real, calls = os.replace, []

        def failing(src, dst):
            calls.append(dst)
            if len(calls) == 3:
                raise OSError("disk full")
            real(src, dst)

        os.replace = failing
        try:
            sign_release.replace_all({p: b"new" for p in sorted(site.iterdir())})
            raise AssertionError("no failure")
        except OSError:
            pass
        finally:
            os.replace = real
        assert {p.name: p.read_bytes() for p in site.iterdir()} == before
        assert run("main").returncode == 0
    print("sign_release: all passed")


main()
