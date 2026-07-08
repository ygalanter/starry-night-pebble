#!/usr/bin/env python3
"""Open the Clay settings page for an emulator, bypassing Chrome's Local
Network Access block.

The stock `pebble emu-app-config` serves the config page through the public
clay.pebble.com proxy, and Chrome now blocks public pages from connecting to
localhost, so saving settings fails with "The connection is blocked because
it was initiated by a public page...". This script renders the identical
page locally (tools/emu-config-page.js) and hands it to
`pebble emu-app-config --file`, keeping the whole flow file:// -> localhost,
which Chrome allows.

Usage: tools/emu-config.py [platform]    (default: basalt)

Requires a prior `pebble build` (for build/js/message_keys.json) and the
watchface installed in the target emulator.
"""
import dbm.dumb
import glob
import json
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.realpath(__file__)))


def app_uuid():
    with open(os.path.join(ROOT, "package.json")) as f:
        return json.load(f)["pebble"]["uuid"]


def read_saved_settings(platform):
    """Best-effort read of Clay's saved settings from pypkjs localStorage,
    so the page shows current values instead of defaults."""
    pattern = os.path.expanduser(
        "~/.pebble-sdk/*/{}/localstorage/{}".format(platform, app_uuid())
    )
    for base in sorted(glob.glob(pattern + ".dat"), key=os.path.getmtime, reverse=True):
        try:
            with dbm.dumb.open(base[: -len(".dat")], "r") as db:
                for key in db.keys():
                    if b"clay-settings" in key:
                        return db[key].decode("utf-8")
        except Exception:
            pass
    return "{}"


def main():
    platform = sys.argv[1] if len(sys.argv) > 1 else "basalt"

    if not os.path.exists(os.path.join(ROOT, "build", "js", "message_keys.json")):
        sys.exit("build/js/message_keys.json not found - run `pebble build` first")

    env = dict(os.environ, CLAY_SETTINGS=read_saved_settings(platform))
    page = subprocess.run(
        ["node", os.path.join(ROOT, "tools", "emu-config-page.js"), platform],
        env=env, capture_output=True, text=True, check=True,
    ).stdout

    # Home dir rather than /tmp: snap-packaged browsers can't read /tmp.
    fd, path = tempfile.mkstemp(
        dir=os.path.expanduser("~"), prefix=".starry-emu-config-", suffix=".html"
    )
    try:
        with os.fdopen(fd, "w") as f:
            f.write(page)
        subprocess.run(
            ["pebble", "emu-app-config", "--emulator", platform, "--file", path],
            check=False,
        )
    finally:
        os.unlink(path)


if __name__ == "__main__":
    main()
