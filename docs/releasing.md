# Releasing

Units on 1.10 or later only install updates signed with this project's key. The key is not on GitHub, so a release is built and signed on the maintainer's computer, then published by GitHub.

Versions look like `1.10.00`. The last two digits go up for fixes, the middle two for new features. Always go up: units never install an older version by themselves.

You need Python with the ESPHome version named in [`caravan.yml`](../.github/workflows/caravan.yml), and `gh` signed in.

1. Tag the reviewed commit and push the tag. This publishes nothing.

   ```bash
   git tag v1.10.00 <commit> && git push origin v1.10.00
   ```

2. Build it. The script works on its own copy of that commit.

   ```bash
   python3 tools/build_release.py 1.10.00 --commit <commit> --out ~/release-1.10.00
   ```

3. Sign it. Pipe the private key straight from where it is kept. Don't save it to a file.

   ```bash
   <command that prints the key> | python3 tools/sign_release.py ~/release-1.10.00/site
   ```

4. Put it up as a draft.

   ```bash
   cd ~/release-1.10.00 && tar -czf site.tar.gz -C site .
   gh release create v1.10.00 --draft --verify-tag --title v1.10.00 --notes-file notes.md site.tar.gz site/*.bin elf/*.elf
   ```

5. Publish. GitHub checks every update is signed, updates the web installer, then makes the release public.

   ```bash
   gh workflow run caravan.yml --ref v1.10.00 -f publish=true
   ```

## Pulling a bad release

Units that install updates automatically wait 3 days after they first see a release, so a bad one can be pulled before then. Release the last good code again with a higher version. Units that already have the bad one get the good one too, and the 3 days start again.

## The keys

Units trust the two keys in [`caravan-signing.yaml`](../firmware/caravan-signing.yaml). The second is a spare, kept offline. If the main key is lost or leaked, make a new key and release a version that lists the new key and the spare, signed with the spare. Keep signing with the spare for as long as you can: a unit that was switched off all that time trusts only the old key and the spare, and needs an update over USB once releases are signed with the new key. Then release one signed with the new key that lists it and a new spare.

Signing protects units if someone gets into the GitHub account or the download is changed on the way: they can't make an update a unit will take. The signature also covers the board and version inside each image, so an old release can't be passed off as a new one, or another board's as this one's. Someone in the GitHub account can still offer an old release under its own version: units don't install it by themselves, but **Install update** would. Signing doesn't protect against a mistake in a release that was signed, against someone who has the key, or against someone holding the unit. USB installs aren't checked, and that includes the web installer.

## Your own version

Put your own key's digest in `caravan-signing.yaml`, or remove the `signing` line from your board's file to install updates without the check. Change `manifest_url` to where your updates are. The version in your manifest must be the one you built with, 15 characters at most.
