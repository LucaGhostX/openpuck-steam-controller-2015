#!/usr/bin/env bash
# Produce independent builds and retain the ELF/map for release review.
set -euo pipefail
cd "$(dirname "$0")/.."
case "${1:-}" in
  0) variant=Standard ;;
  1) variant=Debug ;;
  *) echo "Usage: $0 0|1" >&2; exit 2 ;;
esac
mkdir -p release_assets/review
rm -f "release_assets/OpenPuck-$variant.uf2"
rm -rf "release_assets/review/$variant" build
make build DIAGNOSTICS="$1" PS4_LOG=1
test -s build/OpenPuck.uf2
test -s build/OpenPuck.ino.elf
test -s build/OpenPuck.ino.map
mkdir -p "release_assets/review/$variant"
cp build/OpenPuck.ino.elf "release_assets/review/$variant/"
# The board package may place the map differently; retain all generated maps.
while IFS= read -r -d '' map; do
  target="release_assets/review/$variant/${map#build/}"
  mkdir -p "$(dirname "$target")"
  cp "$map" "$target"
done < <(find build -type f -name '*.map' -print0)
cp build/OpenPuck.uf2 "release_assets/OpenPuck-$variant.uf2"
sha256sum "release_assets/OpenPuck-$variant.uf2"
