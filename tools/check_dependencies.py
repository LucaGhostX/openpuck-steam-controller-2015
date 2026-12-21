#!/usr/bin/env python3
"""Check the locked build dependencies without installing or updating anything."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tarfile

import setup_mbedtls

ROOT = Path(__file__).resolve().parents[1]
LOCK = json.loads((ROOT / "build-dependencies.json").read_text(encoding="utf-8"))


def cli_json(cli, *args):
    try:
        result = subprocess.run([cli, *args, "--json"], check=True,
                                capture_output=True, encoding="utf-8-sig",
                                timeout=60)
        return json.loads(result.stdout)
    except FileNotFoundError as e:
        raise ValueError(f"Arduino CLI not found: {cli}") from e
    except subprocess.CalledProcessError as e:
        raise ValueError(f"Arduino CLI {' '.join(args)} failed: {e.stderr.strip()}") from e
    except (subprocess.TimeoutExpired, ValueError) as e:
        raise ValueError(f"Cannot read Arduino CLI {' '.join(args)}: {e}") from e


def expect_version(name, found, expected, fix):
    if found != expected:
        raise ValueError(f"{name}: expected {expected}, found {found or 'not installed'}. {fix}")
    print(f"{name}: {found}")


def check_cli(cli):
    version = cli_json(cli, "version")
    expect_version("Arduino CLI", version.get("VersionString") or
                   version.get("version_string") or version.get("version"),
                   LOCK["arduino_cli"]["version"],
                   f"Install the pinned CLI: {LOCK['arduino_cli']['release']}")

    core = LOCK["rp2040_core"]
    platforms = cli_json(cli, "core", "list").get("platforms", [])
    matches = [p for p in (platforms or []) if p.get("id") == core["id"]]
    if len(matches) > 1:
        raise ValueError("Multiple RP2040 platform entries; install only the locked platform.")
    expect_version(core["id"], matches[0].get("installed_version") if matches else None,
                   core["version"],
                   f"Run arduino-cli core install {core['id']}@{core['version']} "
                   f"--additional-urls {core['index']}")

    pio = LOCK["pio_usb"]
    entries = cli_json(cli, "lib", "list").get("installed_libraries", [])
    libraries = [entry["library"] for entry in (entries or [])]
    matches = [lib for lib in libraries if lib.get("name") == pio["name"]]
    if len(matches) > 1:
        raise ValueError("Multiple Pico PIO USB installations; keep only the locked version.")
    expect_version(pio["name"], matches[0].get("version") if matches else None,
                   pio["version"],
                   f'Run arduino-cli lib install --no-deps "{pio["name"]}@{pio["version"]}"')

    # The default list excludes libraries bundled in installed platforms.
    # A sketchbook copy could take precedence over the core's TinyUSB.
    if any(lib.get("name", "").casefold() == "adafruit tinyusb library"
           for lib in libraries):
        raise ValueError("External Adafruit TinyUSB Library detected. "
                         "Move it out of the sketchbook for this build; use the core-bundled copy.")
    print("TinyUSB and ARM toolchain: managed by the pinned Arduino-Pico package")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", default="arduino-cli")
    parser.add_argument("--without-mbedtls", action="store_true",
                        help="Legacy diagnostic/forced-mode build without the PS4 backend")
    args = parser.parse_args()
    try:
        check_cli(args.cli)
        if not args.without_mbedtls:
            setup_mbedtls.check_cache()
    except (OSError, ValueError, KeyError, TypeError, AttributeError, tarfile.TarError) as e:
        print(f"Dependency check failed: {e}", file=sys.stderr)
        return 1
    print("Locked build dependencies verified.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
