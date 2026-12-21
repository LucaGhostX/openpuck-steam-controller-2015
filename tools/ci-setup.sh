#!/usr/bin/env bash
# Install only the dependencies locked by this source revision.
set -euo pipefail
cd "$(dirname "$0")/.."
mapfile -t lock < <(python3 - <<'PY'
import json
with open("build-dependencies.json") as f:
    d = json.load(f)
print(d["rp2040_core"]["index"])
print(d["rp2040_core"]["id"] + "@" + d["rp2040_core"]["version"])
print(d["pio_usb"]["name"] + "@" + d["pio_usb"]["version"])
PY
)
test "${#lock[@]}" -eq 3
arduino-cli core update-index --additional-urls "${lock[0]}"
arduino-cli core install "${lock[1]}" --additional-urls "${lock[0]}"
arduino-cli lib update-index
arduino-cli lib install --no-deps "${lock[2]}"
python3 tools/setup_mbedtls.py
make check-dependencies
