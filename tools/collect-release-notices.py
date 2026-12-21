#!/usr/bin/env python3
"""Collect installed dependency licensing evidence for maintainer review."""
import json
from pathlib import Path
import shutil
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
output = Path(sys.argv[1]).resolve()
config = json.loads(subprocess.check_output(
    ["arduino-cli", "config", "dump", "--format", "json"], text=True
))
dirs = config["directories"]
data = Path(dirs["data"])
user = Path(dirs["user"])
lock = json.loads((root / "build-dependencies.json").read_text())
packages = data / "packages" / "rp2040"
core = packages / "hardware" / "rp2040" / lock["rp2040_core"]["version"]
# Resolve the installed PIO library from the CLI, rather than guessing its folder name.
libs = json.loads(subprocess.check_output(["arduino-cli", "lib", "list", "--json"], text=True))
pio = [x["library"] for x in libs["installed_libraries"]
       if x["library"]["name"] == lock["pio_usb"]["name"]]
if len(pio) != 1:
    raise SystemExit("Cannot identify the locked PIO USB installation")
pio_path = Path(pio[0].get("install_dir") or pio[0].get("source_dir") or
                user / "libraries" / "Pico_PIO_USB")
sources = {
    "Arduino-Pico": core,
    "RP2040-tools": packages / "tools",
    "Pico-PIO-USB": pio_path,
    "MbedTLS": root / "third_party" / "OpenPuckMbedTLS",
}
for label, source in sources.items():
    if not source.is_dir():
        raise SystemExit(f"Dependency directory missing: {label}")
    count = 0
    for p in sorted(source.rglob("*")):
        if not p.is_file():
            continue
        name = p.name.upper()
        if not name.startswith(("LICENSE", "LICENCE", "COPYING", "COPYRIGHT",
                                "NOTICE", "LICENSING")):
            continue
        dest = output / label / p.relative_to(source)
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(p, dest)
        count += 1
    print(f"{label}: {count} candidate notice files")
    if label != "RP2040-tools" and count == 0:
        raise SystemExit(f"No notices found: {label}")
